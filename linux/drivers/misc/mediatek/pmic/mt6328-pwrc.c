// SPDX-License-Identifier: GPL-2.0
/*
 * MT6328 PMIC poweroff/restart driver.
 *
 * restart: vendor sequence from wdt_arch_reset() (3.10/3.18/4.9):
 *   kick WDT_RESTART, switch WDT_MODE to external reset mode with key,
 *   then trigger WDT_SWRST.  The vendor kernels never use PSCI restart
 *   (their PSCI node is 0.1 / spin-table), so this handler is registered
 *   above PSCI's SYS_OFF_PRIO_FIRMWARE (129 -> ours is 225) to make sure
 *   the WDT reset runs first.
 *
 * poweroff: RTC BBPU = KEY | AUTO | PWREN (0x4309) + WRTGR, matching
 *   vendor rtc_bbpu_pwrdown().  mt6323's plain 0x4300 is not enough here.
 */
#include <linux/module.h>
#include <linux/platform_device.h>
#include <linux/of.h>
#include <linux/io.h>
#include <linux/regmap.h>
#include <linux/mfd/mt6397/core.h>
#include <linux/reboot.h>
#include <linux/delay.h>

#define MT6328_RTC_BBPU		0x4000
#define MT6328_RTC_WRTGR	0x403c
#define MT6328_TOP_RST_MISC	0x02a0

#define RTC_BBPU_KEY		(0x43 << 8)
#define RTC_BBPU_PWREN		BIT(0)
#define RTC_BBPU_AUTO		BIT(3)
#define RTC_BBPU_CBUSY		BIT(6)

#define WDTRSTB_STATUS		BIT(2)
#define WDTRSTB_STATUS_CLR	BIT(3)

#define MTK_WDT_BASE		0x10212000
#define WDT_MODE		0x00
#define WDT_RESTART		0x08
#define WDT_SWRST		0x14

#define WDT_RESTART_KEY		0x1971
#define WDT_SWRST_KEY		0x1209
#define WDT_MODE_KEY		0x22000000
#define WDT_MODE_DUAL_MODE	0x0040
#define WDT_MODE_AUTO_RESTART	0x0010
#define WDT_MODE_IRQ		0x0008
#define WDT_MODE_EXTEN		0x0004
#define WDT_MODE_ENABLE		0x0001

static bool wdt_rst = true;
module_param_named(wdt_rst, wdt_rst, bool, 0644);
MODULE_PARM_DESC(wdt_rst, "1=restart via MTK WDT SWRST (default), 0=fallback to PSCI");

struct mt6328_pwrc {
	struct device *dev;
	struct regmap *map;
	void __iomem *wdt;
};

static void mt6328_wdt_reset(struct mt6328_pwrc *p)
{
	u32 mode;

	/* vendor wdt_arch_reset(): kick external wdt first */
	writel(WDT_RESTART_KEY, p->wdt + WDT_RESTART);

	mode = readl(p->wdt + WDT_MODE);
	mode &= ~(WDT_MODE_AUTO_RESTART | WDT_MODE_IRQ |
		  WDT_MODE_ENABLE | WDT_MODE_DUAL_MODE);
	/* normal reboot passes mode != 0: bypass power key as well */
	mode |= WDT_MODE_KEY | WDT_MODE_EXTEN | WDT_MODE_AUTO_RESTART;
	writel(mode, p->wdt + WDT_MODE);

	udelay(100);
	writel(WDT_SWRST_KEY, p->wdt + WDT_SWRST);
}

static int pwrc_restart(struct sys_off_data *data)
{
	struct mt6328_pwrc *p = data->cb_data;

	if (!wdt_rst || !p->wdt) {
		dev_info(p->dev, "restart: skip WDT, fallback to PSCI\n");
		return NOTIFY_DONE;
	}

	dev_info(p->dev, "restart via MTK WDT SWRST\n");
	mt6328_wdt_reset(p);

	/* Reset normally happens here; if not, let PSCI try. */
	mdelay(1000);
	return NOTIFY_DONE;
}

static int pwrc_poweroff(struct sys_off_data *data)
{
	struct mt6328_pwrc *p = data->cb_data;

	dev_info(p->dev, "poweroff via RTC BBPU (0x4309)\n");
	regmap_write(p->map, MT6328_RTC_BBPU,
		     RTC_BBPU_KEY | RTC_BBPU_AUTO | RTC_BBPU_PWREN);
	regmap_write(p->map, MT6328_RTC_WRTGR, 1);

	/* Do not regmap_read() here: pwrap uses readx_poll_timeout() and
	 * may sleep, but sys_off poweroff runs in an atomic/RCU context.
	 * Just wait for the PMIC to cut power.
	 */
	mdelay(1000);
	dev_warn(p->dev, "unable to power off system (VBUS still present?)\n");
	return NOTIFY_DONE;
}

static int pwrc_probe(struct platform_device *pdev)
{
	struct device *dev = &pdev->dev;
	struct mt6328_pwrc *p;
	struct mt6397_chip *chip;
	u32 base = MTK_WDT_BASE;
	unsigned int v;
	int ret;

	p = devm_kzalloc(dev, sizeof(*p), GFP_KERNEL);
	if (!p)
		return -ENOMEM;
	p->dev = dev;
	chip = dev_get_drvdata(dev->parent);
	p->map = chip ? chip->regmap : NULL;
	if (!p->map) {
		dev_err(dev, "no parent regmap\n");
		return -ENODEV;
	}

	of_property_read_u32(dev->of_node, "mediatek,wdt-base", &base);
	p->wdt = devm_ioremap(dev, base, 0x100);
	if (!p->wdt)
		dev_warn(dev, "cannot map WDT at 0x%x, restart falls back to PSCI\n",
			 base);

	/* vendor PMIC init: read and clear WDTRSTB status */
	if (!regmap_read(p->map, MT6328_TOP_RST_MISC, &v)) {
		if (v & WDTRSTB_STATUS)
			dev_info(dev, "previous reset was triggered by WDTRSTB\n");
		regmap_update_bits(p->map, MT6328_TOP_RST_MISC,
				   WDTRSTB_STATUS_CLR, WDTRSTB_STATUS_CLR);
	}

	ret = devm_register_sys_off_handler(dev, SYS_OFF_MODE_RESTART,
					    SYS_OFF_PRIO_FIRMWARE + 1,
					    pwrc_restart, p);
	if (ret)
		return ret;
	ret = devm_register_sys_off_handler(dev, SYS_OFF_MODE_POWER_OFF,
					    SYS_OFF_PRIO_FIRMWARE + 1,
					    pwrc_poweroff, p);
	if (ret)
		return ret;

	platform_set_drvdata(pdev, p);
	dev_info(dev, "registered poweroff/restart handlers\n");
	return 0;
}

static const struct of_device_id pwrc_of_match[] = {
	{ .compatible = "mediatek,mt6328-pwrc" },
	{ }
};
MODULE_DEVICE_TABLE(of, pwrc_of_match);

static struct platform_driver pwrc_driver = {
	.probe = pwrc_probe,
	.driver = {
		.name = "mt6328-pwrc",
		.of_match_table = pwrc_of_match,
	},
};
module_platform_driver(pwrc_driver);

MODULE_LICENSE("GPL");
MODULE_DESCRIPTION("MT6328 PMIC poweroff/restart driver");
