/* CLDMA/ECCCI sysfs control and debug nodes, split from modem_cldma.c. */
#include <linux/kernel.h>
#include <linux/module.h>
#include <linux/string.h>
#include <linux/device.h>
#include <linux/interrupt.h>
#include <linux/of.h>
#include <linux/of_irq.h>
#include <linux/sysfs.h>
#include <mt_spm_sleep.h>
#include "ccci_config.h"
#include "ccci_core.h"
#include "ccci_bm.h"
#include "modem_cldma.h"
#include "cldma_platform.h"
#include "ccci_shim.h"

#define TAG "mcd"

static ssize_t md_cd_dump_show(struct ccci_modem *md, char *buf)
{
	int count = 0;

	count = snprintf(buf, 256, "support: ccif cldma register smem image layout\n");
	return count;
}

static ssize_t md_cd_dump_store(struct ccci_modem *md, const char *buf, size_t count)
{
	/* echo will bring "xxx\n" here, so we eliminate the "\n" during comparing */
	if (strncmp(buf, "ccif", count - 1) == 0)
		md->ops->dump_info(md, DUMP_FLAG_CCIF_REG | DUMP_FLAG_CCIF, NULL, 0);
	if (strncmp(buf, "cldma", count - 1) == 0)
		md->ops->dump_info(md, DUMP_FLAG_CLDMA, NULL, -1);
	if (strncmp(buf, "register", count - 1) == 0)
		md->ops->dump_info(md, DUMP_FLAG_REG, NULL, 0);
	if (strncmp(buf, "smem", count - 1) == 0)
		md->ops->dump_info(md, DUMP_FLAG_SMEM, NULL, 0);
	if (strncmp(buf, "image", count - 1) == 0)
		md->ops->dump_info(md, DUMP_FLAG_IMAGE, NULL, 0);
	if (strncmp(buf, "layout", count - 1) == 0)
		md->ops->dump_info(md, DUMP_FLAG_LAYOUT, NULL, 0);
	if (strncmp(buf, "mdslp", count - 1) == 0)
		md->ops->dump_info(md, DUMP_FLAG_SMEM_MDSLP, NULL, 0);
	return count;
}

static ssize_t md_cd_control_show(struct ccci_modem *md, char *buf)
{
	int count = 0;

	count += snprintf(buf, 256, "support: cldma_reset cldma_stop ccif_assert md_type trace_sample md_go irq_off\n");
	return count;
}

static ssize_t md_cd_control_store(struct ccci_modem *md, const char *buf, size_t count)
{
	int size = 0;
	struct md_cd_ctrl *md_ctrl = (struct md_cd_ctrl *)md->private_data;

	if (strncmp(buf, "cldma_reset", count - 1) == 0)
		md_cd_control_reset_cldma(md);
	if (strncmp(buf, "cldma_stop", count - 1) == 0)
		md_cd_control_stop_cldma(md);
	if (strncmp(buf, "ccif_assert", count - 1) == 0) {
		CCCI_INF_MSG(md->index, TAG, "use CCIF to force MD assert\n");
		md->ops->force_assert(md, CCIF_INTERRUPT);
	}
	if (strncmp(buf, "ccci_trm", count - 1) == 0) {
		CCCI_INF_MSG(md->index, TAG, "TRM triggered\n");
		md->ops->reset(md);
		ccci_send_virtual_md_msg(md, CCCI_MONITOR_CH, CCCI_MD_MSG_RESET, 0);
	}
	/* WWR-4G-IoT: manually release the modem when wwr_manual_go=1.
	 * Only allow this after md_cd_start() has loaded the firmware and
	 * powered up the modem (md_go_ready is set there). */
	if (strncmp(buf, "md_go", count - 1) == 0) {
		if (!md_ctrl->md_go_ready) {
			CCCI_ERR_MSG(md->index, TAG,
				     "md_go rejected: firmware not loaded or modem not started (state=%d)\n",
				     md->md_state);
		} else {
			CCCI_DBG_MSG(md->index, TAG, "manual md_cd_let_md_go via control\n");
			if (md_cd_let_md_go(md) == 0)
				CCCI_DBG_MSG(md->index, TAG, "manual md_go done (MD released)\n");
			else
				CCCI_ERR_MSG(md->index, TAG, "manual md_go failed\n");
		}
	}
	/* WWR-4G-IoT: mask all eccci IRQs before releasing MD, to bisect the
	 * post-release IRQ storm that freezes CPU0 (rq clock stops, wdtk starve,
	 * hw WDT -> wdk BUG -> panic ~30s later) */
	if (strncmp(buf, "irq_off", count - 1) == 0) {
		disable_irq_nosync(md_ctrl->hw_info->cldma_irq_id);
		disable_irq_nosync(md_ctrl->hw_info->ap_ccif_irq_id);
		disable_irq_nosync(md_ctrl->hw_info->md_wdt_irq_id);
		disable_irq_nosync(md_ctrl->hw_info->ap2md_bus_timeout_irq_id);
		CCCI_DBG_MSG(md->index, TAG,
			     "irq_off done (cldma=%d ccif=%d wdt=%d bto=%d)\n",
			     md_ctrl->hw_info->cldma_irq_id, md_ctrl->hw_info->ap_ccif_irq_id,
			     md_ctrl->hw_info->md_wdt_irq_id, md_ctrl->hw_info->ap2md_bus_timeout_irq_id);
	}
	/* WWR-4G-IoT: mask the PMIC-wrap IRQ at GIC level.  MD firmware's failing
	 * WACS0 transactions raise a level-high wrap IRQ storm that pins a CPU in
	 * irq context (tick dies, tasks freeze, wdtk starves -> hw WDT -> panic).
	 * AP-side WACS2 polls synchronously and never needs this IRQ.  Re-detect
	 * the line here: pwrap_irq itself is a local var inside pwrap_hal_init. */
	if (strncmp(buf, "wrap_off", count - 1) == 0) {
		struct device_node *pnode =
			of_find_compatible_node(NULL, NULL, "mediatek,PWRAP");

		if (!pnode)
			pnode = of_find_compatible_node(NULL, NULL, "mediatek,mt6735-pwrap");
		if (pnode) {
			unsigned int pirq = irq_of_parse_and_map(pnode, 0);

			of_node_put(pnode);
			if (pirq) {
				disable_irq_nosync(pirq);
				CCCI_DBG_MSG(md->index, TAG, "wrap_off done (pwrap irq=%u)\n", pirq);
			}
		}
	}
	size = strlen("md_type=");
	if (strncmp(buf, "md_type=", size) == 0) {
		md->config.load_type_saving = buf[size] - '0';
		CCCI_INF_MSG(md->index, TAG, "md_type_store %d\n", md->config.load_type_saving);
		ccci_send_virtual_md_msg(md, CCCI_MONITOR_CH, CCCI_MD_MSG_STORE_NVRAM_MD_TYPE, 0);
	}
	size = strlen("trace_sample=");
	if (strncmp(buf, "trace_sample=", size) == 0) {
		trace_sample_time = (buf[size] - '0') * 100000000;
		CCCI_INF_MSG(md->index, TAG, "trace_sample_time %u\n", trace_sample_time);
	}

	return count;
}

static ssize_t md_cd_filter_show(struct ccci_modem *md, char *buf)
{
	int count = 0;
	int i;

	count += snprintf(buf + count, 128, "register port:");
	for (i = 0; i < GF_PORT_LIST_MAX; i++) {
		if (gf_port_list_reg[i] != 0)
			count += snprintf(buf + count, 128, "%d,", gf_port_list_reg[i]);
		else
			break;
	}
	count += snprintf(buf + count, 128, "\n");
	count += snprintf(buf + count, 128, "unregister port:");
	for (i = 0; i < GF_PORT_LIST_MAX; i++) {
		if (gf_port_list_unreg[i] != 0)
			count += snprintf(buf + count, 128, "%d,", gf_port_list_unreg[i]);
		else
			break;
	}
	count += snprintf(buf + count, 128, "\n");
	return count;
}

static ssize_t md_cd_filter_store(struct ccci_modem *md, const char *buf, size_t count)
{
	char command[16];
	int start_id = 0, end_id = 0, i, temp_valu;

	temp_valu = sscanf(buf, "%s %d %d%*s", command, &start_id, &end_id);
	if (temp_valu < 0)
		CCCI_ERR_MSG(md->index, TAG, "sscanf retrun fail: %d\n", temp_valu);
	CCCI_INF_MSG(md->index, TAG, "%s from %d to %d\n", command, start_id, end_id);
	if (strncmp(command, "add", sizeof(command)) == 0) {
		memset(gf_port_list_reg, 0, sizeof(gf_port_list_reg));
		for (i = 0; i < GF_PORT_LIST_MAX && i <= (end_id - start_id); i++)
			gf_port_list_reg[i] = start_id + i;
		ccci_ipc_set_garbage_filter(md, 1);
	}
	if (strncmp(command, "remove", sizeof(command)) == 0) {
		memset(gf_port_list_unreg, 0, sizeof(gf_port_list_unreg));
		for (i = 0; i < GF_PORT_LIST_MAX && i <= (end_id - start_id); i++)
			gf_port_list_unreg[i] = start_id + i;
		ccci_ipc_set_garbage_filter(md, 0);
	}
	return count;
}

static ssize_t md_cd_parameter_show(struct ccci_modem *md, char *buf)
{
	int count = 0;
	int tx_num = 0, rx_num = 0;

	md_cd_get_net_queue_buffer_num(&tx_num, &rx_num);
	count += snprintf(buf + count, 128, "CHECKSUM_SIZE=%d\n", CHECKSUM_SIZE);
	count += snprintf(buf + count, 128, "PACKET_HISTORY_DEPTH=%d\n", PACKET_HISTORY_DEPTH);
	count += snprintf(buf + count, 128, "BD_NUM=%d\n", MAX_BD_NUM);
	count += snprintf(buf + count, 128, "NET_buffer_number=(%d, %d)\n",
				tx_num, rx_num);
	return count;
}

static ssize_t md_cd_parameter_store(struct ccci_modem *md, const char *buf, size_t count)
{
	return count;
}
static unsigned int md_rxd_switcher;
static ssize_t md_cd_rxd_show(struct ccci_modem *md, char *buf)
{
	ssize_t count = 0;

	count += snprintf(buf, 128, "md_rxd=%d\n", md_rxd_switcher);
	return count;
}

static ssize_t md_cd_rxd_store(struct ccci_modem *md, const char *buf, size_t count)
{
	int ret;

	ret = kstrtoint(buf, 10, &md_rxd_switcher);
	if (ret < 0)
		CCCI_ERR_MSG(md->index, TAG, "sscanf retrun fail: %d\n", ret);
	return count;
}

CCCI_MD_ATTR(NULL, dump, 0660, md_cd_dump_show, md_cd_dump_store);
CCCI_MD_ATTR(NULL, control, 0660, md_cd_control_show, md_cd_control_store);
CCCI_MD_ATTR(NULL, filter, 0660, md_cd_filter_show, md_cd_filter_store);
CCCI_MD_ATTR(NULL, parameter, 0660, md_cd_parameter_show, md_cd_parameter_store);
CCCI_MD_ATTR(NULL, md_rxd, 0660, md_cd_rxd_show, md_cd_rxd_store);

/* Read-only low-power diagnostics:
 *   md1_sleep=1 means SPM PCM_REG13_DATA shows MD1 not requesting 26M
 *   (R13_MD1_SRCLKENA=0), i.e. the modem entered sleep.
 */
static ssize_t md_cd_lowpower_show(struct ccci_modem *md, char *buf)
{
	u32 r13 = ccci_spm_get_pcm_r13();

	return scnprintf(buf, PAGE_SIZE,
			 "md1_sleep=%d\npcm_r13=0x%08x\nmdsrc_req_cnt=%d\n",
			 spm_is_md1_sleep() ? 1 : 0, r13, ccci_spm_get_mdsrc_cnt());
}

static ssize_t md_cd_lowpower_store(struct ccci_modem *md, const char *buf, size_t count)
{
	return -EPERM;
}
CCCI_MD_ATTR(NULL, lowpower, 0444, md_cd_lowpower_show, md_cd_lowpower_store);

void md_cd_sysfs_init(struct ccci_modem *md)
{
	int ret;

	ccci_md_attr_dump.modem = md;
	ret = sysfs_create_file(&md->kobj, &ccci_md_attr_dump.attr);
	if (ret)
		CCCI_ERR_MSG(md->index, TAG, "fail to add sysfs node %s %d\n", ccci_md_attr_dump.attr.name, ret);

	ccci_md_attr_control.modem = md;
	ret = sysfs_create_file(&md->kobj, &ccci_md_attr_control.attr);
	if (ret)
		CCCI_ERR_MSG(md->index, TAG, "fail to add sysfs node %s %d\n", ccci_md_attr_control.attr.name, ret);

	ccci_md_attr_parameter.modem = md;
	ret = sysfs_create_file(&md->kobj, &ccci_md_attr_parameter.attr);
	if (ret)
		CCCI_ERR_MSG(md->index, TAG, "fail to add sysfs node %s %d\n", ccci_md_attr_parameter.attr.name, ret);

	ccci_md_attr_filter.modem = md;
	ret = sysfs_create_file(&md->kobj, &ccci_md_attr_filter.attr);
	if (ret)
		CCCI_ERR_MSG(md->index, TAG, "fail to add sysfs node %s %d\n", ccci_md_attr_filter.attr.name, ret);
	ccci_md_attr_md_rxd.modem = md;
	ret = sysfs_create_file(&md->kobj, &ccci_md_attr_md_rxd.attr);
	if (ret)
		CCCI_ERR_MSG(md->index, TAG, "fail to add sysfs node %s %d\n", ccci_md_attr_md_rxd.attr.name, ret);
	ccci_md_attr_lowpower.modem = md;
	ret = sysfs_create_file(&md->kobj, &ccci_md_attr_lowpower.attr);
	if (ret)
		CCCI_ERR_MSG(md->index, TAG, "fail to add sysfs node %s %d\n",
			     ccci_md_attr_lowpower.attr.name, ret);
}

void md_cd_sysfs_exit(struct ccci_modem *md)
{
	sysfs_remove_file(&md->kobj, &ccci_md_attr_dump.attr);
	sysfs_remove_file(&md->kobj, &ccci_md_attr_control.attr);
	sysfs_remove_file(&md->kobj, &ccci_md_attr_parameter.attr);
	sysfs_remove_file(&md->kobj, &ccci_md_attr_filter.attr);
	sysfs_remove_file(&md->kobj, &ccci_md_attr_md_rxd.attr);
	sysfs_remove_file(&md->kobj, &ccci_md_attr_lowpower.attr);
}

