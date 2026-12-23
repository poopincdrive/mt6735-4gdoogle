#ifndef _MTK_AEE_SHIM_H_
#define _MTK_AEE_SHIM_H_

void aee_kernel_warning_api(const char *file, const int line, const int db_opt,
			    const char *module, const char *msg, ...);
void aee_kernel_dal_api(const char *file, const int line, const char *msg);
void aed_combo_exception_api(const int *log, int log_size, const int *phy,
			     int phy_size, const char *detail, const int db_opt);

#endif /* _MTK_AEE_SHIM_H_ */
