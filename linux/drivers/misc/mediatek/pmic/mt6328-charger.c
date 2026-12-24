// SPDX-License-Identifier: GPL-2.0
/*
 * MT6328 PMIC charger driver (power_supply).
 *
 * Minimal driver: reports USB presence and charging status, and enables
 * charging when VBUS is present.  Battery voltage/current are not exposed
 * because the PMIC FGADC/AUXADC path is not ported yet.
 */
#include <linux/module.h>
#include <linux/platform_device.h>
#include <linux/of.h>
#include <linux/regmap.h>
#include <linux/mfd/mt6397/core.h>
#include <linux/power_supply.h>
#include <linux/debugfs.h>
#include <linux/seq_file.h>
#include <linux/uaccess.h>
#include <linux/workqueue.h>
#include <linux/jiffies.h>
#include <linux/mutex.h>
#include <linux/delay.h>
#include <linux/gpio/consumer.h>
#include <linux/err.h>

#define MT6328_CHR_CON0		0x0f48
#define MT6328_CHR_CON2		0x0f4c
#define MT6328_CHR_CON6		0x0f54
#define MT6328_CHR_CON7		0x0f56
#define MT6328_CHR_CON10	0x0f5c
#define MT6328_CHR_CON13	0x0f62
#define MT6328_CHR_CON15	0x0f66
#define MT6328_CHR_CON16	0x0f68
#define MT6328_CHR_CON20	0x0f70
#define MT6328_CHR_CON22	0x0f74
#define MT6328_CHR_CON23	0x0f76
#define MT6328_CHR_CON24	0x0f78
#define MT6328_CHR_CON25	0x0f7a
#define MT6328_CHR_CON4	0x0f50
#define MT6328_CHR_CON21	0x0f72
#define MT6328_CHR_CON41	0x0f9a
#define MT6328_BATON_CON0	0x0f9e

/* PMIC auxadc (MT6328) */
#define MT6328_TOP_CLKSQ	0x028a
#define MT6328_AUXADC_CON0	0x0e94
#define MT6328_AUXADC_CON12	0x0eb0
#define MT6328_AUXADC_CON1	0x0e9a
#define MT6328_AUXADC_CON2	0x0e9c
#define MT6328_AUXADC_RQST0_SET	0x0e8a
#define MT6328_AUXADC_RQST0_CLR	0x0e8c
#define MT6328_AUXADC_ADC23	0x0e2e
#define MT6328_AUXADC_ADC25	0x0e32
#define MT6328_AUXADC_BATSNS	BIT(0)
#define MT6328_AUXADC_RDY	BIT(15)

#define MT6328_CHR_EN		BIT(4)
#define MT6328_CHR_DET		BIT(5)
#define MT6328_CSDAC_EN		BIT(3)
#define MT6328_CSDAC_MODE	BIT(2)
#define MT6328_HWCV_EN		BIT(6)
#define MT6328_ULC_DET_EN	BIT(7)
#define MT6328_VCDT_MODE	BIT(1)
#define MT6328_CHRWDT_FLAG_WR	BIT(1)
#define MT6328_CHRWDT_INT_EN	BIT(0)
#define MT6328_CHRWDT_WR	BIT(8)
#define MT6328_BATON_UNDET	BIT(0)
#define MT6328_BATON_TDET_EN	BIT(2)

/* External charger enable GPIO comes from DT: charging-enable-gpios */

/* BC1.1 (charger type detection) */
#define MT6328_BC11_BB_CTRL	BIT(0)
#define MT6328_BC11_RST		BIT(1)
#define MT6328_BC11_VSRC_EN	GENMASK(3, 2)
#define MT6328_BC11_CMP_OUT	BIT(7)
#define MT6328_BC11_VREF_VTH	GENMASK(1, 0)
#define MT6328_BC11_CMP_EN	GENMASK(3, 2)
#define MT6328_BC11_IPD_EN	GENMASK(5, 4)
#define MT6328_BC11_IPU_EN	GENMASK(7, 6)
#define MT6328_BC11_BIAS_EN	BIT(8)

/* board DT: high_battery_voltage_support = 1 -> VTH=3 (4.4V) */
static int vbat_ov_vth = 3;
module_param(vbat_ov_vth, int, 0444);
MODULE_PARM_DESC(vbat_ov_vth, "VBAT_OV_VTH, 2=4.3V, 3=4.4V");

/* Software charge limit: default 4.40V (above the M9157U 4.35V CV,
 * so it only acts as an over-charge safety net).  Can be lowered via
 * DT or module parameter (e.g. 4200 for 4.2V charging).
 */
static int chg_limit_mv = 4400;
module_param_named(charge_limit_mv, chg_limit_mv, int, 0644);
MODULE_PARM_DESC(charge_limit_mv, "software charge voltage limit in mV");

static int chg_hyst_mv = 150;
module_param_named(charge_hyst_mv, chg_hyst_mv, int, 0644);
MODULE_PARM_DESC(charge_hyst_mv, "charge limit hysteresis in mV");

struct mt6328_chg {
	struct device *dev;
	struct regmap *map;
	struct power_supply *usb;
	struct power_supply *bat;
	struct dentry *dbg;
	struct delayed_work wdt_work;
	struct delayed_work enable_work;
	struct delayed_work maint_work;
	struct mutex adc_lock;
	struct gpio_desc *chg_en;
	int v_limit_mv;
	int v_hyst_mv;
	bool full;
};

static void chg_bc11_set(struct mt6328_chg *chg, u32 reg, u32 mask, u32 val)
{
	regmap_update_bits(chg->map, reg, mask, val);
}

static int chg_bc11_out(struct mt6328_chg *chg, u32 *out)
{
	unsigned int v;
	int ret = regmap_read(chg->map, MT6328_CHR_CON20, &v);

	if (ret)
		return ret;
	*out = !!(v & MT6328_BC11_CMP_OUT);
	return 0;
}

static void chg_bc11_init(struct mt6328_chg *chg)
{
	msleep(200);
	chg_bc11_set(chg, MT6328_CHR_CON21, MT6328_BC11_BIAS_EN,
		     MT6328_BC11_BIAS_EN);
	chg_bc11_set(chg, MT6328_CHR_CON20, MT6328_BC11_VSRC_EN, 0);
	chg_bc11_set(chg, MT6328_CHR_CON21, MT6328_BC11_VREF_VTH, 0);
	chg_bc11_set(chg, MT6328_CHR_CON21, MT6328_BC11_CMP_EN, 0);
	chg_bc11_set(chg, MT6328_CHR_CON21, MT6328_BC11_IPU_EN, 0);
	chg_bc11_set(chg, MT6328_CHR_CON21, MT6328_BC11_IPD_EN, 0);
	chg_bc11_set(chg, MT6328_CHR_CON20, MT6328_BC11_RST,
		     MT6328_BC11_RST);
	chg_bc11_set(chg, MT6328_CHR_CON20, MT6328_BC11_BB_CTRL,
		     MT6328_BC11_BB_CTRL);
	msleep(50);
}

static void chg_bc11_dcd(struct mt6328_chg *chg, u32 *out)
{
	chg_bc11_set(chg, MT6328_CHR_CON21, MT6328_BC11_IPU_EN, 2 << 6);
	chg_bc11_set(chg, MT6328_CHR_CON21, MT6328_BC11_IPD_EN, 1 << 4);
	chg_bc11_set(chg, MT6328_CHR_CON21, MT6328_BC11_VREF_VTH, 1);
	chg_bc11_set(chg, MT6328_CHR_CON21, MT6328_BC11_CMP_EN, 2 << 2);
	msleep(80);
	chg_bc11_out(chg, out);
	chg_bc11_set(chg, MT6328_CHR_CON21, MT6328_BC11_IPU_EN, 0);
	chg_bc11_set(chg, MT6328_CHR_CON21, MT6328_BC11_IPD_EN, 0);
	chg_bc11_set(chg, MT6328_CHR_CON21, MT6328_BC11_CMP_EN, 0);
	chg_bc11_set(chg, MT6328_CHR_CON21, MT6328_BC11_VREF_VTH, 0);
}

static void chg_bc11_a1(struct mt6328_chg *chg, u32 *out)
{
	chg_bc11_set(chg, MT6328_CHR_CON21, MT6328_BC11_IPD_EN, 1 << 4);
	chg_bc11_set(chg, MT6328_CHR_CON21, MT6328_BC11_VREF_VTH, 0);
	chg_bc11_set(chg, MT6328_CHR_CON21, MT6328_BC11_CMP_EN, 1 << 2);
	msleep(80);
	chg_bc11_out(chg, out);
	chg_bc11_set(chg, MT6328_CHR_CON21, MT6328_BC11_IPD_EN, 0);
	chg_bc11_set(chg, MT6328_CHR_CON21, MT6328_BC11_CMP_EN, 0);
}

static void chg_bc11_a2(struct mt6328_chg *chg, u32 *out)
{
	chg_bc11_set(chg, MT6328_CHR_CON20, MT6328_BC11_VSRC_EN, 2 << 2);
	chg_bc11_set(chg, MT6328_CHR_CON21, MT6328_BC11_IPD_EN, 1 << 4);
	chg_bc11_set(chg, MT6328_CHR_CON21, MT6328_BC11_VREF_VTH, 0);
	chg_bc11_set(chg, MT6328_CHR_CON21, MT6328_BC11_CMP_EN, 1 << 2);
	msleep(80);
	chg_bc11_out(chg, out);
	chg_bc11_set(chg, MT6328_CHR_CON20, MT6328_BC11_VSRC_EN, 0);
	chg_bc11_set(chg, MT6328_CHR_CON21, MT6328_BC11_IPD_EN, 0);
	chg_bc11_set(chg, MT6328_CHR_CON21, MT6328_BC11_CMP_EN, 0);
}

static void chg_bc11_b2(struct mt6328_chg *chg, u32 *out)
{
	chg_bc11_set(chg, MT6328_CHR_CON21, MT6328_BC11_IPU_EN, 2 << 6);
	chg_bc11_set(chg, MT6328_CHR_CON21, MT6328_BC11_VREF_VTH, 1);
	chg_bc11_set(chg, MT6328_CHR_CON21, MT6328_BC11_CMP_EN, 1 << 2);
	msleep(80);
	chg_bc11_out(chg, out);
	if (!*out)
		chg_bc11_set(chg, MT6328_CHR_CON20, MT6328_BC11_VSRC_EN, 2 << 2);
	chg_bc11_set(chg, MT6328_CHR_CON21, MT6328_BC11_IPU_EN, 0);
	chg_bc11_set(chg, MT6328_CHR_CON21, MT6328_BC11_CMP_EN, 0);
	chg_bc11_set(chg, MT6328_CHR_CON21, MT6328_BC11_VREF_VTH, 0);
}

static void chg_bc11_done(struct mt6328_chg *chg)
{
	chg_bc11_set(chg, MT6328_CHR_CON20, MT6328_BC11_VSRC_EN, 0);
	chg_bc11_set(chg, MT6328_CHR_CON21, MT6328_BC11_VREF_VTH, 0);
	chg_bc11_set(chg, MT6328_CHR_CON21, MT6328_BC11_CMP_EN, 0);
	chg_bc11_set(chg, MT6328_CHR_CON21, MT6328_BC11_IPU_EN, 0);
	chg_bc11_set(chg, MT6328_CHR_CON21, MT6328_BC11_IPD_EN, 0);
	chg_bc11_set(chg, MT6328_CHR_CON21, MT6328_BC11_BIAS_EN, 0);
}

/* vendor hw_charging_get_charger_type(), CHARGER_TYPE numbering */
static int chg_bc11_detect(struct mt6328_chg *chg)
{
	u32 dcd = 0, a1 = 0, a2 = 0, b2 = 0;
	int type;

	chg_bc11_init(chg);
	chg_bc11_dcd(chg, &dcd);
	chg_bc11_a1(chg, &a1);
	chg_bc11_a2(chg, &a2);
	chg_bc11_b2(chg, &b2);
	chg_bc11_done(chg);

	if (dcd)
		type = a1 ? 5 : 3;      /* APPLE_2_1A / NONSTANDARD */
	else if (a2)
		type = b2 ? 4 : 2;      /* STANDARD_CHARGER / CHARGING_HOST */
	else
		type = 1;               /* STANDARD_HOST (SDP) */

	dev_info(chg->dev, "BC1.1 DCD=%u A1=%u A2=%u B2=%u type=%d\n",
		 dcd, a1, a2, b2, type);
	return type;
}

static int chg_baton_present(struct mt6328_chg *chg, bool *present)
{
	unsigned int val, bat;

	if (regmap_read(chg->map, MT6328_CHR_CON7, &val))
		return -EIO;

	if (val & MT6328_BATON_TDET_EN) {
		regmap_update_bits(chg->map, MT6328_CHR_CON7,
				   MT6328_BATON_TDET_EN, MT6328_BATON_TDET_EN);
		regmap_update_bits(chg->map, MT6328_CHR_CON7, BIT(0), BIT(0));
		if (regmap_read(chg->map, MT6328_CHR_CON41, &bat))
			return -EIO;
		*present = !(bat & MT6328_BATON_UNDET);
	} else {
		/* vendor charging_get_battery_status(): KAL_FALSE */
		*present = true;
	}
	return 0;
}

static int chg_read_adc(struct mt6328_chg *chg, u32 *batsns, u32 *isense)
{
	u32 v0 = 0, v1 = 0;
	int i, ret;

	mutex_lock(&chg->adc_lock);

	regmap_update_bits(chg->map, MT6328_AUXADC_CON0, BIT(15), BIT(15));
	regmap_update_bits(chg->map, MT6328_AUXADC_CON12, BIT(7), BIT(7));
	regmap_update_bits(chg->map, MT6328_TOP_CLKSQ, BIT(8), BIT(8));

	regmap_write(chg->map, MT6328_AUXADC_RQST0_SET, 0x3);

	for (i = 0; i < 20; i++) {
		udelay(2000);
		ret = regmap_read(chg->map, MT6328_AUXADC_ADC23, &v0);
		ret |= regmap_read(chg->map, MT6328_AUXADC_ADC25, &v1);
		if (!ret && (v0 & MT6328_AUXADC_RDY) && (v1 & MT6328_AUXADC_RDY))
			break;
	}

	mutex_unlock(&chg->adc_lock);

	if (i == 20)
		return -ETIMEDOUT;

	*batsns = v0 & 0x7fff;
	*isense = v1 & 0x7fff;
	return 0;
}

static int chg_read_vbat_mv(struct mt6328_chg *chg, int *mv)
{
	u32 batsns, isense;
	int ret;

	ret = chg_read_adc(chg, &batsns, &isense);
	if (ret)
		return ret;

	/* BATSNS is 1/3 divided, 1.8V reference, 15-bit. */
	*mv = (batsns * 3 * 1800) / 32768;
	return 0;
}

static int chg_adc_show(struct seq_file *s, void *unused)
{
	struct mt6328_chg *chg = s->private;
	u32 batsns, isense;

	if (chg_read_adc(chg, &batsns, &isense))
		return -EIO;

	seq_printf(s, "batsns %u %dmV\n", batsns, (int)(batsns * 5400 / 32768));
	seq_printf(s, "isense %u %dmV\n", isense, (int)(isense * 5400 / 32768));
	seq_printf(s, "diff   %d\n", (int)isense - (int)batsns);
	return 0;
}

static int chg_adc_open(struct inode *inode, struct file *file)
{
	return single_open(file, chg_adc_show, inode->i_private);
}

static const struct file_operations chg_adc_fops = {
	.owner = THIS_MODULE,
	.open = chg_adc_open,
	.read = seq_read,
	.llseek = seq_lseek,
	.release = single_release,
};

static int chg_get_property(struct power_supply *psy,
			    enum power_supply_property psp,
			    union power_supply_propval *val)
{
	struct mt6328_chg *chg = power_supply_get_drvdata(psy);
	unsigned int v;
	bool present;
	int ret;

	ret = regmap_read(chg->map, MT6328_CHR_CON0, &v);
	if (ret)
		return ret;
	ret = chg_baton_present(chg, &present);
	if (ret)
		return ret;

	switch (psp) {
	case POWER_SUPPLY_PROP_ONLINE:
		val->intval = !!(v & MT6328_CHR_DET);
		break;
	case POWER_SUPPLY_PROP_PRESENT:
		val->intval = present;
		break;
	case POWER_SUPPLY_PROP_VOLTAGE_NOW: {
		int mv;

		if (chg_read_vbat_mv(chg, &mv))
			return -EIO;
		val->intval = mv * 1000;
		break;
	}
	case POWER_SUPPLY_PROP_STATUS:
		if (chg->full)
			val->intval = POWER_SUPPLY_STATUS_FULL;
		else if (!(v & MT6328_CHR_DET))
			val->intval = POWER_SUPPLY_STATUS_DISCHARGING;
		else if (!present || !(v & MT6328_CHR_EN))
			val->intval = POWER_SUPPLY_STATUS_NOT_CHARGING;
		else
			val->intval = POWER_SUPPLY_STATUS_CHARGING;
		break;
	default:
		return -EINVAL;
	}
	return 0;
}

static enum power_supply_property usb_props[] = {
	POWER_SUPPLY_PROP_ONLINE,
	POWER_SUPPLY_PROP_PRESENT,
	POWER_SUPPLY_PROP_STATUS,
};

static enum power_supply_property bat_props[] = {
	POWER_SUPPLY_PROP_PRESENT,
	POWER_SUPPLY_PROP_STATUS,
	POWER_SUPPLY_PROP_VOLTAGE_NOW,
};

static const struct power_supply_desc usb_desc = {
	.name = "mt6328-usb",
	.type = POWER_SUPPLY_TYPE_USB,
	.properties = usb_props,
	.num_properties = ARRAY_SIZE(usb_props),
	.get_property = chg_get_property,
};

static const struct power_supply_desc bat_desc = {
	.name = "mt6328-battery",
	.type = POWER_SUPPLY_TYPE_BATTERY,
	.properties = bat_props,
	.num_properties = ARRAY_SIZE(bat_props),
	.get_property = chg_get_property,
};

static int chg_reg_show(struct seq_file *s, void *unused)
{
	struct mt6328_chg *chg = s->private;
	unsigned int addr, val;

	for (addr = MT6328_CHR_CON0; addr <= 0x0fa0; addr += 2) {
		if (regmap_read(chg->map, addr, &val))
			continue;
		seq_printf(s, "0x%04x = 0x%04x\n", addr, val);
	}
	return 0;
}

static int chg_reg_open(struct inode *inode, struct file *file)
{
	return single_open(file, chg_reg_show, inode->i_private);
}

static ssize_t chg_reg_write(struct file *file, const char __user *buf,
			     size_t count, loff_t *ppos)
{
	struct seq_file *s = file->private_data;
	struct mt6328_chg *chg = s->private;
	char cmd[32];
	unsigned int addr, val;

	if (count >= sizeof(cmd))
		return -EINVAL;
	if (copy_from_user(cmd, buf, count))
		return -EFAULT;
	cmd[count] = 0;
	if (sscanf(cmd, "%x %x", &addr, &val) == 2) {
		regmap_write(chg->map, addr, val);
		return count;
	}
	if (sscanf(cmd, "%x", &addr) == 1) {
		if (!regmap_read(chg->map, addr, &val))
			dev_info(chg->dev, "reg 0x%04x = 0x%04x\n",
				 addr, val);
		return count;
	}
	return -EINVAL;
}

static const struct file_operations chg_reg_fops = {
	.owner = THIS_MODULE,
	.open = chg_reg_open,
	.read = seq_read,
	.llseek = seq_lseek,
	.release = single_release,
	.write = chg_reg_write,
};

/* vendor charging_reset_watch_dog_timer(): TD/WR/INT_EN/EN/FLAG_WR */
static void chg_wdt_kick(struct mt6328_chg *chg)
{
	regmap_update_bits(chg->map, MT6328_CHR_CON13, 0xf, 3);
	regmap_update_bits(chg->map, MT6328_CHR_CON13,
			   MT6328_CHRWDT_WR, MT6328_CHRWDT_WR);
	regmap_update_bits(chg->map, MT6328_CHR_CON15,
			   MT6328_CHRWDT_INT_EN, MT6328_CHRWDT_INT_EN);
	regmap_update_bits(chg->map, MT6328_CHR_CON13, BIT(4), BIT(4));
	regmap_update_bits(chg->map, MT6328_CHR_CON15,
			   MT6328_CHRWDT_FLAG_WR, MT6328_CHRWDT_FLAG_WR);
}

static void chg_wdt_work(struct work_struct *work)
{
	struct mt6328_chg *chg = container_of(to_delayed_work(work),
					      struct mt6328_chg, wdt_work);

	chg_wdt_kick(chg);
	schedule_delayed_work(&chg->wdt_work, 1 * HZ);
}

static void chg_hw_init(struct mt6328_chg *chg)
{
	struct regmap *m = chg->map;

	/* vendor charging_hw_init() starts with the watchdog setup and
	 * clears any latched CHRWDT flag; otherwise CHR_EN/CSDAC_EN stay 0.
	 */
	chg_wdt_kick(chg);

	regmap_update_bits(m, MT6328_CHR_CON25, MT6328_VCDT_MODE, 0);
	regmap_update_bits(m, MT6328_CHR_CON0, BIT(0), BIT(0));

	/* Force leave USBDL mode, restart BC1.1 detection. */
	regmap_update_bits(m, MT6328_CHR_CON16, BIT(3), 0);
	regmap_update_bits(m, MT6328_CHR_CON16, BIT(2), BIT(2));
	regmap_update_bits(m, MT6328_CHR_CON20, BIT(0), BIT(0));
	regmap_update_bits(m, MT6328_CHR_CON20, BIT(1), BIT(1));

	regmap_update_bits(m, MT6328_CHR_CON25, MT6328_CSDAC_MODE,
			   MT6328_CSDAC_MODE);
	regmap_update_bits(m, MT6328_CHR_CON6, BIT(0), BIT(0));
	regmap_update_bits(m, MT6328_CHR_CON6, 0x7 << 1,
			   (vbat_ov_vth & 0x7) << 1);

	/* vendor BATON: TDET_EN (bit2) + BATON_EN (bit0).
	 * bit8 (RG_BATON_TDET_EN) is a separate field, not used by BSP.
	 */
	regmap_update_bits(m, MT6328_CHR_CON7, BIT(2), BIT(2));
	regmap_update_bits(m, MT6328_CHR_CON7, BIT(0), BIT(0));
	regmap_update_bits(m, MT6328_CHR_CON7, BIT(8), BIT(8));
	regmap_update_bits(m, MT6328_BATON_CON0, BIT(0), 0);

	regmap_update_bits(m, MT6328_CHR_CON25, MT6328_ULC_DET_EN,
			   MT6328_ULC_DET_EN);
	regmap_update_bits(m, MT6328_CHR_CON24, 0x3f, 1);
	/* LK/preloader: CS_VTH = 0xC (450mA) */
	regmap_update_bits(m, MT6328_CHR_CON4, 0xf, 0xc);

	/* charging_enable() sequence. */
	regmap_update_bits(m, MT6328_CHR_CON23, 0x7, 4);
	regmap_update_bits(m, MT6328_CHR_CON23, 0x7 << 4, 1 << 4);
	regmap_update_bits(m, MT6328_CHR_CON22, 0x7, 1);
	regmap_update_bits(m, MT6328_CHR_CON22, 0x7 << 4, 2 << 4);
	regmap_update_bits(m, MT6328_CHR_CON2, BIT(3), BIT(3));
	regmap_update_bits(m, MT6328_CHR_CON25, MT6328_HWCV_EN,
			   MT6328_HWCV_EN);
	regmap_update_bits(m, MT6328_CHR_CON2, BIT(1), BIT(1));
	regmap_update_bits(m, MT6328_CHR_CON0, MT6328_CSDAC_EN,
			   MT6328_CSDAC_EN);
	regmap_update_bits(m, MT6328_CHR_CON10, BIT(4), BIT(4));
}

/* BC1.1 detection restarts in chg_hw_init(); the PMIC clears CHR_EN while
 * detection runs, so enable charging a bit later and retry until it sticks.
 */
static void chg_enable_work(struct work_struct *work)
{
	struct mt6328_chg *chg = container_of(to_delayed_work(work),
					      struct mt6328_chg, enable_work);
	unsigned int v = 0;
	int i;

	for (i = 0; i < 10; i++) {
		chg_wdt_kick(chg);
		regmap_update_bits(chg->map, MT6328_CHR_CON4, 0xf, 0xc);
		regmap_update_bits(chg->map, MT6328_CHR_CON0,
				   MT6328_CSDAC_EN, MT6328_CSDAC_EN);
		regmap_update_bits(chg->map, MT6328_CHR_CON0,
				   MT6328_CHR_EN, MT6328_CHR_EN);
		regmap_update_bits(chg->map, MT6328_CHR_CON25,
				   MT6328_CSDAC_MODE, MT6328_CSDAC_MODE);
		regmap_update_bits(chg->map, MT6328_CHR_CON0,
				   MT6328_CSDAC_EN, MT6328_CSDAC_EN);
		if (!regmap_read(chg->map, MT6328_CHR_CON0, &v) &&
		    (v & MT6328_CHR_EN)) {
			if (chg->chg_en)
				gpiod_set_value(chg->chg_en, 1);  /* assert enable (DT active-low -> raw low) */
			dev_info(chg->dev, "charging enabled (CHR_CON0=0x%x)\n", v);
			return;
		}
		msleep(200);
	}
	dev_warn(chg->dev, "charging enable failed, CHR_CON0=0x%x\n", v);
}

static void chg_maint_work(struct work_struct *work)
{
	struct mt6328_chg *chg = container_of(to_delayed_work(work),
					      struct mt6328_chg, maint_work);
	unsigned int v;
	int mv = -1;

	chg_wdt_kick(chg);

	/* Software charge-voltage limit: cut the external charger when the
	 * battery exceeds the limit, re-enable after hysteresis.
	 */
	if (!chg_read_vbat_mv(chg, &mv)) {
		if (!chg->full && chg->v_limit_mv > 0 &&
		    mv >= chg->v_limit_mv) {
			if (chg->chg_en)
				gpiod_set_value(chg->chg_en, 0);
			chg->full = true;
			dev_info(chg->dev,
				 "charge limit %d mV reached (%d mV), charger off\n",
				 chg->v_limit_mv, mv);
		} else if (chg->full &&
			   mv < chg->v_limit_mv - chg->v_hyst_mv) {
			if (chg->chg_en)
				gpiod_set_value(chg->chg_en, 1);
			chg->full = false;
			dev_info(chg->dev,
				 "battery %d mV, charger re-enabled\n", mv);
		}
	}

	/* Only re-enable PMIC CHR_EN when the battery is clearly low.
	 * Never fight a PMIC termination/OV while at the limit.
	 */
	if (!chg->full && mv >= 0 && mv < 4100 &&
	    !regmap_read(chg->map, MT6328_CHR_CON0, &v) &&
	    (v & MT6328_CHR_DET) && !(v & MT6328_CHR_EN)) {
		dev_info(chg->dev, "re-enable charging (CHR_CON0=0x%x, %d mV)\n",
			 v, mv);
		regmap_update_bits(chg->map, MT6328_CHR_CON4, 0xf, 0xc);
		regmap_update_bits(chg->map, MT6328_CHR_CON0,
				   MT6328_CSDAC_EN, MT6328_CSDAC_EN);
		regmap_update_bits(chg->map, MT6328_CHR_CON0,
				   MT6328_CHR_EN, MT6328_CHR_EN);
		regmap_update_bits(chg->map, MT6328_CHR_CON25,
				   MT6328_CSDAC_MODE, MT6328_CSDAC_MODE);
		regmap_update_bits(chg->map, MT6328_CHR_CON0,
				   MT6328_CSDAC_EN, MT6328_CSDAC_EN);
	}
	schedule_delayed_work(&chg->maint_work, 5 * HZ);
}

static int chg_probe(struct platform_device *pdev)
{
	struct device *dev = &pdev->dev;
	struct mt6328_chg *chg;
	struct mt6397_chip *chip;
	struct power_supply_config cfg = { };
	unsigned int v;
	u32 uv;

	/* The MFD cell is always created; honour the board DTS status. */
	if (dev->of_node && !of_device_is_available(dev->of_node))
		return -ENODEV;

	chg = devm_kzalloc(dev, sizeof(*chg), GFP_KERNEL);
	if (!chg)
		return -ENOMEM;
	chg->dev = dev;
	mutex_init(&chg->adc_lock);
	chg->v_limit_mv = chg_limit_mv;
	chg->v_hyst_mv = chg_hyst_mv;
	if (!of_property_read_u32(dev->of_node,
				  "mediatek,charge-voltage-limit-microvolt", &uv))
		chg->v_limit_mv = uv / 1000;
	else if (!of_property_read_u32(dev->of_node,
				       "constant-charge-voltage-max-microvolt", &uv))
		chg->v_limit_mv = uv / 1000;
	if (!of_property_read_u32(dev->of_node,
				  "mediatek,charge-voltage-hysteresis-microvolt", &uv))
		chg->v_hyst_mv = uv / 1000;
	if (chg->v_limit_mv < 3000 || chg->v_limit_mv > 4600)
		chg->v_limit_mv = 4400;
	dev_info(dev, "charge limit %d mV (hyst %d mV)\n",
		 chg->v_limit_mv, chg->v_hyst_mv);
	chip = dev_get_drvdata(dev->parent);
	chg->map = chip ? chip->regmap : NULL;
	if (!chg->map) {
		dev_err(dev, "no parent regmap\n");
		return -ENODEV;
	}

	/* External charger enable pin: DT names it and its active level */
	chg->chg_en = devm_gpiod_get_optional(dev, "charging-enable",
					     GPIOD_OUT_LOW);
	if (IS_ERR(chg->chg_en))
		dev_warn(dev, "charging-enable-gpios invalid: %ld\n",
			 PTR_ERR(chg->chg_en));
	else if (!chg->chg_en)
		dev_info(dev, "no charging-enable-gpios; external charger not controlled\n");

	/* vendor pmic_auxadc_init(): AVG_NUM_LARGE=6, SMALL=2, SEL=0x83 */
	regmap_update_bits(chg->map, MT6328_AUXADC_CON1, 0x3f, (6 << 3) | 2);
	regmap_update_bits(chg->map, MT6328_AUXADC_CON2, 0xfff, 0x83);
	regmap_update_bits(chg->map, MT6328_AUXADC_CON12, BIT(7), BIT(7));

	cfg.drv_data = chg;
	cfg.fwnode = dev_of_node(dev) ? of_fwnode_handle(dev_of_node(dev)) : NULL;

	chg->usb = devm_power_supply_register(dev, &usb_desc, &cfg);
	if (IS_ERR(chg->usb))
		return PTR_ERR(chg->usb);

	cfg.fwnode = NULL;
	chg->bat = devm_power_supply_register(dev, &bat_desc, &cfg);
	if (IS_ERR(chg->bat))
		return PTR_ERR(chg->bat);

	/* Enable charging if VBUS is present. */
	INIT_DELAYED_WORK(&chg->wdt_work, chg_wdt_work);
	INIT_DELAYED_WORK(&chg->enable_work, chg_enable_work);
	INIT_DELAYED_WORK(&chg->maint_work, chg_maint_work);
	if (!regmap_read(chg->map, MT6328_CHR_CON0, &v) && (v & MT6328_CHR_DET)) {
		chg_bc11_detect(chg);
		chg_hw_init(chg);
		schedule_delayed_work(&chg->wdt_work, 1 * HZ);
		schedule_delayed_work(&chg->enable_work, msecs_to_jiffies(500));
		schedule_delayed_work(&chg->maint_work, 10 * HZ);
	}
	regmap_read(chg->map, MT6328_CHR_CON0, &v);

	chg->dbg = debugfs_create_dir("mt6328-charger", NULL);
	debugfs_create_file("regs", 0600, chg->dbg, chg, &chg_reg_fops);
	debugfs_create_file("adc", 0444, chg->dbg, chg, &chg_adc_fops);
	platform_set_drvdata(pdev, chg);
	dev_info(dev, "registered charger (CHR_CON0 after=0x%x)\n", v);
	return 0;
}

static void chg_remove(struct platform_device *pdev)
{
	struct mt6328_chg *chg = platform_get_drvdata(pdev);

	if (chg->chg_en)
		gpiod_set_value(chg->chg_en, 0);          /* deassert enable */
	cancel_delayed_work_sync(&chg->enable_work);
	cancel_delayed_work_sync(&chg->maint_work);
	cancel_delayed_work_sync(&chg->wdt_work);
	debugfs_remove_recursive(chg->dbg);
}

static const struct of_device_id chg_of_match[] = {
	{ .compatible = "mediatek,mt6328-charger" },
	{ }
};
MODULE_DEVICE_TABLE(of, chg_of_match);

static struct platform_driver chg_driver = {
	.probe = chg_probe,
	.remove = chg_remove,
	.driver = {
		.name = "mt6328-charger",
		.of_match_table = chg_of_match,
	},
};
module_platform_driver(chg_driver);

MODULE_LICENSE("GPL");
MODULE_DESCRIPTION("MT6328 PMIC charger driver");
