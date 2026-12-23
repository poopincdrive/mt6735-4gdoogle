#include <linux/platform_device.h>
#include <linux/pm_domain.h>
#include <linux/io.h>
#include <linux/pinctrl/consumer.h>
#include <linux/interrupt.h>
#include <linux/irq.h>
#include <linux/module.h>
#include "ccci_config.h"
#if defined(CONFIG_MTK_CLKMGR)
#include <mach/mt_clkmgr.h>
#else
#include <linux/clk.h>
#endif /*CONFIG_MTK_CLKMGR */

#ifdef FEATURE_RF_CLK_BUF
#include <mt_clkbuf_ctl.h>
#endif
#ifdef FEATURE_INFORM_NFC_VSIM_CHANGE
#include <mach/mt6605.h>
#endif
#include <mt-plat/upmu_common.h>
#include <mach/mt_pbm.h>
#include <mt_spm_sleep.h>
#include "ccci_core.h"
#include "ccci_platform.h"
#include "modem_cldma.h"
#include "cldma_platform.h"
#include "cldma_reg.h"
#include "modem_reg_base.h"

#ifdef CONFIG_OF
#include <linux/of.h>
#include <linux/of_fdt.h>
#include <linux/of_irq.h>
#include <linux/of_address.h>
#endif
#include "ccci_core.h"

#if !defined(CONFIG_MTK_CLKMGR)
static struct clk *clk_scp_sys_md1_main;
/* mainline: scp-sys-md1-main clock does not exist; use MT6735 MD1 power domain */
static struct device *md_pd_dev;
static bool md_pd_attached;
static bool md_pd_suspended;
#endif

static struct pinctrl *mdcldma_pinctrl;

/* WWR: auto-mask the pwrap IRQ before every md_go (default on).  MD firmware's
 * failing WACS0 activity storms this level IRQ and freezes the AP. */
static int wwr_wrap_off_on_go = 1;
module_param(wwr_wrap_off_on_go, int, 0644);
MODULE_PARM_DESC(wwr_wrap_off_on_go, "mask pwrap IRQ in md_cd_let_md_go (1=auto)");

#define TAG "mcd"

#ifdef FEATURE_RF_CLK_BUF
/*
 * WWR: GPIO110..114 (RFIC0_BSI vs SPM_BSI) are claimed by the CONNSYS
 * "default" pinctrl state on mainline (consys-spm-bsi-pins), so the
 * mdcldma pinctrl states RFIC0_01_mode/RFIC0_04_mode fail with -EINVAL
 * when selected.  Program the MT6735 GPIO_MODE12 mux fields directly
 * instead, matching the vendor DTBO pinctrl groups:
 *   RFIC0_BSI: pins 110..114 mux = 1  -> GPIO_MODE12[14:0] = 0x1249
 *   SPM_BSI:   pins 110..114 mux = 4  -> GPIO_MODE12[14:0] = 0x4924
 * Register layout from drivers/pinctrl/mediatek/pinctrl-mt6735.c:
 *   GPIO_MODE12 = pio base + 0x3b0; pin 110..114 at shifts 0,3,6,9,12.
 */
#define MT6735_GPIO_MODE12_OFFSET	0x3b0
#define MT6735_GPIO110_114_MODE_MASK	0x7fff
#define MT6735_BSI_MUX_RFIC0		0x1249
#define MT6735_BSI_MUX_SPM		0x4924

static int wwr_bsi_direct_mux = 1;
module_param(wwr_bsi_direct_mux, int, 0644);
MODULE_PARM_DESC(wwr_bsi_direct_mux, "program GPIO110..114 BSI pinmux directly (default 1)");

static void __iomem *wwr_pio_base;

static void wwr_set_bsi_pinmux(struct ccci_modem *md, bool rfic0)
{
	u32 val, mux;

	if (!wwr_bsi_direct_mux)
		return;
	if (!wwr_pio_base) {
		struct device_node *np =
			of_find_compatible_node(NULL, NULL, "mediatek,mt6735-pinctrl");

		if (np) {
			wwr_pio_base = of_iomap(np, 0);
			of_node_put(np);
		}
		if (!wwr_pio_base) {
			CCCI_ERR_MSG(md->index, TAG, "cannot map mt6735 pinctrl for BSI mux\n");
			return;
		}
	}
	mux = rfic0 ? MT6735_BSI_MUX_RFIC0 : MT6735_BSI_MUX_SPM;
	val = readl(wwr_pio_base + MT6735_GPIO_MODE12_OFFSET);
	val = (val & ~MT6735_GPIO110_114_MODE_MASK) | mux;
	writel(val, wwr_pio_base + MT6735_GPIO_MODE12_OFFSET);
	CCCI_DBG_MSG(md->index, TAG, "BSI pinmux -> %s (GPIO_MODE12=0x%08x)\n",
		     rfic0 ? "RFIC0_BSI" : "SPM_BSI", val);
}
#endif
void md_cldma_hw_reset(struct ccci_modem *md)
{
	unsigned int reg_value;

	CCCI_DBG_MSG(md->index, TAG, "md_cldma_hw_reset:rst cldma\n");
	/* reset cldma hw */
	reg_value = ccci_read32(infra_ao_base, INFRA_RST0_REG);
	reg_value &= ~(CLDMA_AO_RST_MASK | CLDMA_PD_RST_MASK);
	reg_value |= (CLDMA_AO_RST_MASK | CLDMA_PD_RST_MASK);
	ccci_write32(infra_ao_base, INFRA_RST0_REG, reg_value);
	CCCI_DBG_MSG(md->index, TAG, "md_cldma_hw_reset:clear reset\n");
	/* reset cldma clr */
	reg_value = ccci_read32(infra_ao_base, INFRA_RST1_REG);
	reg_value &= ~(CLDMA_AO_RST_MASK | CLDMA_PD_RST_MASK);
	reg_value |= (CLDMA_AO_RST_MASK | CLDMA_PD_RST_MASK);
	ccci_write32(infra_ao_base, INFRA_RST1_REG, reg_value);
	CCCI_DBG_MSG(md->index, TAG, "md_cldma_hw_reset:done\n");
}

int md_cd_get_modem_hw_info(struct platform_device *dev_ptr, struct ccci_dev_cfg *dev_cfg, struct md_hw_info *hw_info)
{
	memset(dev_cfg, 0, sizeof(struct ccci_dev_cfg));
	memset(hw_info, 0, sizeof(struct md_hw_info));

	if (dev_ptr->dev.of_node == NULL) {
		CCCI_ERR_MSG(dev_cfg->index, TAG, "modem OF node NULL\n");
		return -1;
	}

	of_property_read_u32(dev_ptr->dev.of_node, "mediatek,md_id", &dev_cfg->index);
	CCCI_DBG_MSG(dev_cfg->index, TAG, "modem hw info get idx:%d\n", dev_cfg->index);
	if (!get_modem_is_enabled(dev_cfg->index)) {
		CCCI_ERR_MSG(dev_cfg->index, TAG, "modem %d not enable, exit\n", dev_cfg->index + 1);
		return -1;
	}

	switch (dev_cfg->index) {
	case 0:		/* MD_SYS1 */
		dev_cfg->major = 0;
		dev_cfg->minor_base = 0;
		of_property_read_u32(dev_ptr->dev.of_node, "mediatek,cldma_capability", &dev_cfg->capability);

		hw_info->cldma_ap_ao_base = (unsigned long)of_iomap(dev_ptr->dev.of_node, 0);
		hw_info->cldma_md_ao_base = (unsigned long)of_iomap(dev_ptr->dev.of_node, 1);
		hw_info->cldma_ap_pdn_base = (unsigned long)of_iomap(dev_ptr->dev.of_node, 2);
		hw_info->cldma_md_pdn_base = (unsigned long)of_iomap(dev_ptr->dev.of_node, 3);
		hw_info->ap_ccif_base = (unsigned long)of_iomap(dev_ptr->dev.of_node, 4);
		hw_info->md_ccif_base = (unsigned long)of_iomap(dev_ptr->dev.of_node, 5);
		hw_info->cldma_irq_id = irq_of_parse_and_map(dev_ptr->dev.of_node, 0);
		hw_info->ap_ccif_irq_id = irq_of_parse_and_map(dev_ptr->dev.of_node, 1);
		hw_info->md_wdt_irq_id = irq_of_parse_and_map(dev_ptr->dev.of_node, 2);

		/* Device tree using none flag to register irq, sensitivity has set at "irq_of_parse_and_map" */
		hw_info->cldma_irq_flags = IRQF_TRIGGER_NONE;
		hw_info->ap_ccif_irq_flags = IRQF_TRIGGER_NONE;
		hw_info->md_wdt_irq_flags = IRQF_TRIGGER_NONE;
		hw_info->ap2md_bus_timeout_irq_flags = IRQF_TRIGGER_NONE;

		hw_info->sram_size = CCIF_SRAM_SIZE;
		hw_info->md_rgu_base = MD_RGU_BASE;
		hw_info->md_boot_slave_Vector = MD_BOOT_VECTOR;
		hw_info->md_boot_slave_Key = MD_BOOT_VECTOR_KEY;
		hw_info->md_boot_slave_En = MD_BOOT_VECTOR_EN;
		mdcldma_pinctrl = devm_pinctrl_get(&dev_ptr->dev);
		if (IS_ERR(mdcldma_pinctrl)) {
			/* mainline base DTB has no mdcldma pinctrl states; optional */
			CCCI_DBG_MSG(dev_cfg->index, TAG, "modem %d get mdcldma_pinctrl failed (optional, ignored)\n",
				      dev_cfg->index + 1);
			mdcldma_pinctrl = NULL;
		}

#if !defined(CONFIG_MTK_CLKMGR)
		clk_scp_sys_md1_main = devm_clk_get(&dev_ptr->dev, "scp-sys-md1-main");
		if (IS_ERR(clk_scp_sys_md1_main)) {
			/* mainline: no scp-sys-md1-main clock; MD1 is controlled by its
			 * power domain.  It is attached once in probe (device not yet
			 * bound -> no WARN) and then powered off/on synchronously. */
			clk_scp_sys_md1_main = NULL;
			md_pd_dev = &dev_ptr->dev;
			md_pd_attached = false;
			md_pd_suspended = false;
			CCCI_INF_MSG(dev_cfg->index, TAG,
				     "modem %d use MD1 power domain instead of scp-sys-md1-main clk\n",
				     dev_cfg->index + 1);
		}
#endif
		break;
	default:
		return -1;
	}

	CCCI_DBG_MSG(dev_cfg->index, TAG, "dev_major:%d,minor_base:%d,capability:%d\n",
			dev_cfg->major, dev_cfg->minor_base, dev_cfg->capability);
	CCCI_DBG_MSG(dev_cfg->index, TAG,
			"ap_cldma: ao_base=0x%p, pdn_base=0x%p,md_cldma: ao_base=0x%p, pdn_base=0x%p\n",
			(void *)hw_info->cldma_ap_ao_base, (void *)hw_info->cldma_ap_pdn_base,
			(void *)hw_info->cldma_md_ao_base, (void *)hw_info->cldma_md_pdn_base);

	CCCI_DBG_MSG(dev_cfg->index, TAG, "ap_ccif_base:0x%p, md_ccif_base:0x%p\n", (void *)hw_info->ap_ccif_base,
			(void *)hw_info->md_ccif_base);
	CCCI_DBG_MSG(dev_cfg->index, TAG, "cldma_irq:%d,ccif_irq:%d,md_wdt_irq:%d\n", hw_info->cldma_irq_id,
			hw_info->ap_ccif_irq_id, hw_info->md_wdt_irq_id);

	return 0;
}

int md_cd_io_remap_md_side_register(struct ccci_modem *md)
{
	struct md_cd_ctrl *md_ctrl = (struct md_cd_ctrl *)md->private_data;

	md_ctrl->cldma_ap_pdn_base = (void __iomem *)(md_ctrl->hw_info->cldma_ap_pdn_base);
	md_ctrl->cldma_ap_ao_base = (void __iomem *)(md_ctrl->hw_info->cldma_ap_ao_base);
	md_ctrl->cldma_md_pdn_base = (void __iomem *)(md_ctrl->hw_info->cldma_md_pdn_base);
	md_ctrl->cldma_md_ao_base = (void __iomem *)(md_ctrl->hw_info->cldma_md_ao_base);
	md_ctrl->md_boot_slave_Vector = ioremap(md_ctrl->hw_info->md_boot_slave_Vector, 0x4);
	md_ctrl->md_boot_slave_Key = ioremap(md_ctrl->hw_info->md_boot_slave_Key, 0x4);
	md_ctrl->md_boot_slave_En = ioremap(md_ctrl->hw_info->md_boot_slave_En, 0x4);
	md_ctrl->md_rgu_base = ioremap(md_ctrl->hw_info->md_rgu_base, 0x40);
	md_ctrl->md_global_con0 = ioremap(MD_GLOBAL_CON0, 0x4);

	md_ctrl->md_bus_status = ioremap(MD_BUS_STATUS_BASE, MD_BUS_STATUS_LENGTH);
	md_ctrl->md_pc_monitor = ioremap(MD_PC_MONITOR_BASE, MD_PC_MONITOR_LENGTH);
	md_ctrl->md_topsm_status = ioremap(MD_TOPSM_STATUS_BASE, MD_TOPSM_STATUS_LENGTH);
	md_ctrl->md_ost_status = ioremap(MD_OST_STATUS_BASE, MD_OST_STATUS_LENGTH);
	md_ctrl->md_pll = ioremap(MD_PLL_BASE, MD_PLL_LENGTH);
#ifdef MD_PEER_WAKEUP
	md_ctrl->md_peer_wakeup = ioremap(MD_PEER_WAKEUP, 0x4);
#endif
	return 0;
}

void md_cd_lock_cldma_clock_src(int locked)
{
	/* spm_ap_mdsrc_req(locked); */
}

void md_cd_lock_modem_clock_src(int locked)
{
	spm_ap_mdsrc_req(locked);
}

void md_cd_dump_debug_register(struct ccci_modem *md)
{
	struct md_cd_ctrl *md_ctrl = (struct md_cd_ctrl *)md->private_data;
	unsigned int reg_value;

	md_cd_lock_modem_clock_src(1);
	CCCI_INF_MSG(md->index, TAG, "Dump MD Bus status %x\n", MD_BUS_STATUS_BASE);
	ccci_mem_dump(md->index, md_ctrl->md_bus_status, MD_BUS_STATUS_LENGTH);
	CCCI_INF_MSG(md->index, TAG, "Dump MD PC monitor %x\n", MD_PC_MONITOR_BASE);
	/* stop MD PCMon */
	reg_value = ccci_read32(md_ctrl->md_pc_monitor, 0);
	reg_value &= ~(0x1 << 21);
	ccci_write32(md_ctrl->md_pc_monitor, 0, reg_value);	/* clear bit[21] */
	ccci_write32((md_ctrl->md_pc_monitor + 4), 0, 0x80000000);	/* stop MD PCMon */
	ccci_mem_dump(md->index, md_ctrl->md_pc_monitor, MD_PC_MONITOR_LENGTH);
	ccci_write32(md_ctrl->md_pc_monitor + 4, 0, 0x1);	/* restart MD PCMon */
	CCCI_INF_MSG(md->index, TAG, "Dump MD TOPSM status %x\n", MD_TOPSM_STATUS_BASE);
	ccci_mem_dump(md->index, md_ctrl->md_topsm_status, MD_TOPSM_STATUS_LENGTH);
	CCCI_INF_MSG(md->index, TAG, "Dump MD OST status %x\n", MD_OST_STATUS_BASE);
	ccci_mem_dump(md->index, md_ctrl->md_ost_status, MD_OST_STATUS_LENGTH);
	CCCI_INF_MSG(md->index, TAG, "Dump MD PLL %x\n", MD_PLL_BASE);
	ccci_mem_dump(md->index, md_ctrl->md_pll, MD_PLL_LENGTH);
	md_cd_lock_modem_clock_src(0);
}

void md_cd_check_md_DCM(struct ccci_modem *md)
{
	struct md_cd_ctrl *md_ctrl = (struct md_cd_ctrl *)md->private_data;

	md_cd_lock_modem_clock_src(1);
	CCCI_INF_MSG(md->index, TAG, "MD DCM: 0x%X\n", *(unsigned int *)(md_ctrl->md_bus_status + 0x45C));
	md_cd_lock_modem_clock_src(0);
}

void md_cd_check_emi_state(struct ccci_modem *md, int polling)
{
}
/* callback for system power off*/
void ccci_power_off(void)
{
	/*ALPS02057700 workaround:
	* Power on VLTE for system power off backlight work normal
	*/
	CCCI_INF_MSG(-1, CORE, "ccci_power_off:set VLTE on,bit0,1\n");
	pmic_config_interface(0x04D6, 0x1, 0x1, 0); /* bit[0] =>1'b1 */
	udelay(200);
}

int md_cd_pm_domain_init(struct device *dev)
{
	int ret;

	if (!md_pd_dev)
		return 0;	/* legacy clock-gate path */

	ret = dev_pm_domain_attach(dev, false);
	if (ret) {
		CCCI_ERR_MSG(0, TAG, "attach MD1 power domain failed: %d\n", ret);
		md_pd_dev = NULL;
		return ret;
	}
	if (!dev->pm_domain) {
		CCCI_ERR_MSG(0, TAG, "no MD1 power domain in device tree, power control unavailable\n");
		md_pd_dev = NULL;
		return -ENODEV;
	}
	md_pd_attached = true;

	/* Keep MD1 powered off until md_cd_start() brings the modem up. */
	dev_pm_genpd_suspend(dev);
	md_pd_suspended = true;
	CCCI_INF_MSG(0, TAG, "MD1 power domain attached at probe (is_on=%d)\n",
		     dev_pm_genpd_is_on(dev));
	return 0;
}

void md_cd_pm_domain_exit(struct device *dev)
{
	if (!md_pd_attached || !md_pd_dev)
		return;

	/* Balance genpd->suspended_count before detach, otherwise the next
	 * insmod could never power the domain off again. */
	if (md_pd_suspended) {
		dev_pm_genpd_resume(md_pd_dev);
		md_pd_suspended = false;
	}
	dev_pm_domain_detach(md_pd_dev, true);
	md_pd_attached = false;
	md_pd_dev = NULL;
	CCCI_INF_MSG(0, TAG, "MD1 power domain detached\n");
}

int md_cd_power_on(struct ccci_modem *md)
{
	int ret = 0;
	unsigned int reg_value;
	struct md_cd_ctrl *md_ctrl = (struct md_cd_ctrl *)md->private_data;

	/* turn on VLTE */
#ifdef FEATURE_VLTE_SUPPORT
	struct pinctrl_state *vsram_output_high;

	if (NULL != mdcldma_pinctrl) {
		vsram_output_high = pinctrl_lookup_state(mdcldma_pinctrl, "vsram_output_high");
		if (IS_ERR(vsram_output_high)) {
			CCCI_INF_MSG(md->index, CORE, "cannot find vsram_output_high pintrl. ret=%ld\n",
				     PTR_ERR(vsram_output_high));
		} else {
			pinctrl_select_state(mdcldma_pinctrl, vsram_output_high);
		}
	} else {
		CCCI_INF_MSG(md->index, CORE, "mdcldma_pinctrl is NULL, some error happend.\n");
	}
	CCCI_INF_MSG(md->index, CORE, "md_cd_power_on:mt_set_gpio_out(GPIO_LTE_VSRAM_EXT_POWER_EN_PIN,1)\n");

	/* if(!(mt6325_upmu_get_swcid()==PMIC6325_E1_CID_CODE || */
	/* mt6325_upmu_get_swcid()==PMIC6325_E2_CID_CODE)) */
	{
		CCCI_INF_MSG(md->index, CORE, "md_cd_power_on:set VLTE on,bit0,1\n");
		pmic_config_interface(0x04D6, 0x1, 0x1, 0);	/* bit[0] =>1'b1 */
		udelay(200);
		/*
		 *[Notes] move into md cmos flow, for hardwareissue, so disable on denlai.
		 * bring up need confirm with MD DE & SPM
		 */
		/* reg_value = ccci_read32(infra_ao_base,0x338); */
		/* reg_value &= ~(0x40); //bit[6] =>1'b0 */
		/* ccci_write32(infra_ao_base,0x338,reg_value); */
		/* CCCI_INF_MSG(md->index, CORE, "md_cd_power_on: set infra_misc VLTE bit(0x1000_0338)=0x%x,
		bit[6]=0x%x\n",ccci_read32(infra_ao_base,0x338),(ccci_read32(infra_ao_base,0x338)&0x40)); */
	}
#endif
	reg_value = ccci_read32(infra_ao_base, 0x338);
	reg_value &= ~(0x3 << 2);	/* md1_srcclkena */
	reg_value |= (0x1 << 2);
	ccci_write32(infra_ao_base, 0x338, reg_value);
	CCCI_INF_MSG(md->index, CORE, "md_cd_power_on: set md1_srcclkena bit(0x1000_0338)=0x%x\n",
		     ccci_read32(infra_ao_base, 0x338));
#ifdef FEATURE_RF_CLK_BUF
	/* config RFICx as BSI */
	mutex_lock(&clk_buf_ctrl_lock);	/* fixme,clkbuf, ->down(&clk_buf_ctrl_lock_2); */
	CCCI_DBG_MSG(md->index, TAG, "clock buffer, BSI ignore mode\n");
	wwr_set_bsi_pinmux(md, true);
#endif
	/* power on MD_INFRA and MODEM_TOP */
	switch (md->index) {
	case MD_SYS1:

#if defined(CONFIG_MTK_CLKMGR)
		CCCI_INF_MSG(md->index, TAG, "Call start md_power_on()\n");
		ret = md_power_on(SYS_MD1);
		CCCI_INF_MSG(md->index, TAG, "Call end md_power_on() ret=%d\n", ret);
#else
		if (clk_scp_sys_md1_main) {
			CCCI_DBG_MSG(md->index, TAG, "before clk_prepare_enable(SCP_SYS_MD1)\n");
			ret = clk_prepare_enable(clk_scp_sys_md1_main);
			CCCI_DBG_MSG(md->index, TAG, "after clk_prepare_enable ret=%d\n", ret);
		} else if (md_pd_dev && md_pd_attached) {
			if (md_pd_suspended) {
				dev_pm_genpd_resume(md_pd_dev);
				md_pd_suspended = false;
			}
			CCCI_INF_MSG(md->index, TAG, "MD1 power domain resumed (is_on=%d)\n",
				     dev_pm_genpd_is_on(md_pd_dev));
		}
#endif

		kicker_pbm_by_md(MD1, true);
		CCCI_INF_MSG(md->index, TAG, "Call end kicker_pbm_by_md(0,true)\n");
		break;
	}
#ifdef FEATURE_RF_CLK_BUF
	mutex_unlock(&clk_buf_ctrl_lock);	/* fixme,clkbuf, ->delete */
#endif

#ifdef FEATURE_INFORM_NFC_VSIM_CHANGE
	/* notify NFC */
	inform_nfc_vsim_change(md->index, 1, 0);
#endif

	/* disable MD WDT */
	cldma_write32(md_ctrl->md_rgu_base, WDT_MD_MODE, WDT_MD_MODE_KEY);
	if (!ret)
		md_ctrl->md_powered_on = true;
	return ret;
}

int md_cd_bootup_cleanup(struct ccci_modem *md, int success)
{
	return 0;
}

int md_cd_let_md_go(struct ccci_modem *md)
{
	struct md_cd_ctrl *md_ctrl = (struct md_cd_ctrl *)md->private_data;

	if (MD_IN_DEBUG(md))
		return -1;
	if (!md_ctrl->md_go_ready) {
		CCCI_ERR_MSG(md->index, TAG, "refuse md_cd_let_md_go: firmware not loaded or modem not started\n");
		return -1;
	}
	md_ctrl->md_go_ready = false;
	/* WWR: mask the PMIC-wrap IRQ at GIC level BEFORE releasing MD.  MD
	 * firmware's failing WACS0 activity raises a level-high wrap IRQ storm
	 * that pins a CPU (tick dies, wdtk starves -> hw WDT -> panic).  AP-side
	 * WACS2 polls synchronously and never needs this IRQ.  Module param can
	 * disable this for A/B experiments. */
	if (wwr_wrap_off_on_go) {
		struct device_node *pnode =
			of_find_compatible_node(NULL, NULL, "mediatek,PWRAP");

		if (!pnode)
			pnode = of_find_compatible_node(NULL, NULL, "mediatek,mt6735-pwrap");
		if (pnode) {
			unsigned int pirq = irq_of_parse_and_map(pnode, 0);

			of_node_put(pnode);
			if (pirq) {
				disable_irq_nosync(pirq);
				CCCI_DBG_MSG(md->index, TAG, "auto wrap_off done (pwrap irq=%u)\n", pirq);
			}
		}
	}
	CCCI_DBG_MSG(md->index, TAG, "set MD boot slave\n");
	/* set the start address to let modem to run */
	CCCI_DBG_MSG(md->index, TAG, "boot-go: Key 0x2019379C <- 0x3567C766\n");
	cldma_write32(md_ctrl->md_boot_slave_Key, 0, 0x3567C766);	/* make boot vector programmable */
	CCCI_DBG_MSG(md->index, TAG, "boot-go: Vector 0x20190000 <- 0x0\n");
	cldma_write32(md_ctrl->md_boot_slave_Vector, 0, 0x00000000);
		/* after remap, MD ROM address is 0 from MD's view */
	CCCI_DBG_MSG(md->index, TAG, "boot-go: En 0x20195488 <- 0xA3B66175 (MD released)\n");
	cldma_write32(md_ctrl->md_boot_slave_En, 0, 0xA3B66175);	/* make boot vector take effect */
	CCCI_DBG_MSG(md->index, TAG, "boot-go: all writes done\n");
	return 0;
}

int md_cd_power_off(struct ccci_modem *md, unsigned int timeout)
{
	struct md_cd_ctrl *md_ctrl = (struct md_cd_ctrl *)md->private_data;
	int ret = 0;
	unsigned int reg_value;
#if defined(FEATURE_VLTE_SUPPORT)
	struct pinctrl_state *vsram_output_low;
#endif

#ifdef FEATURE_INFORM_NFC_VSIM_CHANGE
	/* notify NFC */
	inform_nfc_vsim_change(md->index, 0, 0);
#endif

#ifdef FEATURE_RF_CLK_BUF
	mutex_lock(&clk_buf_ctrl_lock);
#endif
	/* power off MD_INFRA and MODEM_TOP */
	switch (md->index) {
	case MD_SYS1:
#if defined(CONFIG_MTK_CLKMGR)
		ret = md_power_off(SYS_MD1, timeout);
#else
		if (clk_scp_sys_md1_main) {
			clk_disable(clk_scp_sys_md1_main);
#ifdef FEATURE_RF_CLK_BUF
			mutex_unlock(&clk_buf_ctrl_lock);
#endif
			clk_unprepare(clk_scp_sys_md1_main);	/* cannot be called in mutex context */
#ifdef FEATURE_RF_CLK_BUF
			mutex_lock(&clk_buf_ctrl_lock);
#endif
		} else if (md_pd_dev && md_pd_attached) {
			if (!md_pd_suspended) {
				dev_pm_genpd_suspend(md_pd_dev);
				md_pd_suspended = true;
			}
			CCCI_INF_MSG(md->index, TAG, "MD1 power domain suspended (is_on=%d)\n",
				     dev_pm_genpd_is_on(md_pd_dev));
		}
#endif
		kicker_pbm_by_md(MD1, false);
		CCCI_INF_MSG(md->index, TAG, "Call end kicker_pbm_by_md(0,false)\n");
		break;
	}
#ifdef FEATURE_RF_CLK_BUF
	/* config RFICx as AP SPM control */
	CCCI_DBG_MSG(md->index, TAG, "clock buffer, AP SPM control mode\n");
	wwr_set_bsi_pinmux(md, false);
	mutex_unlock(&clk_buf_ctrl_lock);
#endif
	reg_value = ccci_read32(infra_ao_base, 0x338);
	reg_value &= ~(0x3 << 2);	/* md1_srcclkena */
	ccci_write32(infra_ao_base, 0x338, reg_value);
	CCCI_INF_MSG(md->index, CORE, "md_cd_power_off: set md1_srcclkena bit(0x1000_0338)=0x%x\n",
		     ccci_read32(infra_ao_base, 0x338));
#ifdef FEATURE_VLTE_SUPPORT
	/* Turn off VLTE */
	/* if(!(mt6325_upmu_get_swcid()==PMIC6325_E1_CID_CODE || */
	/* mt6325_upmu_get_swcid()==PMIC6325_E2_CID_CODE)) */
	{
		/*
		 *[Notes] move into md cmos flow, for hardwareissue, so disable on denlai.
		 * bring up need confirm with MD DE & SPM
		 */
		/* reg_value = ccci_read32(infra_ao_base,0x338); */
		/* reg_value &= ~(0x40); //bit[6] =>1'b0 */
		/* reg_value |= 0x40;//bit[6] =>1'b1 */
		/* ccci_write32(infra_ao_base,0x338,reg_value); */
		/* CCCI_INF_MSG(md->index, CORE, "md_cd_power_off: set SRCLKEN infra_misc(0x1000_0338)=0x%x,
		bit[6]=0x%x\n", ccci_read32(infra_ao_base, 0x338), (ccci_read32(infra_ao_base,0x338)&0x40)); */

		CCCI_INF_MSG(md->index, CORE, "md_cd_power_off:set VLTE on,bit0=0\n");
		pmic_config_interface(0x04D6, 0x0, 0x1, 0);	/* bit[0] =>1'b0 */
	}
	if (NULL != mdcldma_pinctrl) {
		vsram_output_low = pinctrl_lookup_state(mdcldma_pinctrl, "vsram_output_low");
		if (IS_ERR(vsram_output_low)) {
			CCCI_INF_MSG(md->index, CORE, "cannot find vsram_output_low pintrl. ret=%ld\n",
				     PTR_ERR(vsram_output_low));
		} else {
			pinctrl_select_state(mdcldma_pinctrl, vsram_output_low);
		}
	} else {
		CCCI_INF_MSG(md->index, CORE, "mdcldma_pinctrl is NULL, some error happend.\n");
	}
	CCCI_INF_MSG(md->index, CORE, "md_cd_power_off:mt_set_gpio_out(GPIO_LTE_VSRAM_EXT_POWER_EN_PIN,0)\n");
#endif
	md_ctrl->md_powered_on = false;
	return ret;
}

void cldma_dump_register(struct ccci_modem *md)
{
	struct md_cd_ctrl *md_ctrl = (struct md_cd_ctrl *)md->private_data;

	CCCI_INF_MSG(md->index, TAG, "dump AP CLDMA Tx pdn register, active=%x\n", md_ctrl->txq_active);
	ccci_mem_dump(md->index, md_ctrl->cldma_ap_pdn_base + CLDMA_AP_UL_START_ADDR_0,
		      CLDMA_AP_UL_CHECKSUM_CHANNEL_ENABLE - CLDMA_AP_UL_START_ADDR_0 + 4);
	CCCI_INF_MSG(md->index, TAG, "dump AP CLDMA Tx ao register, active=%x\n", md_ctrl->txq_active);
	ccci_mem_dump(md->index, md_ctrl->cldma_ap_ao_base + CLDMA_AP_UL_START_ADDR_BK_0,
		      CLDMA_AP_UL_CURRENT_ADDR_BK_7 - CLDMA_AP_UL_START_ADDR_BK_0 + 4);

	CCCI_INF_MSG(md->index, TAG, "dump AP CLDMA Rx pdn register, active=%x\n", md_ctrl->rxq_active);
	ccci_mem_dump(md->index, md_ctrl->cldma_ap_pdn_base + CLDMA_AP_SO_ERROR,
		      CLDMA_AP_SO_STOP_CMD - CLDMA_AP_SO_ERROR + 4);

	CCCI_INF_MSG(md->index, TAG, "dump AP CLDMA Rx ao register, active=%x\n", md_ctrl->rxq_active);
	ccci_mem_dump(md->index, md_ctrl->cldma_ap_ao_base + CLDMA_AP_SO_CFG,
		      CLDMA_AP_DEBUG_ID_EN - CLDMA_AP_SO_CFG + 4);

	CCCI_INF_MSG(md->index, TAG, "dump AP CLDMA MISC pdn register\n");
	ccci_mem_dump(md->index, md_ctrl->cldma_ap_pdn_base + CLDMA_AP_L2TISAR0,
		      CLDMA_AP_CLDMA_IP_BUSY - CLDMA_AP_L2TISAR0 + 4);

	CCCI_INF_MSG(md->index, TAG, "dump AP CLDMA MISC ao register\n");
	ccci_mem_dump(md->index, md_ctrl->cldma_ap_ao_base + CLDMA_AP_L2RIMR0, CLDMA_AP_DUMMY - CLDMA_AP_L2RIMR0 + 4);

	CCCI_INF_MSG(md->index, TAG, "dump MD CLDMA Tx pdn register, active=%x\n", md_ctrl->txq_active);
	ccci_mem_dump(md->index, md_ctrl->cldma_md_pdn_base + CLDMA_AP_UL_START_ADDR_0,
		      CLDMA_AP_UL_CHECKSUM_CHANNEL_ENABLE - CLDMA_AP_UL_START_ADDR_0 + 4);
	CCCI_INF_MSG(md->index, TAG, "dump MD CLDMA Tx ao register, active=%x\n", md_ctrl->txq_active);
	ccci_mem_dump(md->index, md_ctrl->cldma_md_ao_base + CLDMA_AP_UL_START_ADDR_BK_0,
		      CLDMA_AP_UL_CURRENT_ADDR_BK_7 - CLDMA_AP_UL_START_ADDR_BK_0 + 4);

	CCCI_INF_MSG(md->index, TAG, "dump MD CLDMA Rx pdn register, active=%x\n", md_ctrl->rxq_active);
	ccci_mem_dump(md->index, md_ctrl->cldma_md_pdn_base + CLDMA_AP_SO_ERROR,
		      CLDMA_AP_SO_STOP_CMD - CLDMA_AP_SO_ERROR + 4);
	CCCI_INF_MSG(md->index, TAG, "dump MD CLDMA Rx ao register, active=%x\n", md_ctrl->rxq_active);
	ccci_mem_dump(md->index, md_ctrl->cldma_md_ao_base + CLDMA_AP_SO_CFG,
		      CLDMA_AP_DEBUG_ID_EN - CLDMA_AP_SO_CFG + 4);

	CCCI_INF_MSG(md->index, TAG, "dump MD CLDMA MISC pdn register\n");
	ccci_mem_dump(md->index, md_ctrl->cldma_md_pdn_base + CLDMA_AP_L2TISAR0,
		      CLDMA_AP_CLDMA_IP_BUSY - CLDMA_AP_L2TISAR0 + 4);
	CCCI_INF_MSG(md->index, TAG, "dump MD CLDMA MISC ao register\n");
	ccci_mem_dump(md->index, md_ctrl->cldma_md_ao_base + CLDMA_AP_L2RIMR0, CLDMA_AP_DUMMY - CLDMA_AP_L2RIMR0 + 4);

}

void ccci_modem_remove(struct platform_device *dev)
{
	md_cd_modem_remove(dev);
	md_cd_pm_domain_exit(&dev->dev);
}

void ccci_modem_shutdown(struct platform_device *dev)
{
}

int ccci_modem_suspend(struct platform_device *dev, pm_message_t state)
{
	struct ccci_modem *md = (struct ccci_modem *)dev->dev.platform_data;

	CCCI_DBG_MSG(md->index, TAG, "ccci_modem_suspend\n");
	return 0;
}

int ccci_modem_resume(struct platform_device *dev)
{
	struct ccci_modem *md = (struct ccci_modem *)dev->dev.platform_data;

	CCCI_DBG_MSG(md->index, TAG, "ccci_modem_resume\n");
	return 0;
}

int ccci_modem_pm_suspend(struct device *device)
{
	struct platform_device *pdev = to_platform_device(device);

	BUG_ON(pdev == NULL);

	return ccci_modem_suspend(pdev, PMSG_SUSPEND);
}

int ccci_modem_pm_resume(struct device *device)
{
	struct platform_device *pdev = to_platform_device(device);

	BUG_ON(pdev == NULL);

	return ccci_modem_resume(pdev);
}

int ccci_modem_pm_restore_noirq(struct device *device)
{
	struct ccci_modem *md = (struct ccci_modem *)device->platform_data;
	struct md_cd_ctrl *md_ctrl = (struct md_cd_ctrl *)md->private_data;

	/* set flag for next md_start */
	md->config.setting |= MD_SETTING_RELOAD;
	md->config.setting |= MD_SETTING_FIRST_BOOT;
	/* restore IRQ */
#ifdef FEATURE_PM_IPO_H
	irq_set_irq_type(md_ctrl->cldma_irq_id, IRQF_TRIGGER_HIGH);
	irq_set_irq_type(md_ctrl->md_wdt_irq_id, IRQF_TRIGGER_FALLING);
#endif
	return 0;
}

static void ccci_modem_restore_reg(struct ccci_modem *md)
{
	struct md_cd_ctrl *md_ctrl = (struct md_cd_ctrl *)md->private_data;
	int i;
	unsigned long flags;

	if (md->md_state == GATED || md->md_state == RESET || md->md_state == INVALID) {
		CCCI_DBG_MSG(md->index, TAG, "Resume no need reset cldma for md_state=%d\n", md->md_state);
		return;
	}
	cldma_write32(md_ctrl->ap_ccif_base, APCCIF_CON, 0x01);	/* arbitration */

	if (cldma_read32(md_ctrl->cldma_ap_pdn_base, CLDMA_AP_TQSAR(0))) {
		CCCI_DBG_MSG(md->index, TAG, "Resume cldma pdn register: No need  ...\n");
	} else {
		CCCI_DBG_MSG(md->index, TAG, "Resume cldma pdn register ...11\n");
		spin_lock_irqsave(&md_ctrl->cldma_timeout_lock, flags);
		cldma_write32(md_ctrl->cldma_ap_pdn_base, CLDMA_AP_HPQR, 0x00);
		/* set checksum */
		switch (CHECKSUM_SIZE) {
		case 0:
			cldma_write32(md_ctrl->cldma_ap_pdn_base, CLDMA_AP_UL_CHECKSUM_CHANNEL_ENABLE, 0);
			break;
		case 12:
			cldma_write32(md_ctrl->cldma_ap_pdn_base, CLDMA_AP_UL_CHECKSUM_CHANNEL_ENABLE,
				      CLDMA_BM_ALL_QUEUE);
			cldma_write32(md_ctrl->cldma_ap_pdn_base, CLDMA_AP_UL_CFG,
				      cldma_read32(md_ctrl->cldma_ap_pdn_base, CLDMA_AP_UL_CFG) & ~0x10);
			break;
		case 16:
			cldma_write32(md_ctrl->cldma_ap_pdn_base, CLDMA_AP_UL_CHECKSUM_CHANNEL_ENABLE,
				      CLDMA_BM_ALL_QUEUE);
			cldma_write32(md_ctrl->cldma_ap_pdn_base, CLDMA_AP_UL_CFG,
				      cldma_read32(md_ctrl->cldma_ap_pdn_base, CLDMA_AP_UL_CFG) | 0x10);
			break;
		}
		/* set start address */
		for (i = 0; i < QUEUE_LEN(md_ctrl->txq); i++) {
			if (cldma_read32(md_ctrl->cldma_ap_ao_base, CLDMA_AP_TQCPBAK(md_ctrl->txq[i].index)) == 0) {
				CCCI_DBG_MSG(md->index, TAG, "Resume CH(%d) current bak:== 0\n", i);
				cldma_write32(md_ctrl->cldma_ap_pdn_base, CLDMA_AP_TQSAR(md_ctrl->txq[i].index),
					      md_ctrl->txq[i].tr_done->gpd_addr);
				cldma_write32(md_ctrl->cldma_ap_ao_base, CLDMA_AP_TQSABAK(md_ctrl->txq[i].index),
					      md_ctrl->txq[i].tr_done->gpd_addr);
			} else {
				cldma_write32(md_ctrl->cldma_ap_pdn_base, CLDMA_AP_TQSAR(md_ctrl->txq[i].index),
					      cldma_read32(md_ctrl->cldma_ap_ao_base,
							   CLDMA_AP_TQCPBAK(md_ctrl->txq[i].index)));
				cldma_write32(md_ctrl->cldma_ap_ao_base, CLDMA_AP_TQSABAK(md_ctrl->txq[i].index),
					      cldma_read32(md_ctrl->cldma_ap_ao_base,
							   CLDMA_AP_TQCPBAK(md_ctrl->txq[i].index)));
			}
		}
		/* wait write done*/
		wmb();
		/* start all Tx and Rx queues */
		cldma_write32(md_ctrl->cldma_ap_pdn_base, CLDMA_AP_UL_START_CMD, CLDMA_BM_ALL_QUEUE);
		cldma_read32(md_ctrl->cldma_ap_pdn_base, CLDMA_AP_UL_START_CMD);	/* dummy read */
		md_ctrl->txq_active |= CLDMA_BM_ALL_QUEUE;
		/* cldma_write32(md_ctrl->cldma_ap_pdn_base, CLDMA_AP_SO_START_CMD, CLDMA_BM_ALL_QUEUE); */
		/* cldma_read32(md_ctrl->cldma_ap_pdn_base, CLDMA_AP_SO_START_CMD); // dummy read */
		/* md_ctrl->rxq_active |= CLDMA_BM_ALL_QUEUE; */
		/* enable L2 DONE and ERROR interrupts */
		cldma_write32(md_ctrl->cldma_ap_pdn_base, CLDMA_AP_L2TIMCR0, CLDMA_BM_INT_DONE | CLDMA_BM_INT_ERROR);
		/* enable all L3 interrupts */
		cldma_write32(md_ctrl->cldma_ap_pdn_base, CLDMA_AP_L3TIMCR0, CLDMA_BM_INT_ALL);
		cldma_write32(md_ctrl->cldma_ap_pdn_base, CLDMA_AP_L3TIMCR1, CLDMA_BM_INT_ALL);
		cldma_write32(md_ctrl->cldma_ap_pdn_base, CLDMA_AP_L3RIMCR0, CLDMA_BM_INT_ALL);
		cldma_write32(md_ctrl->cldma_ap_pdn_base, CLDMA_AP_L3RIMCR1, CLDMA_BM_INT_ALL);
		spin_unlock_irqrestore(&md_ctrl->cldma_timeout_lock, flags);
		CCCI_DBG_MSG(md->index, TAG, "Resume cldma pdn register done\n");
	}
}

int ccci_modem_syssuspend(void *data)
{
	CCCI_DBG_MSG(0, TAG, "ccci_modem_syssuspend\n");
	return 0;
}

void ccci_modem_sysresume(void *data)
{
	struct ccci_modem *md;

	CCCI_DBG_MSG(0, TAG, "ccci_modem_sysresume\n");
	md = ccci_get_modem_by_id(0);
	if (md != NULL)
		ccci_modem_restore_reg(md);
}
