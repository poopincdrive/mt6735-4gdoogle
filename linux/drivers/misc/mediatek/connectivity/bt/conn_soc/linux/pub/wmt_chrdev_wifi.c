/*
* Copyright (C) 2011-2014 MediaTek Inc.
*
* This program is free software: you can redistribute it and/or modify it under the terms of the
* GNU General Public License version 2 as published by the Free Software Foundation.
*
* This program is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY;
* without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
* See the GNU General Public License for more details.
*
* You should have received a copy of the GNU General Public License along with this program.
* If not, see <http://www.gnu.org/licenses/>.
*/

#include <linux/init.h>
#include <linux/module.h>
#include <linux/types.h>
#include <linux/kernel.h>
#include <linux/fs.h>
#include <linux/cdev.h>
#include <linux/sched.h>
#include <asm/current.h>
#include <asm/uaccess.h>
#include <linux/fcntl.h>
#include <linux/poll.h>
#include <linux/time.h>
#include <linux/delay.h>
#include <linux/netdevice.h>
#include <linux/inetdevice.h>
#include <net/net_namespace.h>
#include <linux/string.h>
#include <linux/mutex.h>
#include <linux/wait.h>
#include <linux/atomic.h>
#include <linux/compiler.h>

#include "wmt_exp.h"
#include "stp_exp.h"

MODULE_LICENSE("Dual BSD/GPL");
MODULE_DESCRIPTION("MTK WMT WiFi char device");

#define WIFI_DRIVER_NAME "mtk_wmt_WIFI_chrdev"
#define WIFI_DEV_MAJOR 153

#define PFX                         "[MTK-WIFI] "
#define WIFI_LOG_DBG                  3
#define WIFI_LOG_INFO                 2
#define WIFI_LOG_WARN                 1
#define WIFI_LOG_ERR                  0

UINT32 gDbgLevel = WIFI_LOG_DBG;

#define WIFI_DBG_FUNC(fmt, arg...)\
	do {if (gDbgLevel >= WIFI_LOG_DBG) pr_debug(PFX "%s: " fmt, __func__ , ##arg); } while (0)
#define WIFI_INFO_FUNC(fmt, arg...)\
	do {if (gDbgLevel >= WIFI_LOG_INFO) pr_debug(PFX "%s: " fmt, __func__ , ##arg); } while (0)
#define WIFI_WARN_FUNC(fmt, arg...)\
	do {if (gDbgLevel >= WIFI_LOG_WARN) pr_debug(PFX "%s: " fmt, __func__ , ##arg); } while (0)
#define WIFI_ERR_FUNC(fmt, arg...)\
	do {if (gDbgLevel >= WIFI_LOG_ERR) pr_err(PFX "%s: " fmt, __func__ , ##arg); } while (0)
#define WIFI_TRC_FUNC(f)\
	do {if (gDbgLevel >= WIFI_LOG_DBG) pr_debug(PFX "<%s> <%d>\n", __func__, __LINE__); } while (0)

#define VERSION "1.0"

#define WLAN_IFACE_NAME "wlan0"
#if CFG_TC1_FEATURE
#define LEGACY_IFACE_NAME "legacy0"
#endif

enum {
	WLAN_MODE_HALT,
	WLAN_MODE_AP,
	WLAN_MODE_STA_P2P,
	WLAN_MODE_MAX
};
static INT32 wlan_mode = WLAN_MODE_HALT;
static INT32 powered;
static INT8 *ifname = WLAN_IFACE_NAME;
#if CFG_TC1_FEATURE
volatile INT32 wlan_if_changed = 0;
EXPORT_SYMBOL(wlan_if_changed);
#endif

typedef enum _ENUM_RESET_STATUS_T {
	RESET_FAIL,
	RESET_SUCCESS
} ENUM_RESET_STATUS_T;

/*
 *  enable = 1, mode = 0  => init P2P network
 *  enable = 1, mode = 1  => init Soft AP network
 *  enable = 0            => uninit P2P/AP network
 */
typedef struct _PARAM_CUSTOM_P2P_SET_STRUCT_T {
	UINT32 u4Enable;
	UINT32 u4Mode;
} PARAM_CUSTOM_P2P_SET_STRUCT_T, *P_PARAM_CUSTOM_P2P_SET_STRUCT_T;
typedef INT32(*set_p2p_mode) (struct net_device *netdev, PARAM_CUSTOM_P2P_SET_STRUCT_T p2pmode);

static set_p2p_mode pf_set_p2p_mode;
VOID register_set_p2p_mode_handler(set_p2p_mode handler);
VOID register_set_p2p_mode_handler(set_p2p_mode handler)
{
	WIFI_INFO_FUNC("(pid %d) register set p2p mode handler %p\n", current->pid, handler);
	WRITE_ONCE(pf_set_p2p_mode, handler);
}
EXPORT_SYMBOL(register_set_p2p_mode_handler);

/* For dynamical debug level setting */
/* copy of debug.h in wlan driver */
#define DBG_CLASS_ERROR         BIT(0)
#define DBG_CLASS_WARN          BIT(1)
#define DBG_CLASS_STATE         BIT(2)
#define DBG_CLASS_EVENT         BIT(3)
#define DBG_CLASS_TRACE         BIT(4)
#define DBG_CLASS_INFO          BIT(5)
#define DBG_CLASS_LOUD          BIT(6)
#define DBG_CLASS_TEMP          BIT(7)
#define DBG_CLASS_MASK          BITS(0, 7)

typedef enum _ENUM_DBG_MODULE_T {
	DBG_INIT_IDX = 0,	/* For driver initial */
	DBG_HAL_IDX,		/* For HAL(HW) Layer */
	DBG_INTR_IDX,		/* For Interrupt */
	DBG_REQ_IDX,
	DBG_TX_IDX,
	DBG_RX_IDX,
	DBG_RFTEST_IDX,		/* For RF test mode */
	DBG_EMU_IDX,		/* Developer specific */

	DBG_SW1_IDX,		/* Developer specific */
	DBG_SW2_IDX,		/* Developer specific */
	DBG_SW3_IDX,		/* Developer specific */
	DBG_SW4_IDX,		/* Developer specific */

	DBG_HEM_IDX,		/* HEM */
	DBG_AIS_IDX,		/* AIS */
	DBG_RLM_IDX,		/* RLM */
	DBG_MEM_IDX,		/* RLM */
	DBG_CNM_IDX,		/* CNM */
	DBG_RSN_IDX,		/* RSN */
	DBG_BSS_IDX,		/* BSS */
	DBG_SCN_IDX,		/* SCN */
	DBG_SAA_IDX,		/* SAA */
	DBG_AAA_IDX,		/* AAA */
	DBG_P2P_IDX,		/* P2P */
	DBG_QM_IDX,		/* QUE_MGT */
	DBG_SEC_IDX,		/* SEC */
	DBG_BOW_IDX,		/* BOW */
	DBG_WAPI_IDX,		/* WAPI */
	DBG_ROAMING_IDX,	/* ROAMING */

	DBG_MODULE_NUM		/* Notice the XLOG check */
} ENUM_DBG_MODULE_T;
/* end */
typedef VOID(*set_dbg_level) (UINT8 modules[DBG_MODULE_NUM]);

UINT8 wlan_dbg_level[DBG_MODULE_NUM];
static set_dbg_level pf_set_dbg_level;
VOID register_set_dbg_level_handler(set_dbg_level handler);
VOID register_set_dbg_level_handler(set_dbg_level handler)
{
	WRITE_ONCE(pf_set_dbg_level, handler);
}
EXPORT_SYMBOL(register_set_dbg_level_handler);

static INT32 WIFI_devs = 1;
static INT32 WIFI_major = WIFI_DEV_MAJOR;
module_param(WIFI_major, uint, 0);
static struct cdev WIFI_cdev;
volatile INT32 retflag = 0;

/*
 * Locking (whole-chip reset vs /dev/wmtWifi writers):
 *
 *  - wifi_op_mtx serializes WIFI_write() and the reset recovery path
 *    (wifi_reset_end()).  It is taken from process/workqueue context only.
 *  - wifi_p2p_mtx protects netdev lookup and pf_set_p2p_mode() calls.
 *    The WMT reset callback (wifi_reset_start()) runs on the WMT thread and
 *    may take wifi_p2p_mtx, but must NEVER take wifi_op_mtx: a writer may
 *    hold wifi_op_mtx while blocked in mtk_wcn_wmt_func_on/off() waiting for
 *    the WMT thread (ABBA deadlock, audit W1).
 *  - wifi_in_reset is set by wifi_reset_start() and cleared by
 *    wifi_reset_end(); writers wait for it to clear without holding
 *    wifi_op_mtx.
 */
static DEFINE_MUTEX(wifi_op_mtx);
static DEFINE_MUTEX(wifi_p2p_mtx);
static atomic_t wifi_in_reset = ATOMIC_INIT(0);
static DECLARE_WAIT_QUEUE_HEAD(wifi_reset_wq);

#define WMT_CHECK_DO_CHIP_RESET() \
do { \
	if (g_IsNeedDoChipReset) { \
		g_IsNeedDoChipReset = 0; \
		WIFI_ERR_FUNC("Do core dump and chip reset in %s line %d\n", __func__, __LINE__); \
		mtk_wcn_wmt_assert(WMTDRV_TYPE_WIFI, 40); \
	} \
} while (0)

/*******************************************************************
 *  WHOLE CHIP RESET PROCEDURE:
 *
 *  WMTRSTMSG_RESET_START callback
 *  -> wlanRemove
 *  -> WMTRSTMSG_RESET_END callback
 *
 *******************************************************************
*/
/*-----------------------------------------------------------------*/
/*
 *  Receiving RESET_START message
 */
/*-----------------------------------------------------------------*/
INT32 wifi_reset_start(VOID);
INT32 wifi_reset_start(VOID)
{
	struct net_device *netdev = NULL;
	PARAM_CUSTOM_P2P_SET_STRUCT_T p2pmode;
	set_p2p_mode set_p2p;

	/*
	 * Called from the WMT thread (wmt_lib_cmb_rst -> glResetCallback).
	 * Do NOT take wifi_op_mtx here: a writer may hold it while blocked in
	 * mtk_wcn_wmt_func_on/off(WIFI) waiting for this WMT thread, which
	 * would deadlock.  wifi_p2p_mtx is never held across a wait for the
	 * WMT thread, so it is safe.
	 */
	atomic_set(&wifi_in_reset, 1);

	if (READ_ONCE(powered) == 1) {
		mutex_lock(&wifi_p2p_mtx);
		set_p2p = READ_ONCE(pf_set_p2p_mode);
		netdev = dev_get_by_name(&init_net, READ_ONCE(ifname));
		if (netdev == NULL) {
			WIFI_ERR_FUNC("Fail to get %s net device\n", ifname);
		} else {
			p2pmode.u4Enable = 0;
			p2pmode.u4Mode = 0;

			if (set_p2p) {
				if (set_p2p(netdev, p2pmode) != 0)
					WIFI_ERR_FUNC("Turn off p2p/ap mode fail");
				else
					WIFI_INFO_FUNC("Turn off p2p/ap mode");
			}
			dev_put(netdev);
			netdev = NULL;
		}
		mutex_unlock(&wifi_p2p_mtx);
	} else {
		/* WIFI is off before whole chip reset, do nothing */
	}

	return 0;
}
EXPORT_SYMBOL(wifi_reset_start);

/*-----------------------------------------------------------------*/
/*
 *  Receiving RESET_END/RESET_END_FAIL message
 */
/*-----------------------------------------------------------------*/
INT32 wifi_reset_end(ENUM_RESET_STATUS_T status);
INT32 wifi_reset_end(ENUM_RESET_STATUS_T status)
{
	struct net_device *netdev = NULL;
	PARAM_CUSTOM_P2P_SET_STRUCT_T p2pmode;
	set_p2p_mode set_p2p;
	INT32 wait_cnt = 0;
	INT32 ret = -1;

	/*
	 * Runs in a workqueue (glResetCallback schedules it on RESET_END).
	 * Taking wifi_op_mtx here is safe: the WMT thread never waits on it.
	 */
	mutex_lock(&wifi_op_mtx);

	if (status == RESET_FAIL) {
		/* whole chip reset fail, donot recover WIFI */
		ret = 0;
		goto out;
	}
	if (status != RESET_SUCCESS)
		goto out;

	WIFI_WARN_FUNC("WIFI state recovering...\n");

	if (READ_ONCE(powered) != 1) {
		/* WIFI is off before whole chip reset, do nothing */
		ret = 0;
		goto out;
	}

	/* WIFI is on before whole chip reset, reopen it now */
	if (MTK_WCN_BOOL_FALSE == mtk_wcn_wmt_func_on(WMTDRV_TYPE_WIFI)) {
		WIFI_ERR_FUNC("WMT turn on WIFI fail!\n");
		goto out;
	}
	WIFI_INFO_FUNC("WMT turn on WIFI success!\n");

	mutex_lock(&wifi_p2p_mtx);
	for (;;) {
		set_p2p = READ_ONCE(pf_set_p2p_mode);
		if (set_p2p == NULL) {
			WIFI_ERR_FUNC("Set p2p mode handler is NULL\n");
			goto out_unlock_p2p;
		}
		netdev = dev_get_by_name(&init_net, READ_ONCE(ifname));
		if (netdev != NULL)
			break;
		if (wait_cnt >= 10) {
			WIFI_ERR_FUNC("Get %s net device timeout\n", ifname);
			goto out_unlock_p2p;
		}
		WIFI_ERR_FUNC("Fail to get %s net device, sleep 300ms\n", ifname);
		mutex_unlock(&wifi_p2p_mtx);
		msleep(300);
		wait_cnt++;
		mutex_lock(&wifi_p2p_mtx);
	}

	if (READ_ONCE(wlan_mode) == WLAN_MODE_STA_P2P) {
		p2pmode.u4Enable = 1;
		p2pmode.u4Mode = 0;
		if (set_p2p(netdev, p2pmode) != 0) {
			WIFI_ERR_FUNC("Set wlan mode fail\n");
		} else {
			WIFI_WARN_FUNC("Set wlan mode %d\n", WLAN_MODE_STA_P2P);
			ret = 0;
		}
	} else if (READ_ONCE(wlan_mode) == WLAN_MODE_AP) {
		p2pmode.u4Enable = 1;
		p2pmode.u4Mode = 1;
		if (set_p2p(netdev, p2pmode) != 0) {
			WIFI_ERR_FUNC("Set wlan mode fail\n");
		} else {
			WIFI_WARN_FUNC("Set wlan mode %d\n", WLAN_MODE_AP);
			ret = 0;
		}
	}

out_unlock_p2p:
	if (netdev != NULL) {
		dev_put(netdev);
		netdev = NULL;
	}
	mutex_unlock(&wifi_p2p_mtx);
out:
	atomic_set(&wifi_in_reset, 0);
	wake_up_all(&wifi_reset_wq);
	mutex_unlock(&wifi_op_mtx);
	return ret;
}
EXPORT_SYMBOL(wifi_reset_end);

static int WIFI_open(struct inode *inode, struct file *file)
{
	WIFI_INFO_FUNC("%s: major %d minor %d (pid %d)\n", __func__, imajor(inode), iminor(inode), current->pid);

	return 0;
}

static int WIFI_close(struct inode *inode, struct file *file)
{
	WIFI_INFO_FUNC("%s: major %d minor %d (pid %d)\n", __func__, imajor(inode), iminor(inode), current->pid);
	retflag = 0;

	return 0;
}

static ssize_t WIFI_write(struct file *filp, const char __user *buf, size_t count, loff_t *f_pos)
{
	INT32 retval = -EIO;
	INT8 local[12] = { 0 };
	struct net_device *netdev = NULL;
	PARAM_CUSTOM_P2P_SET_STRUCT_T p2pmode;
	set_p2p_mode set_p2p;
	INT32 wait_cnt = 0;
	int copy_size = 0;
	int ret;

	/* Wait out a whole-chip reset.  We must not hold wifi_op_mtx while
	 * waiting (wifi_reset_end() needs it), so re-check after taking it. */
	for (;;) {
		ret = wait_event_interruptible(wifi_reset_wq,
					       !atomic_read(&wifi_in_reset));
		if (ret)
			return -ERESTARTSYS;
		mutex_lock(&wifi_op_mtx);
		if (!atomic_read(&wifi_in_reset))
			break;
		mutex_unlock(&wifi_op_mtx);
	}

	if (count <= 0) {
		WIFI_ERR_FUNC("WIFI_write invalid param\n");
		goto done;
	}

	copy_size = min(sizeof(local) - 1, count);
	if (0 == copy_from_user(local, buf, copy_size)) {
		WIFI_INFO_FUNC("WIFI_write %s\n", local);

		if (local[0] == '0') {
			if (READ_ONCE(powered) == 0) {
				WIFI_INFO_FUNC("WIFI is already power off!\n");
				retval = count;
				WRITE_ONCE(wlan_mode, WLAN_MODE_HALT);
				goto done;
			}

			mutex_lock(&wifi_p2p_mtx);
			netdev = dev_get_by_name(&init_net, READ_ONCE(ifname));
			if (netdev == NULL) {
				WIFI_ERR_FUNC("Fail to get %s net device\n", ifname);
			} else {
				p2pmode.u4Enable = 0;
				p2pmode.u4Mode = 0;
				set_p2p = READ_ONCE(pf_set_p2p_mode);
				if (set_p2p) {
					if (set_p2p(netdev, p2pmode) != 0) {
						WIFI_ERR_FUNC("Turn off p2p/ap mode fail");
					} else {
						WIFI_INFO_FUNC("Turn off p2p/ap mode");
						WRITE_ONCE(wlan_mode, WLAN_MODE_HALT);
					}
				}
				dev_put(netdev);
				netdev = NULL;
			}
			mutex_unlock(&wifi_p2p_mtx);

			if (MTK_WCN_BOOL_FALSE == mtk_wcn_wmt_func_off(WMTDRV_TYPE_WIFI)) {
				WIFI_ERR_FUNC("WMT turn off WIFI fail!\n");
				WMT_CHECK_DO_CHIP_RESET();
			} else {
				WIFI_INFO_FUNC("WMT turn off WIFI OK!\n");
				WRITE_ONCE(powered, 0);
				retval = count;
				WRITE_ONCE(wlan_mode, WLAN_MODE_HALT);
#if CFG_TC1_FEATURE
				ifname = WLAN_IFACE_NAME;
				wlan_if_changed = 0;
#endif
			}
		} else if (local[0] == '1') {
			if (READ_ONCE(powered) == 1) {
				WIFI_INFO_FUNC("WIFI is already power on!\n");
				retval = count;
				goto done;
			}

			if (MTK_WCN_BOOL_FALSE == mtk_wcn_wmt_func_on(WMTDRV_TYPE_WIFI)) {
				WIFI_ERR_FUNC("WMT turn on WIFI fail!\n");
				WMT_CHECK_DO_CHIP_RESET();
			} else {
				WRITE_ONCE(powered, 1);
				retval = count;
				WIFI_INFO_FUNC("WMT turn on WIFI success!\n");
				WRITE_ONCE(wlan_mode, WLAN_MODE_HALT);
			}
		} else if (local[0] == 'D') {
			INT32 k = 0;
			set_dbg_level set_dbg = READ_ONCE(pf_set_dbg_level);

			/*
			 * 0: no debug
			 * 1: common debug output
			 * 2: more detials
			 * 3: verbose
			 */
			switch (local[1]) {
			case '0':
				for (k = 0; k < DBG_MODULE_NUM; k++)
					wlan_dbg_level[k] = 0;
				if (set_dbg)
					set_dbg(wlan_dbg_level);
				break;
			case '1':
				for (k = 0; k < DBG_MODULE_NUM; k++) {
					wlan_dbg_level[k] = DBG_CLASS_ERROR |
					    DBG_CLASS_WARN |
					    DBG_CLASS_STATE | DBG_CLASS_EVENT | DBG_CLASS_TRACE | DBG_CLASS_INFO;
				}
				wlan_dbg_level[DBG_TX_IDX] &= ~(DBG_CLASS_EVENT | DBG_CLASS_TRACE | DBG_CLASS_INFO);
				wlan_dbg_level[DBG_RX_IDX] &= ~(DBG_CLASS_EVENT | DBG_CLASS_TRACE | DBG_CLASS_INFO);
				wlan_dbg_level[DBG_REQ_IDX] &= ~(DBG_CLASS_EVENT | DBG_CLASS_TRACE | DBG_CLASS_INFO);
				wlan_dbg_level[DBG_INTR_IDX] = 0;
				wlan_dbg_level[DBG_MEM_IDX] = 0;
				if (set_dbg)
					set_dbg(wlan_dbg_level);
				break;
			case '2':
				for (k = 0; k < DBG_MODULE_NUM; k++) {
					wlan_dbg_level[k] = DBG_CLASS_ERROR |
					    DBG_CLASS_WARN |
					    DBG_CLASS_STATE | DBG_CLASS_EVENT | DBG_CLASS_TRACE | DBG_CLASS_INFO;
				}
				wlan_dbg_level[DBG_INTR_IDX] = 0;
				wlan_dbg_level[DBG_MEM_IDX] = 0;
				if (set_dbg)
					set_dbg(wlan_dbg_level);
				break;
			case '3':
				for (k = 0; k < DBG_MODULE_NUM; k++) {
					wlan_dbg_level[k] = DBG_CLASS_ERROR |
					    DBG_CLASS_WARN |
					    DBG_CLASS_STATE |
					    DBG_CLASS_EVENT | DBG_CLASS_TRACE | DBG_CLASS_INFO | DBG_CLASS_LOUD;
				}
				if (set_dbg)
					set_dbg(wlan_dbg_level);
				break;
			default:
				break;
			}
		} else if (local[0] == 'S' || local[0] == 'P' || local[0] == 'A') {
			if (READ_ONCE(powered) == 0) {
				/* If WIFI is off, turn on WIFI first */
				if (MTK_WCN_BOOL_FALSE == mtk_wcn_wmt_func_on(WMTDRV_TYPE_WIFI)) {
					WIFI_ERR_FUNC("WMT turn on WIFI fail!\n");
					WMT_CHECK_DO_CHIP_RESET();
					goto done;
				} else {
					WRITE_ONCE(powered, 1);
					WIFI_INFO_FUNC("WMT turn on WIFI success!\n");
					WRITE_ONCE(wlan_mode, WLAN_MODE_HALT);
				}
			}

			mutex_lock(&wifi_p2p_mtx);
			for (;;) {
				set_p2p = READ_ONCE(pf_set_p2p_mode);
				if (set_p2p == NULL) {
					WIFI_ERR_FUNC("Set p2p mode handler is NULL\n");
					goto done_unlock_p2p;
				}
				netdev = dev_get_by_name(&init_net, READ_ONCE(ifname));
				if (netdev != NULL)
					break;
				if (wait_cnt >= 10) {
					WIFI_ERR_FUNC("Get %s net device timeout\n", ifname);
					goto done_unlock_p2p;
				}
				WIFI_ERR_FUNC("Fail to get %s net device, sleep 300ms\n", ifname);
				mutex_unlock(&wifi_p2p_mtx);
				msleep(300);
				wait_cnt++;
				mutex_lock(&wifi_p2p_mtx);
			}

			if ((READ_ONCE(wlan_mode) == WLAN_MODE_STA_P2P && (local[0] == 'S' || local[0] == 'P')) ||
			    (READ_ONCE(wlan_mode) == WLAN_MODE_AP && (local[0] == 'A'))) {
				WIFI_INFO_FUNC("WIFI is already in mode %d!\n", READ_ONCE(wlan_mode));
				retval = count;
				goto done_unlock_p2p;
			}

			if ((READ_ONCE(wlan_mode) == WLAN_MODE_AP && (local[0] == 'S' || local[0] == 'P')) ||
			    (READ_ONCE(wlan_mode) == WLAN_MODE_STA_P2P && (local[0] == 'A'))) {
				p2pmode.u4Enable = 0;
				p2pmode.u4Mode = 0;
				if (set_p2p(netdev, p2pmode) != 0) {
					WIFI_ERR_FUNC("Turn off p2p/ap mode fail");
					goto done_unlock_p2p;
				}
			}

			if (local[0] == 'S' || local[0] == 'P') {
#if CFG_TC1_FEATURE
				/* Restore NIC name to wlan0 */
				rtnl_lock();
				if (strcmp(ifname, WLAN_IFACE_NAME) != 0) {
					if (dev_change_name(netdev, WLAN_IFACE_NAME) != 0) {
						WIFI_ERR_FUNC("netdev name change to %s fail\n", WLAN_IFACE_NAME);
						rtnl_unlock();
						goto done_unlock_p2p;
					} else {
						WIFI_INFO_FUNC("netdev name changed %s --> %s\n", ifname,
							       WLAN_IFACE_NAME);
						ifname = WLAN_IFACE_NAME;
						wlan_if_changed = 0;
					}
				}
				rtnl_unlock();
#endif
				p2pmode.u4Enable = 1;
				p2pmode.u4Mode = 0;
				if (set_p2p(netdev, p2pmode) != 0) {
					WIFI_ERR_FUNC("Set wlan mode fail\n");
				} else {
					WIFI_INFO_FUNC("Set wlan mode %d --> %d\n", READ_ONCE(wlan_mode), WLAN_MODE_STA_P2P);
					WRITE_ONCE(wlan_mode, WLAN_MODE_STA_P2P);
					retval = count;
				}
			} else if (local[0] == 'A') {
#if CFG_TC1_FEATURE
				/* Change NIC name to legacy0, since wlan0 is used for AP */
				rtnl_lock();
				if (strcmp(ifname, LEGACY_IFACE_NAME) != 0) {
					if (dev_change_name(netdev, LEGACY_IFACE_NAME) != 0) {
						WIFI_ERR_FUNC("netdev name change to %s fail\n", LEGACY_IFACE_NAME);
						rtnl_unlock();
						goto done_unlock_p2p;
					} else {
						WIFI_INFO_FUNC("netdev name changed %s --> %s\n", ifname,
							       LEGACY_IFACE_NAME);
						ifname = LEGACY_IFACE_NAME;
						wlan_if_changed = 1;
					}
				}
				rtnl_unlock();
#endif
				p2pmode.u4Enable = 1;
				p2pmode.u4Mode = 1;
				if (set_p2p(netdev, p2pmode) != 0) {
					WIFI_ERR_FUNC("Set wlan mode fail\n");
				} else {
					WIFI_INFO_FUNC("Set wlan mode %d --> %d\n", READ_ONCE(wlan_mode), WLAN_MODE_AP);
					WRITE_ONCE(wlan_mode, WLAN_MODE_AP);
					retval = count;
				}
			}
			dev_put(netdev);
			netdev = NULL;
			mutex_unlock(&wifi_p2p_mtx);
			goto done;
		}
	}
done:
	if (netdev != NULL)
		dev_put(netdev);
	mutex_unlock(&wifi_op_mtx);
	return retval;

done_unlock_p2p:
	if (netdev != NULL)
		dev_put(netdev);
	mutex_unlock(&wifi_p2p_mtx);
	mutex_unlock(&wifi_op_mtx);
	return retval;
}

const struct file_operations WIFI_fops = {
	.open = WIFI_open,
	.release = WIFI_close,
	.write = WIFI_write,
};

#if WMT_CREATE_NODE_DYNAMIC
struct class *wmtwifi_class = NULL;
#endif

static int WIFI_init(void)
{
	
	dev_t dev = MKDEV(WIFI_major, 0);
	INT32 alloc_ret = 0;
	INT32 cdev_err = 0;
#if WMT_CREATE_NODE_DYNAMIC
	struct device *wmtwifi_dev = NULL;
#endif
	pr_debug("================WIFI_init==============\n");
	/* static allocate chrdev */
	alloc_ret = register_chrdev_region(dev, 1, WIFI_DRIVER_NAME);
	if (alloc_ret) {
		WIFI_ERR_FUNC("Fail to register chrdev\n");
		return alloc_ret;
	}

	cdev_init(&WIFI_cdev, &WIFI_fops);
	WIFI_cdev.owner = THIS_MODULE;

	cdev_err = cdev_add(&WIFI_cdev, dev, WIFI_devs);
	if (cdev_err)
		goto error;

#if WMT_CREATE_NODE_DYNAMIC	/* mknod replace */
	wmtwifi_class = class_create("wmtWifi");
	if (IS_ERR(wmtwifi_class))
		goto error;
	wmtwifi_dev = device_create(wmtwifi_class, NULL, dev, NULL, "wmtWifi");
	if (wmtwifi_dev == NULL)
		goto error;
	if (IS_ERR(wmtwifi_dev))
		goto error;
#endif

	WIFI_INFO_FUNC("%s driver(major %d) installed.\n", WIFI_DRIVER_NAME, WIFI_major);
	retflag = 0;
	wlan_mode = WLAN_MODE_HALT;
	WRITE_ONCE(pf_set_p2p_mode, NULL);

	return 0;

error:
#if WMT_CREATE_NODE_DYNAMIC
	if (!IS_ERR(wmtwifi_dev))
		device_destroy(wmtwifi_class, dev);
	if (!IS_ERR(wmtwifi_class)) {
		class_destroy(wmtwifi_class);
		wmtwifi_class = NULL;
	}
#endif

	if (cdev_err == 0)
		cdev_del(&WIFI_cdev);

	if (alloc_ret == 0)
		unregister_chrdev_region(dev, WIFI_devs);

	return -1;
}

static void WIFI_exit(void)
{
	dev_t dev = MKDEV(WIFI_major, 0);

	retflag = 0;

#if WMT_CREATE_NODE_DYNAMIC
	device_destroy(wmtwifi_class, dev);
	class_destroy(wmtwifi_class);
	wmtwifi_class = NULL;
#endif

	cdev_del(&WIFI_cdev);
	unregister_chrdev_region(dev, WIFI_devs);

	WIFI_INFO_FUNC("%s driver removed.\n", WIFI_DRIVER_NAME);
}

#ifdef MTK_WCN_REMOVE_KERNEL_MODULE

INT32 mtk_wcn_wmt_wifi_init(VOID)
{
	return WIFI_init();
}
EXPORT_SYMBOL(mtk_wcn_wmt_wifi_init);

VOID mtk_wcn_wmt_wifi_exit(VOID)
{
	return WIFI_exit();
}
EXPORT_SYMBOL(mtk_wcn_wmt_wifi_exit);

#else

module_init(WIFI_init);
module_exit(WIFI_exit);

#endif
