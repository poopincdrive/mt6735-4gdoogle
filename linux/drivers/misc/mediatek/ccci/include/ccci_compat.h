/* Mainline 7.3 compat shims for 3.18-era ECCCI code (forced include). */
#ifndef _CCCI_COMPAT_H
#define _CCCI_COMPAT_H

#include <linux/timekeeping.h>
#include <linux/ktime.h>
#include <linux/rtc.h>
#include <linux/printk.h>

struct ccci_timeval {
	__s64 tv_sec;
	__s64 tv_usec;
};

static inline void ccci_gettimeofday(struct ccci_timeval *tv)
{
	struct timespec64 ts;

	ktime_get_real_ts64(&ts);
	tv->tv_sec = ts.tv_sec;
	tv->tv_usec = ts.tv_nsec / NSEC_PER_USEC;
}

#define timeval ccci_timeval
#define do_gettimeofday ccci_gettimeofday
#define rtc_time_to_tm(t, tm) rtc_time64_to_tm((time64_t)(t), (tm))

/* _printk_deferred() is not exported to modules in mainline 7.3 */
#undef printk_deferred
#define printk_deferred(fmt, ...) printk(fmt, ##__VA_ARGS__)

int ccci_claim_reserved_range(phys_addr_t *base, unsigned int size);
void *ccci_ioremap_ram(phys_addr_t phys, size_t size);
void ccci_release_reserved_range(phys_addr_t base, unsigned int size);

#endif
