/* Minimal AEE stubs for the mainline port.  The vendor AEE/exception
 * framework is not present; log the message and continue. */
#include <linux/kernel.h>
#include <linux/module.h>
#include <linux/string.h>
#include <linux/stdarg.h>
#include "mtk_aee_shim.h"

void aee_kernel_warning_api(const char *file, const int line, const int db_opt,
			    const char *module, const char *msg, ...)
{
	va_list ap;
	char buf[256];

	va_start(ap, msg);
	vsnprintf(buf, sizeof(buf), msg ? msg : "", ap);
	va_end(ap);
	pr_warn("WMT-AEE %s:%d [%s] %s\n", file, line, module ? module : "", buf);
}

void aee_kernel_dal_api(const char *file, const int line, const char *msg)
{
	pr_warn("WMT-AEE-DAL %s:%d %s\n", file, line, msg ? msg : "");
}

void aed_combo_exception_api(const int *log, int log_size, const int *phy,
			     int phy_size, const char *detail, const int db_opt)
{
	pr_err("WMT-AEE-EXC %s (log=%d phy=%d)\n", detail ? detail : "", log_size, phy_size);
}
