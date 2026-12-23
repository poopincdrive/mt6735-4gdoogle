#include <linux/module.h>
#include <linux/of.h>
#include <linux/errno.h>

extern const unsigned char wifi_dtbo_blob[];
extern const unsigned char wifi_dtbo_blob_end[];

static int ovcs_id = -1;

static int __init wifi_dtbo_init(void)
{
	int ret;
	size_t sz = (size_t)(wifi_dtbo_blob_end - wifi_dtbo_blob);

	ret = of_overlay_fdt_apply(wifi_dtbo_blob, (u32)sz, &ovcs_id, NULL);
	if (ret) {
		pr_err("wifi_dtbo: apply failed: %d\n", ret);
		return ret;
	}
	pr_info("wifi_dtbo: applied %zu bytes, ovcs_id=%d\n", sz, ovcs_id);
	return 0;
}

static void __exit wifi_dtbo_exit(void)
{
	if (ovcs_id >= 0) {
		of_overlay_remove(&ovcs_id);
		pr_info("wifi_dtbo: removed\n");
	}
}

module_init(wifi_dtbo_init);
module_exit(wifi_dtbo_exit);
MODULE_LICENSE("GPL");
MODULE_DESCRIPTION("MT6735 WiFi DT overlay loader");
