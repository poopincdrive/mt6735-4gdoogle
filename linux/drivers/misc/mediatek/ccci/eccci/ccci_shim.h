/* Mainline shim helpers shared inside ccci.ko. */
#ifndef __CCCI_SHIM_H__
#define __CCCI_SHIM_H__

#include <linux/types.h>

/* Vendor platform helpers implemented in ccci_shim.c. */
phys_addr_t get_phys_offset(void);
phys_addr_t get_max_DRAM_size(void);
unsigned int pmic_read_interface(unsigned int RegNum, unsigned int *val,
				 unsigned int MASK, unsigned int SHIFT);
unsigned int pmic_config_interface(unsigned int RegNum, unsigned int val,
				   unsigned int MASK, unsigned int SHIFT);
int IMM_GetOneChannelValue(int dwChannel, int data[4], int *rawdata);
int IMM_get_adc_channel_num(char *channel_name, int len);
int emi_mpu_set_region_protection(unsigned int start_addr, unsigned int end_addr,
				  int region, unsigned int access_permission);
void mt_irq_dump_status(int irq);

/* MT6735 SPM low-power helpers (mapped from mediatek,mt6735-scpsys) */
int ccci_spm_hw_init(void);
void ccci_spm_hw_exit(void);
u32 ccci_spm_get_pcm_r13(void);
int ccci_spm_get_mdsrc_cnt(void);

#endif /* __CCCI_SHIM_H__ */
