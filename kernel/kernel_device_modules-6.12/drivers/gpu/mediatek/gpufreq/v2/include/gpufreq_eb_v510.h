/* SPDX-License-Identifier: GPL-2.0 */
/*
 * Copyright (C) 2021 MediaTek Inc.
 *
 * Clean wire-ABI adapter between the 6.12 mtk_gpufreq_wrapper driver and
 * legacy 5.10 GPUEB firmware (pre-magic / 8-slot IPI / 344B shared status).
 */

#ifndef __GPUFREQ_EB_V510_H__
#define __GPUFREQ_EB_V510_H__

#include <linux/spinlock.h>
#include <linux/types.h>
#include <gpufreq_v2.h>

#define GPUFREQ_EB510_STATUS_MEM_SZ	(0x400)
#define GPUFREQ_EB510_IPI_DATA_LEN \
	(sizeof(struct gpufreq_eb510_ipi_data) / sizeof(unsigned int))

enum gpufreq_eb510_ipi_cmd {
	/* Common */
	EB510_CMD_INIT_SHARED_MEM	= 0,
	EB510_CMD_GET_FREQ_BY_IDX	= 1,
	EB510_CMD_GET_POWER_BY_IDX	= 2,
	EB510_CMD_GET_OPPIDX_BY_FREQ	= 3,
	EB510_CMD_GET_LEAKAGE_POWER	= 4,
	EB510_CMD_SET_LIMIT		= 5,
	EB510_CMD_POWER_CONTROL		= 6,
	EB510_CMD_COMMIT		= 7,
	/* Debug */
	EB510_CMD_GET_DEBUG_OPP_INFO	= 8,
	EB510_CMD_GET_DEBUG_LIMIT_INFO	= 9,
	EB510_CMD_GET_WORKING_TABLE	= 10,
	EB510_CMD_GET_SIGNED_TABLE	= 11,
	EB510_CMD_GET_LIMIT_TABLE	= 12,
	EB510_CMD_SWITCH_LIMIT		= 13,
	EB510_CMD_FIX_TARGET_OPPIDX	= 14,
	EB510_CMD_FIX_CUSTOM_FREQ_VOLT	= 15,
	EB510_CMD_SET_STRESS_TEST	= 16,
	EB510_CMD_SET_AGING_MODE	= 17,
	EB510_CMD_SET_GPM_MODE		= 18,
	EB510_CMD_SET_TEST_MODE		= 19,
	EB510_CMD_NUM			= 20,
};

enum gpufreq_eb510_limiter {
	EB510_LIMIT_SEGMENT		= 0,
	EB510_LIMIT_DEBUG		= 1,
	EB510_LIMIT_THERMAL_AP		= 2,
	EB510_LIMIT_THERMAL_EB		= 3,
	EB510_LIMIT_SRAMRC		= 4,
	EB510_LIMIT_BATT_OC		= 5,
	EB510_LIMIT_BATT_PERCENT	= 6,
	EB510_LIMIT_LOW_BATT		= 7,
	EB510_LIMIT_PBM			= 8,
	EB510_LIMIT_APIBOOST		= 9,
	EB510_LIMIT_FPSGO		= 10,
	EB510_LIMIT_NUM			= 11,
};

struct gpufreq_eb510_ipi_data {
	enum gpufreq_eb510_ipi_cmd cmd_id;
	unsigned int target;
	union {
		int oppidx;
		int return_value;
		unsigned int freq;
		unsigned int volt;
		unsigned int power;
		unsigned int power_state;
		unsigned int mode;
		struct {
			unsigned long long status_base;
			unsigned long long debug_base;
			unsigned int status_size;
			unsigned int debug_size;
		} addr;
		struct {
			unsigned int freq;
			unsigned int volt;
		} custom;
		struct {
			unsigned int limiter;
			int ceiling_info;
			int floor_info;
		} setlimit;
	} u;
};

struct gpufreq_eb510_debug_opp_info {
	int cur_oppidx;
	unsigned int cur_freq;
	unsigned int cur_volt;
	unsigned int cur_vsram;
	unsigned int fmeter_freq;
	unsigned int con1_freq;
	unsigned int regulator_volt;
	unsigned int regulator_vsram;
	int buck_count;
	int mtcmos_count;
	int cg_count;
	int power_count;
	unsigned int segment_id;
	int opp_num;
	int signed_opp_num;
	unsigned int dvfs_state;
	unsigned int shader_present;
	unsigned int aging_enable;
	unsigned int avs_enable;
	unsigned int gpm_enable;
	unsigned int sb_version;
	unsigned int ptp_version;
	unsigned int temp_compensate;
};

struct gpufreq_eb510_debug_limit_info {
	int ceiling;
	unsigned int c_limiter;
	unsigned int c_priority;
	int floor;
	unsigned int f_limiter;
	unsigned int f_priority;
};

struct gpufreq_eb510_shared_status {
	int cur_oppidx_gpu;
	int cur_oppidx_stack;
	int opp_num_gpu;
	int opp_num_stack;
	unsigned int cur_fgpu;
	unsigned int cur_fstack;
	unsigned int cur_vgpu;
	unsigned int cur_vstack;
	unsigned int cur_vsram_gpu;
	unsigned int cur_vsram_stack;
	unsigned int cur_power_gpu;
	unsigned int cur_power_stack;
	unsigned int max_power_gpu;
	unsigned int max_power_stack;
	unsigned int min_power_gpu;
	unsigned int min_power_stack;
	unsigned int cur_ceiling_gpu;
	unsigned int cur_floor_gpu;
	unsigned int cur_ceiling_stack;
	unsigned int cur_floor_stack;
	unsigned int cur_c_limiter_gpu;
	unsigned int cur_f_limiter_gpu;
	unsigned int cur_c_limiter_stack;
	unsigned int cur_f_limiter_stack;
	unsigned int power_control;
	unsigned int dvfs_state;
	unsigned int shader_present;
	int power_count;
	unsigned int aging_enable;
	unsigned int avs_enable;
	unsigned int sb_version;
	unsigned int ptp_version;
	struct gpufreq_eb510_debug_opp_info opp_info;
	struct gpufreq_eb510_debug_limit_info limit_info;
	struct gpufreq_asensor_info asensor_info;
};

bool gpufreq_eb510_is_active(void);
int gpufreq_eb510_init(int ipi_channel, phys_addr_t shmem_pa, void *shmem_va,
		       unsigned int shmem_size, unsigned int dual_buck,
		       raw_spinlock_t *ipi_lock,
		       struct gpufreq_shared_status **out_shadow);
void gpufreq_eb510_exit(void);
void gpufreq_eb510_sync_fast(struct gpufreq_shared_status *shadow);
int gpufreq_eb510_get_limit_idx(enum gpufreq_target target,
				enum gpuppm_limit_type limit);
unsigned int gpufreq_eb510_get_limiter(enum gpufreq_target target,
				       enum gpuppm_limit_type limit);
unsigned int gpufreq_eb510_get_freq_by_idx(enum gpufreq_target target,
					   int oppidx);
unsigned int gpufreq_eb510_get_power_by_idx(enum gpufreq_target target,
					    int oppidx);
int gpufreq_eb510_get_oppidx_by_freq(enum gpufreq_target target,
				     unsigned int freq);
unsigned int gpufreq_eb510_get_leakage_power(enum gpufreq_target target,
					     unsigned int volt);
int gpufreq_eb510_power_control(enum gpufreq_power_state power);
int gpufreq_eb510_commit(enum gpufreq_target target, int oppidx);
int gpufreq_eb510_dual_commit(int gpu_oppidx, int stack_oppidx);
int gpufreq_eb510_set_limit(enum gpufreq_target target,
			    enum gpuppm_limiter limiter, int ceiling_info,
			    int floor_info);
int gpufreq_eb510_switch_limit(enum gpufreq_target target,
			       enum gpuppm_limiter limiter, int c_enable,
			       int f_enable);
int gpufreq_eb510_update_debug_opp_info(void);
int gpufreq_eb510_fix_target_oppidx(enum gpufreq_target target, int oppidx);
int gpufreq_eb510_fix_dual_target_oppidx(int gpu_oppidx, int stack_oppidx);
int gpufreq_eb510_fix_custom_freq_volt(enum gpufreq_target target,
				       unsigned int freq, unsigned int volt);
int gpufreq_eb510_fix_dual_custom_freq_volt(unsigned int fgpu,
					    unsigned int vgpu,
					    unsigned int fstack,
					    unsigned int vstack);
int gpufreq_eb510_set_mfgsys_config(enum gpufreq_config_target target,
				    enum gpufreq_config_value val);

#endif /* __GPUFREQ_EB_V510_H__ */
