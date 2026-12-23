#include <linux/module.h>
#include <linux/of.h>
#include <linux/errno.h>

extern const unsigned char modem_dtbo_blob[];
extern const unsigned char modem_dtbo_blob_end[];

static int ovcs_id = -1;

static int __init modem_dtbo_init(void)
{
	struct device_node *np;
	int ret;
	size_t sz = (size_t)(modem_dtbo_blob_end - modem_dtbo_blob);

	/* Current mm01/ufi6735w base DTBs already describe the modem nodes. */
	np = of_find_node_by_path("/mdcldma@1000A000");
	if (np) {
		of_node_put(np);
		pr_info("modem_dtbo: base DTB already has modem nodes, skipping overlay\n");
		return 0;
	}

	ret = of_overlay_fdt_apply(modem_dtbo_blob, (u32)sz, &ovcs_id, NULL);
	if (ret) {
		pr_err("modem_dtbo: apply failed: %d\n", ret);
		return ret;
	}
	pr_info("modem_dtbo: applied %zu bytes, ovcs_id=%d\n", sz, ovcs_id);
	return 0;
}

static void __exit modem_dtbo_exit(void)
{
	if (ovcs_id >= 0) {
		of_overlay_remove(&ovcs_id);
		pr_info("modem_dtbo: removed\n");
	}
}

module_init(modem_dtbo_init);
module_exit(modem_dtbo_exit);
MODULE_LICENSE("GPL");
MODULE_DESCRIPTION("MT6735M modem (ECCCI/CLDMA) DT overlay loader");
MODULE_VERSION("0.1");
