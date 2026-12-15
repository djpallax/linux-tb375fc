// SPDX-License-Identifier: GPL-2.0 or MIT
/* Copyright 2019 Collabora ltd. */

#include <linux/clk.h>
#include <linux/devfreq.h>
#include <linux/devfreq_cooling.h>
#include <linux/math64.h>
#include <linux/minmax.h>
#include <linux/module.h>
#include <linux/platform_device.h>
#include <linux/pm_opp.h>
#include <linux/pm_qos.h>
#include <linux/sort.h>

#ifdef CONFIG_ARM_ARCH_TIMER
#include <asm/arch_timer.h>
#endif

#include <drm/drm_managed.h>
#include <drm/drm_print.h>

#include "panthor_devfreq.h"
#include "panthor_device.h"

/* Jobs that finished between two polls. More than this are summed instead. */
#define PANTHOR_DEVFREQ_MAX_SPANS	256

/**
 * struct panthor_devfreq_span - GPU timestamps of one finished job
 */
struct panthor_devfreq_span {
	/** @start: GPU timestamp before the job's command stream. */
	u64 start;

	/** @end: GPU timestamp after the job's command stream. */
	u64 end;
};

/**
 * struct panthor_devfreq - Device frequency management
 */
struct panthor_devfreq {
	/** @devfreq: devfreq device. */
	struct devfreq *devfreq;

	/** @gov_data: Governor data. */
	struct devfreq_simple_ondemand_data gov_data;

	/** @busy_time: Busy time. */
	ktime_t busy_time;

	/** @idle_time: Idle time. */
	ktime_t idle_time;

	/** @time_last_update: Last update time. */
	ktime_t time_last_update;

	/** @last_busy_state: True if the GPU was busy last time we updated the state. */
	bool last_busy_state;

	/** @spans: Jobs that finished since the last poll. */
	struct panthor_devfreq_span spans[PANTHOR_DEVFREQ_MAX_SPANS];

	/** @span_count: Number of valid entries in @spans. */
	unsigned int span_count;

	/** @span_overflow: Summed ticks of the jobs that did not fit in @spans. */
	u64 span_overflow;

	/** @unlocked: True while the GPU may go above the soft ceiling. */
	bool unlocked;

	/** @saturated_ms: Balance of saturated time at the soft ceiling. */
	u32 saturated_ms;

	/** @quiet_ms: Balance of light-load time while unlocked. */
	u32 quiet_ms;

	/**
	 * @lock: Lock used to protect busy_time, idle_time, time_last_update,
	 * last_busy_state and the spans.
	 *
	 * These fields can be accessed concurrently by panthor_devfreq_get_dev_status()
	 * and panthor_devfreq_record_{busy,idle,job}().
	 */
	spinlock_t lock;
};

static void panthor_devfreq_update_utilization(struct panthor_devfreq *pdevfreq)
{
	ktime_t now, last;

	now = ktime_get();
	last = pdevfreq->time_last_update;

	if (pdevfreq->last_busy_state)
		pdevfreq->busy_time += ktime_sub(now, last);
	else
		pdevfreq->idle_time += ktime_sub(now, last);

	pdevfreq->time_last_update = now;
}

static unsigned int soft_max_mhz;
module_param(soft_max_mhz, uint, 0644);
MODULE_PARM_DESC(soft_max_mhz,
		 "Highest GPU frequency in MHz for everyday work, 0 for none (default: 0)");

/* Load, in percent, and time at the soft ceiling that lift it. */
#define PANTHOR_DEVFREQ_UNLOCK_PCT	75
#define PANTHOR_DEVFREQ_UNLOCK_MS	2000

/* Load, in percent, and time that put the soft ceiling back. */
#define PANTHOR_DEVFREQ_RELOCK_PCT	40
#define PANTHOR_DEVFREQ_RELOCK_MS	1000

/*
 * The soft ceiling as an OPP frequency, or 0 when there is none. A minimum
 * frequency requested through sysfs or PM QoS above it wins.
 */
static unsigned long panthor_devfreq_soft_max(struct device *dev)
{
	unsigned long f = (unsigned long)READ_ONCE(soft_max_mhz) * 1000000UL;
	struct dev_pm_opp *opp;
	s32 qos_min_khz;

	if (!f)
		return 0;

	opp = dev_pm_opp_find_freq_floor(dev, &f);
	if (IS_ERR(opp))
		return 0;
	dev_pm_opp_put(opp);

	qos_min_khz = dev_pm_qos_read_value(dev, DEV_PM_QOS_MIN_FREQUENCY);
	if (qos_min_khz > 0 && (unsigned long)qos_min_khz * 1000UL > f)
		f = (unsigned long)qos_min_khz * 1000UL;

	return f;
}

/*
 * Keep everyday work under the soft ceiling. Scrolling and window motion are
 * latency bound: they render as many frames as the GPU allows, so a load
 * based governor climbs to the fastest OPP for them, and on some boards the
 * GPU supply is audible there. Only lift the ceiling for work that keeps the
 * GPU saturated at it (see panthor_devfreq_track_ceiling()), and put it back
 * once the governor asks for the ceiling or less.
 */
static void panthor_devfreq_limit_ceiling(struct device *dev, unsigned long *freq,
					  u32 *flags)
{
	struct panthor_device *ptdev = dev_get_drvdata(dev);
	struct panthor_devfreq *pdevfreq = ptdev->devfreq;
	unsigned long ceil = panthor_devfreq_soft_max(dev);

	if (!ceil || !pdevfreq)
		return;

	if (pdevfreq->unlocked) {
		if (*freq > ceil)
			return;
		pdevfreq->unlocked = false;
		pdevfreq->saturated_ms = 0;
		pdevfreq->quiet_ms = 0;
	}

	if (*freq > ceil) {
		*freq = ceil;
		*flags &= ~DEVFREQ_FLAG_LEAST_UPPER_BOUND;
	}
}

/*
 * Count up while the condition holds and down while it does not, so short
 * dips in a saturated load do not restart the wait and short spikes in an
 * interactive load do not add up. Called with the devfreq lock held, which
 * serializes it with panthor_devfreq_limit_ceiling().
 */
static void panthor_devfreq_track_ceiling(struct panthor_devfreq *pdevfreq,
					  unsigned long ceil, u64 load, u32 window_ms)
{
	if (!ceil || !pdevfreq->devfreq) {
		pdevfreq->unlocked = false;
		return;
	}

	if (!pdevfreq->unlocked) {
		if (pdevfreq->devfreq->previous_freq >= ceil &&
		    load >= PANTHOR_DEVFREQ_UNLOCK_PCT)
			pdevfreq->saturated_ms += window_ms;
		else
			pdevfreq->saturated_ms -= min(pdevfreq->saturated_ms, window_ms);
		if (pdevfreq->saturated_ms >= PANTHOR_DEVFREQ_UNLOCK_MS) {
			pdevfreq->unlocked = true;
			pdevfreq->quiet_ms = 0;
		}
	} else {
		if (load < PANTHOR_DEVFREQ_RELOCK_PCT)
			pdevfreq->quiet_ms += window_ms;
		else
			pdevfreq->quiet_ms -= min(pdevfreq->quiet_ms, window_ms);
		if (pdevfreq->quiet_ms >= PANTHOR_DEVFREQ_RELOCK_MS) {
			pdevfreq->unlocked = false;
			pdevfreq->saturated_ms = 0;
		}
	}
}

/* How far, in percent, the frequency may rise in one poll. */
#define PANTHOR_DEVFREQ_STEP_PCT	25

/*
 * Limit how fast the frequency rises. simple_ondemand jumps straight to the
 * fastest OPP once the load crosses its threshold; climb at most
 * PANTHOR_DEVFREQ_STEP_PCT per poll instead, and let the next polls go
 * further if the load stays high.
 */
static void panthor_devfreq_limit_step(struct device *dev, unsigned long *freq,
				       u32 *flags)
{
	struct panthor_device *ptdev = dev_get_drvdata(dev);
	struct devfreq *devfreq = ptdev->devfreq ? ptdev->devfreq->devfreq : NULL;
	unsigned long cur, limit, f;
	struct dev_pm_opp *opp;

	if (!devfreq)
		return;

	cur = devfreq->previous_freq;
	if (!cur || *freq <= cur)
		return;

	limit = cur + (unsigned long)div_u64((u64)cur * PANTHOR_DEVFREQ_STEP_PCT, 100);
	if (*freq <= limit)
		return;

	/* Highest OPP under the limit, or the next one up if none lies between. */
	f = limit;
	opp = dev_pm_opp_find_freq_floor(dev, &f);
	if (IS_ERR(opp))
		return;
	dev_pm_opp_put(opp);

	if (f <= cur) {
		f = cur + 1;
		opp = dev_pm_opp_find_freq_ceil(dev, &f);
		if (IS_ERR(opp))
			return;
		dev_pm_opp_put(opp);
	}

	*freq = f;
	*flags &= ~DEVFREQ_FLAG_LEAST_UPPER_BOUND;
}

static int panthor_devfreq_target(struct device *dev, unsigned long *freq,
				  u32 flags)
{
	struct dev_pm_opp *opp;
	int err;

	panthor_devfreq_limit_ceiling(dev, freq, &flags);
	panthor_devfreq_limit_step(dev, freq, &flags);

	opp = devfreq_recommended_opp(dev, freq, flags);
	if (IS_ERR(opp))
		return PTR_ERR(opp);
	dev_pm_opp_put(opp);

	err = dev_pm_opp_set_rate(dev, *freq);

	return err;
}

static void panthor_devfreq_reset(struct panthor_devfreq *pdevfreq)
{
	pdevfreq->busy_time = 0;
	pdevfreq->idle_time = 0;
	pdevfreq->time_last_update = ktime_get();
	pdevfreq->span_count = 0;
	pdevfreq->span_overflow = 0;
}

static int panthor_devfreq_span_cmp(const void *a, const void *b)
{
	const struct panthor_devfreq_span *x = a, *y = b;

	if (x->start < y->start)
		return -1;
	return x->start > y->start;
}

/* Time covered by at least one finished job, in GPU timestamp ticks. */
static u64 panthor_devfreq_job_ticks(struct panthor_devfreq *pdevfreq)
{
	u64 ticks = pdevfreq->span_overflow, until = 0;
	unsigned int i;

	sort(pdevfreq->spans, pdevfreq->span_count, sizeof(pdevfreq->spans[0]),
	     panthor_devfreq_span_cmp, NULL);

	for (i = 0; i < pdevfreq->span_count; i++) {
		const struct panthor_devfreq_span *s = &pdevfreq->spans[i];
		u64 start = max(s->start, until);

		if (s->end > start)
			ticks += s->end - start;
		until = max(until, s->end);
	}

	return ticks;
}

static u64 panthor_devfreq_ticks_to_ns(u64 ticks)
{
#ifdef CONFIG_ARM_ARCH_TIMER
	u32 rate = arch_timer_get_cntfrq();

	if (rate)
		return mul_u64_u64_div_u64(ticks, NSEC_PER_SEC, rate);
#endif
	return 0;
}

static int panthor_devfreq_get_dev_status(struct device *dev,
					  struct devfreq_dev_status *status)
{
	struct panthor_device *ptdev = dev_get_drvdata(dev);
	struct panthor_devfreq *pdevfreq = ptdev->devfreq;
	unsigned long ceil = panthor_devfreq_soft_max(dev);
	unsigned long irqflags;
	u64 job_ns = 0;

	status->current_frequency = clk_get_rate(ptdev->clks.core);

	spin_lock_irqsave(&pdevfreq->lock, irqflags);

	panthor_devfreq_update_utilization(pdevfreq);

	status->total_time = ktime_to_ns(ktime_add(pdevfreq->busy_time,
						   pdevfreq->idle_time));

	if (pdevfreq->span_count || pdevfreq->span_overflow) {
		u64 ticks = panthor_devfreq_job_ticks(pdevfreq);

		job_ns = min_t(u64, panthor_devfreq_ticks_to_ns(ticks), status->total_time);
	}

	/*
	 * The GPU counts as busy from the moment a job is queued until a
	 * scheduler tick finds every group idle, which is much more than the
	 * time it works. Prefer the time the finished jobs spent on the GPU,
	 * and keep the old estimate for a window where no job finished (a
	 * long job, or none at all).
	 */
	if (job_ns)
		status->busy_time = job_ns;
	else
		status->busy_time = ktime_to_ns(pdevfreq->busy_time);

	panthor_devfreq_reset(pdevfreq);

	spin_unlock_irqrestore(&pdevfreq->lock, irqflags);

	if (status->total_time) {
		u64 load = div64_u64(status->busy_time * 100, status->total_time);

		panthor_devfreq_track_ceiling(pdevfreq, ceil, load,
					      div_u64(status->total_time, NSEC_PER_MSEC));
	}

	drm_dbg(&ptdev->base, "busy %lu total %lu %lu %% freq %lu MHz\n",
		status->busy_time, status->total_time,
		status->busy_time / (status->total_time / 100),
		status->current_frequency / 1000 / 1000);

	return 0;
}

static int panthor_devfreq_get_cur_freq(struct device *dev, unsigned long *freq)
{
	struct panthor_device *ptdev = dev_get_drvdata(dev);

	*freq = clk_get_rate(ptdev->clks.core);

	return 0;
}

static struct devfreq_dev_profile panthor_devfreq_profile = {
	.timer = DEVFREQ_TIMER_DELAYED,
	.polling_ms = 50, /* ~3 frames */
	.target = panthor_devfreq_target,
	.get_dev_status = panthor_devfreq_get_dev_status,
	.get_cur_freq = panthor_devfreq_get_cur_freq,
};

int panthor_devfreq_init(struct panthor_device *ptdev)
{
	/* There's actually 2 regulators (mali and sram), but the OPP core only
	 * supports one.
	 *
	 * We assume the sram regulator is coupled with the mali one and let
	 * the coupling logic deal with voltage updates.
	 */
	static const char * const reg_names[] = { "mali", NULL };
	struct thermal_cooling_device *cooling;
	struct device *dev = ptdev->base.dev;
	struct panthor_devfreq *pdevfreq;
	struct opp_table *table;
	struct dev_pm_opp *opp;
	unsigned long cur_freq;
	unsigned long freq = ULONG_MAX;
	int ret;

	pdevfreq = drmm_kzalloc(&ptdev->base, sizeof(*ptdev->devfreq), GFP_KERNEL);
	if (!pdevfreq)
		return -ENOMEM;

	ptdev->devfreq = pdevfreq;

	/*
	 * The power domain associated with the GPU may have already added an
	 * OPP table, complete with OPPs, as part of the platform bus
	 * initialization. If this is the case, the power domain is in charge of
	 * also controlling the performance, with a set_performance callback.
	 * Only add a new OPP table from DT if there isn't such a table present
	 * already.
	 */
	table = dev_pm_opp_get_opp_table(dev);
	if (IS_ERR_OR_NULL(table)) {
		ret = devm_pm_opp_set_regulators(dev, reg_names);
		if (ret && ret != -ENODEV) {
			if (ret != -EPROBE_DEFER)
				DRM_DEV_ERROR(dev, "Couldn't set OPP regulators\n");
			return ret;
		}

		ret = devm_pm_opp_of_add_table(dev);
		if (ret)
			return ret;
	} else {
		dev_pm_opp_put_opp_table(table);
	}

	spin_lock_init(&pdevfreq->lock);

	panthor_devfreq_reset(pdevfreq);

	cur_freq = clk_get_rate(ptdev->clks.core);

	/* Regulator coupling only takes care of synchronizing/balancing voltage
	 * updates, but the coupled regulator needs to be enabled manually.
	 *
	 * We use devm_regulator_get_enable_optional() and keep the sram supply
	 * enabled until the device is removed, just like we do for the mali
	 * supply, which is enabled when dev_pm_opp_set_opp(dev, opp) is called,
	 * and disabled when the opp_table is torn down, using the devm action.
	 *
	 * If we really care about disabling regulators on suspend, we should:
	 * - use devm_regulator_get_optional() here
	 * - call dev_pm_opp_set_opp(dev, NULL) before leaving this function
	 *   (this disables the regulator passed to the OPP layer)
	 * - call dev_pm_opp_set_opp(dev, NULL) and
	 *   regulator_disable(ptdev->regulators.sram) in
	 *   panthor_devfreq_suspend()
	 * - call dev_pm_opp_set_opp(dev, default_opp) and
	 *   regulator_enable(ptdev->regulators.sram) in
	 *   panthor_devfreq_resume()
	 *
	 * But without knowing if it's beneficial or not (in term of power
	 * consumption), or how much it slows down the suspend/resume steps,
	 * let's just keep regulators enabled for the device lifetime.
	 */
	ret = devm_regulator_get_enable_optional(dev, "sram");
	if (ret && ret != -ENODEV) {
		if (ret != -EPROBE_DEFER)
			DRM_DEV_ERROR(dev, "Couldn't retrieve/enable sram supply\n");
		return ret;
	}

	opp = devfreq_recommended_opp(dev, &cur_freq, 0);
	if (IS_ERR(opp))
		return PTR_ERR(opp);

	panthor_devfreq_profile.initial_freq = cur_freq;

	/*
	 * Set the recommend OPP this will enable and configure the regulator
	 * if any and will avoid a switch off by regulator_late_cleanup()
	 */
	ret = dev_pm_opp_set_opp(dev, opp);
	dev_pm_opp_put(opp);
	if (ret) {
		DRM_DEV_ERROR(dev, "Couldn't set recommended OPP\n");
		return ret;
	}

	/* Find the fastest defined rate  */
	opp = dev_pm_opp_find_freq_floor(dev, &freq);
	if (IS_ERR(opp))
		return PTR_ERR(opp);
	ptdev->fast_rate = freq;

	dev_pm_opp_put(opp);

	/*
	 * Setup default thresholds for the simple_ondemand governor. Busy time
	 * comes from job timestamps, and interactive frames are latency bound,
	 * so aim at about half load to keep headroom for the next frame.
	 */
	pdevfreq->gov_data.upthreshold = 50;
	pdevfreq->gov_data.downdifferential = 10;

	pdevfreq->devfreq = devm_devfreq_add_device(dev, &panthor_devfreq_profile,
						    DEVFREQ_GOV_SIMPLE_ONDEMAND,
						    &pdevfreq->gov_data);
	if (IS_ERR(pdevfreq->devfreq)) {
		DRM_DEV_ERROR(dev, "Couldn't initialize GPU devfreq\n");
		ret = PTR_ERR(pdevfreq->devfreq);
		pdevfreq->devfreq = NULL;
		return ret;
	}

	cooling = devfreq_cooling_em_register(pdevfreq->devfreq, NULL);
	if (IS_ERR(cooling))
		DRM_DEV_INFO(dev, "Failed to register cooling device\n");

	return 0;
}

void panthor_devfreq_resume(struct panthor_device *ptdev)
{
	struct panthor_devfreq *pdevfreq = ptdev->devfreq;

	if (!pdevfreq->devfreq)
		return;

	panthor_devfreq_reset(pdevfreq);

	drm_WARN_ON(&ptdev->base, devfreq_resume_device(pdevfreq->devfreq));
}

void panthor_devfreq_suspend(struct panthor_device *ptdev)
{
	struct panthor_devfreq *pdevfreq = ptdev->devfreq;

	if (!pdevfreq->devfreq)
		return;

	drm_WARN_ON(&ptdev->base, devfreq_suspend_device(pdevfreq->devfreq));
}

void panthor_devfreq_record_busy(struct panthor_device *ptdev)
{
	struct panthor_devfreq *pdevfreq = ptdev->devfreq;
	unsigned long irqflags;

	if (!pdevfreq->devfreq)
		return;

	spin_lock_irqsave(&pdevfreq->lock, irqflags);

	panthor_devfreq_update_utilization(pdevfreq);
	pdevfreq->last_busy_state = true;

	spin_unlock_irqrestore(&pdevfreq->lock, irqflags);
}

void panthor_devfreq_record_idle(struct panthor_device *ptdev)
{
	struct panthor_devfreq *pdevfreq = ptdev->devfreq;
	unsigned long irqflags;

	if (!pdevfreq->devfreq)
		return;

	spin_lock_irqsave(&pdevfreq->lock, irqflags);

	panthor_devfreq_update_utilization(pdevfreq);
	pdevfreq->last_busy_state = false;

	spin_unlock_irqrestore(&pdevfreq->lock, irqflags);
}

/**
 * panthor_devfreq_profile_mask() - Job profiling the governor needs
 * @ptdev: Device.
 *
 * Return: PANTHOR_DEVICE_PROFILING_TIMESTAMP when devfreq is in use, 0 otherwise.
 */
u32 panthor_devfreq_profile_mask(struct panthor_device *ptdev)
{
	if (!ptdev->devfreq || !ptdev->devfreq->devfreq)
		return 0;

	return PANTHOR_DEVICE_PROFILING_TIMESTAMP;
}

/**
 * panthor_devfreq_record_job() - Account a finished job
 * @ptdev: Device.
 * @start: GPU timestamp before the job's command stream.
 * @end: GPU timestamp after it.
 */
void panthor_devfreq_record_job(struct panthor_device *ptdev, u64 start, u64 end)
{
	struct panthor_devfreq *pdevfreq = ptdev->devfreq;
	unsigned long irqflags;

	if (!pdevfreq || !pdevfreq->devfreq || end <= start)
		return;

	spin_lock_irqsave(&pdevfreq->lock, irqflags);

	if (pdevfreq->span_count < ARRAY_SIZE(pdevfreq->spans)) {
		pdevfreq->spans[pdevfreq->span_count].start = start;
		pdevfreq->spans[pdevfreq->span_count].end = end;
		pdevfreq->span_count++;
	} else {
		pdevfreq->span_overflow += end - start;
	}

	spin_unlock_irqrestore(&pdevfreq->lock, irqflags);
}

unsigned long panthor_devfreq_get_freq(struct panthor_device *ptdev)
{
	struct panthor_devfreq *pdevfreq = ptdev->devfreq;
	unsigned long freq = 0;
	int ret;

	if (!pdevfreq->devfreq)
		return 0;

	ret = pdevfreq->devfreq->profile->get_cur_freq(ptdev->base.dev, &freq);
	if (ret)
		return 0;

	return freq;
}
