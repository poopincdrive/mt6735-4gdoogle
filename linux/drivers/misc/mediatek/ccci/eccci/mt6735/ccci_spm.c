/* MT6735 SPM low-power hooks for the ECCCI modem driver.
 *
 * Ported from vendor drivers/misc/mediatek/base/power/spm_v1/mt_spm_sleep.c.
 *
 * SPM base (scpsys syscon, 0x10006000 on MT6735) is mapped once at module
 * init.  Offsets/bits match vendor mt6735/mt_spm.h + mt_spm_internal.h:
 *   AP_MD1SRC_REQ   : SPM_POWER_ON_VAL1 (0x014) bit17
 *   PCM_REG13_DATA  : 0x3b4
 *     R13_MD1_SRCLKENA bit3  (1 = MD awake, 0 = MD asleep)
 *     R13_MD1_APSRC_REQ bit4 (MD requests AP clock source)
 *     R13_AP_MD1SRC_ACK bit5 (SPM acknowledges AP source request)
 */
#include <linux/module.h>
#include <linux/types.h>
#include <linux/io.h>
#include <linux/bitops.h>
#include <linux/of.h>
#include <linux/of_address.h>
#include <linux/spinlock.h>
#include <linux/delay.h>
#include <mt_spm_sleep.h>
#include "ccci_shim.h"

#define CCCI_SPM_POWER_ON_VAL1		0x014
#define CCCI_SPM_PCM_REG13_DATA		0x3b4
#define CCCI_SPM_AP_MD1SRC_REQ		BIT(17)
#define CCCI_R13_MD1_SRCLKENA		BIT(3)
#define CCCI_R13_MD1_APSRC_REQ		BIT(4)
#define CCCI_R13_AP_MD1SRC_ACK		BIT(5)

static void __iomem *ccci_spm_base;
static DEFINE_SPINLOCK(ccci_spm_lock);
static int ccci_ap_mdsrc_req_cnt;

int ccci_spm_hw_init(void)
{
	struct device_node *np;
	void __iomem *base;

	np = of_find_compatible_node(NULL, NULL, "mediatek,mt6735-scpsys");
	if (!np) {
		pr_warn("ccci: SPM node (mediatek,mt6735-scpsys) not found, low-power hooks disabled\n");
		return -ENODEV;
	}
	base = of_iomap(np, 0);
	of_node_put(np);
	if (!base) {
		pr_warn("ccci: failed to map SPM base, low-power hooks disabled\n");
		return -ENOMEM;
	}
	ccci_spm_base = base;
	ccci_ap_mdsrc_req_cnt = 0;
	pr_info("ccci: SPM low-power hooks ready (PCM_REG13_DATA=0x%08x)\n",
		readl(ccci_spm_base + CCCI_SPM_PCM_REG13_DATA));
	return 0;
}

void ccci_spm_hw_exit(void)
{
	unsigned long flags;

	spin_lock_irqsave(&ccci_spm_lock, flags);
	if (ccci_spm_base && ccci_ap_mdsrc_req_cnt > 0) {
		writel(readl(ccci_spm_base + CCCI_SPM_POWER_ON_VAL1) & ~CCCI_SPM_AP_MD1SRC_REQ,
		       ccci_spm_base + CCCI_SPM_POWER_ON_VAL1);
		ccci_ap_mdsrc_req_cnt = 0;
	}
	spin_unlock_irqrestore(&ccci_spm_lock, flags);
	if (ccci_spm_base) {
		iounmap(ccci_spm_base);
		ccci_spm_base = NULL;
	}
}

u32 ccci_spm_get_pcm_r13(void)
{
	if (!ccci_spm_base)
		return 0;
	return readl(ccci_spm_base + CCCI_SPM_PCM_REG13_DATA);
}

int ccci_spm_get_mdsrc_cnt(void)
{
	return ccci_ap_mdsrc_req_cnt;
}

void spm_ap_mdsrc_req(u8 set)
{
	unsigned long flags;
	u32 i = 0;
	u32 md_sleep = 0;
	u32 r13;

	if (!ccci_spm_base)
		return;

	if (set) {
		spin_lock_irqsave(&ccci_spm_lock, flags);
		if (ccci_ap_mdsrc_req_cnt < 0xffff)
			ccci_ap_mdsrc_req_cnt++;
		writel(readl(ccci_spm_base + CCCI_SPM_POWER_ON_VAL1) | CCCI_SPM_AP_MD1SRC_REQ,
		       ccci_spm_base + CCCI_SPM_POWER_ON_VAL1);
		spin_unlock_irqrestore(&ccci_spm_lock, flags);

		/* MD is asleep: wait 26M settling time (3ms), same as vendor. */
		if (!(readl(ccci_spm_base + CCCI_SPM_PCM_REG13_DATA) & CCCI_R13_MD1_APSRC_REQ)) {
			md_sleep = 1;
			mdelay(3);
		}
		/* Poll AP_MD1SRC_ACK for at most ~10ms (vendor: 10 x 1ms). */
		while (!(readl(ccci_spm_base + CCCI_SPM_PCM_REG13_DATA) & CCCI_R13_AP_MD1SRC_ACK)) {
			if (i++ < 10) {
				mdelay(1);
			} else {
				r13 = readl(ccci_spm_base + CCCI_SPM_PCM_REG13_DATA);
				pr_warn("ccci: spm_ap_mdsrc_req ack timeout (md_sleep=%u r13=0x%08x)\n",
					md_sleep, r13);
				break;
			}
		}
	} else {
		spin_lock_irqsave(&ccci_spm_lock, flags);
		if (ccci_ap_mdsrc_req_cnt > 0)
			ccci_ap_mdsrc_req_cnt--;
		if (ccci_ap_mdsrc_req_cnt == 0)
			writel(readl(ccci_spm_base + CCCI_SPM_POWER_ON_VAL1) & ~CCCI_SPM_AP_MD1SRC_REQ,
			       ccci_spm_base + CCCI_SPM_POWER_ON_VAL1);
		spin_unlock_irqrestore(&ccci_spm_lock, flags);
	}
}
EXPORT_SYMBOL(spm_ap_mdsrc_req);

bool spm_is_md1_sleep(void)
{
	u32 r13;

	if (!ccci_spm_base)
		return true;
	r13 = readl(ccci_spm_base + CCCI_SPM_PCM_REG13_DATA);
	return !(r13 & CCCI_R13_MD1_SRCLKENA);
}
EXPORT_SYMBOL(spm_is_md1_sleep);
