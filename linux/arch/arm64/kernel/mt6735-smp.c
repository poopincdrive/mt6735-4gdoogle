// SPDX-License-Identifier: GPL-2.0-only
/*
 * MT6735 SMP bring-up.
 *
 * LK's PSCI v0.2 CPU_ON implementation acknowledges the request but does not
 * power on the per-core MTCMOS domain, so the secondary core never leaves
 * reset and the kernel waits 5 seconds per CPU at boot.  The vendor 4.9
 * kernel wraps the PSCI cpu_ops with spm_mtcmos_ctrl_cpu(STA_POWER_ON); this
 * file does the same from the mainline cpu_ops.
 *
 * The register sequence below is the one proven to work on this board from
 * userspace (see spm_on.c in the porting tree).
 */

#define pr_fmt(fmt) "mt6735-smp: " fmt

#include <linux/init.h>
#include <linux/io.h>
#include <linux/psci.h>
#include <linux/delay.h>
#include <linux/jiffies.h>
#include <uapi/linux/psci.h>

#include <asm/cpu_ops.h>
#include <asm/smp.h>
#include <asm/smp_plat.h>

#define SPM_BASE			0x10006000
#define SPM_POWERON_CONFIG_SET		0x000
#define SPM_CA7_CPU1_PWR_CON		0x218
#define SPM_CA7_CPU2_PWR_CON		0x21c
#define SPM_CA7_CPU3_PWR_CON		0x220
#define SPM_CA7_CPU1_L1_PDN		0x264
#define SPM_CA7_CPU2_L1_PDN		0x26c
#define SPM_CA7_CPU3_L1_PDN		0x274

#define SPM_PROJECT_CODE		0xb16

/* PWR_CON bits: RST_B 0, ISO 1, ON 2, ON_2ND 3, CLK_DIS 4, CKISO 5, ISOINT_B 6 */
#define PWR_START			0x36	/* CKISO | CLK_DIS | ON | ISO */
#define PWR_ON_2ND			(PWR_START | 0x08)
#define PWR_ISO_OFF			(PWR_ON_2ND & ~0x02)
#define PWR_SRAM_OUT			(PWR_ISO_OFF | 0x40)
#define PWR_CKISO_OFF			(PWR_SRAM_OUT & ~0x20)
#define PWR_CLK_ON			(PWR_CKISO_OFF & ~0x10)
#define PWR_RST_DEASSERT		(PWR_CLK_ON | 0x01)

static void __iomem *spm;

#ifdef CONFIG_HOTPLUG_CPU
/* CPU MTCMOS power-down sequence ported from vendor mt_spm_mtcmos.c */
#define SPM_PWR_STATUS			0x60c
#define SPM_PWR_STATUS_2ND		0x610
#define SPM_SLEEP_TIMER_STA		0x720
#define PD_PWR_RST_B			(1U << 0)
#define PD_PWR_ISO			(1U << 1)
#define PD_PWR_ON			(1U << 2)
#define PD_PWR_ON_2ND			(1U << 3)
#define PD_PWR_CLK_DIS			(1U << 4)
#define PD_SRAM_CKISO			(1U << 5)
#define PD_SRAM_ISOINT_B		(1U << 6)
#define PD_L1_PDN			(1U << 0)
#define PD_L1_PDN_ACK			(1U << 8)

struct mt6735_pd_cpu {
	u32 pwr_con;
	u32 l1_pdn;
	u32 pwr_mask;
	u32 wfi_mask;
};

static const struct mt6735_pd_cpu mt6735_pd_cpus[] = {
	[1] = { SPM_CA7_CPU1_PWR_CON, SPM_CA7_CPU1_L1_PDN, (1U << 12), (1U << 17) },
	[2] = { SPM_CA7_CPU2_PWR_CON, SPM_CA7_CPU2_L1_PDN, (1U << 11), (1U << 18) },
	[3] = { SPM_CA7_CPU3_PWR_CON, SPM_CA7_CPU3_L1_PDN, (1U << 10), (1U << 19) },
};

static bool mt6735_smp_wait_mask(void __iomem *reg, u32 mask, bool set,
				  unsigned int timeout_us)
{
	unsigned int i;

	for (i = 0; i < timeout_us / 10; i++) {
		if (!!(readl(reg) & mask) == set)
			return true;
		udelay(10);
	}
	return false;
}

static int mt6735_smp_cpu_power_off(unsigned int cpu)
{
	const struct mt6735_pd_cpu *c;
	void __iomem *pwr_con, *l1_pdn;
	u32 sta, sta2;

	if (!spm || cpu < 1 || cpu >= ARRAY_SIZE(mt6735_pd_cpus))
		return -EINVAL;
	c = &mt6735_pd_cpus[cpu];
	pwr_con = spm + c->pwr_con;
	l1_pdn = spm + c->l1_pdn;

	/* enable SPM register control (same write as vendor) */
	writel((SPM_PROJECT_CODE << 16) | 0x1, spm + SPM_POWERON_CONFIG_SET);

	if (!mt6735_smp_wait_mask(spm + SPM_SLEEP_TIMER_STA, c->wfi_mask,
				   true, 100000))
		pr_warn("CPU%u: STANDBYWFI not seen before powerdown\n", cpu);

	writel(readl(pwr_con) | PD_PWR_ISO, pwr_con);
	writel(readl(pwr_con) | PD_SRAM_CKISO, pwr_con);
	writel(readl(pwr_con) & ~PD_SRAM_ISOINT_B, pwr_con);
	writel(readl(l1_pdn) | PD_L1_PDN, l1_pdn);
	if (!mt6735_smp_wait_mask(l1_pdn, PD_L1_PDN_ACK, true, 20000))
		pr_warn("CPU%u: L1_PDN_ACK timeout\n", cpu);

	writel(readl(pwr_con) & ~PD_PWR_RST_B, pwr_con);
	writel(readl(pwr_con) | PD_PWR_CLK_DIS, pwr_con);
	writel(readl(pwr_con) & ~PD_PWR_ON, pwr_con);
	writel(readl(pwr_con) & ~PD_PWR_ON_2ND, pwr_con);

	if (!mt6735_smp_wait_mask(spm + SPM_PWR_STATUS, c->pwr_mask, false, 20000) ||
	    !mt6735_smp_wait_mask(spm + SPM_PWR_STATUS_2ND, c->pwr_mask, false, 20000))
		pr_warn("CPU%u: powerdown status timeout\n", cpu);

	sta = readl(spm + SPM_PWR_STATUS);
	sta2 = readl(spm + SPM_PWR_STATUS_2ND);
	pr_info("CPU%u powered down: pwr_con=0x%08x l1_pdn=0x%08x PWR_STATUS=0x%08x 2ND=0x%08x\n",
		cpu, readl(pwr_con), readl(l1_pdn), sta, sta2);
	return 0;
}

static int mt6735_smp_cpu_disable(unsigned int cpu)
{
	if (!psci_ops.cpu_off)
		return -EOPNOTSUPP;
	return 0;
}

static void mt6735_smp_cpu_die(unsigned int cpu)
{
	u32 state = PSCI_POWER_STATE_TYPE_POWER_DOWN <<
		    PSCI_0_2_POWER_STATE_TYPE_SHIFT;

	if (psci_ops.cpu_off)
		psci_ops.cpu_off(state);

	/* firmware returned without parking: stay in WFI for kill side */
	pr_warn("CPU%u: PSCI CPU_OFF returned, parking in WFI\n", cpu);
	dsb(sy);
	for (;;)
		wfi();
}

static int mt6735_smp_cpu_kill(unsigned int cpu)
{
	int ret = PSCI_0_2_AFFINITY_LEVEL_OFF;

	if (psci_ops.affinity_info) {
		unsigned long timeout = jiffies + msecs_to_jiffies(100);

		do {
			ret = psci_ops.affinity_info(cpu_logical_map(cpu), 0);
			if (ret == PSCI_0_2_AFFINITY_LEVEL_OFF)
				break;
			usleep_range(100, 500);
		} while (time_before(jiffies, timeout));
		if (ret != PSCI_0_2_AFFINITY_LEVEL_OFF)
			pr_warn("CPU%u: AFFINITY_INFO=%d before SPM powerdown\n", cpu, ret);
	} else {
		usleep_range(1000, 2000);
	}

	return mt6735_smp_cpu_power_off(cpu);
}
#endif /* CONFIG_HOTPLUG_CPU */

static int mt6735_smp_cpu_init(unsigned int cpu)
{
	return 0;
}

static int mt6735_smp_cpu_prepare(unsigned int cpu)
{
	if (!psci_ops.cpu_on) {
		pr_err("no cpu_on method, not booting CPU%d\n", cpu);
		return -ENODEV;
	}

	if (!spm) {
		spm = ioremap(SPM_BASE, 0x1000);
		if (!spm) {
			pr_err("failed to map SPM registers\n");
			return -ENOMEM;
		}
		/* Enable SPM register control, disabled again by LK on boot. */
		writel((SPM_PROJECT_CODE << 16) | 0x1,
		       spm + SPM_POWERON_CONFIG_SET);
	}

	return 0;
}

static void mt6735_spm_cpu_power_on(unsigned int cpu)
{
	void __iomem *pwr_con, *l1_pdn;

	switch (cpu) {
	case 1:
		pwr_con = spm + SPM_CA7_CPU1_PWR_CON;
		l1_pdn = spm + SPM_CA7_CPU1_L1_PDN;
		break;
	case 2:
		pwr_con = spm + SPM_CA7_CPU2_PWR_CON;
		l1_pdn = spm + SPM_CA7_CPU2_L1_PDN;
		break;
	case 3:
		pwr_con = spm + SPM_CA7_CPU3_PWR_CON;
		l1_pdn = spm + SPM_CA7_CPU3_L1_PDN;
		break;
	default:
		return;
	}

	writel(PWR_START, pwr_con);
	mdelay(10);
	writel(PWR_ON_2ND, pwr_con);
	mdelay(10);
	writel(PWR_ISO_OFF, pwr_con);
	writel(0x100, l1_pdn);
	mdelay(10);
	writel(PWR_SRAM_OUT, pwr_con);
	writel(PWR_CKISO_OFF, pwr_con);
	writel(PWR_CLK_ON, pwr_con);
	writel(PWR_RST_DEASSERT, pwr_con);
}

static int mt6735_smp_cpu_boot(unsigned int cpu)
{
	phys_addr_t pa_secondary_entry = __pa_symbol(secondary_entry);
	int err;

	err = psci_ops.cpu_on(cpu_logical_map(cpu), pa_secondary_entry);
	if (err && err != -EPERM)
		pr_warn("CPU%d: psci cpu_on returned %d, powering MTCMOS anyway\n",
			cpu, err);

	/*
	 * LK latches the entry point on the first CPU_ON and reports -EINVAL
	 * on later attempts, so the PSCI return value is not reliable here.
	 * Release the core from reset and let it enter the kernel; the frame
	 * work will wait up to 5s for it in the worst case, as before.
	 */
	mt6735_spm_cpu_power_on(cpu);

	return 0;
}

const struct cpu_operations mt6735_smp_ops = {
	.name		= "mediatek,mt6735-smp",
	.cpu_init	= mt6735_smp_cpu_init,
	.cpu_prepare	= mt6735_smp_cpu_prepare,
	.cpu_boot	= mt6735_smp_cpu_boot,
#ifdef CONFIG_HOTPLUG_CPU
	.cpu_disable	= mt6735_smp_cpu_disable,
	.cpu_die	= mt6735_smp_cpu_die,
	.cpu_kill	= mt6735_smp_cpu_kill,
#endif
};
