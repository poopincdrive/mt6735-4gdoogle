#ifndef __CCCI_UTIL_LIB_MAIN_H__
#define __CCCI_UTIL_LIB_MAIN_H__

#include <linux/init.h>

struct file;
struct poll_table_struct;

extern char *ccci_get_ap_platform(void);
int __init ccci_util_init(void);
extern void ccci_util_exit(void);
extern int ccci_common_sysfs_init(void);
extern void ccci_common_sysfs_exit(void);
extern int ccci_util_fo_init(void);
extern void ccci_util_fo_exit(void);
extern void ccci_timer_for_md_init(void);
extern void ccci_sysfs_remove_modem(int md_id, void *kobj);
extern int ccci_log_write(const char *fmt, ...);
extern unsigned int ccci_log_poll(struct file *fp, struct poll_table_struct *poll);
extern void ccci_log_init(void);
extern void ccci_log_exit(void);
extern void update_ccci_port_ver(unsigned int new_ver);

#endif /* __CCCI_UTIL_LIB_MAIN_H__ */
