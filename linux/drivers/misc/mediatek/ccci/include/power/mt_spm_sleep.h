#ifndef __MT_SPM_SLEEP_H__
#define __MT_SPM_SLEEP_H__

#if defined(CONFIG_ARCH_MT6755) || defined(CONFIG_ARCH_MT6797)

#include "spm_v2/mt_spm_sleep.h"

#elif defined(CONFIG_ARCH_MT6735) || defined(CONFIG_ARCH_MT6735M) || defined(CONFIG_ARCH_MT6753)
extern void spm_ap_mdsrc_req(u8 set);
extern bool spm_is_md1_sleep(void);

#elif defined(CONFIG_ARCH_MT6580)

#include "spm_v1/mt_spm_sleep_mt6580.h"

#endif

#endif /* __MT_SPM_SLEEP_H__ */

