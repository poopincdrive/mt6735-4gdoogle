/* Legacy vendor-API shims for the MT6735 ECCCI port.
 *
 * Platform-specific low-power hooks live in eccci/mt6735/ccci_spm.c and
 * reserved-memory/RAM mapping helpers live in eccci/ccci_mem.c.
 */
#include <linux/module.h>
#include <linux/mutex.h>
#include <linux/types.h>
#include <linux/mm.h>
#include <linux/io.h>
#include <asm/memory.h>
#include <mt_clkbuf_ctl.h>
#include <linux/clk.h>
#include <linux/delay.h>
#include <linux/of.h>
#include <linux/of_address.h>
#include <linux/of_platform.h>
#include <linux/platform_device.h>
#include <linux/regmap.h>
#include <linux/string.h>
#include <mt-plat/mt_boot_common.h>
#include <mach/mt_pbm.h>
#include "ccci_shim.h"

DEFINE_MUTEX(clk_buf_ctrl_lock);
EXPORT_SYMBOL(clk_buf_ctrl_lock);

extern int mt6328_clkbuf_get_swctrl_status(unsigned char status[CLKBUF_NUM]);

/* -1 = query mt6328-clkbuf live state, 0/1 = override CONN status for debug */
static int wwr_swctrl_conn = -1;
module_param(wwr_swctrl_conn, int, 0644);
MODULE_PARM_DESC(wwr_swctrl_conn, "override CONN 26M swctrl report (-1=query clkbuf, 0=off, 1=on)");

void clk_buf_get_swctrl_status(CLK_BUF_SWCTRL_STATUS_T *status)
{
	int (*get_state)(unsigned char *) = symbol_get(mt6328_clkbuf_get_swctrl_status);
	unsigned char st[CLKBUF_NUM] = { 1, 0, 0, 0 };
	int i, ret = -ENODEV;

	/* MTK modem firmware queries IPC_RPC_GET_RF_CLK_BUF at boot and uses
	 * the SW-control state to preserve AP-controlled 26M buffers (CONN).
	 * Report the live state from mt6328-clkbuf when available. */
	if (get_state) {
		ret = get_state(st);
		symbol_put(mt6328_clkbuf_get_swctrl_status);
	}
	if (ret) {
		/* Vendor default clk_buf_swctrl[]={ENABLE,DISABLE,DISABLE,DISABLE}. */
		for (i = 0; i < CLKBUF_NUM; i++)
			st[i] = (i == 0);
	}
	if (wwr_swctrl_conn >= 0)
		st[1] = !!wwr_swctrl_conn;
	for (i = 0; i < CLKBUF_NUM; i++)
		status[i] = st[i] ? CLK_BUF_SW_ENABLE : CLK_BUF_SW_DISABLE;
}
EXPORT_SYMBOL(clk_buf_get_swctrl_status);

/*
 * Vendor boot / DRAM / PBM / PMIC / ADC / EMI-MPU / IRQ helpers.
 * PMIC uses the mainline pwrap MFD regmap; ADC uses the AP AUXADC node
 * supplied by the runtime overlay.  EMI-MPU/IRQ remain conservative stubs
 * until their platform drivers are ported.
 */
phys_addr_t get_phys_offset(void)
{
	return (phys_addr_t)memstart_addr;
}
EXPORT_SYMBOL(get_phys_offset);

phys_addr_t get_max_DRAM_size(void)
{
	return (phys_addr_t)totalram_pages() << PAGE_SHIFT;
}
EXPORT_SYMBOL(get_max_DRAM_size);

enum boot_mode_t get_boot_mode(void)
{
	return NORMAL_BOOT;
}
EXPORT_SYMBOL(get_boot_mode);

bool is_meta_mode(void)
{
	return false;
}
EXPORT_SYMBOL(is_meta_mode);

bool is_advanced_meta_mode(void)
{
	return false;
}
EXPORT_SYMBOL(is_advanced_meta_mode);

static bool ccci_pbm_md1_on;

static bool ccci_pbm_md1_on;

void kicker_pbm_by_md(enum md_id id, bool status)
{
	/* Mainline has no MTK DLPT/cpufreq/gpufreq PBM framework.  Keep the
	 * kernel-side state in sync so the helper is no longer a blind stub
	 * and can be wired to a real power-budget backend later. */
	if (id == MD1 && ccci_pbm_md1_on != status) {
		ccci_pbm_md1_on = status;
		pr_debug("ccci: PBM MD1 %s\n", status ? "on" : "off");
	}
}
EXPORT_SYMBOL(kicker_pbm_by_md);

static struct regmap *ccci_get_pmic_regmap(void)
{
	struct device_node *np;
	struct platform_device *pdev;
	struct regmap *map;

	np = of_find_compatible_node(NULL, NULL, "mediatek,mt6735-pwrap");
	if (!np)
		return NULL;
	pdev = of_find_device_by_node(np);
	of_node_put(np);
	if (!pdev)
		return NULL;
	map = dev_get_regmap(&pdev->dev, NULL);
	put_device(&pdev->dev);
	return map;
}

unsigned int pmic_read_interface(unsigned int RegNum, unsigned int *val,
				 unsigned int MASK, unsigned int SHIFT)
{
	struct regmap *map;
	unsigned int regval;
	int ret;

	if (!val)
		return -EINVAL;
	map = ccci_get_pmic_regmap();
	if (!map)
		return -ENODEV;
	ret = regmap_read(map, RegNum, &regval);
	if (ret)
		return (unsigned int)ret;
	*val = (regval >> SHIFT) & MASK;
	return 0;
}
EXPORT_SYMBOL(pmic_read_interface);

unsigned int pmic_config_interface(unsigned int RegNum, unsigned int val,
				   unsigned int MASK, unsigned int SHIFT)
{
	struct regmap *map = ccci_get_pmic_regmap();
	int ret;

	if (!map)
		return -ENODEV;
	ret = regmap_update_bits(map, RegNum, MASK << SHIFT,
				 (val & MASK) << SHIFT);
	if (ret)
		pr_err_ratelimited("ccci: pmic_config_interface reg 0x%x failed: %d\n",
				   RegNum, ret);
	return ret < 0 ? (unsigned int)ret : 0;
}
EXPORT_SYMBOL(pmic_config_interface);

/* AP AUXADC helper (MT6735 adc_hw@11001000), parent of modem RPC ADC reads. */
#define CCCI_AUXADC_NODE	"mediatek,mt6735-auxadc"
#define CCCI_AUXADC_CON1	0x04
#define CCCI_AUXADC_CON2	0x10
#define CCCI_AUXADC_DAT0	0x14
#define CCCI_AUXADC_MISC	0x94
#define CCCI_AUXADC_PDN		(1 << 14)

static DEFINE_MUTEX(ccci_adc_lock);
static void __iomem *ccci_adc_base;
static struct clk *ccci_adc_clk;

static int ccci_adc_prepare_locked(void)
{
	struct device_node *np;
	void __iomem *base;
	struct clk *clk;

	if (ccci_adc_base)
		return 0;
	np = of_find_compatible_node(NULL, NULL, CCCI_AUXADC_NODE);
	if (!np)
		return -ENODEV;
	base = of_iomap(np, 0);
	if (!base) {
		of_node_put(np);
		return -ENOMEM;
	}
	clk = of_clk_get(np, 0);
	of_node_put(np);
	if (IS_ERR(clk)) {
		iounmap(base);
		return PTR_ERR(clk);
	}
	ccci_adc_base = base;
	ccci_adc_clk = clk;
	return 0;
}

int IMM_GetOneChannelValue(int dwChannel, int data[4], int *rawdata)
{
	void __iomem *base;
	unsigned int raw;
	int ret, idle = 0, ready = 0;

	if (dwChannel < 0 || dwChannel >= 16)
		return -EINVAL;
	mutex_lock(&ccci_adc_lock);
	ret = ccci_adc_prepare_locked();
	if (ret)
		goto out;
	base = ccci_adc_base;
	ret = clk_prepare_enable(ccci_adc_clk);
	if (ret)
		goto out;
	writew(readw(base + CCCI_AUXADC_MISC) | CCCI_AUXADC_PDN,
	       base + CCCI_AUXADC_MISC);
	mdelay(1);

	while (readw(base + CCCI_AUXADC_CON2) & 0x1) {
		mdelay(1);
		if (++idle > 30) {
			ret = -EBUSY;
			goto out_clk;
		}
	}
	writew(readw(base + CCCI_AUXADC_CON1) & ~(1 << dwChannel),
	       base + CCCI_AUXADC_CON1);
	while (readw(base + CCCI_AUXADC_DAT0 + dwChannel * 4) & (1 << 12)) {
		mdelay(1);
		if (++ready > 30) {
			ret = -ETIMEDOUT;
			goto out_clk;
		}
	}
	writew(readw(base + CCCI_AUXADC_CON1) | (1 << dwChannel),
	       base + CCCI_AUXADC_CON1);
	udelay(25);
	while (!(readw(base + CCCI_AUXADC_DAT0 + dwChannel * 4) & (1 << 12))) {
		mdelay(1);
		if (++ready > 30) {
			ret = -ETIMEDOUT;
			goto out_clk;
		}
	}
	raw = readw(base + CCCI_AUXADC_DAT0 + dwChannel * 4) & 0x0fff;
	if (rawdata)
		*rawdata = (int)raw;
	if (data) {
		data[0] = (raw * 150 / 4096) / 100;
		data[1] = (raw * 150 / 4096) % 100;
		data[2] = (raw * 1500 / 4096) % 1000;
		data[3] = 0;
	}
	ret = 0;
out_clk:
	clk_disable_unprepare(ccci_adc_clk);
out:
	mutex_unlock(&ccci_adc_lock);
	return ret;
}
EXPORT_SYMBOL(IMM_GetOneChannelValue);

int IMM_get_adc_channel_num(char *channel_name, int len)
{
	static const struct {
		const char *name;
		const char *prop;
		u32 def;
	} map[] = {
		{ "ADC_RFTMP", "mediatek,temperature0", 0 },
		{ "ADC_APTMP", "mediatek,temperature1", 1 },
		{ "ADC_FDD_Rf_Params_Dynamic_Custom",
		  "mediatek,adc_fdd_rf_params_dynamic_custom_ch", 12 },
		{ "ADC_MIC", "mediatek,hf_mic", 0xffffffff },
		{ "ADC_LCM_VOLTAGE", "mediatek,lcm_voltage", 0xffffffff },
		{ "ADC_BATTERY_VOLTAGE", "mediatek,battery_voltage", 0xffffffff },
		{ "ADC_CHARGER_VOLTAGE", "mediatek,charger_voltage", 0xffffffff },
		{ "ADC_UTMS", "mediatek,utms", 0xffffffff },
		{ "ADC_REF_CURRENT", "mediatek,ref_current", 0xffffffff },
	};
	struct device_node *np;
	u32 val;
	unsigned int i;
	int ret = -1;

	if (!channel_name || len <= 0)
		return -1;
	np = of_find_compatible_node(NULL, NULL, "mediatek,adc_channel");
	for (i = 0; i < ARRAY_SIZE(map); i++) {
		if (strncmp(channel_name, map[i].name, len))
			continue;
		if (np) {
			if (!of_property_read_u32(np, map[i].prop, &val)) {
				ret = (int)val;
				break;
			}
		} else if (map[i].def != 0xffffffff) {
			ret = (int)map[i].def;
			break;
		}
	}
	if (np)
		of_node_put(np);
	return ret;
}
EXPORT_SYMBOL(IMM_get_adc_channel_num);

int emi_mpu_set_region_protection(unsigned int start_addr, unsigned int end_addr,
				  int region, unsigned int access_permission)
{
	return 0;
}
EXPORT_SYMBOL(emi_mpu_set_region_protection);

void mt_irq_dump_status(int irq)
{
}
EXPORT_SYMBOL(mt_irq_dump_status);
