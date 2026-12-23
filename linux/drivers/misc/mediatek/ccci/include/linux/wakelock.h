/* shim: Android/vendor 3.18 linux/wakelock.h -> mainline 7.3 pm_wakeup */
#ifndef _LINUX_WAKELOCK_H
#define _LINUX_WAKELOCK_H

#include <linux/pm_wakeup.h>
#include <linux/kernel.h>
#include <linux/jiffies.h>

enum {
	WAKE_LOCK_SUSPEND = 0,
	WAKE_LOCK_IDLE,
};

struct wake_lock {
	struct wakeup_source *ws;
};

static inline void wake_lock_init(struct wake_lock *lock, int type, const char *name)
{
	lock->ws = wakeup_source_register(NULL, name ? name : "wake_lock");
}

static inline void wake_lock_destroy(struct wake_lock *lock)
{
	if (lock->ws)
		wakeup_source_unregister(lock->ws);
	lock->ws = NULL;
}

static inline void wake_lock(struct wake_lock *lock)
{
	if (lock->ws)
		__pm_stay_awake(lock->ws);
}

static inline void wake_unlock(struct wake_lock *lock)
{
	if (lock->ws)
		__pm_relax(lock->ws);
}

static inline void wake_lock_timeout(struct wake_lock *lock, long timeout)
{
	if (lock->ws)
		__pm_wakeup_event(lock->ws, jiffies_to_msecs(timeout));
}

static inline int wake_lock_active(struct wake_lock *lock)
{
	return lock->ws && lock->ws->active;
}

#endif
