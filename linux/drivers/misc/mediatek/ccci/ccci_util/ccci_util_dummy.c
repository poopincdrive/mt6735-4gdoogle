#include <linux/module.h>
#include <linux/kernel.h>
#include <linux/types.h>
#include <mt-plat/mt_ccci_common.h>


int __weak switch_sim_mode(int id, char *buf, unsigned int len)
{
	pr_debug("[ccci/dummy] %s is not supported!\n", __func__);
	return 0;
}

unsigned int __weak get_sim_switch_type(void)
{
	pr_debug("[ccci/dummy] %s is not supported!\n", __func__);
	return 0;
}



unsigned int __weak mt_irq_get_pending(unsigned int irq)
{
	pr_debug("[ccci/dummy] %s is not supported!\n", __func__);
	return 0;
}


