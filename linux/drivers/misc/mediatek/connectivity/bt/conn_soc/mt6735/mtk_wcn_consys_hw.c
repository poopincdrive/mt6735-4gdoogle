/*! \file
    \brief  Declaration of library functions

    Any definitions in this file will be shared among GLUE Layer and internal Driver Stack.
*/

/*******************************************************************************
*                         C O M P I L E R   F L A G S
********************************************************************************
*/

/*******************************************************************************
*                                 M A C R O S
********************************************************************************
*/

#ifdef DFT_TAG
#undef DFT_TAG
#endif
#define DFT_TAG "[WMT-CONSYS-HW]"

/* CONN 26M (PMIC CLK_BUF2) is owned by the mt6328-clkbuf CCF driver.
 * consys only consumes it as the "clkbuf_conn" clock, so the buffer
 * state/refcount stays in one place. */
#define CLK_BUF_CONN 1



/*******************************************************************************
*                    E X T E R N A L   R E F E R E N C E S
********************************************************************************
*/
#if defined(CONFIG_MTK_CLKMGR)
#include <mt_clkmgr.h>
#include <linux/notifier.h>
#else
#include <linux/clk.h>
#include <linux/kdebug.h>
#include <linux/notifier.h>
#endif /* defined(CONFIG_MTK_CLKMGR) */
#include <linux/delay.h>
#include <linux/pinctrl/consumer.h>
#include <linux/proc_fs.h>
#include <linux/seq_file.h>
#include <linux/string.h>
#include <linux/memblock.h>
#include "osal_typedef.h"
#include "mtk_wcn_consys_hw.h"

/* CONSYS_EMI_MPU_SETTING: local helper below, no BSP emi_mpu.h */

#if CONSYS_PMIC_CTRL_ENABLE
#include <linux/regulator/consumer.h>
#endif

#ifdef CONFIG_MTK_HIBERNATION
#include <mtk_hibernate_dpm.h>
#endif

#include <linux/of_reserved_mem.h>
#include <linux/io.h>



/*******************************************************************************
*                              C O N S T A N T S
********************************************************************************
*/

/*******************************************************************************
*                             D A T A   T Y P E S
********************************************************************************
*/

/*******************************************************************************
*                  F U N C T I O N   D E C L A R A T I O N S
********************************************************************************
*/
static INT32 mtk_wmt_probe(struct platform_device *pdev);
static void mtk_wmt_remove(struct platform_device *pdev);

/*******************************************************************************
*                            P U B L I C   D A T A
********************************************************************************
*/
UINT8 __iomem *pEmibaseaddr = NULL;
phys_addr_t gConEmiPhyBase;
EXPORT_SYMBOL(gConEmiPhyBase);
struct CONSYS_BASE_ADDRESS conn_reg;

/* init progress, so deinit only rolls back what was really registered */
static bool gConsysDrvRegistered;
static bool gConsysProcCreated;
static bool gConsysDieNbRegistered;

#define SPM_POWER_ON_VAL1	0x014
#define SPM_MDBSI_CON		0x614
#define SPM_PCM_REG13_DATA	0x3b4
#define R13_AP_MD1SRC_ACK	(1u << 5)

/* CCF part */
#if !defined(CONFIG_MTK_CLKMGR)
struct clk *clk_scp_conn_main;	/*ctrl conn_power_on/off */
struct clk *clk_infra_conn_main;	/*ctrl infra_connmcu_bus clk */
struct clk *clk_clkbuf_conn;	/* PMIC CLK_BUF2 (CONN 26M) */
#endif /* !defined(CONFIG_MTK_CLKMGR) */

#ifdef CONFIG_OF
static const struct of_device_id apwmt_of_ids[] = {
	{.compatible = "mediatek,mt6735-consys",},
	{}
};
#endif

static struct platform_driver mtk_wmt_dev_drv = {
	.probe = mtk_wmt_probe,
	.remove = mtk_wmt_remove,
	.driver = {
		   .name = "mtk_wmt",
		   .owner = THIS_MODULE,
#ifdef CONFIG_OF
		   .of_match_table = apwmt_of_ids,
#endif
		   },
};

/* PMIC part */
#if CONSYS_PMIC_CTRL_ENABLE
#if !defined(CONFIG_MTK_PMIC_LEGACY)
struct regulator *reg_VCN18;
struct regulator *reg_VCN28;
struct regulator *reg_VCN33_BT;
struct regulator *reg_VCN33_WIFI;
#endif
#endif

/* GPIO part */
#if !defined(CONFIG_MTK_GPIO_LEGACY)
struct pinctrl *consys_pinctrl = NULL;
#endif

/*******************************************************************************
*                           P R I V A T E   D A T A
********************************************************************************
*/

/*******************************************************************************
*                              F U N C T I O N S
********************************************************************************
*/
#if CONSYS_ENALBE_SET_JTAG
UINT32 gJtagCtrl = 0;

/* CON-DBG: when 1, skip connsys power off so MCU/26M stays alive for register dump */
UINT32 gConDbgKeepOn;

#define JTAG_ADDR1_BASE 0x10002000

char *jtag_addr1 = (char *)JTAG_ADDR1_BASE;

#define JTAG1_REG_WRITE(addr, value)	\
writel(value, ((PUINT32)(jtag_addr1+(addr-JTAG_ADDR1_BASE))))
#define JTAG1_REG_READ(addr)			\
readl(((PUINT32)(jtag_addr1+(addr-JTAG_ADDR1_BASE))))

static INT32 mtk_wcn_consys_jtag_set_for_mcu(VOID)
{
#if 0
	int iRet = -1;

	WMT_PLAT_INFO_FUNC("WCN jtag_set_for_mcu start...\n");
	jtag_addr1 = ioremap(JTAG_ADDR1_BASE, 0x5000);
	if (jtag_addr1 == 0) {
		WMT_PLAT_ERR_FUNC("remap jtag_addr1 fail!\n");
		return iRet;
	}
	WMT_PLAT_INFO_FUNC("jtag_addr1 = 0x%p\n", jtag_addr1);

	JTAG1_REG_WRITE(0x100053c4, 0x11111100);
	JTAG1_REG_WRITE(0x100053d4, 0x00111111);

	/*Enable IES of all pins */
	JTAG1_REG_WRITE(0x10002014, 0x00000003);
	JTAG1_REG_WRITE(0x10005334, 0x55000000);
	JTAG1_REG_WRITE(0x10005344, 0x00555555);
	JTAG1_REG_WRITE(0x10005008, 0xc0000000);
	JTAG1_REG_WRITE(0x10005018, 0x0000000d);
	JTAG1_REG_WRITE(0x10005014, 0x00000032);
	JTAG1_REG_WRITE(0x100020a4, 0x000000ff);
	JTAG1_REG_WRITE(0x100020d4, 0x000000b4);
	JTAG1_REG_WRITE(0x100020d8, 0x0000004b);

	WMT_PLAT_INFO_FUNC("WCN jtag set for mcu start...\n");
	kal_int32 iRet = 0;
	kal_uint32 tmp = 0;
	kal_int32 addr = 0;
	kal_int32 remap_addr1 = 0;
	kal_int32 remap_addr2 = 0;

	remap_addr1 = ioremap(JTAG_ADDR1_BASE, 0x1000);
	if (remap_addr1 == 0) {
		WMT_PLAT_ERR_FUNC("remap jtag_addr1 fail!\n");
		return -1;
	}

	remap_addr2 = ioremap(JTAG_ADDR2_BASE, 0x100);
	if (remap_addr2 == 0) {
		WMT_PLAT_ERR_FUNC("remap jtag_addr2 fail!\n");
		return -1;
	}

	/*Pinmux setting for MT6625 I/F */
	addr = remap_addr1 + 0x03C0;
	tmp = DRV_Reg32(addr);
	tmp = tmp & 0xff;
	tmp = tmp | 0x11111100;
	DRV_WriteReg32(addr, tmp);
	WMT_PLAT_INFO_FUNC("(RegAddr, RegVal):(0x%08x, 0x%08x)", addr, DRV_Reg32(addr));

	addr = remap_addr1 + 0x03D0;
	tmp = DRV_Reg32(addr);
	tmp = tmp & 0xff000000;
	tmp = tmp | 0x00111111;
	DRV_WriteReg32(addr, tmp);
	WMT_PLAT_INFO_FUNC("(RegAddr, RegVal):(0x%08x, 0x%08x)", addr, DRV_Reg32(addr));

	/*AP GPIO Setting 1 <default use> */
	/*Enable IES */
	/* addr = 0x10002014; */
	addr = remap_addr2 + 0x0014;
	tmp = 0x00000003;
	DRV_WriteReg32(addr, tmp);
	WMT_PLAT_INFO_FUNC("(RegAddr, RegVal):(0x%08x, 0x%08x)", addr, DRV_Reg32(addr));
	/*GPIO mode setting */
	/* addr = 0x10005334; */
	addr = remap_addr1 + 0x0334;
	tmp = 0x55000000;
	DRV_WriteReg32(addr, tmp);
	WMT_PLAT_INFO_FUNC("(RegAddr, RegVal):(0x%08x, 0x%08x)", addr, DRV_Reg32(addr));

	/* addr = 0x10005344; */
	addr = remap_addr1 + 0x0344;
	tmp = 0x00555555;
	DRV_WriteReg32(addr, tmp);
	WMT_PLAT_INFO_FUNC("(RegAddr, RegVal):(0x%08x, 0x%08x)", addr, DRV_Reg32(addr));
	/*GPIO direction control */
	/* addr = 0x10005008; */
	addr = remap_addr1 + 0x0008;
	tmp = 0xc0000000;
	DRV_WriteReg32(addr, tmp);
	WMT_PLAT_INFO_FUNC("(RegAddr, RegVal):(0x%08x, 0x%08x)", addr, DRV_Reg32(addr));

	/* addr = 0x10005018; */
	addr = remap_addr1 + 0x0018;
	tmp = 0x0000000d;
	DRV_WriteReg32(addr, tmp);
	WMT_PLAT_INFO_FUNC("(RegAddr, RegVal):(0x%08x, 0x%08x)", addr, DRV_Reg32(addr));

	/* addr = 0x10005014; */
	addr = remap_addr1 + 0x0014;
	tmp = 0x00000032;
	DRV_WriteReg32(addr, tmp);
	WMT_PLAT_INFO_FUNC("(RegAddr, RegVal):(0x%08x, 0x%08x)", addr, DRV_Reg32(addr));

	/*PULL Enable */
	/* addr = 0x100020a4; */
	addr = remap_addr2 + 0x00a4;
	tmp = 0x000000ff;
	DRV_WriteReg32(addr, tmp);
	WMT_PLAT_INFO_FUNC("(RegAddr, RegVal):(0x%08x, 0x%08x)", addr, DRV_Reg32(addr));

	/*PULL select enable */
	/* addr = 0x100020d4; */
	addr = remap_addr2 + 0x00d4;
	tmp = 0x000000b4;
	DRV_WriteReg32(addr, tmp);
	WMT_PLAT_INFO_FUNC("(RegAddr, RegVal):(0x%08x, 0x%08x)", addr, DRV_Reg32(addr));

	/* addr = 0x100020d8; */
	addr = remap_addr2 + 0x00d8;
	tmp = 0x0000004b;
	DRV_WriteReg32(addr, tmp);
	WMT_PLAT_INFO_FUNC("(RegAddr, RegVal):(0x%08x, 0x%08x)", addr, DRV_Reg32(addr));
#endif

	return 0;
}

UINT32 mtk_wcn_consys_jtag_flag_ctrl(UINT32 en)
{
	WMT_PLAT_INFO_FUNC("%s jtag set for MCU\n", en ? "enable" : "disable");
	gJtagCtrl = en;
	return 0;
}

#endif

static INT32 mtk_wmt_probe(struct platform_device *pdev)
{
#if !defined(CONFIG_MTK_CLKMGR)
	clk_scp_conn_main = devm_clk_get(&pdev->dev, "conn");
	if (IS_ERR(clk_scp_conn_main)) {
		WMT_PLAT_ERR_FUNC("[CCF]cannot get clk_scp_conn_main clock.\n");
		return PTR_ERR(clk_scp_conn_main);
	}
	WMT_PLAT_DBG_FUNC("[CCF]clk_scp_conn_main=%p\n", clk_scp_conn_main);

	clk_infra_conn_main = devm_clk_get(&pdev->dev, "bus");
	if (IS_ERR(clk_infra_conn_main)) {
		WMT_PLAT_ERR_FUNC("[CCF]cannot get clk_infra_conn_main clock.\n");
		return PTR_ERR(clk_infra_conn_main);
	}
	WMT_PLAT_DBG_FUNC("[CCF]clk_infra_conn_main=%p\n", clk_infra_conn_main);

	clk_clkbuf_conn = devm_clk_get(&pdev->dev, "clkbuf_conn");
	if (IS_ERR(clk_clkbuf_conn)) {
		INT32 clk_ret = PTR_ERR(clk_clkbuf_conn);

		clk_clkbuf_conn = NULL;
		if (-EPROBE_DEFER == clk_ret) {
			WMT_PLAT_INFO_FUNC("[CCF]clkbuf_conn not ready, defer probe\n");
			return clk_ret;
		}
		WMT_PLAT_ERR_FUNC("[CCF]cannot get clkbuf_conn clock(%d)\n", clk_ret);
		return clk_ret;
	}
	WMT_PLAT_DBG_FUNC("[CCF]clk_clkbuf_conn=%p\n", clk_clkbuf_conn);
#endif /* !defined(CONFIG_MTK_CLKMGR) */

#if CONSYS_PMIC_CTRL_ENABLE
#if !defined(CONFIG_MTK_PMIC_LEGACY)
	reg_VCN18 = devm_regulator_get(&pdev->dev, "vcn18");
	if (IS_ERR_OR_NULL(reg_VCN18))
		WMT_PLAT_ERR_FUNC("Regulator_get VCN_1V8 fail\n");
	reg_VCN28 = devm_regulator_get(&pdev->dev, "vcn28");
	if (IS_ERR_OR_NULL(reg_VCN28))
		WMT_PLAT_ERR_FUNC("Regulator_get VCN_2V8 fail\n");
	reg_VCN33_BT = devm_regulator_get(&pdev->dev, "vcn33_bt");
	if (IS_ERR_OR_NULL(reg_VCN33_BT))
		WMT_PLAT_ERR_FUNC("Regulator_get VCN33_BT fail\n");
	reg_VCN33_WIFI = devm_regulator_get(&pdev->dev, "vcn33_wifi");
	if (IS_ERR_OR_NULL(reg_VCN33_WIFI))
		WMT_PLAT_ERR_FUNC("Regulator_get VCN33_WIFI fail\n");
#endif
#endif

#if !defined(CONFIG_MTK_GPIO_LEGACY)
	consys_pinctrl = devm_pinctrl_get(&pdev->dev);
	if (IS_ERR(consys_pinctrl)) {
		WMT_PLAT_WARN_FUNC("cannot find consys pinctrl, continue\n");
		consys_pinctrl = NULL;
	}
#endif /* !defined(CONFIG_MTK_GPIO_LEGACY) */

	return 0;
}

static void mtk_wmt_remove(struct platform_device *pdev)
{
}

static INT32 mtk_wcn_consys_hw_reg_ctrl(UINT32 on, UINT32 co_clock_type)
{
	INT32 iRet = -1;
	UINT32 retry = 10;
	UINT32 consysHwChipId = 0;

	WMT_PLAT_WARN_FUNC("CONSYS-HW-REG-CTRL(0x%08x),start\n", on);

	/* CON-DBG: keep-on mode, skip power off so registers stay readable */
	if (!on && gConDbgKeepOn) {
		WMT_PLAT_WARN_FUNC("CON-DBG keep-on: skip power off\n");
		return 0;
	}

	if (on) {
		WMT_PLAT_DBG_FUNC("++\n");
/*step1.PMIC ctrl*/
#if CONSYS_PMIC_CTRL_ENABLE
		/* 1. AP power on VCN_1V8 LDO */
#if defined(CONFIG_MTK_PMIC_LEGACY)
		hwPowerOn(MT6328_POWER_LDO_VCN18, VOL_1800, "wcn_drv");
#else
		if (!IS_ERR_OR_NULL(reg_VCN18)) {
			if (regulator_set_voltage(reg_VCN18, 1800000, 1800000))
				WMT_PLAT_WARN_FUNC("set VCN18 voltage fail\n");
			if (regulator_enable(reg_VCN18))
				WMT_PLAT_ERR_FUNC("enable VCN18 fail\n");
		}
#endif
		udelay(150);

		/* Vendor order: request CONN 26M (CLK_BUF2) right after VCN18,
		 * BEFORE CONNSYS is powered up.  The conn MCU/ROM samples its
		 * clock at power-on; requesting 26M later leaves it running
		 * clockless and it never answers the WMT hw_check. */
#if !defined(CONFIG_MTK_CLKMGR)
		if (!IS_ERR_OR_NULL(clk_clkbuf_conn)) {
			INT32 clk_ret = clk_prepare_enable(clk_clkbuf_conn);

			if (clk_ret)
				WMT_PLAT_ERR_FUNC("enable clkbuf_conn fail(%d)\n", clk_ret);
			else
				WMT_PLAT_INFO_FUNC("CONN 26M requested (clkbuf_conn)\n");
		}
#endif /* !defined(CONFIG_MTK_CLKMGR) */

		/* 2. VCN28 (CONNSYS 2.8V analog rail).  This board has no
		 * modem/VREQ source, so keep it on in SW mode for both
		 * co-clock and non-co-clock configurations. */
		if (co_clock_type)
			WMT_PLAT_INFO_FUNC("co clock type(%d),turn on clk buf\n", co_clock_type);
#if defined(CONFIG_MTK_PMIC_LEGACY)
		hwPowerOn(MT6328_POWER_LDO_VCN28, VOL_2800, "wcn_drv");
#else
		if (!IS_ERR_OR_NULL(reg_VCN28)) {
			if (regulator_set_voltage(reg_VCN28, 2800000, 2800000))
				WMT_PLAT_WARN_FUNC("set VCN28 voltage fail\n");
			if (regulator_enable(reg_VCN28))
				WMT_PLAT_ERR_FUNC("enable VCN28 fail\n");
		}
#endif
#endif

		/* Ensure CONNSYS starts from a clean power-off state.  The
		 * bootloader/earlier boot stage may leave CONNSYS powered;
		 * in that case writing the ON bits would not create a fresh
		 * power-up edge and the first WMT hw_check can time out. */
#ifdef CONFIG_OF
		CONSYS_REG_WRITE(conn_reg.spm_base + CONSYS_TOP1_PWR_CTRL_OFFSET,
				 CONSYS_REG_READ(conn_reg.spm_base + CONSYS_TOP1_PWR_CTRL_OFFSET) |
				 CONSYS_SPM_PWR_ISO_S_BIT);
		CONSYS_REG_WRITE(conn_reg.spm_base + CONSYS_TOP1_PWR_CTRL_OFFSET,
				 CONSYS_REG_READ(conn_reg.spm_base + CONSYS_TOP1_PWR_CTRL_OFFSET) &
				 ~CONSYS_SPM_PWR_RST_BIT);
		CONSYS_REG_WRITE(conn_reg.spm_base + CONSYS_TOP1_PWR_CTRL_OFFSET,
				 CONSYS_REG_READ(conn_reg.spm_base + CONSYS_TOP1_PWR_CTRL_OFFSET) |
				 CONSYS_CLK_CTRL_BIT);
		udelay(1);
		CONSYS_REG_WRITE(conn_reg.spm_base + CONSYS_TOP1_PWR_CTRL_OFFSET,
				 CONSYS_REG_READ(conn_reg.spm_base + CONSYS_TOP1_PWR_CTRL_OFFSET) &
				 ~(CONSYS_SPM_PWR_ON_BIT | CONSYS_SPM_PWR_ON_S_BIT));
		msleep(2);
#endif

/*step2.MTCMOS ctrl*/

#ifdef CONFIG_OF		/*use DT */
		/*3.assert CONNSYS CPU SW reset  0x10007018 "[12]=1'b1  [31:24]=8'h88 (key)" */
		CONSYS_REG_WRITE((conn_reg.ap_rgu_base + CONSYS_CPU_SW_RST_OFFSET),
				 CONSYS_REG_READ(conn_reg.ap_rgu_base + CONSYS_CPU_SW_RST_OFFSET) |
				 CONSYS_CPU_SW_RST_BIT | CONSYS_CPU_SW_RST_CTRL_KEY);
		/*turn on SPM clock gating enable PWRON_CONFG_EN  0x10006000  32'h0b160001 */
		CONSYS_REG_WRITE((conn_reg.spm_base + CONSYS_PWRON_CONFG_EN_OFFSET), CONSYS_PWRON_CONFG_EN_VALUE);

#if CONSYS_PWR_ON_OFF_API_AVAILABLE
#if defined(CONFIG_MTK_CLKMGR)
		iRet = conn_power_on();	/* consult clkmgr owner. */
		if (iRet)
			WMT_PLAT_ERR_FUNC("conn_power_on fail(%d)\n", iRet);
		WMT_PLAT_DBG_FUNC("conn_power_on ok\n");
#else
		iRet = clk_prepare_enable(clk_scp_conn_main);
		if (iRet)
			WMT_PLAT_ERR_FUNC("clk_prepare_enable(clk_scp_conn_main) fail(%d)\n", iRet);
		WMT_PLAT_DBG_FUNC("clk_prepare_enable(clk_scp_conn_main) ok\n");
#endif /* defined(CONFIG_MTK_CLKMGR) */
#else
		/*2.write conn_top1_pwr_on=1, power on conn_top1 0x10006280 [2]  1'b1 */
		CONSYS_REG_WRITE(conn_reg.spm_base + CONSYS_TOP1_PWR_CTRL_OFFSET,
				 CONSYS_REG_READ(conn_reg.spm_base + CONSYS_TOP1_PWR_CTRL_OFFSET) |
				 CONSYS_SPM_PWR_ON_BIT);
		/*3.read conn_top1_pwr_on_ack =1, power on ack ready 0x1000660C [1] */
		while (0 == (CONSYS_PWR_ON_ACK_BIT & CONSYS_REG_READ(conn_reg.spm_base + CONSYS_PWR_CONN_ACK_OFFSET)))
			{
				/* wait for ack */
			}
		/*5.write conn_top1_pwr_on_s=1, power on conn_top1 0x10006280 [3]  1'b1 */
		CONSYS_REG_WRITE(conn_reg.spm_base + CONSYS_TOP1_PWR_CTRL_OFFSET,
				 CONSYS_REG_READ(conn_reg.spm_base + CONSYS_TOP1_PWR_CTRL_OFFSET) |
				 CONSYS_SPM_PWR_ON_S_BIT);
		/*6.write conn_clk_dis=0, enable connsys clock 0x10006280 [4]  1'b0 */
		CONSYS_REG_WRITE(conn_reg.spm_base + CONSYS_TOP1_PWR_CTRL_OFFSET,
				 CONSYS_REG_READ(conn_reg.spm_base + CONSYS_TOP1_PWR_CTRL_OFFSET) &
				 ~CONSYS_CLK_CTRL_BIT);
		/*7.wait 1us    */
		udelay(1);
		/*8.read conn_top1_pwr_on_ack_s =1, power on ack ready 0x10006610 [1] */
		while (0 == (CONSYS_PWR_CONN_ACK_S_BIT &
			CONSYS_REG_READ(conn_reg.spm_base + CONSYS_PWR_CONN_ACK_S_OFFSET)))
			{
				/* wait for ack */
			}
		/*9.release connsys ISO, conn_top1_iso_en=0 0x10006280 [1]  1'b0 */
		CONSYS_REG_WRITE(conn_reg.spm_base + CONSYS_TOP1_PWR_CTRL_OFFSET,
				 CONSYS_REG_READ(conn_reg.spm_base + CONSYS_TOP1_PWR_CTRL_OFFSET) &
				 ~CONSYS_SPM_PWR_ISO_S_BIT);
		/*10.release SW reset of connsys, conn_ap_sw_rst_b=1  0x10006280[0]   1'b1 */
		CONSYS_REG_WRITE(conn_reg.spm_base + CONSYS_TOP1_PWR_CTRL_OFFSET,
				 CONSYS_REG_READ(conn_reg.spm_base + CONSYS_TOP1_PWR_CTRL_OFFSET) |
				 CONSYS_SPM_PWR_RST_BIT);
		/*disable AXI BUS protect */
		CONSYS_REG_WRITE(conn_reg.topckgen_base + CONSYS_TOPAXI_PROT_EN_OFFSET,
				 CONSYS_REG_READ(conn_reg.topckgen_base + CONSYS_TOPAXI_PROT_EN_OFFSET) &
				 ~CONSYS_PROT_MASK);
		while (CONSYS_REG_READ(conn_reg.topckgen_base + CONSYS_TOPAXI_PROT_STA1_OFFSET) & CONSYS_PROT_MASK)
			{
				/* wait for ack */
			}
#endif
		/*11.26M is ready now, delay 10us for mem_pd de-assert */
		udelay(10);
		/*enable AP bus clock : connmcu_bus_pd  API: enable_clock() ++?? */
#if CONSYS_AHB_CLK_MAGEMENT
#if defined(CONFIG_MTK_CLKMGR)
		enable_clock(MT_CG_INFRA_CONNMCU_BUS, "WCN_MOD");
		WMT_PLAT_DBG_FUNC("enable MT_CG_INFRA_CONNMCU_BUS CLK\n");
#else
		iRet = clk_prepare_enable(clk_infra_conn_main);
		if (iRet)
			WMT_PLAT_ERR_FUNC("clk_prepare_enable(clk_infra_conn_main) fail(%d)\n", iRet);
		WMT_PLAT_DBG_FUNC("[CCF]enable clk_infra_conn_main\n");
#endif /* defined(CONFIG_MTK_CLKMGR) */
#endif
		/*11.5 AP2CONN_OSC_EN bit10 at the DT-mode register 0x700 (same
		 * register as WAKEUP bit9). 0x1800 is hardcode-mode only; writes
		 * there never stick on this board.  CLK_BUF2 (26M) itself was
		 * already requested before CONNSYS power-up (see step 1).
		 */
		CONSYS_REG_WRITE(conn_reg.topckgen_base + CONSYS_AP2CONN_OSC_EN_OFFSET,
				 CONSYS_REG_READ(conn_reg.topckgen_base + CONSYS_AP2CONN_OSC_EN_OFFSET) |
				 CONSYS_AP2CONN_OSC_EN_BIT);
		WMT_PLAT_INFO_FUNC("AP2CONN_OSC(0x700)=0x%08x\n",
				   CONSYS_REG_READ(conn_reg.topckgen_base + CONSYS_AP2CONN_OSC_EN_OFFSET));

		/*12.poll CONNSYS CHIP ID until chipid is returned  0x18070008 */
		while (retry > 0) {
			consysHwChipId = CONSYS_REG_READ(conn_reg.mcu_base + CONSYS_CHIP_ID_OFFSET);
			if ((consysHwChipId == 0x0321) || (consysHwChipId == 0x0335) || (consysHwChipId == 0x0337)) {
				WMT_PLAT_INFO_FUNC("retry(%d)consys chipId(0x%08x)\n", retry, consysHwChipId);
				break;
			}
			WMT_PLAT_INFO_FUNC("Read CONSYS chipId(0x%08x)", consysHwChipId);
			msleep(20);
			retry--;
		}

		if ((0 == retry) || (0 == consysHwChipId)) {
			WMT_PLAT_ERR_FUNC("Maybe has a consys power on issue,(0x%08x)\n", consysHwChipId);
			WMT_PLAT_ERR_FUNC("reg dump:CONSYS_CPU_SW_RST_REG(0x%x)\n",
				  CONSYS_REG_READ(conn_reg.ap_rgu_base + CONSYS_CPU_SW_RST_OFFSET));
			WMT_PLAT_ERR_FUNC("reg dump:CONSYS_PWR_CONN_ACK_REG(0x%x)\n",
				   CONSYS_REG_READ(conn_reg.spm_base + CONSYS_PWR_CONN_ACK_OFFSET));
			WMT_PLAT_ERR_FUNC("reg dump:CONSYS_PWR_CONN_ACK_S_REG(0x%x)\n",
				   CONSYS_REG_READ(conn_reg.spm_base + CONSYS_PWR_CONN_ACK_S_OFFSET));
			WMT_PLAT_ERR_FUNC("reg dump:CONSYS_TOP1_PWR_CTRL_REG(0x%x)\n",
				   CONSYS_REG_READ(conn_reg.spm_base + CONSYS_TOP1_PWR_CTRL_OFFSET));
			return -1;
		}

		/*13.{default no need}update ROMDEL/PATCH RAM DELSEL if needed 0x18070114 */

		/*
		 *14.write 1 to conn_mcu_confg ACR[1] if real speed MBIST
		 *(default write "1") ACR 0x18070110[18] 1'b1
		 *if this bit is 0, HW will do memory auto test under low CPU frequence (26M Hz)
		 *if this bit is 0, HW will do memory auto test under high CPU frequence(138M Hz)
		 *inclulding low CPU frequence
		 */
		CONSYS_REG_WRITE(conn_reg.mcu_base + CONSYS_MCU_CFG_ACR_OFFSET,
				 CONSYS_REG_READ(conn_reg.mcu_base + CONSYS_MCU_CFG_ACR_OFFSET) |
				 CONSYS_MCU_CFG_ACR_MBIST_BIT);

#if 0
		/*15.default no need,update ANA_WBG(AFE) CR if needed, CONSYS_AFE_REG */
		CONSYS_REG_WRITE(CONSYS_AFE_REG_DIG_RCK_01, CONSYS_AFE_REG_DIG_RCK_01_VALUE);
		CONSYS_REG_WRITE(CONSYS_AFE_REG_WBG_PLL_02, CONSYS_AFE_REG_WBG_PLL_02_VALUE);
		CONSYS_REG_WRITE(CONSYS_AFE_REG_WBG_WB_TX_01, CONSYS_AFE_REG_WBG_WB_TX_01_VALUE);
#endif
		/*16.deassert CONNSYS CPU SW reset 0x10007018 "[12]=1'b0 [31:24] =8'h88 (key)" */
		CONSYS_REG_WRITE(conn_reg.ap_rgu_base + CONSYS_CPU_SW_RST_OFFSET,
				 (CONSYS_REG_READ(conn_reg.ap_rgu_base + CONSYS_CPU_SW_RST_OFFSET) &
				 ~CONSYS_CPU_SW_RST_BIT) | CONSYS_CPU_SW_RST_CTRL_KEY);

		/* The vendor deassert above can be lost while the CONN domain is
		 * still settling; without a real reset pulse the ROM core never
		 * starts and WMT hw_check times out.  Pulse RGU explicitly and
		 * wait until CPUPCR moves. */
		{
			UINT32 pc1, pc2;
			int i;

			CONSYS_REG_WRITE(conn_reg.ap_rgu_base + CONSYS_CPU_SW_RST_OFFSET,
					 CONSYS_REG_READ(conn_reg.ap_rgu_base + CONSYS_CPU_SW_RST_OFFSET) |
					 CONSYS_CPU_SW_RST_BIT | CONSYS_CPU_SW_RST_CTRL_KEY);
			udelay(100);
			CONSYS_REG_WRITE(conn_reg.ap_rgu_base + CONSYS_CPU_SW_RST_OFFSET,
					 (CONSYS_REG_READ(conn_reg.ap_rgu_base + CONSYS_CPU_SW_RST_OFFSET) &
					  ~CONSYS_CPU_SW_RST_BIT) | CONSYS_CPU_SW_RST_CTRL_KEY);

			pc1 = CONSYS_REG_READ(conn_reg.mcu_base + CONSYS_CPUPCR_OFFSET);
			pc2 = pc1;
			for (i = 0; i < 100; i++) {
				udelay(1000);
				pc2 = CONSYS_REG_READ(conn_reg.mcu_base + CONSYS_CPUPCR_OFFSET);
				if (pc2 != pc1)
					break;
			}
			if (pc2 == pc1)
				WMT_PLAT_ERR_FUNC("CONNSYS MCU not running after reset (CPUPCR=0x%08x)\n", pc1);
			else
				WMT_PLAT_WARN_FUNC("CONNSYS MCU running (CPUPCR 0x%08x->0x%08x)\n", pc1, pc2);
		}

#else /*use HADRCODE, maybe no use.. */
		/*3.assert CONNSYS CPU SW reset  0x10007018  "[12]=1'b1  [31:24]=8'h88 (key)" */
		CONSYS_REG_WRITE(CONSYS_CPU_SW_RST_REG,
				 (CONSYS_REG_READ(CONSYS_CPU_SW_RST_REG) | CONSYS_CPU_SW_RST_BIT |
				  CONSYS_CPU_SW_RST_CTRL_KEY));
		/*turn on SPM clock gating enable PWRON_CONFG_EN 0x10006000 32'h0b160001 */
		CONSYS_REG_WRITE(CONSYS_PWRON_CONFG_EN_REG, CONSYS_PWRON_CONFG_EN_VALUE);

#if CONSYS_PWR_ON_OFF_API_AVAILABLE
#if defined(CONFIG_MTK_CLKMGR)
		iRet = conn_power_on();	/* consult clkmgr owner */
		if (iRet)
			WMT_PLAT_ERR_FUNC("conn_power_on fail(%d)\n", iRet);
		WMT_PLAT_DBG_FUNC("conn_power_on ok\n");
#else
		iRet = clk_prepare_enable(clk_scp_conn_main);
		if (iRet)
			WMT_PLAT_ERR_FUNC("clk_prepare_enable(clk_scp_conn_main) fail(%d)\n", iRet);
		WMT_PLAT_DBG_FUNC("clk_prepare_enable(clk_scp_conn_main) ok\n");
#endif /* defined(CONFIG_MTK_CLKMGR) */
#else
		/*2.write conn_top1_pwr_on=1, power on conn_top1 0x10006280 [2]  1'b1 */
		CONSYS_REG_WRITE(CONSYS_TOP1_PWR_CTRL_REG,
				 CONSYS_REG_READ(CONSYS_TOP1_PWR_CTRL_REG) | CONSYS_SPM_PWR_ON_BIT);
		/*3.read conn_top1_pwr_on_ack =1, power on ack ready 0x1000660C [1] */
		while (0 == (CONSYS_PWR_ON_ACK_BIT & CONSYS_REG_READ(CONSYS_PWR_CONN_ACK_REG)))
			{
				/* wait for ack */
			}
		/*5.write conn_top1_pwr_on_s=1, power on conn_top1 0x10006280 [3]  1'b1 */
		CONSYS_REG_WRITE(CONSYS_TOP1_PWR_CTRL_REG,
				 CONSYS_REG_READ(CONSYS_TOP1_PWR_CTRL_REG) | CONSYS_SPM_PWR_ON_S_BIT);
		/*6.write conn_clk_dis=0, enable connsys clock 0x10006280 [4]  1'b0 */
		CONSYS_REG_WRITE(CONSYS_TOP1_PWR_CTRL_REG,
				 CONSYS_REG_READ(CONSYS_TOP1_PWR_CTRL_REG) & ~CONSYS_CLK_CTRL_BIT);
		/*7.wait 1us    */
		udelay(1);
		/*8.read conn_top1_pwr_on_ack_s =1, power on ack ready 0x10006610 [1]  */
		while (0 == (CONSYS_PWR_CONN_ACK_S_BIT & CONSYS_REG_READ(CONSYS_PWR_CONN_ACK_S_REG)))
			{
				/* wait for ack */
			}
		/*9.release connsys ISO, conn_top1_iso_en=0 0x10006280 [1]  1'b0 */
		CONSYS_REG_WRITE(CONSYS_TOP1_PWR_CTRL_REG,
				 CONSYS_REG_READ(CONSYS_TOP1_PWR_CTRL_REG) & ~CONSYS_SPM_PWR_ISO_S_BIT);
		/*10.release SW reset of connsys, conn_ap_sw_rst_b=1 0x10006280[0] 1'b1 */
		CONSYS_REG_WRITE(CONSYS_TOP1_PWR_CTRL_REG,
				 CONSYS_REG_READ(CONSYS_TOP1_PWR_CTRL_REG) | CONSYS_SPM_PWR_RST_BIT);
		/*disable AXI BUS protect */
		CONSYS_REG_WRITE(CONSYS_TOPAXI_PROT_EN, CONSYS_REG_READ(CONSYS_TOPAXI_PROT_EN) & ~CONSYS_PROT_MASK);
		while (CONSYS_REG_READ(CONSYS_TOPAXI_PROT_STA1) & CONSYS_PROT_MASK)
			{
				/* wait for ack */
			}
#endif
		/*11.26M is ready now, delay 10us for mem_pd de-assert */
		udelay(10);
		/*enable AP bus clock : connmcu_bus_pd  API: enable_clock() ++?? */
#if CONSYS_AHB_CLK_MAGEMENT
#if defined(CONFIG_MTK_CLKMGR)
		enable_clock(MT_CG_INFRA_CONNMCU_BUS, "WCN_MOD");
		WMT_PLAT_DBG_FUNC("enable MT_CG_INFRA_CONNMCU_BUS CLK\n");
#else
		iRet = clk_prepare_enable(clk_infra_conn_main);
		if (iRet)
			WMT_PLAT_ERR_FUNC("clk_prepare_enable(clk_infra_conn_main) fail(%d)\n", iRet);
		WMT_PLAT_DBG_FUNC("[CCF]enable clk_infra_conn_main\n");
#endif /* defined(CONFIG_MTK_CLKMGR) */
#endif
		/*12.poll CONNSYS CHIP ID until 6752 is returned 0x18070008 32'h6752 */
		while (retry-- > 0) {
			WMT_PLAT_DBG_FUNC("CONSYS_CHIP_ID_REG(0x%08x)", CONSYS_REG_READ(CONSYS_CHIP_ID_REG));
			consysHwChipId = CONSYS_REG_READ(CONSYS_CHIP_ID_REG);
			if ((consysHwChipId == 0x0321) || (consysHwChipId == 0x0335) || (consysHwChipId == 0x0337)) {
				WMT_PLAT_INFO_FUNC("retry(%d)consys chipId(0x%08x)\n", retry, consysHwChipId);
				break;
			}
			msleep(20);
		}

		if ((0 == retry) || (0 == consysHwChipId)) {
			WMT_PLAT_ERR_FUNC("Maybe has a consys power on issue,(0x%08x)\n", consysHwChipId);
			WMT_PLAT_INFO_FUNC("reg dump:CONSYS_CPU_SW_RST_REG(0x%x)\n",
					   CONSYS_REG_READ(CONSYS_CPU_SW_RST_REG));
			WMT_PLAT_INFO_FUNC("reg dump:CONSYS_PWR_CONN_ACK_REG(0x%x)\n",
					   CONSYS_REG_READ(CONSYS_PWR_CONN_ACK_REG));
			WMT_PLAT_INFO_FUNC("reg dump:CONSYS_PWR_CONN_ACK_S_REG(0x%x)\n",
					   CONSYS_REG_READ(CONSYS_PWR_CONN_ACK_S_REG));
			WMT_PLAT_INFO_FUNC("reg dump:CONSYS_TOP1_PWR_CTRL_REG(0x%x)\n",
					   CONSYS_REG_READ(CONSYS_TOP1_PWR_CTRL_REG));
		}

		/*13.{default no need}update ROMDEL/PATCH RAM DELSEL if needed 0x18070114  */

		/*
		 *14.write 1 to conn_mcu_confg ACR[1] if real speed MBIST
		 *(default write "1") ACR 0x18070110[18] 1'b1
		 *if this bit is 0, HW will do memory auto test under low CPU frequence (26M Hz)
		 *if this bit is 0, HW will do memory auto test under high CPU frequence(138M Hz)
		 *inclulding low CPU frequence
		 */
		CONSYS_REG_WRITE(CONSYS_MCU_CFG_ACR_REG,
				 CONSYS_REG_READ(CONSYS_MCU_CFG_ACR_REG) | CONSYS_MCU_CFG_ACR_MBIST_BIT);

		/*update ANA_WBG(AFE) CR. AFE setting file:  AP Offset = 0x180B2000   */

#if 0
		/*15.default no need,update ANA_WBG(AFE) CR if needed, CONSYS_AFE_REG */
		CONSYS_REG_WRITE(CONSYS_AFE_REG_DIG_RCK_01, CONSYS_AFE_REG_DIG_RCK_01_VALUE);
		CONSYS_REG_WRITE(CONSYS_AFE_REG_WBG_PLL_02, CONSYS_AFE_REG_WBG_PLL_02_VALUE);
		CONSYS_REG_WRITE(CONSYS_AFE_REG_WBG_WB_TX_01, CONSYS_AFE_REG_WBG_WB_TX_01_VALUE);
#endif
		/*16.deassert CONNSYS CPU SW reset 0x10007018 "[12]=1'b0 [31:24] =8'h88(key)" */
		CONSYS_REG_WRITE(CONSYS_CPU_SW_RST_REG,
				 (CONSYS_REG_READ(CONSYS_CPU_SW_RST_REG) & ~CONSYS_CPU_SW_RST_BIT) |
				 CONSYS_CPU_SW_RST_CTRL_KEY);

#endif
		msleep(20);	/* msleep < 20ms can sleep for up to 20ms */

	} else {

#ifdef CONFIG_OF

#if CONSYS_AHB_CLK_MAGEMENT
#if defined(CONFIG_MTK_CLKMGR)
		disable_clock(MT_CG_INFRA_CONNMCU_BUS, "WMT_MOD");
#else
		clk_disable_unprepare(clk_infra_conn_main);
		WMT_PLAT_DBG_FUNC("[CCF] clk_disable_unprepare(clk_infra_conn_main) calling\n");
#endif /* defined(CONFIG_MTK_CLKMGR) */
#endif

#if CONSYS_PWR_ON_OFF_API_AVAILABLE
#if defined(CONFIG_MTK_CLKMGR)
		/*power off connsys by API (MT6582, MT6572 are different) API: conn_power_off() */
		iRet = conn_power_off();	/* consult clkmgr owner */
		if (iRet)
			WMT_PLAT_ERR_FUNC("conn_power_off fail(%d)\n", iRet);
		WMT_PLAT_DBG_FUNC("conn_power_off ok\n");
#else
		clk_disable_unprepare(clk_scp_conn_main);
		WMT_PLAT_DBG_FUNC("clk_disable_unprepare(clk_scp_conn_main) calling\n");
#endif /* defined(CONFIG_MTK_CLKMGR) */
#else
		{
			INT32 count = 0;

			CONSYS_REG_WRITE(conn_reg.topckgen_base + CONSYS_TOPAXI_PROT_EN_OFFSET,
					 CONSYS_REG_READ(conn_reg.topckgen_base + CONSYS_TOPAXI_PROT_EN_OFFSET) |
					 CONSYS_PROT_MASK);
			while ((CONSYS_REG_READ(conn_reg.topckgen_base + CONSYS_TOPAXI_PROT_STA1_OFFSET) &
				CONSYS_PROT_MASK) != CONSYS_PROT_MASK) {
				count++;
				if (count > 1000)
					break;
			}
		}
		/*release connsys ISO, conn_top1_iso_en=1  0x10006280 [1]  1'b1 */
		CONSYS_REG_WRITE(conn_reg.spm_base + CONSYS_TOP1_PWR_CTRL_OFFSET,
				 CONSYS_REG_READ(conn_reg.spm_base + CONSYS_TOP1_PWR_CTRL_OFFSET) |
				 CONSYS_SPM_PWR_ISO_S_BIT);
		/*assert SW reset of connsys, conn_ap_sw_rst_b=0  0x10006280[0] 1'b0 */
		CONSYS_REG_WRITE(conn_reg.spm_base + CONSYS_TOP1_PWR_CTRL_OFFSET,
				 CONSYS_REG_READ(conn_reg.spm_base + CONSYS_TOP1_PWR_CTRL_OFFSET) &
				 ~CONSYS_SPM_PWR_RST_BIT);
		/*write conn_clk_dis=1, disable connsys clock  0x10006280 [4]  1'b1 */
		CONSYS_REG_WRITE(conn_reg.spm_base + CONSYS_TOP1_PWR_CTRL_OFFSET,
				 CONSYS_REG_READ(conn_reg.spm_base + CONSYS_TOP1_PWR_CTRL_OFFSET) |
				 CONSYS_CLK_CTRL_BIT);
		/*wait 1us      */
		udelay(1);
		/*write conn_top1_pwr_on=0, power off conn_top1 0x10006280 [3:2] 2'b00 */
		CONSYS_REG_WRITE(conn_reg.spm_base + CONSYS_TOP1_PWR_CTRL_OFFSET,
				 CONSYS_REG_READ(conn_reg.spm_base + CONSYS_TOP1_PWR_CTRL_OFFSET) &
				 ~(CONSYS_SPM_PWR_ON_BIT | CONSYS_SPM_PWR_ON_S_BIT));

#endif

#else

#if CONSYS_PWR_ON_OFF_API_AVAILABLE

#if CONSYS_AHB_CLK_MAGEMENT
#if defined(CONFIG_MTK_CLKMGR)
		disable_clock(MT_CG_INFRA_CONNMCU_BUS, "WMT_MOD");
#else
		clk_disable_unprepare(clk_infra_conn_main);
#endif /* defined(CONFIG_MTK_CLKMGR) */
#endif

#if defined(CONFIG_MTK_CLKMGR)
		/*power off connsys by API: conn_power_off() */
		iRet = conn_power_off();	/* consult clkmgr owner */
		if (iRet)
			WMT_PLAT_ERR_FUNC("conn_power_off fail(%d)\n", iRet);
		WMT_PLAT_DBG_FUNC("conn_power_off ok\n");
#else
		clk_disable_unprepare(clk_scp_conn_main);
		WMT_PLAT_DBG_FUNC("clk_disable_unprepare(clk_scp_conn_main) calling\n");
#endif /* defined(CONFIG_MTK_CLKMGR) */
#else
		{
			INT32 count = 0;

			CONSYS_REG_WRITE(CONSYS_TOPAXI_PROT_EN,
					 CONSYS_REG_READ(CONSYS_TOPAXI_PROT_EN) | CONSYS_PROT_MASK);
			while ((CONSYS_REG_READ(CONSYS_TOPAXI_PROT_STA1) & CONSYS_PROT_MASK) != CONSYS_PROT_MASK) {
				count++;
				if (count > 1000)
					break;
			}

		}
		/*release connsys ISO, conn_top1_iso_en=1 0x10006280 [1]  1'b1 */
		CONSYS_REG_WRITE(CONSYS_TOP1_PWR_CTRL_REG,
				 CONSYS_REG_READ(CONSYS_TOP1_PWR_CTRL_REG) | CONSYS_SPM_PWR_ISO_S_BIT);
		/*assert SW reset of connsys, conn_ap_sw_rst_b=0 0x10006280[0] 1'b0  */
		CONSYS_REG_WRITE(CONSYS_TOP1_PWR_CTRL_REG,
				 CONSYS_REG_READ(CONSYS_TOP1_PWR_CTRL_REG) & ~CONSYS_SPM_PWR_RST_BIT);
		/*write conn_clk_dis=1, disable connsys clock 0x10006280 [4]  1'b1 */
		CONSYS_REG_WRITE(CONSYS_TOP1_PWR_CTRL_REG,
				 CONSYS_REG_READ(CONSYS_TOP1_PWR_CTRL_REG) | CONSYS_CLK_CTRL_BIT);
		/*wait 1us      */
		udelay(1);
		/*write conn_top1_pwr_on=0, power off conn_top1 0x10006280 [3:2] 2'b00 */
		CONSYS_REG_WRITE(CONSYS_TOP1_PWR_CTRL_REG, CONSYS_REG_READ(CONSYS_TOP1_PWR_CTRL_REG) &
		~(CONSYS_SPM_PWR_ON_BIT | CONSYS_SPM_PWR_ON_S_BIT));
#endif

#endif

#if CONSYS_PMIC_CTRL_ENABLE
#if !defined(CONFIG_MTK_CLKMGR)
		if (!IS_ERR_OR_NULL(clk_clkbuf_conn))
			clk_disable_unprepare(clk_clkbuf_conn);
#endif /* !defined(CONFIG_MTK_CLKMGR) */
		/* VCN28 is enabled unconditionally in the power-on path
		 * (this board has no modem/VREQ source), so it must be
		 * disabled unconditionally here as well.  The old
		 * "if (!co_clock_type)" guard assumed GPS/FM had already
		 * dropped their PALDO reference, but the power-on reference
		 * remained and leaked (regulator use_count kept growing).
		 * GPS/FM PALDO still adds/removes its own reference while
		 * the chip is on; the chip-power reference is balanced here. */
		if (!IS_ERR_OR_NULL(reg_VCN28)) {
			if (regulator_disable(reg_VCN28))
				WMT_PLAT_ERR_FUNC("disable VCN_2V8 fail!\n");
		}
		/* AP power off VCN_1V8 LDO */
		if (!IS_ERR_OR_NULL(reg_VCN18)) {
			if (regulator_disable(reg_VCN18))
				WMT_PLAT_ERR_FUNC("disable VCN_1V8 fail!\n");
		}
#endif

	}
	WMT_PLAT_WARN_FUNC("CONSYS-HW-REG-CTRL(0x%08x),finish\n", on);
	return 0;
}

static INT32 mtk_wcn_consys_hw_gpio_ctrl(UINT32 on)
{
	INT32 iRet = 0;

	WMT_PLAT_DBG_FUNC("CONSYS-HW-GPIO-CTRL(0x%08x), start\n", on);

	if (on) {

		/*if external modem used,GPS_SYNC still needed to control */
		iRet += wmt_plat_gpio_ctrl(PIN_GPS_SYNC, PIN_STA_INIT);
		iRet += wmt_plat_gpio_ctrl(PIN_GPS_LNA, PIN_STA_INIT);

		iRet += wmt_plat_gpio_ctrl(PIN_I2S_GRP, PIN_STA_INIT);

		/* TODO: [FixMe][GeorgeKuo] double check if BGF_INT is implemented ok */
		/* iRet += wmt_plat_gpio_ctrl(PIN_BGF_EINT, PIN_STA_MUX); */
		iRet += wmt_plat_eirq_ctrl(PIN_BGF_EINT, PIN_STA_INIT);
		iRet += wmt_plat_eirq_ctrl(PIN_BGF_EINT, PIN_STA_EINT_DIS);
		WMT_PLAT_DBG_FUNC("CONSYS-HW, BGF IRQ registered and disabled\n");

	} else {

		/* set bgf eint/all eint to deinit state, namely input low state */
		iRet += wmt_plat_eirq_ctrl(PIN_BGF_EINT, PIN_STA_EINT_DIS);
		iRet += wmt_plat_eirq_ctrl(PIN_BGF_EINT, PIN_STA_DEINIT);
		WMT_PLAT_DBG_FUNC("CONSYS-HW, BGF IRQ unregistered and disabled\n");
		/* iRet += wmt_plat_gpio_ctrl(PIN_BGF_EINT, PIN_STA_DEINIT); */

		/*if external modem used,GPS_SYNC still needed to control */
		iRet += wmt_plat_gpio_ctrl(PIN_GPS_SYNC, PIN_STA_DEINIT);
		iRet += wmt_plat_gpio_ctrl(PIN_I2S_GRP, PIN_STA_DEINIT);
		/* deinit gps_lna */
		iRet += wmt_plat_gpio_ctrl(PIN_GPS_LNA, PIN_STA_DEINIT);

	}
	WMT_PLAT_DBG_FUNC("CONSYS-HW-GPIO-CTRL(0x%08x), finish\n", on);
	return iRet;

}

INT32 mtk_wcn_consys_hw_pwr_on(UINT32 co_clock_type)
{
	INT32 iRet = 0;

	WMT_PLAT_INFO_FUNC("CONSYS-HW-PWR-ON, start\n");

	iRet += mtk_wcn_consys_hw_reg_ctrl(1, co_clock_type);
	iRet += mtk_wcn_consys_hw_gpio_ctrl(1);
#if CONSYS_ENALBE_SET_JTAG
	if (gJtagCtrl)
		mtk_wcn_consys_jtag_set_for_mcu();
#endif
	WMT_PLAT_INFO_FUNC("CONSYS-HW-PWR-ON, finish(%d)\n", iRet);
	return iRet;
}

INT32 mtk_wcn_consys_hw_pwr_off(UINT32 co_clock_type)
{
	INT32 iRet = 0;

	WMT_PLAT_INFO_FUNC("CONSYS-HW-PWR-OFF, start\n");

	iRet += mtk_wcn_consys_hw_reg_ctrl(0, co_clock_type);
	iRet += mtk_wcn_consys_hw_gpio_ctrl(0);

	WMT_PLAT_INFO_FUNC("CONSYS-HW-PWR-OFF, finish(%d)\n", iRet);
	return iRet;
}

INT32 mtk_wcn_consys_hw_rst(UINT32 co_clock_type)
{
	INT32 iRet = 0;

	WMT_PLAT_INFO_FUNC("CONSYS-HW, hw_rst start, eirq should be disabled before this step\n");

	/*1. do whole hw power off flow */
	iRet += mtk_wcn_consys_hw_reg_ctrl(0, co_clock_type);

	/*2. do whole hw power on flow */
	iRet += mtk_wcn_consys_hw_reg_ctrl(1, co_clock_type);

	WMT_PLAT_INFO_FUNC("CONSYS-HW, hw_rst finish, eirq should be enabled after this step\n");
	return iRet;
}

#if CONSYS_BT_WIFI_SHARE_V33
INT32 mtk_wcn_consys_hw_bt_paldo_ctrl(UINT32 enable)
{
	/* spin_lock_irqsave(&gBtWifiV33.lock,gBtWifiV33.flags); */
	if (enable) {
		if (1 == gBtWifiV33.counter) {
			gBtWifiV33.counter++;
			WMT_PLAT_DBG_FUNC("V33 has been enabled,counter(%d)\n", gBtWifiV33.counter);
		} else if (2 == gBtWifiV33.counter) {
			WMT_PLAT_DBG_FUNC("V33 has been enabled,counter(%d)\n", gBtWifiV33.counter);
		} else {
#if CONSYS_PMIC_CTRL_ENABLE
			/*do BT PMIC on,depenency PMIC API ready */
			/*switch BT PALDO control from SW mode to HW mode:0x416[5]-->0x1 */
			/* VOL_DEFAULT, VOL_3300, VOL_3400, VOL_3500, VOL_3600 */
			hwPowerOn(MT6325_POWER_LDO_VCN33, VOL_3300, "wcn_drv");
			mt6325_upmu_set_rg_vcn33_on_ctrl(1);
#endif
			WMT_PLAT_INFO_FUNC("WMT do BT/WIFI v3.3 on\n");
			gBtWifiV33.counter++;
		}

	} else {
		if (1 == gBtWifiV33.counter) {
			/*do BT PMIC off */
			/*switch BT PALDO control from HW mode to SW mode:0x416[5]-->0x0 */
#if CONSYS_PMIC_CTRL_ENABLE
			mt6325_upmu_set_rg_vcn33_on_ctrl(0);
			hwPowerDown(MT6325_POWER_LDO_VCN33, "wcn_drv");
#endif
			WMT_PLAT_INFO_FUNC("WMT do BT/WIFI v3.3 off\n");
			gBtWifiV33.counter--;
		} else if (2 == gBtWifiV33.counter) {
			gBtWifiV33.counter--;
			WMT_PLAT_DBG_FUNC("V33 no need disabled,counter(%d)\n", gBtWifiV33.counter);
		} else {
			WMT_PLAT_DBG_FUNC("V33 has been disabled,counter(%d)\n", gBtWifiV33.counter);
		}

	}
	/* spin_unlock_irqrestore(&gBtWifiV33.lock,gBtWifiV33.flags); */
	return 0;
}

INT32 mtk_wcn_consys_hw_wifi_paldo_ctrl(UINT32 enable)
{
	mtk_wcn_consys_hw_bt_paldo_ctrl(enable);
	return 0;
}
EXPORT_SYMBOL(mtk_wcn_consys_hw_wifi_paldo_ctrl);

#else
INT32 mtk_wcn_consys_hw_bt_paldo_ctrl(UINT32 enable)
{

	if (enable) {
		/*do BT PMIC on,depenency PMIC API ready */
		/*switch BT PALDO control from SW mode to HW mode:0x416[5]-->0x1 */
#if CONSYS_PMIC_CTRL_ENABLE
		/* VOL_DEFAULT, VOL_3300, VOL_3400, VOL_3500, VOL_3600 */
#if defined(CONFIG_MTK_PMIC_LEGACY)
		hwPowerOn(MT6328_POWER_LDO_VCN33_BT, VOL_3300, "wcn_drv");
#else
		if (!IS_ERR_OR_NULL(reg_VCN33_BT)) {
			regulator_set_voltage(reg_VCN33_BT, 3300000, 3300000);
			if (regulator_enable(reg_VCN33_BT))
				WMT_PLAT_ERR_FUNC("WMT do BT PMIC on fail!\n");
		}
#endif

#endif
		WMT_PLAT_INFO_FUNC("WMT do BT PMIC on\n");
	} else {
		/*do BT PMIC off */
		/*switch BT PALDO control from HW mode to SW mode:0x416[5]-->0x0 */
#if CONSYS_PMIC_CTRL_ENABLE
#if defined(CONFIG_MTK_PMIC_LEGACY)
		hwPowerDown(MT6328_POWER_LDO_VCN33_BT, "wcn_drv");
#else
		if (!IS_ERR_OR_NULL(reg_VCN33_BT))
			regulator_disable(reg_VCN33_BT);
#endif
#endif
		WMT_PLAT_INFO_FUNC("WMT do BT PMIC off\n");
	}

	return 0;

}

INT32 mtk_wcn_consys_hw_wifi_paldo_ctrl(UINT32 enable)
{

	if (enable) {
		/*do WIFI PMIC on,depenency PMIC API ready */
		/*switch WIFI PALDO control from SW mode to HW mode:0x418[14]-->0x1 */
#if CONSYS_PMIC_CTRL_ENABLE
#if defined(CONFIG_MTK_PMIC_LEGACY)
		hwPowerOn(MT6328_POWER_LDO_VCN33_WIFI, VOL_3300, "wcn_drv");
#else
		if (!IS_ERR_OR_NULL(reg_VCN33_WIFI)) {
			regulator_set_voltage(reg_VCN33_WIFI, 3300000, 3300000);
			if (regulator_enable(reg_VCN33_WIFI))
				WMT_PLAT_ERR_FUNC("WMT do WIFI PMIC on fail!\n");
		}
#endif
#endif
		WMT_PLAT_INFO_FUNC("WMT do WIFI PMIC on\n");
	} else {
		/*do WIFI PMIC off */
		/*switch WIFI PALDO control from HW mode to SW mode:0x418[14]-->0x0 */
#if CONSYS_PMIC_CTRL_ENABLE
#if defined(CONFIG_MTK_PMIC_LEGACY)
		hwPowerDown(MT6328_POWER_LDO_VCN33_WIFI, "wcn_drv");
#else
		if (!IS_ERR_OR_NULL(reg_VCN33_WIFI))
			regulator_disable(reg_VCN33_WIFI);
#endif

#endif
		WMT_PLAT_INFO_FUNC("WMT do WIFI PMIC off\n");
	}

	return 0;

}
EXPORT_SYMBOL(mtk_wcn_consys_hw_wifi_paldo_ctrl);

#endif
INT32 mtk_wcn_consys_hw_vcn28_ctrl(UINT32 enable)
{
	if (enable) {
		/*in co-clock mode,need to turn on vcn28 when fm on */
#if CONSYS_PMIC_CTRL_ENABLE
#if defined(CONFIG_MTK_PMIC_LEGACY)
		hwPowerOn(MT6328_POWER_LDO_VCN28, VOL_2800, "wcn_drv");
#else
		if (!IS_ERR_OR_NULL(reg_VCN28)) {
			regulator_set_voltage(reg_VCN28, 2800000, 2800000);
			if (regulator_enable(reg_VCN28))
				WMT_PLAT_ERR_FUNC("WMT do VCN28 PMIC on fail!\n");
		}
#endif
#endif
		WMT_PLAT_INFO_FUNC("turn on vcn28 for fm/gps usage in co-clock mode\n");
	} else {
		/*in co-clock mode,need to turn off vcn28 when fm off */
#if CONSYS_PMIC_CTRL_ENABLE
#if defined(CONFIG_MTK_PMIC_LEGACY)
		hwPowerDown(MT6328_POWER_LDO_VCN28, "wcn_drv");
#else
		if (!IS_ERR_OR_NULL(reg_VCN28))
			regulator_disable(reg_VCN28);
#endif
#endif
		WMT_PLAT_INFO_FUNC("turn off vcn28 for fm/gps usage in co-clock mode\n");
	}
	return 0;
}

INT32 mtk_wcn_consys_hw_state_show(VOID)
{
	return 0;
}

#ifdef CONFIG_MTK_HIBERNATION
static INT32 mtk_wcn_consys_hw_restore(struct device *device)
{
	UINT32 addrPhy = 0;

	if (gConEmiPhyBase) {

#if CONSYS_EMI_MPU_SETTING
		/*set MPU for EMI share Memory */
		WMT_PLAT_INFO_FUNC("setting MPU for EMI share memory\n");

#if defined(CONFIG_ARCH_MT6735)
		emi_mpu_set_region_protection(gConEmiPhyBase + SZ_1M / 2,
							gConEmiPhyBase + SZ_1M - 1,
							13,
							SET_ACCESS_PERMISSON(FORBIDDEN, FORBIDDEN, FORBIDDEN, FORBIDDEN,
							FORBIDDEN, NO_PROTECTION, FORBIDDEN, NO_PROTECTION));

#elif defined(CONFIG_ARCH_MT6735M)
		emi_mpu_set_region_protection(gConEmiPhyBase,
							gConEmiPhyBase + SZ_1M - 1,
							6,
							SET_ACCESS_PERMISSON(FORBIDDEN, NO_PROTECTION, FORBIDDEN,
							NO_PROTECTION));
#elif defined(CONFIG_ARCH_MT6753)
		emi_mpu_set_region_protection(gConEmiPhyBase + SZ_1M / 2,
							gConEmiPhyBase + SZ_1M - 1,
							13,
							SET_ACCESS_PERMISSON(FORBIDDEN, FORBIDDEN, FORBIDDEN,
							FORBIDDEN, FORBIDDEN, NO_PROTECTION, FORBIDDEN, NO_PROTECTION));

#else
		WMT_PLAT_WARN_FUNC("not define platform config\n");
#endif

#endif
		/*consys to ap emi remapping register:10000320, cal remapping address */
		addrPhy = (gConEmiPhyBase & 0xFFF00000) >> 20;

		/*enable consys to ap emi remapping bit12 */
		addrPhy = addrPhy | 0x1000;

		CONSYS_REG_WRITE(conn_reg.topckgen_base + CONSYS_EMI_MAPPING_OFFSET,
				 CONSYS_REG_READ(conn_reg.topckgen_base + CONSYS_EMI_MAPPING_OFFSET) | addrPhy);

		WMT_PLAT_INFO_FUNC("CONSYS_EMI_MAPPING dump in restore cb(0x%08x)\n",
				   CONSYS_REG_READ(conn_reg.topckgen_base + CONSYS_EMI_MAPPING_OFFSET));

#if 1
		pEmibaseaddr = ioremap(gConEmiPhyBase + SZ_1M / 2, CONSYS_EMI_MEM_SIZE);
#else
		pEmibaseaddr = ioremap(CONSYS_EMI_AP_PHY_BASE, CONSYS_EMI_MEM_SIZE);
#endif
		if (pEmibaseaddr) {
			WMT_PLAT_WARN_FUNC("EMI mapping OK(0x%p)\n", pEmibaseaddr);
			memset_io(pEmibaseaddr, 0, CONSYS_EMI_MEM_SIZE);
		} else {
			WMT_PLAT_ERR_FUNC("EMI mapping fail\n");
		}
	} else {
		WMT_PLAT_ERR_FUNC("consys emi memory address gConEmiPhyBase invalid\n");
	}

	return 0;
}
#endif /* CONFIG_MTK_HIBERNATION */



/*------------------- CON-DBG proc node -------------------*/
static void __iomem *dbg_infra_base;
static void __iomem *dbg_peri_base;
static void __iomem *dbg_btif_base;

static void con_dbg_ext_map(void)
{
	if (!dbg_infra_base)
		dbg_infra_base = ioremap(0x10004000, 0x1000);
	if (!dbg_peri_base)
		dbg_peri_base = ioremap(0x10005000, 0x1000);
	if (!dbg_btif_base)
		dbg_btif_base = ioremap(0x1100C000, 0x1000);
}

/* CON-DBG raw r/w windows (kept narrow so a typo can't hit architecture regs) */
static const struct {
	UINT32 pa;
	UINT32 size;
} con_dbg_wins[] = {
	{0x10000000, 0x10000},	/* topckgen/apmixed/infracfg/pericfg/spm/rgu */
	{0x11002000, 0xE000},	/* uart0-4 + apdma + btif */
	{0x18070000, 0x10000},	/* conn mcu config */
	{0x180B0000, 0x10000},	/* conn AFE */
	{0x20190000, 0x10000},	/* MD1 boot vector (MDPL) */
	{0x20050000, 0x100},	/* MD1 RGU (WDT) */
	{0x10211000, 0x1000},	/* GIC400 distributor (ISPR/ICPEND/IACTIVE) */
	{0x10450000, 0x20000},	/* DEBUGTOP_MD1 (MD1 debug: PC/state during stall) */
	{0x5C000000, 0x40000},	/* MD1 image load region head (verify DDR copy) */
	{0x5CA20000, 0x40000},	/* MD1 DSP load region head */
	{0x5AA00000, 0x40000},	/* WWR: MD1 DSP region if md_base=0x5A000000 */
	{0x20040000, 0x400},	/* WWR: MD OST status (AP view; live tick sample) */
	{0x5F600000, 0x400000},	/* WWR: consys EMI shared mem (dynamic no-map reserve) */
};
static void __iomem *con_dbg_win_va[ARRAY_SIZE(con_dbg_wins)];

/* WWR: ring buffer of recent con_dbg ops. printk can wedge the console once
 * MD firmware starts, so results are stored here and shown via cat /proc/con_dbg. */
#define CON_DBG_RING_N 96
static struct {
	UINT32 pa;
	UINT32 val;
	UINT32 rb;	/* readback (write ops) or value (read ops) */
	UINT8  is_write;
} con_dbg_ring[CON_DBG_RING_N];
static UINT32 con_dbg_ring_idx;

static void con_dbg_ring_add(UINT32 pa, UINT32 val, UINT32 rb, int is_write)
{
	UINT32 i = con_dbg_ring_idx % CON_DBG_RING_N;

	con_dbg_ring[i].pa = pa;
	con_dbg_ring[i].val = val;
	con_dbg_ring[i].rb = rb;
	con_dbg_ring[i].is_write = (UINT8)is_write;
	con_dbg_ring_idx++;
}

/* WWR: die notifier - dump GIC pending/active state when the kernel dies.
 * The panic path can still print (busts console locks), so this reveals
 * which IRQ line is stuck active/pending at the moment of a CPU freeze. */
static void __iomem *con_dbg_gic_va;

static int con_dbg_die_nb(struct notifier_block *nb, unsigned long action, void *data)
{
	unsigned int off;

	if (!con_dbg_gic_va)
		return NOTIFY_DONE;

	printk(KERN_ERR "==== CON-DBG GIC dump (die) ====\n");
	printk(KERN_ERR "GICD ISPR (pending-en):");
	for (off = 0x200; off < 0x220; off += 4)
		printk(KERN_CONT " %08x", CONSYS_REG_READ(con_dbg_gic_va + off));
	printk(KERN_CONT "\n");
	printk(KERN_ERR "GICD ICPEND:");
	for (off = 0x280; off < 0x2A0; off += 4)
		printk(KERN_CONT " %08x", CONSYS_REG_READ(con_dbg_gic_va + off));
	printk(KERN_CONT "\n");
	printk(KERN_ERR "GICD IACTIVE:");
	for (off = 0x300; off < 0x320; off += 4)
		printk(KERN_CONT " %08x", CONSYS_REG_READ(con_dbg_gic_va + off));
	printk(KERN_CONT "\n");

	/* WWR: dump clock/power state at freeze time (window0 = 0x10000000+64K) */
	if (con_dbg_win_va[0]) {
		void __iomem *w0 = con_dbg_win_va[0];

		printk(KERN_ERR "CLK_CFG_0..3:");
		for (off = 0x48; off < 0x58; off += 4)
			printk(KERN_CONT " %08x", CONSYS_REG_READ(w0 + off));
		printk(KERN_CONT "\n");
		printk(KERN_ERR "CLK_CFG_4..6/OTHER:");
		for (off = 0x58; off < 0x64; off += 4)
			printk(KERN_CONT " %08x", CONSYS_REG_READ(w0 + off));
		printk(KERN_CONT "\n");
		printk(KERN_ERR "INFRA 0x338/0x330/0x33C: %08x %08x %08x\n",
			   CONSYS_REG_READ(w0 + 0x338), CONSYS_REG_READ(w0 + 0x330),
			   CONSYS_REG_READ(w0 + 0x33C));
		printk(KERN_ERR "RGU MODE/LENG/RESTART/STA: %08x %08x %08x %08x\n",
			   CONSYS_REG_READ(w0 + 0x7000), CONSYS_REG_READ(w0 + 0x7004),
			   CONSYS_REG_READ(w0 + 0x7008), CONSYS_REG_READ(w0 + 0x700C));
		printk(KERN_ERR "SPM_PWR_STATUS/0x600/0x604/0x608: %08x %08x %08x %08x\n",
			   CONSYS_REG_READ(w0 + 0x660C), CONSYS_REG_READ(w0 + 0x6600),
			   CONSYS_REG_READ(w0 + 0x6604), CONSYS_REG_READ(w0 + 0x6608));
		printk(KERN_ERR "SPM 0x670/0x674/0x678/0x67C: %08x %08x %08x %08x\n",
			   CONSYS_REG_READ(w0 + 0x6670), CONSYS_REG_READ(w0 + 0x6674),
			   CONSYS_REG_READ(w0 + 0x6678), CONSYS_REG_READ(w0 + 0x667C));
		printk(KERN_ERR "TOPCK 0x100/0x104/0x108/0x120: %08x %08x %08x %08x\n",
			   CONSYS_REG_READ(w0 + 0x100), CONSYS_REG_READ(w0 + 0x104),
			   CONSYS_REG_READ(w0 + 0x108), CONSYS_REG_READ(w0 + 0x120));
		printk(KERN_ERR "TOPCK 0x200/0x210/0x220/0x230: %08x %08x %08x %08x\n",
			   CONSYS_REG_READ(w0 + 0x200), CONSYS_REG_READ(w0 + 0x210),
			   CONSYS_REG_READ(w0 + 0x220), CONSYS_REG_READ(w0 + 0x230));
	}
	return NOTIFY_DONE;
}

static struct notifier_block con_dbg_die_notifier = {
	.notifier_call = con_dbg_die_nb,
	.priority = 120,
};

static void con_dbg_rw(UINT32 pa, UINT32 val, int is_write)
{
	int i;
	void __iomem *va = NULL;
	UINT32 old = 0, rb = 0;

	for (i = 0; i < (int)ARRAY_SIZE(con_dbg_wins); i++) {
		if (pa >= con_dbg_wins[i].pa && pa < con_dbg_wins[i].pa + con_dbg_wins[i].size) {
			if (!con_dbg_win_va[i])
				con_dbg_win_va[i] = ioremap(con_dbg_wins[i].pa, con_dbg_wins[i].size);
			if (con_dbg_win_va[i])
				va = con_dbg_win_va[i] + (pa - con_dbg_wins[i].pa);
			break;
		}
	}

	if (!va) {
		pr_err("CON-DBG rw: PA 0x%08x outside debug windows\n", pa);
		return;
	}

	if (is_write) {
		old = CONSYS_REG_READ(va);

		CONSYS_REG_WRITE(va, val);
		rb = CONSYS_REG_READ(va);
		con_dbg_ring_add(pa, val, rb, 1);
		pr_warn("CON-DBG w(0x%08x): 0x%08x -> 0x%08x, readback 0x%08x\n",
				pa, old, val, rb);
	} else {
		rb = CONSYS_REG_READ(va);
		con_dbg_ring_add(pa, 0, rb, 0);
		pr_warn("CON-DBG r(0x%08x) = 0x%08x\n", pa, rb);
	}
}

static int con_dbg_show(struct seq_file *m, void *v)
{
	UINT32 v1, v2, pwr;
	int i;

	con_dbg_ext_map();

	seq_printf(m, "==== CONSYS debug dump (keep_on=%u) ====\n", gConDbgKeepOn);
	seq_printf(m, "virt: mcu=0x%08x rgu=0x%08x ckgen=0x%08x spm=0x%08x infra=0x%08x peri=0x%08x btif=0x%08x\n",
		   (UINT32)conn_reg.mcu_base, (UINT32)conn_reg.ap_rgu_base,
		   (UINT32)conn_reg.topckgen_base, (UINT32)conn_reg.spm_base,
		   (UINT32)(unsigned long)dbg_infra_base, (UINT32)(unsigned long)dbg_peri_base,
		   (UINT32)(unsigned long)dbg_btif_base);

	/* AP-always-on domain: safe to read anytime */
	seq_printf(m, "SPM_PWR_CONN_ACK/ACK_S(0x1000660c/610): 0x%08x / 0x%08x\n",
		   CONSYS_REG_READ(conn_reg.spm_base + CONSYS_PWR_CONN_ACK_OFFSET),
		   CONSYS_REG_READ(conn_reg.spm_base + CONSYS_PWR_CONN_ACK_S_OFFSET));
	seq_printf(m, "SPM_TOP1_PWR_CTRL(0x10006280): 0x%08x\n",
		   CONSYS_REG_READ(conn_reg.spm_base + CONSYS_TOP1_PWR_CTRL_OFFSET));
	seq_printf(m, "SPM_PWRON_CONFG_EN(0x10006000): 0x%08x\n",
		   CONSYS_REG_READ(conn_reg.spm_base + CONSYS_PWRON_CONFG_EN_OFFSET));
	seq_printf(m, "SPM_PWR_STATUS(0x1000660c): 0x%08x [bit0=MD bit1=CONN]\n",
		   CONSYS_REG_READ(conn_reg.spm_base + 0x60c));
	seq_printf(m, "SPM_MDBSI_CON(0x10006614): 0x%08x [bit1=CLKBUF2 req]\n",
		   CONSYS_REG_READ(conn_reg.spm_base + 0x614));
	seq_printf(m, "AP2CONN_OSC_EN(0x10001800): 0x%08x\n",
		   CONSYS_REG_READ(conn_reg.topckgen_base + 0x1800));
	seq_printf(m, "AP2CONN(0x10000700): 0x%08x\n",
		   CONSYS_REG_READ(conn_reg.topckgen_base + 0x700));
	/* WWR: last con_dbg r/w ops (survives console wedge) */
	seq_printf(m, "==== con_dbg ring (idx=%u, newest last) ====\n", con_dbg_ring_idx);
	{
		UINT32 n, k;

		for (n = 0; n < CON_DBG_RING_N && n < con_dbg_ring_idx; n++) {
			k = (con_dbg_ring_idx + CON_DBG_RING_N - 1 - n) % CON_DBG_RING_N;
			if (con_dbg_ring[k].is_write)
				seq_printf(m, "ring w(0x%08x) val=0x%08x rb=0x%08x\n",
					   con_dbg_ring[k].pa, con_dbg_ring[k].val, con_dbg_ring[k].rb);
			else
				seq_printf(m, "ring r(0x%08x) = 0x%08x\n",
					   con_dbg_ring[k].pa, con_dbg_ring[k].rb);
		}
	}
	seq_printf(m, "EMI_MAPPING(0x10000320): 0x%08x\n",
		   CONSYS_REG_READ(conn_reg.topckgen_base + CONSYS_EMI_MAPPING_OFFSET));
	seq_printf(m, "TOPAXI_PROT_EN/STA1(0x220/0x228): 0x%08x / 0x%08x\n",
		   CONSYS_REG_READ(conn_reg.topckgen_base + CONSYS_TOPAXI_PROT_EN_OFFSET),
		   CONSYS_REG_READ(conn_reg.topckgen_base + CONSYS_TOPAXI_PROT_STA1_OFFSET));
	seq_printf(m, "RGU_CPU_SW_RST(0x10007018): 0x%08x\n",
		   CONSYS_REG_READ(conn_reg.ap_rgu_base + CONSYS_CPU_SW_RST_OFFSET));

	/* clock gates: PDN_STA bit set = clock off */
	if (dbg_infra_base)
		seq_printf(m, "INFRA_PDN_STA0(0x10004048): 0x%08x [bit15=CONNMCU_BUS 1=off]\n",
			   CONSYS_REG_READ(dbg_infra_base + 0x48));
	if (dbg_peri_base)
		seq_printf(m, "PERI_PDN_STA0(0x10005018): 0x%08x [bit22=BTIF bit12=APDMA 1=off]\n",
			   CONSYS_REG_READ(dbg_peri_base + 0x18));
	if (dbg_btif_base) {
		seq_printf(m, "BTIF regs(0x1100c000):\n");
		for (i = 0; i < 16; i++)
			seq_printf(m, "  +0x%02x: 0x%08x\n", i * 4,
				   CONSYS_REG_READ(dbg_btif_base + i * 4));
	}

	/* CONSYS MCU domain: only readable when conn domain is powered */
	pwr = CONSYS_REG_READ(conn_reg.spm_base + CONSYS_PWR_CONN_ACK_OFFSET);
	if (pwr & CONSYS_PWR_ON_ACK_BIT) {
		seq_printf(m, "CHIP_ID(0x18070008): 0x%08x\n",
			   CONSYS_REG_READ(conn_reg.mcu_base + CONSYS_CHIP_ID_OFFSET));
		v1 = CONSYS_REG_READ(conn_reg.mcu_base + CONSYS_CPUPCR_OFFSET);
		v2 = CONSYS_REG_READ(conn_reg.mcu_base + CONSYS_CPUPCR_OFFSET);
		seq_printf(m, "CPUPCR(0x18070160): 0x%08x -> 0x%08x %s\n",
			   v1, v2, (v1 != v2) ? "[MCU RUNNING]" : "[MCU NOT RUNNING]");
		seq_printf(m, "ACR(0x18070110): 0x%08x\n",
			   CONSYS_REG_READ(conn_reg.mcu_base + CONSYS_MCU_CFG_ACR_OFFSET));
		seq_printf(m, "DELSEL(0x18070114): 0x%08x\n",
			   CONSYS_REG_READ(conn_reg.mcu_base + CONSYS_ROM_RAM_DELSEL_OFFSET));
		seq_printf(m, "MCU cfg 0x18070000-0x3c:\n");
		for (i = 0; i < 16; i++)
			seq_printf(m, "  +0x%02x: 0x%08x\n", i * 4,
				   CONSYS_REG_READ(conn_reg.mcu_base + i * 4));
		seq_printf(m, "MCU cfg 0x18070100-0x13c:\n");
		for (i = 0; i < 16; i++)
			seq_printf(m, "  +0x%02x: 0x%08x\n", 0x100 + i * 4,
				   CONSYS_REG_READ(conn_reg.mcu_base + 0x100 + i * 4));
	} else {
		seq_printf(m, "CONN domain powered OFF, skip MCU regs\n");
	}
	return 0;
}

static int con_dbg_open(struct inode *inode, struct file *file)
{
	return single_open(file, con_dbg_show, NULL);
}

static void con_dbg_probe(const char *tag)
{
	UINT32 c1, c2;

	c1 = CONSYS_REG_READ(conn_reg.mcu_base + CONSYS_CPUPCR_OFFSET);
	mdelay(100);
	c2 = CONSYS_REG_READ(conn_reg.mcu_base + CONSYS_CPUPCR_OFFSET);

	WMT_PLAT_WARN_FUNC("CON-DBG[%s] AP2CONN(0x700)=0x%08x AP2CONN(0x1800)=0x%08x CHIP_ID=0x%08x CPUPCR=0x%08x->0x%08x %s\n",
			   tag,
			   CONSYS_REG_READ(conn_reg.topckgen_base + 0x700),
			   CONSYS_REG_READ(conn_reg.topckgen_base + 0x1800),
			   CONSYS_REG_READ(conn_reg.mcu_base + CONSYS_CHIP_ID_OFFSET),
			   c1, c2, (c1 != c2) ? "[MCU RUNNING]" : "[MCU NOT RUNNING]");
	WMT_PLAT_WARN_FUNC("CON-DBG[%s] SPM_MDBSI_CON(0x614)=0x%08x POWER_ON_VAL1(0x14)=0x%08x PCM_REG13(0x3b4)=0x%08x\n",
			   tag,
			   CONSYS_REG_READ(conn_reg.spm_base + SPM_MDBSI_CON),
			   CONSYS_REG_READ(conn_reg.spm_base + SPM_POWER_ON_VAL1),
			   CONSYS_REG_READ(conn_reg.spm_base + SPM_PCM_REG13_DATA));
}

static ssize_t con_dbg_write(struct file *file, const char __user *buf,
			     size_t count, loff_t *ppos)
{
	char cmd[32];
	size_t n = min_t(size_t, count, sizeof(cmd) - 1);
	UINT32 v;

	if (copy_from_user(cmd, buf, n))
		return -EFAULT;
	cmd[n] = '\0';
	while (n > 0 && (cmd[n-1] == '\n' || cmd[n-1] == '\r'))
		cmd[--n] = '\0';

	if (cmd[0] == '0' && cmd[1] == '\0') {
		gConDbgKeepOn = 0;
		WMT_PLAT_WARN_FUNC("CON-DBG keep_on set to 0\n");
	} else if (cmd[0] == '1' && cmd[1] == '\0') {
		gConDbgKeepOn = 1;
		WMT_PLAT_WARN_FUNC("CON-DBG keep_on set to 1\n");
	} else if (!strcmp(cmd, "osc1")) {
		v = CONSYS_REG_READ(conn_reg.topckgen_base + 0x700);
		WMT_PLAT_WARN_FUNC("CON-DBG osc1: AP2CONN(0x700) before=0x%08x\n", v);
		CONSYS_REG_WRITE(conn_reg.topckgen_base + 0x700,
				 v | CONSYS_AP2CONN_OSC_EN_BIT);
		con_dbg_probe("osc1-after");
	} else if (!strcmp(cmd, "osc0")) {
		v = CONSYS_REG_READ(conn_reg.topckgen_base + 0x700);
		CONSYS_REG_WRITE(conn_reg.topckgen_base + 0x700,
				 v & ~CONSYS_AP2CONN_OSC_EN_BIT);
		con_dbg_probe("osc0-after");
	} else if (!strcmp(cmd, "osc1800")) {
		v = CONSYS_REG_READ(conn_reg.topckgen_base + 0x1800);
		WMT_PLAT_WARN_FUNC("CON-DBG osc1800: before=0x%08x\n", v);
		CONSYS_REG_WRITE(conn_reg.topckgen_base + 0x1800,
				 v | CONSYS_AP2CONN_OSC_EN_BIT);
		con_dbg_probe("osc1800-after");
	} else if (!strcmp(cmd, "bsi1")) {
#if !defined(CONFIG_MTK_CLKMGR)
		if (!IS_ERR_OR_NULL(clk_clkbuf_conn))
			clk_prepare_enable(clk_clkbuf_conn);
#endif
		WMT_PLAT_WARN_FUNC("CON-DBG bsi1: clkbuf_conn enable\n");
		con_dbg_probe("bsi1-after");
	} else if (!strcmp(cmd, "bsi0")) {
#if !defined(CONFIG_MTK_CLKMGR)
		if (!IS_ERR_OR_NULL(clk_clkbuf_conn))
			clk_disable_unprepare(clk_clkbuf_conn);
#endif
		WMT_PLAT_WARN_FUNC("CON-DBG bsi0: clkbuf_conn disable\n");
		con_dbg_probe("bsi0-after");
	} else if (!strcmp(cmd, "rst")) {
		/* re-pulse CONNSYS MCU reset via RGU (key 0x88 << 24, bit12) */
		v = CONSYS_REG_READ(conn_reg.ap_rgu_base + CONSYS_CPU_SW_RST_OFFSET);
		WMT_PLAT_WARN_FUNC("CON-DBG rst: RGU(0x10007018) before=0x%08x\n", v);
		CONSYS_REG_WRITE(conn_reg.ap_rgu_base + CONSYS_CPU_SW_RST_OFFSET,
				 v | CONSYS_CPU_SW_RST_BIT | CONSYS_CPU_SW_RST_CTRL_KEY);
		udelay(100);
		CONSYS_REG_WRITE(conn_reg.ap_rgu_base + CONSYS_CPU_SW_RST_OFFSET,
				 (CONSYS_REG_READ(conn_reg.ap_rgu_base + CONSYS_CPU_SW_RST_OFFSET) &
				  ~CONSYS_CPU_SW_RST_BIT) | CONSYS_CPU_SW_RST_CTRL_KEY);
		con_dbg_probe("rst-after");
	} else if (cmd[0] == 'w' && cmd[1] == ' ') {
		UINT32 pa, val;

		if (sscanf(cmd + 2, "%x %x", &pa, &val) == 2)
			con_dbg_rw(pa, val, 1);
		else
			WMT_PLAT_ERR_FUNC("CON-DBG usage: w <hexpa> <hexval>\n");
	} else if (cmd[0] == 'r' && cmd[1] == ' ') {
		UINT32 pa;

		if (sscanf(cmd + 2, "%x", &pa) == 1)
			con_dbg_rw(pa, 0, 0);
		else
			WMT_PLAT_ERR_FUNC("CON-DBG usage: r <hexpa>\n");
	} else if (!strcmp(cmd, "probe")) {
		con_dbg_probe("probe");
	} else {
		WMT_PLAT_WARN_FUNC("CON-DBG unknown cmd '%s'\n", cmd);
	}
	return count;
}

static const struct proc_ops con_dbg_proc_ops = {
	.proc_open = con_dbg_open,
	.proc_read = seq_read,
	.proc_lseek = seq_lseek,
	.proc_release = single_release,
	.proc_write = con_dbg_write,
};

INT32 mtk_wcn_consys_hw_init(void)
{

	INT32 iRet = -1;
	UINT32 addrPhy = 0;
	struct device_node *node = NULL;

	node = of_find_compatible_node(NULL, NULL, "mediatek,mt6735-consys");
	if (node) {
		/* registers base address */
		conn_reg.mcu_base = (SIZE_T) of_iomap(node, 0);
		WMT_PLAT_DBG_FUNC("Get mcu register base(0x%zx)\n", conn_reg.mcu_base);
		conn_reg.ap_rgu_base = (SIZE_T) of_iomap(node, 1);
		WMT_PLAT_DBG_FUNC("Get ap_rgu register base(0x%zx)\n", conn_reg.ap_rgu_base);
		conn_reg.topckgen_base = (SIZE_T) of_iomap(node, 2);
		WMT_PLAT_DBG_FUNC("Get topckgen register base(0x%zx)\n", conn_reg.topckgen_base);
		conn_reg.spm_base = (SIZE_T) of_iomap(node, 3);
		WMT_PLAT_DBG_FUNC("Get spm register base(0x%zx)\n", conn_reg.spm_base);

		if (!conn_reg.mcu_base || !conn_reg.ap_rgu_base ||
		    !conn_reg.topckgen_base || !conn_reg.spm_base) {
			WMT_PLAT_ERR_FUNC("consys of_iomap failed: mcu=0x%zx rgu=0x%zx top=0x%zx spm=0x%zx\n",
					  (size_t)conn_reg.mcu_base,
					  (size_t)conn_reg.ap_rgu_base,
					  (size_t)conn_reg.topckgen_base,
					  (size_t)conn_reg.spm_base);
			if (conn_reg.mcu_base)
				iounmap((void __iomem *)conn_reg.mcu_base);
			if (conn_reg.ap_rgu_base)
				iounmap((void __iomem *)conn_reg.ap_rgu_base);
			if (conn_reg.topckgen_base)
				iounmap((void __iomem *)conn_reg.topckgen_base);
			if (conn_reg.spm_base)
				iounmap((void __iomem *)conn_reg.spm_base);
			conn_reg.mcu_base = 0;
			conn_reg.ap_rgu_base = 0;
			conn_reg.topckgen_base = 0;
			conn_reg.spm_base = 0;
			of_node_put(node);
			return -1;
		}
	} else {
		WMT_PLAT_ERR_FUNC("[%s] can't find CONSYS compatible node\n", __func__);
		return iRet;
	}

	/* The base mt6735.dtsi reserved-memory node has no vendor
	 * compatible, so RESERVEDMEM_OF_DECLARE() never runs.  Take the
	 * CONNSYS EMI region from the consys node memory-region phandle. */
	if (!gConEmiPhyBase) {
		struct device_node *mem = of_parse_phandle(node, "memory-region", 0);

		if (mem) {
			struct resource res;

			if (!of_address_to_resource(mem, 0, &res))
				gConEmiPhyBase = res.start;
			of_node_put(mem);
		}
		WMT_PLAT_INFO_FUNC("consys EMI base from memory-region: 0x%llx\n",
				   (unsigned long long)gConEmiPhyBase);
	}
	of_node_put(node);

	if (gConEmiPhyBase) {
#if CONSYS_EMI_MPU_SETTING
		/*set MPU for EMI share Memory */
		WMT_PLAT_INFO_FUNC("setting MPU for EMI share memory\n");

#if defined(CONFIG_ARCH_MT6735)
		emi_mpu_set_region_protection(gConEmiPhyBase + SZ_1M / 2,
							gConEmiPhyBase + SZ_1M - 1,
							13,
							SET_ACCESS_PERMISSON(FORBIDDEN, FORBIDDEN, FORBIDDEN, FORBIDDEN,
							FORBIDDEN, NO_PROTECTION, FORBIDDEN, NO_PROTECTION));

#elif defined(CONFIG_ARCH_MT6735M)
		emi_mpu_set_region_protection(gConEmiPhyBase,
							gConEmiPhyBase + SZ_1M - 1,
							6,
							SET_ACCESS_PERMISSON(FORBIDDEN, NO_PROTECTION, FORBIDDEN,
							NO_PROTECTION));
#elif defined(CONFIG_ARCH_MT6753)
		emi_mpu_set_region_protection(gConEmiPhyBase + SZ_1M / 2,
							gConEmiPhyBase + SZ_1M - 1,
							13,
							SET_ACCESS_PERMISSON(FORBIDDEN, FORBIDDEN, FORBIDDEN,
							FORBIDDEN, FORBIDDEN, NO_PROTECTION, FORBIDDEN, NO_PROTECTION));

#else
		WMT_PLAT_WARN_FUNC("not define platform config\n");
#endif

#endif
		WMT_PLAT_DBG_FUNC("get consys start phy address(0x%zx)\n", (SIZE_T) gConEmiPhyBase);

		/*consys to ap emi remapping register:10000320, cal remapping address */
		addrPhy = (gConEmiPhyBase & 0xFFF00000) >> 20;

		/*enable consys to ap emi remapping bit12 */
		addrPhy = addrPhy | 0x1000;

		CONSYS_REG_WRITE(conn_reg.topckgen_base + CONSYS_EMI_MAPPING_OFFSET,
				 CONSYS_REG_READ(conn_reg.topckgen_base + CONSYS_EMI_MAPPING_OFFSET) | addrPhy);

		WMT_PLAT_INFO_FUNC("CONSYS_EMI_MAPPING dump(0x%08x)\n",
				   CONSYS_REG_READ(conn_reg.topckgen_base + CONSYS_EMI_MAPPING_OFFSET));

#if 1
		pEmibaseaddr = ioremap(gConEmiPhyBase + SZ_1M / 2, CONSYS_EMI_MEM_SIZE);
#else
		pEmibaseaddr = ioremap(CONSYS_EMI_AP_PHY_BASE, CONSYS_EMI_MEM_SIZE);
#endif
		/* pEmibaseaddr = ioremap(0x80090400,270*KBYTE); */
		if (pEmibaseaddr) {
			WMT_PLAT_INFO_FUNC("EMI mapping OK(0x%p)\n", pEmibaseaddr);
			memset_io(pEmibaseaddr, 0, CONSYS_EMI_MEM_SIZE);
			iRet = 0;
		} else {
			WMT_PLAT_ERR_FUNC("EMI mapping fail\n");
		}
	} else {
		WMT_PLAT_ERR_FUNC("consys emi memory address gConEmiPhyBase invalid\n");
	}
#ifdef CONFIG_MTK_HIBERNATION
	WMT_PLAT_INFO_FUNC("register connsys restore cb for complying with IPOH function\n");
	register_swsusp_restore_noirq_func(ID_M_CONNSYS, mtk_wcn_consys_hw_restore, NULL);
#endif

	iRet = platform_driver_register(&mtk_wmt_dev_drv);
	if (iRet)
		WMT_PLAT_ERR_FUNC("WMT platform driver registered failed(%d)\n", iRet);
	else
		gConsysDrvRegistered = true;

	if (!proc_create("con_dbg", 0644, NULL, &con_dbg_proc_ops))
		WMT_PLAT_ERR_FUNC("CON-DBG create /proc/con_dbg failed\n");
	else {
		gConsysProcCreated = true;
		WMT_PLAT_WARN_FUNC("CON-DBG /proc/con_dbg created, keep_on=%u\n", gConDbgKeepOn);
	}

	/* WWR: dump GIC state into the panic log when the kernel dies.
	 * Map the GIC distributor now (die context cannot ioremap). */
	con_dbg_gic_va = ioremap(0x10211000, 0x1000);
	if (!con_dbg_win_va[0])
		con_dbg_win_va[0] = ioremap(con_dbg_wins[0].pa, con_dbg_wins[0].size);
	if (register_die_notifier(&con_dbg_die_notifier))
		WMT_PLAT_WARN_FUNC("CON-DBG register die notifier failed\n");
	else
		gConsysDieNbRegistered = true;

	return iRet;

}

INT32 mtk_wcn_consys_hw_deinit(void)
{
	int i;

	if (pEmibaseaddr) {
		iounmap(pEmibaseaddr);
		pEmibaseaddr = NULL;
	}
#ifdef CONFIG_MTK_HIBERNATION
	unregister_swsusp_restore_noirq_func(ID_M_CONNSYS);
#endif

	if (gConsysProcCreated) {
		remove_proc_entry("con_dbg", NULL);
		gConsysProcCreated = false;
	}
	if (gConsysDieNbRegistered) {
		unregister_die_notifier(&con_dbg_die_notifier);
		gConsysDieNbRegistered = false;
	}
	if (gConsysDrvRegistered) {
		platform_driver_unregister(&mtk_wmt_dev_drv);
		gConsysDrvRegistered = false;
	}

	if (con_dbg_gic_va) {
		iounmap(con_dbg_gic_va);
		con_dbg_gic_va = NULL;
	}
	for (i = 0; i < ARRAY_SIZE(con_dbg_win_va); i++) {
		if (con_dbg_win_va[i]) {
			iounmap(con_dbg_win_va[i]);
			con_dbg_win_va[i] = NULL;
		}
	}

	if (conn_reg.mcu_base) {
		iounmap((void __iomem *)conn_reg.mcu_base);
		conn_reg.mcu_base = 0;
	}
	if (conn_reg.ap_rgu_base) {
		iounmap((void __iomem *)conn_reg.ap_rgu_base);
		conn_reg.ap_rgu_base = 0;
	}
	if (conn_reg.topckgen_base) {
		iounmap((void __iomem *)conn_reg.topckgen_base);
		conn_reg.topckgen_base = 0;
	}
	if (conn_reg.spm_base) {
		iounmap((void __iomem *)conn_reg.spm_base);
		conn_reg.spm_base = 0;
	}

	return 0;
}

UINT8 *mtk_wcn_consys_emi_virt_addr_get(UINT32 ctrl_state_offset)
{
	UINT8 *p_virtual_addr = NULL;

	if (!pEmibaseaddr) {
		WMT_PLAT_ERR_FUNC("EMI base address is NULL\n");
		return NULL;
	}
	WMT_PLAT_DBG_FUNC("ctrl_state_offset(%08x)\n", ctrl_state_offset);
	p_virtual_addr = pEmibaseaddr + ctrl_state_offset;

	return p_virtual_addr;
}

UINT32 mtk_wcn_consys_soc_chipid(void)
{
	return PLATFORM_SOC_CHIP;
}

#if !defined(CONFIG_MTK_GPIO_LEGACY)
struct pinctrl *mtk_wcn_consys_get_pinctrl()
{
	return consys_pinctrl;
}
#endif
