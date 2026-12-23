/* Module entry for the combined MT6735M ECCCI (ccci.ko) module.
 * In the vendor BSP these were separate initcalls spread over built-in objects;
 * for the mainline in-tree port they are stitched into one module entry.
 */
#include <linux/module.h>
#include <linux/init.h>
#include <linux/kernel.h>
#include "ccci_shim.h"
#include "ccci_core.h"
#include "modem_cldma.h"
#include "ccci_util_lib_main.h"
#include "ccci_off.h"

static int __init ccci_module_init(void)
{
	int ret;

	/* Best effort: real MT6735 SPM hooks (sleep status / MDSRC request).
	 * Falls back to the previous benign behaviour if SPM node is absent. */
	ccci_spm_hw_init();

	ret = ccci_util_init();
	if (ret) {
		pr_err("ccci: util init failed (%d)\n", ret);
		return ret;
	}

	ret = ccci_init();
	if (ret) {
		pr_err("ccci: core init failed (%d)\n", ret);
		ccci_util_exit();
		return ret;
	}

	ret = modem_cd_init();
	if (ret) {
		pr_err("ccci: modem_cd init failed (%d)\n", ret);
		ccci_exit();
		ccci_util_exit();
		return ret;
	}

	ccci_off_init();

	return 0;
}

static void __exit ccci_module_exit(void)
{
	ccci_off_exit();
	modem_cd_exit();
	ccci_exit();
	ccci_util_exit();
	ccci_spm_hw_exit();
}

module_init(ccci_module_init);
module_exit(ccci_module_exit);

MODULE_AUTHOR("Xiao Wang <xiao.wang@mediatek.com>");
MODULE_DESCRIPTION("MT6735M CCCI/ECCCI modem driver (mainline 7.3 port)");
MODULE_LICENSE("GPL");
