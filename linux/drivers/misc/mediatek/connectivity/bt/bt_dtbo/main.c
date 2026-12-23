#include <linux/module.h>
#include <linux/of.h>
#include <linux/errno.h>

extern const unsigned char btif_consys_dtbo[];
extern const unsigned char btif_consys_dtbo_end[];

static int ovcs_id = -1;

static int __init bt_dtbo_init(void)
{
	int ret;
	size_t sz = (size_t)(btif_consys_dtbo_end - btif_consys_dtbo);

	ret = of_overlay_fdt_apply(btif_consys_dtbo, (u32)sz, &ovcs_id, NULL);
	if (ret) {
		pr_err("bt_dtbo: apply failed: %d\n", ret);
		return ret;
	}
	pr_info("bt_dtbo: applied %zu bytes, ovcs_id=%d\n", sz, ovcs_id);
	return 0;
}

static void __exit bt_dtbo_exit(void)
{
	if (ovcs_id >= 0) {
		of_overlay_remove(&ovcs_id);
		pr_info("bt_dtbo: removed\n");
	}
}

module_init(bt_dtbo_init);
module_exit(bt_dtbo_exit);
MODULE_LICENSE("GPL");
MODULE_DESCRIPTION("MT6735 BTIF/CONSYS dtbo loader");
MODULE_VERSION("0.1");
