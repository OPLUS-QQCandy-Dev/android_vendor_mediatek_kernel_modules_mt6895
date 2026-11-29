// SPDX-License-Identifier: GPL-2.0
/*
 * Copyright (c) 2018 MediaTek Inc.
 */

#include <linux/seq_file.h>
#include <linux/proc_fs.h>
#include <linux/cpumask.h>
#include "mtk_perfmgr_internal.h"
#include "load_track.h"
#include "uload_ind.h"

#define CREATE_TRACE_POINTS
#include "trace_uload_ind.h"

#if IS_ENABLED(CONFIG_CPU_FREQ)
#include <linux/cpufreq.h>
#endif

#include <linux/module.h>
#include <linux/moduleparam.h>
#include <linux/kobject.h>
#include <linux/device.h>
#include <linux/slab.h>
#include <linux/miscdevice.h>   /* for misc_register, and SYNTH_MINOR */
#include <linux/proc_fs.h>

#include <linux/preempt.h>
#include <linux/trace_events.h>
#include <linux/kernel.h>

#define REG_SUCCESS (0)
#define REG_FAIL (-1)
#define UNREG_SUCCESS (-2)
#define UNREG_FAIL (-3)

static int onoff;/*master switch*/
static int polling_sec;
static int polling_ms;
static bool debug_enable;
static int over_threshold; /*threshold value for sent uevent*/
static int specify_overThrhld; /*specify cpus threshold value for sent uevent*/
static int under_threshold; /*threshold value for sent uevent*/
static bool uevent_enable; /*sent uevent switch*/
static int curr_cpu_loading; /*cat curr cpu loading node*/
static int specify_cpus; /*specify cpus' scope, for example 10 means from cpu0 to cpu1*/
static int core_cpus; /*cpus' scope, for example 6430 means core1:4~6, core0:0~3*/
static int core_cpus_overThrhld; /*threshold value for sent uevent*/
static int nr_cpus;/*cpu numbers*/
static int state;

struct core_cpus_struct {
	int core_id;
	int start;
	int end;
	struct core_cpus_struct *next;
};

static struct core_cpus_struct *core_cpus_head;

static cpumask_t specify_cpu_mask = CPU_MASK_NONE; /*specify cpus' mask*/

#define show_debug(fmt, x...) \
	do { \
		if (debug_enable) \
			pr_debug(fmt, ##x); \
	} while (0)

/*
 * Lock hierarchy: uload_op_lock -> provider lt_mlock -> cl_mlock.
 * calculat_loading_callback() only acquires cl_mlock under provider lt_mlock,
 * while proc writers and uload_cleanup() serialize tracking transitions with
 * uload_op_lock and never call reg/unreg_loading_tracking() holding cl_mlock.
 */
static DEFINE_MUTEX(uload_op_lock);
DEFINE_MUTEX(cl_mlock);
static inline void cl_lock(const char *tag)
{
	mutex_lock(&cl_mlock);
}

static inline void cl_unlock(const char *tag)
{
	mutex_unlock(&cl_mlock);
}

enum {
	ULOAD_STATE_HIGH = 1,
	ULOAD_STATE_MID,
	ULOAD_STATE_LOW,
};

static struct miscdevice cpu_loading_object;
static struct proc_dir_entry *lt_dir;

/*default setting*/
static void init_cpu_loading_value(void)
{

	cl_lock(__func__);

	/*default setting*/
	onoff = 0;
	polling_sec = 10;
	polling_ms = 10000;
	over_threshold = 85;
	specify_overThrhld = 85;
	specify_cpus = 0;
	core_cpus = 0;
	core_cpus_overThrhld = 85;
	nr_cpus = num_possible_cpus();
	under_threshold = 20;
	uevent_enable = 1;
	debug_enable = 0;
	curr_cpu_loading = 0;
	state = ULOAD_STATE_MID;
	cl_unlock(__func__);
}

void perfmgr_trace_printk(char *module, char *string)
{
#if IS_ENABLED(CONFIG_MTK_LOAD_TRACKER_DEBUG)
	preempt_disable();
	trace_cpu_loading(module, string);
	preempt_enable();
#endif
}

void perfmgr_trace_log(char *module, const char *fmt, ...)
{
#if IS_ENABLED(CONFIG_MTK_LOAD_TRACKER_DEBUG)
	char log[256];
	va_list args;
	int len;

	va_start(args, fmt);
	len = vsnprintf(log, sizeof(log), fmt, args);

	if (unlikely(len == 256))
		log[255] = '\0';
	va_end(args);
	trace_cpu_loading(module, log);
#endif
}

static bool sentuevent(const char *src)
{
	int ret;
	char *envp[2];
	char event_string[32];

	envp[0] = event_string;
	envp[1] = NULL;


	/*send uevent*/
	if (uevent_enable) {
		strscpy(event_string, src, 32);
		if (event_string[0] == '\0') { /*string is null*/

			perfmgr_trace_printk("cpu_loading", "string is null");
			return false;
		}

		ret = kobject_uevent_env(
				&cpu_loading_object.this_device->kobj,
				KOBJ_CHANGE, envp);
		if (ret != 0) {
			perfmgr_trace_printk("cpu_loading", "uevent failed");
			show_debug("uevent failed");

			return false;
		}

		show_debug("sent uevent success:%s", src);

		perfmgr_trace_log("cpu_loading",
				"sent uevent success:%s", src);
	}
	return true;
}

/*update info*/
static void calculat_loading_callback(int mask_loading, int loading,
		u64 *per_cpu_idle_time, u64 *per_cpu_wall_time)
{
	int cpu;
	int core_cpus_loading = 0;
	u64 cpu_idle_time = 0;
	u64 cpu_wall_time = 0;
	cl_lock(__func__);

	show_debug("update cpu_loading");
	perfmgr_trace_log("cpu_loading",
			"loading:%d mask_loading:%d curr_cpu_loading:%d previous state:%d",
			loading, mask_loading, curr_cpu_loading, state);

	show_debug("loading:%d mask_loading:%d curr_cpu_loading:%d previous state:%d\n",
			loading, mask_loading, curr_cpu_loading, state);

	if (loading > over_threshold) {
		state = ULOAD_STATE_HIGH;
		sentuevent("over=1");
	} else if (loading > under_threshold) {
		state = ULOAD_STATE_MID;
		if (specify_cpus != 0
				&& mask_loading >= specify_overThrhld) {
			sentuevent("specify_over=1");
		} else {
			struct core_cpus_struct *core_cpus = core_cpus_head;

			while (core_cpus != NULL) {
				for (cpu = core_cpus->start;
					cpu < nr_cpus && cpu <= core_cpus->end; cpu++) {
					cpu_idle_time += per_cpu_idle_time[cpu];
					cpu_wall_time += per_cpu_wall_time[cpu];
				}

				if (cpu_wall_time > 0 && cpu_wall_time >= cpu_idle_time) {
					core_cpus_loading = div_u64(
						(cpu_wall_time - cpu_idle_time) * 100,
							cpu_wall_time);
				}
				show_debug("%s, core_cpus_loading:%d\n",
					__func__, core_cpus_loading);
				if (core_cpus_loading >= core_cpus_overThrhld) {
					sentuevent("cpu_cores_over=1");
					break;
				}
				core_cpus = core_cpus->next;
			}
		}
	} else {
		state = ULOAD_STATE_LOW;
	}

	show_debug("current state:%d\n", state);
	curr_cpu_loading = loading;
	cl_unlock(__func__);
}

static bool uload_valid_specify_cpus(int val)
{
	int start, end;

	if (val < 0)
		return false;
	if (val == 0)
		return true;
	start = val % 10;
	end = val / 10;
	return (start <= end && end < nr_cpus);
}

/* Caller holds uload_op_lock and must NOT hold cl_mlock. */
static int uload_do_start_locked(void)
{
	int ret_reg;
	int poll_ms, spec;
	unsigned int i, start, end;

	cl_lock(__func__);
	poll_ms = polling_ms;
	spec = specify_cpus;
	if (spec != 0) {
		cpumask_clear(&specify_cpu_mask);
		start = (unsigned int)(spec % 10);
		end = (unsigned int)(spec / 10);
		for (i = start; i <= end && i < (unsigned int)nr_cpus; i++)
			cpumask_set_cpu(i, &specify_cpu_mask);
	}
	cl_unlock(__func__);

	if (spec != 0)
		ret_reg = reg_loading_tracking(calculat_loading_callback, poll_ms,
				&specify_cpu_mask);
	else
		ret_reg = reg_loading_tracking(calculat_loading_callback, poll_ms,
				cpu_possible_mask);

	show_debug("ret_reg:%d\n", ret_reg);

	cl_lock(__func__);
	if (!ret_reg) {
		curr_cpu_loading = REG_SUCCESS;
		onoff = 1;
	} else {
		curr_cpu_loading = REG_FAIL;
		onoff = 0;
	}
	perfmgr_trace_log("cpu_loading", "ret_reg:%d\n", ret_reg);
	state = ULOAD_STATE_MID;
	cl_unlock(__func__);

	return ret_reg;
}

/* Caller holds uload_op_lock and must NOT hold cl_mlock. */
static int uload_do_stop_locked(void)
{
	int ret_unreg;

	ret_unreg = unreg_loading_tracking(calculat_loading_callback);

	cl_lock(__func__);
	onoff = 0;
	show_debug("ret_unreg:%d\n", ret_unreg);
	if (!ret_unreg)
		curr_cpu_loading = UNREG_SUCCESS;
	else
		curr_cpu_loading = UNREG_FAIL;
	perfmgr_trace_log("cpu_loading", "ret_unreg:%d\n", ret_unreg);
	cl_unlock(__func__);

	return ret_unreg;
}

/* Caller holds uload_op_lock and must NOT hold cl_mlock. */
static int uload_restart_if_active_locked(void)
{
	bool was_active;

	cl_lock(__func__);
	was_active = (onoff != 0);
	cl_unlock(__func__);

	if (!was_active)
		return 0;

	uload_do_stop_locked();
	return uload_do_start_locked();
}

static void free_core_cpus_list(struct core_cpus_struct *head)
{
	struct core_cpus_struct *next;

	while (head) {
		next = head->next;
		kfree(head);
		head = next;
	}
}

static void free_core_cpus(void)
{
	struct core_cpus_struct *head = core_cpus_head;

	core_cpus_head = NULL;
	free_core_cpus_list(head);
}

static struct core_cpus_struct *new_core_cpus(int start, int end)
{
	struct core_cpus_struct *core_cpus;

	core_cpus = kzalloc(sizeof(*core_cpus), GFP_KERNEL);
	if (!core_cpus)
		return NULL;

	core_cpus->start = start;
	core_cpus->end = end;
	core_cpus->next = NULL;

	return core_cpus;
}

static int init_core_cpus(int val)
{
	int value = val;
	int start, end, core_cpu_value;
	struct core_cpus_struct *head = NULL, *tail = NULL, *node;

	while (value) {
		core_cpu_value = value % 100;
		if (core_cpu_value <= 10)
			goto alloc_error;
		start = core_cpu_value % 10;
		end = core_cpu_value / 10;
		if (start > end || end >= nr_cpus)
			goto alloc_error;
		node = new_core_cpus(start, end);
		if (!node)
			goto alloc_error;
		if (tail)
			tail->next = node;
		else
			head = node;
		tail = node;
		value /= 100;
	}
	/* Caller holds cl_mlock, also used by the loading callback. */
	free_core_cpus();
	core_cpus_head = head;
	return 0;

alloc_error:
	free_core_cpus_list(head);
	return 1;
}

static int perfmgr_proc_open(struct inode *inode, struct file *file)
{
	file->private_data = inode->i_private;

	return 0;
}

static ssize_t perfmgr_poltime_secs_proc_write(struct file *filp,
		const char __user *ubuf, size_t cnt, loff_t *pos)
{
	int val, ret;

	ret = kstrtoint_from_user(ubuf, cnt, 10, &val);

	if (ret != 0)
		return ret;

	if (val <= 0 || val >= 10000)
		return -EINVAL;

	mutex_lock(&uload_op_lock);
	cl_lock(__func__);
	polling_sec = val;
	polling_ms = val * 1000;
	pr_debug("c polling_sec :%d\n", polling_sec);
	cl_unlock(__func__);

	ret = uload_restart_if_active_locked();
	mutex_unlock(&uload_op_lock);

	return ret ? ret : cnt;
}

static ssize_t perfmgr_poltime_secs_proc_show(struct file *file,
		char __user *ubuf, size_t count, loff_t *ppos)
{
	int n = 0;
	char buffer[512];

	if (*ppos != 0)
		goto out;

	n = scnprintf(buffer, 512, "%u", polling_sec);
out:
	if (n < 0)
		return -EINVAL;

	return simple_read_from_buffer(ubuf, count, ppos, buffer, n);
}

static ssize_t perfmgr_poltime_nsecs_proc_write(struct file *filp,
		const char __user *ubuf, size_t cnt, loff_t *pos)
{
	int val, ret;

	ret = kstrtoint_from_user(ubuf, cnt, 10, &val);

	if (ret != 0)
		return ret;

	if (val <= 0)
		return -EINVAL;

	pr_debug("c polling_nsec :%d\n", val);

	return cnt;
}

static ssize_t perfmgr_poltime_nsecs_proc_show(struct file *file,
		char __user *ubuf, size_t count, loff_t *ppos)
{
	int n = 0;
	char buffer[512];

	if (*ppos != 0)
		goto out;

	n = scnprintf(buffer, 512, "%u", 0);
out:
	if (n < 0)
		return -EINVAL;

	return simple_read_from_buffer(ubuf, count, ppos, buffer, n);
}

static ssize_t perfmgr_onoff_proc_write(struct file *filp,
		const char __user *ubuf, size_t cnt, loff_t *pos)
{
	int val, ret;

	ret = kstrtoint_from_user(ubuf, cnt, 10, &val);

	if (ret != 0)
		return ret;

	if (val > 1 || 0 > val)
		return -EINVAL;

	mutex_lock(&uload_op_lock);
	cl_lock(__func__);
	if (val == onoff) {
		cl_unlock(__func__);
		mutex_unlock(&uload_op_lock);
		return -EINVAL;
	}
	cl_unlock(__func__);

	if (val)
		ret = uload_do_start_locked();
	else {
		uload_do_stop_locked();
		ret = 0;
	}
	pr_debug("c onoff :%d\n", onoff);
	mutex_unlock(&uload_op_lock);

	return ret ? ret : cnt;
}

static ssize_t perfmgr_onoff_proc_show(struct file *file,
		char __user *ubuf, size_t count, loff_t *ppos)
{
	int n = 0;
	char buffer[512];

	if (*ppos != 0)
		goto out;

	n = scnprintf(buffer, 512, "%u", onoff);
out:
	if (n < 0)
		return -EINVAL;

	return simple_read_from_buffer(ubuf, count, ppos, buffer, n);
}

static ssize_t perfmgr_underThrhld_proc_show(struct file *file,
		char __user *ubuf, size_t count, loff_t *ppos)
{
	int n = 0;
	char buffer[512];

	if (*ppos != 0)
		goto out;

	n = scnprintf(buffer, 512, "%u", under_threshold);
out:
	if (n < 0)
		return -EINVAL;

	return simple_read_from_buffer(ubuf, count, ppos, buffer, n);
}

static ssize_t perfmgr_underThrhld_proc_write(
		struct file *filp, const char *ubuf,
		size_t cnt, loff_t *data)
{
	int val, ret;

	ret = kstrtoint_from_user(ubuf, cnt, 10, &val);

	if (ret != 0)
		return ret;

	mutex_lock(&uload_op_lock);
	cl_lock(__func__);
	if (val < 1 || over_threshold <= val) {
		cl_unlock(__func__);
		mutex_unlock(&uload_op_lock);
		return -EINVAL;
	}
	under_threshold = val;
	pr_debug("c under_threshold :%d\n", under_threshold);
	cl_unlock(__func__);

	ret = uload_restart_if_active_locked();
	mutex_unlock(&uload_op_lock);

	return ret ? ret : cnt;
}

static ssize_t perfmgr_overThrhld_proc_show(struct file *file,
		char __user *ubuf, size_t count, loff_t *ppos)
{
	int n = 0;
	char buffer[512];

	if (*ppos != 0)
		goto out;

	n = scnprintf(buffer, 512, "%u", over_threshold);
out:
	if (n < 0)
		return -EINVAL;

	return simple_read_from_buffer(ubuf, count, ppos, buffer, n);
}

static ssize_t perfmgr_overThrhld_proc_write(
		struct file *filp, const char *ubuf,
		size_t cnt, loff_t *data)
{
	int val, ret;

	ret = kstrtoint_from_user(ubuf, cnt, 10, &val);

	if (ret != 0)
		return ret;

	mutex_lock(&uload_op_lock);
	cl_lock(__func__);
	if (val > 99 || under_threshold >= val) {
		cl_unlock(__func__);
		mutex_unlock(&uload_op_lock);
		return -EINVAL;
	}
	over_threshold = val;
	pr_debug("c over_threshold :%d\n", over_threshold);
	cl_unlock(__func__);

	ret = uload_restart_if_active_locked();
	mutex_unlock(&uload_op_lock);

	return ret ? ret : cnt;
}

static ssize_t perfmgr_specify_cpus_proc_show(struct file *file,
		char __user *ubuf, size_t count, loff_t *ppos)
{
	int n = 0;
	char buffer[512];

	if (*ppos != 0)
		goto out;

	n = scnprintf(buffer, 512, "%u", specify_cpus);
out:
	if (n < 0)
		return -EINVAL;

	return simple_read_from_buffer(ubuf, count, ppos, buffer, n);
}

static ssize_t perfmgr_specify_cpus_proc_write(
		struct file *filp, const char *ubuf,
		size_t cnt, loff_t *data)
{
	int val, ret;

	ret = kstrtoint_from_user(ubuf, cnt, 10, &val);

	if (ret != 0)
		return ret;

	mutex_lock(&uload_op_lock);
	cl_lock(__func__);
	if (!uload_valid_specify_cpus(val)) {
		cl_unlock(__func__);
		mutex_unlock(&uload_op_lock);
		return -EINVAL;
	}
	specify_cpus = val;
	pr_debug("c specify_cpus :%d\n", specify_cpus);
	cl_unlock(__func__);

	ret = uload_restart_if_active_locked();
	mutex_unlock(&uload_op_lock);

	return ret ? ret : cnt;

}

static ssize_t perfmgr_specify_overThrhld_proc_show(struct file *file,
		char __user *ubuf, size_t count, loff_t *ppos)
{
	int n = 0;
	char buffer[512];

	if (*ppos != 0)
		goto out;

	n = scnprintf(buffer, 512, "%u", specify_overThrhld);
out:
	if (n < 0)
		return -EINVAL;

	return simple_read_from_buffer(ubuf, count, ppos, buffer, n);
}

static ssize_t perfmgr_specify_overThrhld_proc_write(
		struct file *filp, const char *ubuf,
		size_t cnt, loff_t *data)
{
	int val, ret;

	ret = kstrtoint_from_user(ubuf, cnt, 10, &val);

	if (ret != 0)
		return ret;

	if (val < 0 || val > 100)
		return -EINVAL;

	mutex_lock(&uload_op_lock);
	cl_lock(__func__);
	specify_overThrhld = val;
	pr_debug("c specify_overThrhld :%d\n", specify_overThrhld);
	cl_unlock(__func__);

	ret = uload_restart_if_active_locked();
	mutex_unlock(&uload_op_lock);

	return ret ? ret : cnt;

}

static ssize_t perfmgr_core_cpus_proc_show(struct file *file,
		char __user *ubuf, size_t count, loff_t *ppos)
{
	int n = 0;
	char buffer[512];

	if (*ppos != 0)
		goto out;

	n = scnprintf(buffer, 512, "%u", core_cpus);
out:
	if (n < 0)
		return -EINVAL;

	return simple_read_from_buffer(ubuf, count, ppos, buffer, n);
}
static ssize_t perfmgr_core_cpus_proc_write(
		struct file *filp, const char *ubuf,
		size_t cnt, loff_t *data)
{
	int val, ret;

	ret = kstrtoint_from_user(ubuf, cnt, 10, &val);

	if (ret != 0)
		return ret;

	if (val < 10)
		return -EINVAL;

	mutex_lock(&uload_op_lock);
	cl_lock(__func__);
	ret = init_core_cpus(val);
	if (ret != 0) {
		cl_unlock(__func__);
		mutex_unlock(&uload_op_lock);
		return -EINVAL;
	}
	core_cpus = val;
	pr_debug("c core_cpus_value :%d\n", core_cpus);
	cl_unlock(__func__);

	ret = uload_restart_if_active_locked();
	mutex_unlock(&uload_op_lock);
	return ret ? ret : cnt;
}
static ssize_t perfmgr_core_cpus_overThrhld_proc_show(struct file *file,
		char __user *ubuf, size_t count, loff_t *ppos)
{
	int n = 0;
	char buffer[512];

	if (*ppos != 0)
		goto out;

	n = scnprintf(buffer, 512, "%u", core_cpus_overThrhld);
out:
	if (n < 0)
		return -EINVAL;

	return simple_read_from_buffer(ubuf, count, ppos, buffer, n);
}
static ssize_t perfmgr_core_cpus_overThrhld_proc_write(
		struct file *filp, const char *ubuf,
		size_t cnt, loff_t *data)
{
	int val, ret;

	ret = kstrtoint_from_user(ubuf, cnt, 10, &val);
	if (ret != 0)
		return ret;

	if (val < 0 || val > 100)
		return -EINVAL;

	mutex_lock(&uload_op_lock);
	cl_lock(__func__);
	core_cpus_overThrhld = val;
	pr_debug("c core_cpus_overThrhld :%d\n", core_cpus_overThrhld);
	cl_unlock(__func__);

	ret = uload_restart_if_active_locked();
	mutex_unlock(&uload_op_lock);
	return ret ? ret : cnt;
}

static ssize_t perfmgr_uevent_enable_proc_show(struct file *file,
		char __user *ubuf, size_t count, loff_t *ppos)
{
	int n = 0;
	char buffer[512];

	if (*ppos != 0)
		goto out;

	n = scnprintf(buffer, 512, "%u", uevent_enable);
out:
	if (n < 0)
		return -EINVAL;

	return simple_read_from_buffer(ubuf, count, ppos, buffer, n);
}

static ssize_t perfmgr_uevent_enable_proc_write(
		struct file *filp, const char *ubuf,
		size_t cnt, loff_t *data)
{
	int val, ret;

	ret = kstrtoint_from_user(ubuf, cnt, 10, &val);

	if (ret != 0)
		return ret;


	if (val > 1 || 0 > val)
		return -EINVAL;

	mutex_lock(&uload_op_lock);
	cl_lock(__func__);
	uevent_enable = val;
	pr_debug("c uevent_enable :%d\n", uevent_enable);
	cl_unlock(__func__);

	ret = uload_restart_if_active_locked();
	mutex_unlock(&uload_op_lock);

	return ret ? ret : cnt;

}

static ssize_t perfmgr_curr_cpu_loading_proc_show(struct file *file,
		char __user *ubuf, size_t count, loff_t *ppos)
{
	int n = 0;
	char buffer[512];

	if (*ppos != 0)
		goto out;

	n = scnprintf(buffer, 512, "%u", curr_cpu_loading);
out:
	if (n < 0)
		return -EINVAL;

	return simple_read_from_buffer(ubuf, count, ppos, buffer, n);
}

static ssize_t perfmgr_debug_enable_proc_show(struct file *file,
		char __user *ubuf, size_t count, loff_t *ppos)
{
	int n = 0;
	char buffer[512];

	if (*ppos != 0)
		goto out;

	n = scnprintf(buffer, 512, "%u", debug_enable);
out:
	if (n < 0)
		return -EINVAL;

	return simple_read_from_buffer(ubuf, count, ppos, buffer, n);
}

static ssize_t perfmgr_debug_enable_proc_write(
		struct file *filp, const char *ubuf,
		size_t cnt, loff_t *data)
{
	int val, ret;

	ret = kstrtoint_from_user(ubuf, cnt, 10, &val);

	if (ret != 0)
		return ret;

	if (val > 1 || 0 > val)
		return -EINVAL;

	cl_lock(__func__);

	debug_enable = val;

	cl_unlock(__func__);

	return cnt;

}

PROC_FOPS_RW(poltime_secs);
PROC_FOPS_RW(poltime_nsecs);
PROC_FOPS_RW(onoff);
PROC_FOPS_RW(overThrhld);
PROC_FOPS_RW(specify_cpus);
PROC_FOPS_RW(specify_overThrhld);
PROC_FOPS_RW(core_cpus);
PROC_FOPS_RW(core_cpus_overThrhld);
PROC_FOPS_RW(underThrhld);
PROC_FOPS_RW(uevent_enable);
PROC_FOPS_RW(debug_enable);
PROC_FOPS_RO(curr_cpu_loading);

static int init_cpu_loading_kobj(void)
{
	int ret = 0;

	/* dev init */

	cpu_loading_object.name = "cpu_loading";
	cpu_loading_object.minor = MISC_DYNAMIC_MINOR;
	ret = misc_register(&cpu_loading_object);
	if (ret) {
		pr_debug("misc_register error:%d\n", ret);
		return ret;
	}

	ret = kobject_uevent(
			&cpu_loading_object.this_device->kobj, KOBJ_ADD);

	if (ret) {
		misc_deregister(&cpu_loading_object);
		pr_debug("uevent creat fail:%d\n", ret);
		return ret;
	}

	return ret;

}

static void uload_cleanup(void)
{
	int ret;

	/* proc_remove drains active operations, including start/stop writers. */
	proc_remove(lt_dir);
	lt_dir = NULL;
	mutex_lock(&uload_op_lock);
	/* Provider serializes its callback and unregister with lt_mlock.
	 * Do not hold cl_mlock here: that callback also acquires cl_mlock.
	 */
	ret = unreg_loading_tracking(calculat_loading_callback);
	if (ret && ret != -EINVAL)
		pr_warn("uload_ind: loading callback unregister failed: %d\n", ret);
	cl_lock(__func__);
	onoff = 0;
	free_core_cpus();
	cl_unlock(__func__);
	mutex_unlock(&uload_op_lock);
	misc_deregister(&cpu_loading_object);
}

static int __init uload_init(void)
{
	struct proc_dir_entry *parent = NULL;
	int ret;
	size_t i;

	struct pentry {
		const char *name;
		const struct proc_ops *fops;
	};

	const struct pentry entries[] = {
		PROC_ENTRY(poltime_secs),
		PROC_ENTRY(poltime_nsecs),
		PROC_ENTRY(overThrhld),
		PROC_ENTRY(specify_cpus),
		PROC_ENTRY(specify_overThrhld),
		PROC_ENTRY(core_cpus),
		PROC_ENTRY(core_cpus_overThrhld),
		PROC_ENTRY(underThrhld),
		PROC_ENTRY(uevent_enable),
		PROC_ENTRY(curr_cpu_loading),
		PROC_ENTRY(debug_enable),
		/* Publish the only start control last, after every fallible entry. */
		PROC_ENTRY(onoff),
	};

	init_cpu_loading_value();
	ret = init_cpu_loading_kobj();
	if (ret)
		return ret;
	lt_dir = proc_mkdir("cpu_loading", parent);
	if (!lt_dir) {
		ret = -ENOMEM;
		goto err_cleanup;
	}

	for (i = 0; i < ARRAY_SIZE(entries); i++) {
		if (!proc_create(entries[i].name, 0644,
					lt_dir, entries[i].fops)) {
			pr_debug("%s(), lt_dir%s failed\n",
					__func__, entries[i].name);
			ret = -ENOMEM;
			goto err_cleanup;
		}
	}

	return 0;

err_cleanup:
	uload_cleanup();
	return ret;
}

static void __exit uload_exit(void)
{
	uload_cleanup();
}

module_init(uload_init);
module_exit(uload_exit);

MODULE_LICENSE("GPL");
MODULE_DESCRIPTION("MediaTek ULOAD_IND");
MODULE_AUTHOR("MediaTek Inc.");
