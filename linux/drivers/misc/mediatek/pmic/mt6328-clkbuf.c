// SPDX-License-Identifier: GPL-2.0
/*
 * MT6328 CLK_BUF (26M clock buffers) driver.
 *
 * Exposes the four PMIC clock buffers as CCF clocks:
 *   0 = BB/MD, 1 = CONN (BT/WiFi/GPS), 2 = NFC, 3 = AUDIO
 *
 * SW buffers are programmed through the SPM AP-BSI generator; HW buffers
 * through the SPM MDBSI request register.  The board's clkbuf-config
 * property selects the mode per buffer (1 = SW, 2 = HW).
 */
#include <linux/module.h>
#include <linux/platform_device.h>
#include <linux/of.h>
#include <linux/io.h>
#include <linux/clk-provider.h>
#include <linux/mutex.h>
#include <linux/delay.h>
#include <linux/debugfs.h>
#include <linux/seq_file.h>
#include <linux/slab.h>
#include <linux/bitops.h>

#define CLKBUF_NUM	4

/* SPM registers (MT6735 SPM base 0x10006000) */
#define SPM_POWER_ON_VAL1	0x014
#define SPM_MDBSI_CON		0x614
#define SPM_PWR_STATUS		0x60c
#define SPM_PWR_STATUS_2ND	0x610
#define SPM_PCM_REG13_DATA	0x3b4
#define SPM_BSI_GEN		0x620
#define SPM_BSI_EN		0x624
#define SPM_BSI_CLK		0x628
#define SPM_BSI_D0		0x62c
#define SPM_BSI_D1		0x630
#define SPM_BSI_D2		0x634
#define SPM_MD_PWR		BIT(0)
#define R13_MD1_APSRC_REQ	BIT(4)
#define R13_AP_MD1SRC_ACK	BIT(5)

struct mt6328_clkbuf;

struct clkbuf_hw {
	struct clk_hw hw;
	struct mt6328_clkbuf *cb;
	int id;
};

struct mt6328_clkbuf {
	struct device *dev;
	void __iomem *spm;
	struct mutex lock;
	u32 cfg[CLKBUF_NUM];
	u32 enabled;
	struct clkbuf_hw clks[CLKBUF_NUM];
	struct clk_hw_onecell_data *clk_data;
	struct dentry *debugfs_dir;
};

static struct mt6328_clkbuf *g_clkbuf;

static char *clkbuf_cfg;
module_param(clkbuf_cfg, charp, 0444);
MODULE_PARM_DESC(clkbuf_cfg, "override config, e.g. 2,1,1,1 (1=SW 2=HW)");

static const char * const clkbuf_names[CLKBUF_NUM] = {
	"clkbuf_bb_md", "clkbuf_conn", "clkbuf_nfc", "clkbuf_audio"
};

static void clkbuf_mdbsi_write(struct mt6328_clkbuf *cb, u8 settings)
{
	u32 v;
	int i;

	/* vendor spm_ap_mdsrc_req(1) */
	writel(readl(cb->spm + SPM_POWER_ON_VAL1) | BIT(17),
	       cb->spm + SPM_POWER_ON_VAL1);

	/* If MD is not requesting AP src, wait 26M settling time (3ms). */
	if (!(readl(cb->spm + SPM_PCM_REG13_DATA) & R13_MD1_APSRC_REQ))
		mdelay(3);

	for (i = 0; i < 10; i++) {
		if (readl(cb->spm + SPM_PCM_REG13_DATA) & R13_AP_MD1SRC_ACK)
			break;
		mdelay(1);
	}

	v = readl(cb->spm + SPM_MDBSI_CON) & ~0x7u;
	v |= settings & 0x7u;
	writel(v, cb->spm + SPM_MDBSI_CON);
	udelay(2);

	/* vendor spm_ap_mdsrc_req(0) */
	writel(readl(cb->spm + SPM_POWER_ON_VAL1) & ~BIT(17),
	       cb->spm + SPM_POWER_ON_VAL1);
}

static void clkbuf_bsi_write(struct mt6328_clkbuf *cb, u8 settings)
{
	u32 cfg[5] = { 0x20000000, 0, 0, 0, 0 };
	u32 cw, data;
	int i, bit = 29;

	data = (0x01E8F & ~(0x7 << 4)) | ((settings & 0x7) << 4);
	cw = ((252 & 0xFF) << 20) | (data & 0xFFFFF);

	for (i = 29; i >= 0; i -= 3) {
		int d0 = (cw >> (i - 2)) & 1;
		int d1 = (cw >> (i - 1)) & 1;
		int d2 = (cw >> i) & 1;

		bit--;
		cfg[0] |= 1u << bit;
		cfg[2] |= d0 << bit;
		cfg[3] |= d1 << bit;
		cfg[4] |= d2 << bit;

		bit--;
		cfg[0] |= 1u << bit;
		cfg[1] |= 1u << bit;
		cfg[2] |= d0 << bit;
		cfg[3] |= d1 << bit;
		cfg[4] |= d2 << bit;
	}
	bit--;
	cfg[0] |= 1u << bit;
	bit--;
	cfg[0] &= ~(1u << bit);

	writel(cfg[0], cb->spm + SPM_BSI_EN);
	writel(cfg[1], cb->spm + SPM_BSI_CLK);
	writel(cfg[2], cb->spm + SPM_BSI_D0);
	writel(cfg[3], cb->spm + SPM_BSI_D1);
	writel(cfg[4], cb->spm + SPM_BSI_D2);
	writel(readl(cb->spm + SPM_BSI_GEN) | 1u, cb->spm + SPM_BSI_GEN);
	while (readl(cb->spm + SPM_BSI_GEN) & 1u)
		cpu_relax();
}

static void clkbuf_apply(struct mt6328_clkbuf *cb)
{
	u8 settings = 0;
	bool sw_present = false;
	int i;

	/* AP only controls SW buffers; HW buffers are left to MD. */
	for (i = 1; i < CLKBUF_NUM; i++) {
		if (cb->cfg[i] != 1)
			continue;
		sw_present = true;
		if (cb->enabled & BIT(i))
			settings |= BIT(i - 1);
	}
	if (!sw_present)
		return;

	/* vendor: MD on -> MDBSI, MD off -> AP-BSI (one path, not both) */
	if ((readl(cb->spm + SPM_PWR_STATUS) & SPM_MD_PWR) &&
	    (readl(cb->spm + SPM_PWR_STATUS_2ND) & SPM_MD_PWR))
		clkbuf_mdbsi_write(cb, settings);
	else
		clkbuf_bsi_write(cb, settings);
}

static int clkbuf_enable(struct clk_hw *hw)
{
	struct clkbuf_hw *ch = container_of(hw, struct clkbuf_hw, hw);
	struct mt6328_clkbuf *cb = ch->cb;

	if (ch->id == 0)
		return 0;
	if (cb->cfg[ch->id] == 2) {
		dev_warn_once(cb->dev, "clkbuf%d is HW controlled, AP cannot enable it\n",
			      ch->id);
		return -EPERM;
	}
	mutex_lock(&cb->lock);
	cb->enabled |= BIT(ch->id);
	clkbuf_apply(cb);
	mutex_unlock(&cb->lock);
	return 0;
}

static void clkbuf_disable(struct clk_hw *hw)
{
	struct clkbuf_hw *ch = container_of(hw, struct clkbuf_hw, hw);
	struct mt6328_clkbuf *cb = ch->cb;

	if (ch->id == 0 || cb->cfg[ch->id] == 2)
		return;
	mutex_lock(&cb->lock);
	cb->enabled &= ~BIT(ch->id);
	clkbuf_apply(cb);
	mutex_unlock(&cb->lock);
}

static int clkbuf_is_enabled(struct clk_hw *hw)
{
	struct clkbuf_hw *ch = container_of(hw, struct clkbuf_hw, hw);
	struct mt6328_clkbuf *cb = ch->cb;

	if (ch->id == 0 || cb->cfg[ch->id] == 2)
		return 1;
	return !!(cb->enabled & BIT(ch->id));
}

static const struct clk_ops clkbuf_ops = {
	.enable = clkbuf_enable,
	.disable = clkbuf_disable,
	.is_enabled = clkbuf_is_enabled,
};

static int clkbuf_debug_show(struct seq_file *s, void *unused)
{
	struct mt6328_clkbuf *cb = s->private;

	seq_printf(s, "cfg:     %u %u %u %u (1=SW 2=HW)\n",
		   cb->cfg[0], cb->cfg[1], cb->cfg[2], cb->cfg[3]);
	seq_printf(s, "enabled: 0x%x\n", cb->enabled);
	seq_printf(s, "MDBSI_CON(0x614)=0x%08x\n",
		   readl(cb->spm + SPM_MDBSI_CON));
	seq_printf(s, "POWER_ON_VAL1(0x014)=0x%08x\n",
		   readl(cb->spm + SPM_POWER_ON_VAL1));
	seq_printf(s, "BSI_GEN(0x620)=0x%08x\n",
		   readl(cb->spm + SPM_BSI_GEN));
	return 0;
}

static int clkbuf_debug_open(struct inode *inode, struct file *file)
{
	return single_open(file, clkbuf_debug_show, inode->i_private);
}

static const struct file_operations clkbuf_debug_fops = {
	.owner = THIS_MODULE,
	.open = clkbuf_debug_open,
	.read = seq_read,
	.llseek = seq_lseek,
	.release = single_release,
};

static ssize_t clkbuf_test_write(struct file *file, const char __user *buf,
				  size_t count, loff_t *ppos)
{
	struct mt6328_clkbuf *cb = file_inode(file)->i_private;
	char cmd[32];
	int id, on;

	if (count >= sizeof(cmd))
		return -EINVAL;
	if (copy_from_user(cmd, buf, count))
		return -EFAULT;
	cmd[count] = 0;
	if (sscanf(cmd, "%d %d", &id, &on) != 2)
		return -EINVAL;
	if (id < 0 || id >= CLKBUF_NUM)
		return -EINVAL;

	if (on)
		clkbuf_enable(&cb->clks[id].hw);
	else
		clkbuf_disable(&cb->clks[id].hw);
	return count;
}

static const struct file_operations clkbuf_test_fops = {
	.owner = THIS_MODULE,
	.write = clkbuf_test_write,
};

int mt6328_clkbuf_get_swctrl_status(unsigned char status[CLKBUF_NUM]);
int mt6328_clkbuf_get_swctrl_status(unsigned char status[CLKBUF_NUM])
{
	struct mt6328_clkbuf *cb = g_clkbuf;
	int i;

	if (!cb)
		return -ENODEV;

	mutex_lock(&cb->lock);
	status[0] = 1;
	for (i = 1; i < CLKBUF_NUM; i++)
		status[i] = (cb->cfg[i] == 1 && (cb->enabled & BIT(i))) ? 1 : 0;
	mutex_unlock(&cb->lock);
	return 0;
}
EXPORT_SYMBOL_GPL(mt6328_clkbuf_get_swctrl_status);

static int clkbuf_probe(struct platform_device *pdev)
{
	struct device *dev = &pdev->dev;
	struct mt6328_clkbuf *cb;
	int i, ret;

	cb = devm_kzalloc(dev, sizeof(*cb), GFP_KERNEL);
	if (!cb)
		return -ENOMEM;
	cb->dev = dev;
	mutex_init(&cb->lock);

	for (i = 0; i < CLKBUF_NUM; i++)
		cb->cfg[i] = 1;
	of_property_read_u32_array(dev->of_node, "mediatek,clkbuf-config",
				   cb->cfg, CLKBUF_NUM);
	if (clkbuf_cfg) {
		unsigned int a, b, c, d;

		if (sscanf(clkbuf_cfg, "%u,%u,%u,%u", &a, &b, &c, &d) == 4) {
			cb->cfg[0] = a; cb->cfg[1] = b;
			cb->cfg[2] = c; cb->cfg[3] = d;
			dev_info(dev, "clkbuf config override %u %u %u %u\n",
				 a, b, c, d);
		}
	}

	cb->spm = devm_ioremap(dev, 0x10006000, 0x1000);
	if (!cb->spm)
		return -ENOMEM;

	cb->clk_data = devm_kzalloc(dev,
				    struct_size(cb->clk_data, hws, CLKBUF_NUM),
				    GFP_KERNEL);
	if (!cb->clk_data)
		return -ENOMEM;

	for (i = 0; i < CLKBUF_NUM; i++) {
		struct clk_init_data init = {
			.name = clkbuf_names[i],
			.ops = &clkbuf_ops,
			.num_parents = 0,
		};

		cb->clks[i].cb = cb;
		cb->clks[i].id = i;
		cb->clks[i].hw.init = &init;
		ret = devm_clk_hw_register(dev, &cb->clks[i].hw);
		if (ret)
			return ret;
		cb->clk_data->hws[i] = &cb->clks[i].hw;
	}
	cb->clk_data->num = CLKBUF_NUM;

	ret = devm_of_clk_add_hw_provider(dev, of_clk_hw_onecell_get,
					  cb->clk_data);
	if (ret)
		return ret;

	platform_set_drvdata(pdev, cb);
	g_clkbuf = cb;
	cb->debugfs_dir = debugfs_create_dir("clkbuf", NULL);
	debugfs_create_file("state", 0444, cb->debugfs_dir, cb,
			    &clkbuf_debug_fops);
	debugfs_create_file("test", 0200, cb->debugfs_dir, cb,
			    &clkbuf_test_fops);
	dev_info(dev, "registered %d clkbuf clocks\n", CLKBUF_NUM);
	return 0;
}

static void clkbuf_remove(struct platform_device *pdev)
{
	struct mt6328_clkbuf *cb = platform_get_drvdata(pdev);

	if (g_clkbuf == cb)
		g_clkbuf = NULL;
	debugfs_remove_recursive(cb->debugfs_dir);
}

static const struct of_device_id clkbuf_of_match[] = {
	{ .compatible = "mediatek,mt6328-clkbuf" },
	{ }
};
MODULE_DEVICE_TABLE(of, clkbuf_of_match);

static struct platform_driver clkbuf_driver = {
	.probe = clkbuf_probe,
	.remove = clkbuf_remove,
	.driver = {
		.name = "mt6328-clkbuf",
		.of_match_table = clkbuf_of_match,
	},
};
module_platform_driver(clkbuf_driver);

MODULE_LICENSE("GPL");
MODULE_DESCRIPTION("MT6328 PMIC clock buffer (26M) driver");
