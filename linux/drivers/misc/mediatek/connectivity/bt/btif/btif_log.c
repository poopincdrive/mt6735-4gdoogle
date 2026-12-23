/*
 * MTK BTIF log buffer / dump helpers.
 * Split from mtk_btif.c (Phase 6 structural refactor).
 */
#include <linux/kernel.h>
#include <linux/module.h>
#include <linux/spinlock.h>
#include <linux/timekeeping.h>
#include <linux/string.h>
#ifdef DFT_TAG
#undef DFT_TAG
#endif
#define DFT_TAG "MTK-BTIF"
#include "btif_pub.h"
#include "btif_dma_pub.h"
#include "mtk_btif_exp.h"
#include "mtk_btif.h"

int btif_dump_data(char *p_buf, int len)
{
	unsigned int idx = 0;

	for (idx = 0; idx < len; idx++, p_buf++) {
		pr_debug("%02x ", *p_buf);
		if (7 == (idx % 8))
			pr_debug("\n");
	}
	pr_debug("\n");
	return 0;
}

int btif_log_buf_dmp_in(P_BTIF_LOG_QUEUE_T p_log_que, const char *p_buf,
			int len)
{
	P_BTIF_LOG_BUF_T p_log_buf = NULL;
	char *dir = NULL;
	struct timespec64 *p_timer = NULL;
	unsigned long flags;
	bool output_flag = false;

	BTIF_DBG_FUNC("++\n");

	if ((NULL == p_log_que) || (NULL == p_buf) || (0 == len)) {
		BTIF_ERR_FUNC("invalid parameter, p_log_que(%p), buf(%p), len(%d)\n",
			       p_log_que, p_buf, len);
		return 0;
	}
	if (!(p_log_que->enable))
		return 0;

	dir = p_log_que->dir == BTIF_TX ? "Tx" : "Rx";
	output_flag = p_log_que->output_flag;

	spin_lock_irqsave(&(p_log_que->lock), flags);

/*get next log buffer for record usage*/
	p_log_buf = p_log_que->p_queue[0] + p_log_que->in;
	p_timer = &p_log_buf->timer;

/*log time stamp*/
	ktime_get_real_ts64(p_timer);

/*record data information including length and content*/
	p_log_buf->len = len;
	memcpy(p_log_buf->buffer, p_buf, len > BTIF_LOG_SZ ? BTIF_LOG_SZ : len);

/*update log queue size information*/
	p_log_que->size++;
	p_log_que->size = p_log_que->size >
	    BTIF_LOG_ENTRY_NUM ? BTIF_LOG_ENTRY_NUM : p_log_que->size;

/*update log queue index information*/
	p_log_que->in++;
	p_log_que->in %= BTIF_LOG_ENTRY_NUM;

	spin_unlock_irqrestore(&p_log_que->lock, flags);

/*check if log dynamic output function is enabled or not*/
	if (output_flag) {
		pr_debug("BTIF-DBG, dir:%s, %d.%ds len:%d\n",
		       dir, (int)p_timer->tv_sec, (int)p_timer->tv_nsec / 1000, len);
/*output buffer content*/
		btif_dump_data((char *)p_buf, len);
	}
	BTIF_DBG_FUNC("--\n");

	return 0;
}

int btif_log_buf_dmp_out(P_BTIF_LOG_QUEUE_T p_log_que)
{
	P_BTIF_LOG_BUF_T p_log_buf = NULL;
	unsigned int out_index = 0;
	unsigned int in_index = 0;
	unsigned int dump_size = 0;
	unsigned char *p_buf = NULL;
	unsigned int len = 0;
	unsigned int pkt_count = 0;
	unsigned char *p_dir = NULL;
	struct timespec64 *p_timer = NULL;
	unsigned long flags;

#if 0				/* no matter enable or not, we allowed output */
	if (!(p_log_que->enable))
		return;
#endif
	BTIF_DBG_FUNC("++\n");

	spin_lock_irqsave(&p_log_que->lock, flags);
	in_index = p_log_que->in;
	dump_size = p_log_que->size;
	out_index = p_log_que->size >=
	    BTIF_LOG_ENTRY_NUM ? in_index : (BTIF_LOG_ENTRY_NUM -
					     p_log_que->size +
					     in_index) % BTIF_LOG_ENTRY_NUM;
	p_dir = BTIF_TX == p_log_que->dir ? "Tx" : "Rx";

	BTIF_INFO_FUNC("btif %s log buffer size:%d\n", p_dir, dump_size);

	if (0 != dump_size) {
		while (dump_size--) {
			p_log_buf = p_log_que->p_queue[0] + out_index;

			len = p_log_buf->len;
			p_buf = p_log_buf->buffer;
			p_timer = &p_log_buf->timer;

			len = len > BTIF_LOG_SZ ? BTIF_LOG_SZ : len;

			BTIF_INFO_FUNC("dir:%s, pkt_count:%d, %d.%ds len:%d\n",
			       p_dir,
			       pkt_count++,
			       (int)p_timer->tv_sec,
			       (int)p_timer->tv_nsec / 1000, len);
/*output buffer content*/
			btif_dump_data(p_log_buf->buffer, len);
			out_index++;
			out_index %= BTIF_LOG_ENTRY_NUM;
		}
	}
	spin_unlock_irqrestore(&p_log_que->lock, flags);
	BTIF_DBG_FUNC("--\n");

	return 0;
}

int btif_log_buf_enable(P_BTIF_LOG_QUEUE_T p_log_que)
{
	unsigned long flags;

	spin_lock_irqsave(&p_log_que->lock, flags);
	p_log_que->enable = true;
	spin_unlock_irqrestore(&p_log_que->lock, flags);
	BTIF_INFO_FUNC("enable %s log function\n",
		       p_log_que->dir == BTIF_TX ? "Tx" : "Rx");
	return 0;
}

int btif_log_buf_disable(P_BTIF_LOG_QUEUE_T p_log_que)
{
	unsigned long flags;

	spin_lock_irqsave(&p_log_que->lock, flags);
	p_log_que->enable = false;
	spin_unlock_irqrestore(&p_log_que->lock, flags);
	BTIF_INFO_FUNC("disable %s log function\n",
		       p_log_que->dir == BTIF_TX ? "Tx" : "Rx");
	return 0;
}

int btif_log_output_enable(P_BTIF_LOG_QUEUE_T p_log_que)
{
	unsigned long flags;

	spin_lock_irqsave(&p_log_que->lock, flags);
	p_log_que->output_flag = true;
	spin_unlock_irqrestore(&p_log_que->lock, flags);
	BTIF_INFO_FUNC("%s log rt output enabled\n",
		       p_log_que->dir == BTIF_TX ? "Tx" : "Rx");
	return 0;
}

int btif_log_output_disable(P_BTIF_LOG_QUEUE_T p_log_que)
{
	unsigned long flags;

	spin_lock_irqsave(&p_log_que->lock, flags);
	p_log_que->output_flag = false;
	spin_unlock_irqrestore(&p_log_que->lock, flags);
	BTIF_INFO_FUNC("%s log rt output disabled\n",
		       p_log_que->dir == BTIF_TX ? "Tx" : "Rx");
	return 0;
}

int btif_log_buf_reset(P_BTIF_LOG_QUEUE_T p_log_que)
{
	unsigned long flags;

	spin_lock_irqsave(&p_log_que->lock, flags);

/*tx log buffer init*/
	p_log_que->in = 0;
	p_log_que->out = 0;
	p_log_que->size = 0;
	p_log_que->enable = true;
	memset((p_log_que->p_queue[0]), 0, sizeof(BTIF_LOG_BUF_T));

	spin_unlock_irqrestore(&p_log_que->lock, flags);
	BTIF_DBG_FUNC("reset %s log buffer\n",
		       p_log_que->dir == BTIF_TX ? "Tx" : "Rx");
	return 0;
}

int btif_log_buf_init(p_mtk_btif p_btif)
{
/*tx log buffer init*/
	p_btif->tx_log.dir = BTIF_TX;
	p_btif->tx_log.in = 0;
	p_btif->tx_log.out = 0;
	p_btif->tx_log.size = 0;
	p_btif->tx_log.output_flag = false;
	p_btif->tx_log.enable = true;
	spin_lock_init(&(p_btif->tx_log.lock));
	BTIF_DBG_FUNC("tx_log.p_queue:0x%p\n", p_btif->tx_log.p_queue[0]);
	memset((p_btif->tx_log.p_queue[0]), 0, sizeof(BTIF_LOG_BUF_T));

/*rx log buffer init*/
	p_btif->rx_log.dir = BTIF_RX;
	p_btif->rx_log.in = 0;
	p_btif->rx_log.out = 0;
	p_btif->rx_log.size = 0;
	p_btif->rx_log.output_flag = false;
	p_btif->rx_log.enable = true;
	spin_lock_init(&(p_btif->rx_log.lock));
	BTIF_DBG_FUNC("rx_log.p_queue:0x%p\n", p_btif->rx_log.p_queue[0]);
	memset((p_btif->rx_log.p_queue[0]), 0, sizeof(BTIF_LOG_BUF_T));

	return 0;
}

