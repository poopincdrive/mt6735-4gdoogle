/*
 * btif_hci.c - MTK 旧版 STP(over BTIF) → 标准 Linux hci_core 兼容层
 *
 * 目标：让 BlueZ 原生看到 hci0。固件上电/patch 下载仍由 wmtd 负责，
 * 本模块只做 STP ↔ H4 字节流转换。
 *
 * RX: 固件 → BTIF → STP 解析（f_bluez=1 时直通 mtk_wcn_sys_if_rx）
 *     → if_rx 回调（本模块） → hci_recv_frame
 * TX: BlueZ → hci_core → send 回调（本模块） → mtk_wcn_stp_send_data(BT_TASK_INDX)
 *     → STP 封装旧格式帧 → BTIF
 *
 * 时序：register 只在 hci open（用户态 hciconfig hci0 up）时执行，
 * 此时 wmtd 早已完成 patch 下载，天然满足时序约束。
 *
 * 生命周期：STP 侧对 if_rx 回调使用 RCU 保护
 * （mtk_wcn_stp_register_if_rx(NULL) 会 synchronize_rcu() 等在途回调退出），
 * 因此 close()/exit() 里先注销回调再释放 hdev/g_bhd 是安全的。
 * /dev/stpbt（MTK 原生蓝牙栈）和 BlueZ HCI 互斥，不能同时打开。
 */

#include <linux/module.h>
#include <linux/kernel.h>
#include <linux/init.h>
#include <linux/slab.h>
#include <linux/errno.h>
#include <linux/skbuff.h>
#include <linux/mutex.h>
#include <linux/compiler.h>
#include <linux/workqueue.h>
#include <linux/delay.h>
#include <linux/atomic.h>
#include <linux/spinlock.h>

#include <net/bluetooth/bluetooth.h>
#include <net/bluetooth/hci_core.h>

#include "osal_typedef.h"
#include "stp_exp.h"
#include "wmt_exp.h"

#define VERSION "0.4"
#define DRIVER_NAME "btif_hci"

#define BHC_INFO(fmt, ...) pr_debug(DRIVER_NAME ": " fmt, ##__VA_ARGS__)
#define BHC_WARN(fmt, ...) pr_warn(DRIVER_NAME ": " fmt, ##__VA_ARGS__)
#define BHC_ERR(fmt, ...) pr_err(DRIVER_NAME ": " fmt, ##__VA_ARGS__)

struct btif_hci_data {
	struct hci_dev *hdev;
	bool opened;
	bool reset_cb_registered;
	bool removed;
	atomic_t in_reset;
	atomic_t reset_pending;
	atomic_t cb_inflight;
	struct work_struct reset_work;
};

static struct btif_hci_data *g_bhd;
static DEFINE_MUTEX(btif_hci_mtx);
static DEFINE_SPINLOCK(btif_hci_cb_lock);

/* RX: STP 解包后的 H4 字节流（首字节为 pkt_type） */
static void btif_hci_if_rx(const UINT8 *data, INT32 size)
{
	struct btif_hci_data *bhd = READ_ONCE(g_bhd);
	struct hci_dev *hdev;
	struct sk_buff *skb;
	__u8 pkt_type;

	if (!bhd || !(hdev = READ_ONCE(bhd->hdev)) || size < 1)
		return;

	/* Whole-chip reset 期间丢弃旧固件的残余数据 */
	if (atomic_read(&bhd->in_reset))
		return;

	/* 只在 HCI 已 open 时接收；close 后/期间到达的旧包直接丢弃 */
	if (!READ_ONCE(bhd->opened))
		return;

	pkt_type = data[0];
	switch (pkt_type) {
	case HCI_EVENT_PKT:
	case HCI_ACLDATA_PKT:
	case HCI_SCODATA_PKT:
		break;
	default:
		pr_warn_ratelimited(DRIVER_NAME ": if_rx unknown type 0x%02x, drop %d bytes\n",
				    pkt_type, size);
		return;
	}

	/* data[0] 是 H4 pkt_type，不进 skb 载荷（hci_core 只认载荷） */
	skb = bt_skb_alloc(size - 1, GFP_ATOMIC);
	if (!skb)
		return;

	memcpy(skb_put(skb, size - 1), data + 1, size - 1);
	bt_cb(skb)->pkt_type = pkt_type;
	hdev->stat.byte_rx += size - 1;

	/* hci_recv_frame() always consumes the skb, including on error.
	 * Do NOT free it here again. */
	hci_recv_frame(hdev, skb);
}

static void btif_hci_reset_work(struct work_struct *work)
{
	struct btif_hci_data *bhd =
		container_of(work, struct btif_hci_data, reset_work);
	struct hci_dev *hdev;
	int err;

	mutex_lock(&btif_hci_mtx);
	hdev = READ_ONCE(bhd->hdev);
	/* If hci0 is still open, inject HCI Hardware Error so hci_core
	 * closes and reopens the device (calls btif_hci_close/open).
	 * in_reset stays set until btif_hci_open() re-registers if_rx, so
	 * packets from the newly reset firmware are not delivered to the
	 * stale hci0 instance. */
	if (g_bhd == bhd && hdev && READ_ONCE(bhd->opened)) {
		BHC_INFO("%s: injecting HCI hardware error to recover hci0\n",
			 DRIVER_NAME);
		err = hci_reset_dev(hdev);
		if (err) {
			BHC_WARN("%s: hci_reset_dev failed %d\n",
				 DRIVER_NAME, err);
			atomic_set(&bhd->in_reset, 0);
		}
	} else {
		atomic_set(&bhd->in_reset, 0);
	}
	mutex_unlock(&btif_hci_mtx);
}

/* WMT whole-chip reset callback (runs in WMT thread; must not sleep). */
static void btif_hci_reset_cb(ENUM_WMTDRV_TYPE_T src,
			      ENUM_WMTDRV_TYPE_T dst,
			      ENUM_WMTMSG_TYPE_T type,
			      PVOID buf, UINT32 sz)
{
	struct btif_hci_data *bhd;
	ENUM_WMTRSTMSG_TYPE_T msg;
	unsigned long flags;

	if (src != WMTDRV_TYPE_WMT || dst != WMTDRV_TYPE_BT ||
	    type != WMTMSG_TYPE_RESET || !buf || sz < sizeof(msg))
		return;
	memcpy(&msg, buf, sizeof(msg));

	spin_lock_irqsave(&btif_hci_cb_lock, flags);
	bhd = g_bhd;
	if (!bhd || bhd->removed) {
		spin_unlock_irqrestore(&btif_hci_cb_lock, flags);
		return;
	}
	atomic_inc(&bhd->cb_inflight);
	spin_unlock_irqrestore(&btif_hci_cb_lock, flags);

	if (msg == WMTRSTMSG_RESET_START) {
		atomic_set(&bhd->in_reset, 1);
		atomic_set(&bhd->reset_pending,
			   READ_ONCE(bhd->opened) ? 1 : 0);
		BHC_INFO("%s: whole-chip reset start (opened=%d)\n",
			 DRIVER_NAME, READ_ONCE(bhd->opened) ? 1 : 0);
	} else if (msg == WMTRSTMSG_RESET_END ||
		   msg == WMTRSTMSG_RESET_END_FAIL) {
		bool was_open = atomic_xchg(&bhd->reset_pending, 0) != 0;

		if (was_open) {
			BHC_INFO("%s: whole-chip reset %s, scheduling hci0 recovery\n",
				 DRIVER_NAME,
				 msg == WMTRSTMSG_RESET_END ? "end" : "failed");
			schedule_work(&bhd->reset_work);
		} else {
			atomic_set(&bhd->in_reset, 0);
			BHC_INFO("%s: whole-chip reset %s (hci0 closed)\n",
				 DRIVER_NAME,
				 msg == WMTRSTMSG_RESET_END ? "end" : "failed");
		}
	}

	atomic_dec(&bhd->cb_inflight);
}

static int btif_hci_open(struct hci_dev *hdev)
{
	struct btif_hci_data *bhd;
	INT32 ret;

	mutex_lock(&btif_hci_mtx);
	bhd = g_bhd;
	if (!bhd || bhd->hdev != hdev) {
		mutex_unlock(&btif_hci_mtx);
		return -ENODEV;
	}

	/* /dev/stpbt (MTK native BT stack) 和 BlueZ HCI 互斥 */
	if (mtk_wcn_stp_bt_cdev_is_opened() == MTK_WCN_BOOL_TRUE) {
		BHC_ERR("%s: /dev/stpbt is open, refusing BlueZ HCI mode\n", DRIVER_NAME);
		mutex_unlock(&btif_hci_mtx);
		return -EBUSY;
	}

	/* func_on is idempotent: if wmtd already powered BT it returns
	 * immediately, otherwise it drives the power-on + patch download
	 * (wmtd-lite answers "srh_patch"). */
	ret = mtk_wcn_wmt_func_on(WMTDRV_TYPE_BT);
	if (ret == MTK_WCN_BOOL_FALSE) {
		BHC_ERR("%s: wmt_func_on(BT) failed\n", DRIVER_NAME);
		mutex_unlock(&btif_hci_mtx);
		return -EIO;
	}

	if (!mtk_wcn_stp_is_ready()) {
		int i;

		for (i = 0; i < 100; i++) {
			msleep(20);
			if (mtk_wcn_stp_is_ready())
				break;
		}
	}
	if (!mtk_wcn_stp_is_ready()) {
		BHC_WARN("%s: STP not ready after func_on (2s)\n", DRIVER_NAME);
		mtk_wcn_wmt_func_off(WMTDRV_TYPE_BT);
		mutex_unlock(&btif_hci_mtx);
		return -EAGAIN;
	}

	/* 先注册 if_rx 再切 BlueZ 直通，避免中间窗口的 BT 包无人接收。
	 * 注册/注销由 STP 侧 RCU 保护，与 if_rx 回调同步。 */
	atomic_set(&bhd->in_reset, 0);
	mtk_wcn_stp_register_if_rx(btif_hci_if_rx);
	mtk_wcn_stp_set_bluez(MTK_WCN_BOOL_TRUE);
	WRITE_ONCE(bhd->opened, true);

	mutex_unlock(&btif_hci_mtx);
	BHC_INFO("%s: opened, bluez direct mode on\n", DRIVER_NAME);
	return 0;
}

static int btif_hci_close(struct hci_dev *hdev)
{
	struct btif_hci_data *bhd;

	mutex_lock(&btif_hci_mtx);
	bhd = g_bhd;
	if (!bhd || !READ_ONCE(bhd->opened)) {
		mutex_unlock(&btif_hci_mtx);
		return 0;
	}

	WRITE_ONCE(bhd->opened, false);
	mtk_wcn_stp_set_bluez(MTK_WCN_BOOL_FALSE);
	/* 等所有在途 if_rx 回调退出（RCU），之后再不会进入本模块 */
	mtk_wcn_stp_register_if_rx(NULL);
	mtk_wcn_wmt_func_off(WMTDRV_TYPE_BT);

	mutex_unlock(&btif_hci_mtx);
	BHC_INFO("%s: closed\n", DRIVER_NAME);
	return 0;
}

static int btif_hci_flush(struct hci_dev *hdev)
{
	return 0;
}

/* TX: H4 包（skb 含 pkt_type 在 bt_cb）→ STP */
static int btif_hci_send(struct hci_dev *hdev, struct sk_buff *skb)
{
	INT32 ret;
	UINT8 type;
	UINT32 plen;

	if (!test_bit(HCI_RUNNING, &hdev->flags)) {
		kfree_skb(skb);
		return -EBUSY;
	}

	/* STP 层需要 H4 完整帧（首字节 pkt_type）。hci_core 下发的 TX
	 * skb 在 data 前有 headroom，直接用 skb_push 写入 type，避免每包
	 * kmalloc + memcpy（与 hci_ll / hci_vhci 做法一致）。 */
	plen = skb->len;
	type = bt_cb(skb)->pkt_type;
	memcpy(skb_push(skb, 1), &type, 1);

	ret = mtk_wcn_stp_send_data(skb->data, skb->len, BT_TASK_INDX);
	kfree_skb(skb);

	if (ret < 0) {
		BHC_ERR("%s: stp_send_data failed %d\n", DRIVER_NAME, ret);
		return -EIO;
	}

	hdev->stat.byte_tx += plen;
	return 0;
}

/* MTK vendor command HCI_VS_MTK_WRITE_BD_ADDR (0xFC1A), same as btmtk_set_bdaddr. */
static int btif_hci_set_bdaddr(struct hci_dev *hdev, const bdaddr_t *bdaddr)
{
	struct sk_buff *skb;
	int err;

	if (!test_bit(HCI_RUNNING, &hdev->flags))
		return -EBUSY;

	skb = __hci_cmd_sync(hdev, 0xfc1a, 6, bdaddr, HCI_INIT_TIMEOUT);
	if (IS_ERR(skb)) {
		err = PTR_ERR(skb);
		BHC_ERR("%s: set_bdaddr failed %d\n", DRIVER_NAME, err);
		return err;
	}
	kfree_skb(skb);
	BHC_INFO("%s: set_bdaddr accepted\n", DRIVER_NAME);
	return 0;
}

static int __init btif_hci_init(void)
{
	struct hci_dev *hdev;

	BHC_INFO("%s: MTK STP/BTIF -> HCI bridge ver %s\n", DRIVER_NAME, VERSION);

	g_bhd = kzalloc(sizeof(*g_bhd), GFP_KERNEL);
	if (!g_bhd)
		return -ENOMEM;

	atomic_set(&g_bhd->in_reset, 0);
	atomic_set(&g_bhd->reset_pending, 0);
	atomic_set(&g_bhd->cb_inflight, 0);
	INIT_WORK(&g_bhd->reset_work, btif_hci_reset_work);

	hdev = hci_alloc_dev();
	if (!hdev) {
		kfree(g_bhd);
		g_bhd = NULL;
		return -ENOMEM;
	}

	g_bhd->hdev = hdev;
	hdev->bus = HCI_VIRTUAL;
	hci_set_drvdata(hdev, g_bhd);

	/* connac firmware returns 0x30 for Read Local Extended Features
	 * page >= 2; let hci_core skip the page instead of failing open. */
	hci_set_quirk(hdev, HCI_QUIRK_BROKEN_LOCAL_EXT_FEATURES_PAGE_2);

	hdev->open  = btif_hci_open;
	hdev->close = btif_hci_close;
	hdev->flush = btif_hci_flush;
	hdev->send  = btif_hci_send;
	hdev->set_bdaddr = btif_hci_set_bdaddr;

	if (hci_register_dev(hdev) < 0) {
		BHC_ERR("%s: can't register HCI device\n", DRIVER_NAME);
		hci_free_dev(hdev);
		kfree(g_bhd);
		g_bhd = NULL;
		return -ENODEV;
	}

	if (mtk_wcn_wmt_msgcb_reg(WMTDRV_TYPE_BT, btif_hci_reset_cb) ==
	    MTK_WCN_BOOL_TRUE)
		g_bhd->reset_cb_registered = true;
	else
		BHC_WARN("%s: register WMT reset callback failed\n",
			 DRIVER_NAME);

	return 0;
}

static void __exit btif_hci_exit(void)
{
	struct btif_hci_data *bhd = g_bhd;
	bool was_opened;

	if (!bhd)
		return;

	if (bhd->reset_cb_registered) {
		unsigned long flags;

		spin_lock_irqsave(&btif_hci_cb_lock, flags);
		bhd->removed = true;
		spin_unlock_irqrestore(&btif_hci_cb_lock, flags);
		mtk_wcn_wmt_msgcb_unreg(WMTDRV_TYPE_BT);
		/* 等待在途 reset 回调退出，之后不会再进入本模块 */
		while (atomic_read(&bhd->cb_inflight))
			msleep(1);
	} else {
		bhd->removed = true;
	}

	/* 持锁摘掉 STP 直通回调，挡住并发的 hdev->open()；register_if_rx(NULL)
	 * 会 synchronize_rcu() 等在途 if_rx 退出，之后本模块代码不会再被
	 * STP RX 路径调用，才能安全释放 hdev / bhd。 */
	mutex_lock(&btif_hci_mtx);
	was_opened = READ_ONCE(bhd->opened);
	WRITE_ONCE(bhd->opened, false);
	mtk_wcn_stp_set_bluez(MTK_WCN_BOOL_FALSE);
	mtk_wcn_stp_register_if_rx(NULL);
	if (was_opened)
		mtk_wcn_wmt_func_off(WMTDRV_TYPE_BT);
	g_bhd = NULL;
	mutex_unlock(&btif_hci_mtx);
	cancel_work_sync(&bhd->reset_work);

	if (bhd->hdev) {
		hci_unregister_dev(bhd->hdev);
		hci_free_dev(bhd->hdev);
	}
	kfree(bhd);
}

module_init(btif_hci_init);
module_exit(btif_hci_exit);

MODULE_AUTHOR("WWR project");
MODULE_DESCRIPTION("MTK STP(BTIF) to standard HCI bridge ver " VERSION);
MODULE_VERSION(VERSION);
MODULE_LICENSE("GPL");
