// SPDX-License-Identifier: GPL-2.0
/*
 * Copyright (C) 2021 MediaTek Inc.
 *
 * Clean wire-ABI backend translating 6.12 gpufreq_v2 wrapper API calls to
 * official 5.10 GPUEB firmware IPI & shared-memory layout while maintaining
 * a shadow struct gpufreq_shared_status in kernel RAM for 6.12 consumers.
 */

#include <linux/bug.h>
#include <linux/io.h>
#include <linux/minmax.h>
#include <linux/soc/mediatek/mtk_tinysys_ipi.h>
#include <linux/string.h>
#include <linux/vmalloc.h>

#include <gpueb_ipi.h>
#include <gpufreq_eb_v510.h>
#include <gpufreq_v2.h>

struct gpufreq_eb510_fast_header {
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
};

static bool g_eb510_active;
static int g_eb510_ipi_ch = -1;
static unsigned int g_eb510_dual_buck;
static void __iomem *g_eb510_status_va;
static void __iomem *g_eb510_debug_va;
static unsigned int g_eb510_debug_size;
static raw_spinlock_t *g_eb510_ipi_lock;
static struct gpufreq_shared_status *g_eb510_shadow;
static struct gpufreq_eb510_ipi_data g_eb510_recv_msg;

bool gpufreq_eb510_is_active(void)
{
	return READ_ONCE(g_eb510_active);
}

static int eb510_limiter_to_wire(enum gpuppm_limiter limiter)
{
	switch (limiter) {
	case LIMIT_SEGMENT:
		return EB510_LIMIT_SEGMENT;
	case LIMIT_DEBUG:
		return EB510_LIMIT_DEBUG;
	case LIMIT_THERMAL_AP:
		return EB510_LIMIT_THERMAL_AP;
	case LIMIT_THERMAL_EB:
		return EB510_LIMIT_THERMAL_EB;
	case LIMIT_SRAMRC:
		return EB510_LIMIT_SRAMRC;
	case LIMIT_BATT_OC:
		return EB510_LIMIT_BATT_OC;
	case LIMIT_BATT_PERCENT:
		return EB510_LIMIT_BATT_PERCENT;
	case LIMIT_LOW_BATT:
		return EB510_LIMIT_LOW_BATT;
	case LIMIT_PBM:
		return EB510_LIMIT_PBM;
	case LIMIT_APIBOOST:
		return EB510_LIMIT_APIBOOST;
	case LIMIT_POWERHAL:
		return EB510_LIMIT_FPSGO;
	case LIMIT_GPM3:
	case LIMIT_PEAK_POWER:
	case LIMIT_FIXCMD:
	default:
		return -1;
	}
}

static unsigned int eb510_limiter_from_wire(unsigned int wire_limiter)
{
	switch (wire_limiter) {
	case EB510_LIMIT_SEGMENT:
		return LIMIT_SEGMENT;
	case EB510_LIMIT_DEBUG:
		return LIMIT_DEBUG;
	case EB510_LIMIT_THERMAL_AP:
		return LIMIT_THERMAL_AP;
	case EB510_LIMIT_THERMAL_EB:
		return LIMIT_THERMAL_EB;
	case EB510_LIMIT_SRAMRC:
		return LIMIT_SRAMRC;
	case EB510_LIMIT_BATT_OC:
		return LIMIT_BATT_OC;
	case EB510_LIMIT_BATT_PERCENT:
		return LIMIT_BATT_PERCENT;
	case EB510_LIMIT_LOW_BATT:
		return LIMIT_LOW_BATT;
	case EB510_LIMIT_PBM:
		return LIMIT_PBM;
	case EB510_LIMIT_APIBOOST:
		return LIMIT_APIBOOST;
	case EB510_LIMIT_FPSGO:
		return LIMIT_POWERHAL;
	default:
		return LIMIT_NUM;
	}
}

static int eb510_ipi_send_locked(const struct gpufreq_eb510_ipi_data *data)
{
	struct gpufreq_eb510_ipi_data tx = *data;
	int ret;

	if (tx.cmd_id < 0 || tx.cmd_id >= EB510_CMD_NUM) {
		GPUFREQ_LOGE("invalid eb510 IPI cmd: %d (EINVAL)", tx.cmd_id);
		return GPUFREQ_EINVAL;
	}

	ret = mtk_ipi_send_compl_to_gpueb(g_eb510_ipi_ch, IPI_SEND_POLLING,
					  (void *)&tx,
					  GPUFREQ_EB510_IPI_DATA_LEN,
					  IPI_TIMEOUT_MS);
	if (unlikely(ret != IPI_ACTION_DONE)) {
		GPUFREQ_LOGE("fail to send eb510 IPI ch:%d cmd:%d ret:%d",
			     g_eb510_ipi_ch, tx.cmd_id, ret);
		return GPUFREQ_EINVAL;
	}

	return GPUFREQ_SUCCESS;
}

static void eb510_apply_fast_header(const struct gpufreq_eb510_fast_header *hw,
				    struct gpufreq_shared_status *shadow)
{
	shadow->cur_oppidx_gpu = hw->cur_oppidx_gpu;
	shadow->cur_oppidx_stack = hw->cur_oppidx_stack;
	shadow->opp_num_gpu = hw->opp_num_gpu;
	shadow->opp_num_stack = hw->opp_num_stack;
	shadow->cur_fgpu = hw->cur_fgpu;
	shadow->cur_fstack = hw->cur_fstack;
	if (!shadow->cur_out_fgpu)
		shadow->cur_out_fgpu = hw->cur_fgpu;
	if (!shadow->cur_out_fstack)
		shadow->cur_out_fstack = hw->cur_fstack;
	shadow->prbc_info.avg_freq =
		g_eb510_dual_buck ? hw->cur_fstack : hw->cur_fgpu;

	shadow->cur_vgpu = hw->cur_vgpu;
	shadow->cur_vstack = hw->cur_vstack;
	shadow->cur_vsram_gpu = hw->cur_vsram_gpu;
	shadow->cur_vsram_stack = hw->cur_vsram_stack;
	shadow->cur_power_gpu = hw->cur_power_gpu;
	shadow->cur_power_stack = hw->cur_power_stack;
	shadow->max_power_gpu = hw->max_power_gpu;
	shadow->max_power_stack = hw->max_power_stack;
	shadow->min_power_gpu = hw->min_power_gpu;
	shadow->min_power_stack = hw->min_power_stack;

	shadow->power_control = hw->power_control;
	shadow->dvfs_state = hw->dvfs_state;
	shadow->shader_present = hw->shader_present;
	shadow->power_count = hw->power_count;
	shadow->aging_margin = hw->aging_enable;
	shadow->avs_enable = hw->avs_enable;
	shadow->avs_margin = hw->avs_enable;
	shadow->sb_version = hw->sb_version;
	shadow->ptp_version = hw->ptp_version;

	if (g_eb510_dual_buck) {
		shadow->cur_ceiling = hw->cur_ceiling_stack;
		shadow->cur_floor = hw->cur_floor_stack;
		shadow->cur_c_limiter =
			eb510_limiter_from_wire(hw->cur_c_limiter_stack);
		shadow->cur_f_limiter =
			eb510_limiter_from_wire(hw->cur_f_limiter_stack);
	} else {
		shadow->cur_ceiling = hw->cur_ceiling_gpu;
		shadow->cur_floor = hw->cur_floor_gpu;
		shadow->cur_c_limiter =
			eb510_limiter_from_wire(hw->cur_c_limiter_gpu);
		shadow->cur_f_limiter =
			eb510_limiter_from_wire(hw->cur_f_limiter_gpu);
	}
}

void gpufreq_eb510_sync_fast(struct gpufreq_shared_status *shadow)
{
	struct gpufreq_eb510_fast_header hw = {};

	if (unlikely(!g_eb510_status_va || !shadow))
		return;

	memcpy_fromio(&hw, g_eb510_status_va, sizeof(hw));
	eb510_apply_fast_header(&hw, shadow);
}

static void eb510_copy_opp_table_locked(enum gpufreq_eb510_ipi_cmd cmd,
					enum gpufreq_target target,
					int raw_count,
					struct gpufreq_opp_info *dst)
{
	struct gpufreq_eb510_ipi_data msg = {};
	unsigned int count;

	if (raw_count <= 0)
		return;

	count = min_t(unsigned int, (unsigned int)raw_count,
		      GPUFREQ_MAX_OPP_NUM);
	if (count * sizeof(*dst) > g_eb510_debug_size)
		count = g_eb510_debug_size / sizeof(*dst);
	if (!count)
		return;

	msg.cmd_id = cmd;
	msg.target = target;
	if (!eb510_ipi_send_locked(&msg) && !g_eb510_recv_msg.u.return_value)
		memcpy_fromio(dst, g_eb510_debug_va, count * sizeof(*dst));
}

static void eb510_apply_debug_opp_info(
	const struct gpufreq_eb510_debug_opp_info *info,
	bool is_stack,
	struct gpufreq_shared_status *shadow)
{
	if (is_stack) {
		shadow->cur_fmeter_fstack = info->fmeter_freq;
		shadow->cur_out_fstack =
			info->con1_freq ? info->con1_freq : info->cur_freq;
		shadow->cur_regulator_vstack = info->regulator_volt;
		shadow->cur_regulator_vsram_stack = info->regulator_vsram;
		shadow->opp_num_stack = info->opp_num;
		shadow->signed_opp_num_stack = info->signed_opp_num;
		shadow->temper_comp_norm_stack = info->temp_compensate;
		return;
	}

	shadow->cur_fmeter_fgpu = info->fmeter_freq;
	shadow->cur_out_fgpu =
		info->con1_freq ? info->con1_freq : info->cur_freq;
	shadow->cur_regulator_vgpu = info->regulator_volt;
	shadow->cur_regulator_vsram_gpu = info->regulator_vsram;
	shadow->buck_count = info->buck_count;
	shadow->mtcmos_count = info->mtcmos_count;
	shadow->cg_count = info->cg_count;
	shadow->power_count = info->power_count;
	shadow->segment_id = info->segment_id;
	shadow->opp_num_gpu = info->opp_num;
	shadow->signed_opp_num_gpu = info->signed_opp_num;
	shadow->dvfs_state = info->dvfs_state;
	shadow->shader_present = info->shader_present;
	shadow->aging_margin = info->aging_enable;
	shadow->avs_enable = info->avs_enable;
	shadow->avs_margin = info->avs_enable;
	shadow->gpm1_mode = info->gpm_enable;
	shadow->sb_version = info->sb_version;
	shadow->ptp_version = info->ptp_version;
	shadow->temper_comp_norm_gpu = info->temp_compensate;
}

static void eb510_populate_limit_table(
	const struct gpuppm_limit_info *wire_tbl,
	struct gpufreq_shared_status *shadow)
{
	unsigned int i;

	for (i = 0; i < LIMIT_NUM; i++) {
		memset(&shadow->limit_table[i], 0,
		       sizeof(shadow->limit_table[i]));
		shadow->limit_table[i].limiter = i;
		strscpy(shadow->limit_table[i].name, "N/A_EB510",
			sizeof(shadow->limit_table[i].name));
		shadow->limit_table[i].ceiling = GPUPPM_DEFAULT_IDX;
		shadow->limit_table[i].floor = GPUPPM_DEFAULT_IDX;
	}

	for (i = 0; i < EB510_LIMIT_NUM; i++) {
		unsigned int mapped = eb510_limiter_from_wire(i);

		if (mapped >= LIMIT_NUM)
			continue;
		shadow->limit_table[mapped] = wire_tbl[i];
		shadow->limit_table[mapped].limiter = mapped;
	}
}

int gpufreq_eb510_update_debug_opp_info(void)
{
	struct gpufreq_eb510_debug_opp_info gpu_opp = {};
	struct gpufreq_eb510_debug_opp_info stack_opp = {};
	struct gpufreq_eb510_debug_limit_info lim = {};
	struct gpufreq_asensor_info asensor = {};
	struct gpuppm_limit_info wire_lim[EB510_LIMIT_NUM] = {};
	struct gpufreq_eb510_ipi_data msg = {};
	enum gpufreq_target def_target =
		g_eb510_dual_buck ? TARGET_STACK : TARGET_GPU;
	bool got_gpu = false, got_stack = false, got_lim = false, got_tbl = false;
	unsigned long flags;
	int ret = GPUFREQ_SUCCESS;

	if (unlikely(!g_eb510_status_va || !g_eb510_shadow || !g_eb510_ipi_lock))
		return GPUFREQ_ENOENT;

	raw_spin_lock_irqsave(g_eb510_ipi_lock, flags);

	msg.cmd_id = EB510_CMD_GET_DEBUG_OPP_INFO;
	msg.target = TARGET_GPU;
	ret = eb510_ipi_send_locked(&msg);
	if (!ret) {
		memcpy_fromio(&gpu_opp,
			      g_eb510_status_va +
			      offsetof(struct gpufreq_eb510_shared_status,
				       opp_info),
			      sizeof(gpu_opp));
		got_gpu = true;
	}

	if (!ret && g_eb510_dual_buck) {
		memset(&msg, 0, sizeof(msg));
		msg.cmd_id = EB510_CMD_GET_DEBUG_OPP_INFO;
		msg.target = TARGET_STACK;
		ret = eb510_ipi_send_locked(&msg);
		if (!ret) {
			memcpy_fromio(&stack_opp,
				      g_eb510_status_va +
				      offsetof(struct gpufreq_eb510_shared_status,
					       opp_info),
				      sizeof(stack_opp));
			got_stack = true;
		}
	}

	if (!ret) {
		memset(&msg, 0, sizeof(msg));
		msg.cmd_id = EB510_CMD_GET_DEBUG_LIMIT_INFO;
		msg.target = def_target;
		ret = eb510_ipi_send_locked(&msg);
		if (!ret) {
			memcpy_fromio(&lim,
				      g_eb510_status_va +
				      offsetof(struct gpufreq_eb510_shared_status,
					       limit_info),
				      sizeof(lim));
			got_lim = true;
		}
	}

	if (!ret && g_eb510_debug_va &&
	    g_eb510_debug_size >= sizeof(wire_lim)) {
		memset(&msg, 0, sizeof(msg));
		msg.cmd_id = EB510_CMD_GET_LIMIT_TABLE;
		msg.target = def_target;
		if (!eb510_ipi_send_locked(&msg) &&
		    !g_eb510_recv_msg.u.return_value) {
			memcpy_fromio(wire_lim, g_eb510_debug_va,
				      sizeof(wire_lim));
			got_tbl = true;
		}
	}

	memcpy_fromio(&asensor,
		      g_eb510_status_va +
		      offsetof(struct gpufreq_eb510_shared_status,
			       asensor_info),
		      sizeof(asensor));

	raw_spin_unlock_irqrestore(g_eb510_ipi_lock, flags);

	if (got_gpu)
		eb510_apply_debug_opp_info(&gpu_opp, false, g_eb510_shadow);
	if (got_stack)
		eb510_apply_debug_opp_info(&stack_opp, true, g_eb510_shadow);
	if (got_lim) {
		g_eb510_shadow->cur_ceiling = lim.ceiling;
		g_eb510_shadow->cur_floor = lim.floor;
		g_eb510_shadow->cur_c_limiter =
			eb510_limiter_from_wire(lim.c_limiter);
		g_eb510_shadow->cur_f_limiter =
			eb510_limiter_from_wire(lim.f_limiter);
		g_eb510_shadow->cur_c_priority = lim.c_priority;
		g_eb510_shadow->cur_f_priority = lim.f_priority;
	}
	if (got_tbl)
		eb510_populate_limit_table(wire_lim, g_eb510_shadow);

	g_eb510_shadow->asensor_info = asensor;
	gpufreq_eb510_sync_fast(g_eb510_shadow);

	return ret;
}

int gpufreq_eb510_init(int ipi_channel, phys_addr_t shmem_pa, void *shmem_va,
		       unsigned int shmem_size, unsigned int dual_buck,
		       raw_spinlock_t *ipi_lock,
		       struct gpufreq_shared_status **out_shadow)
{
	struct gpufreq_shared_status *shadow;
	struct gpufreq_eb510_ipi_data msg = {};
	unsigned long flags;
	int ret;

	BUILD_BUG_ON(sizeof(struct gpufreq_eb510_ipi_data) != 32);
	BUILD_BUG_ON(offsetof(struct gpufreq_eb510_ipi_data, u.addr.status_base) != 8);
	BUILD_BUG_ON(offsetof(struct gpufreq_eb510_ipi_data, u.addr.debug_base) != 16);
	BUILD_BUG_ON(offsetof(struct gpufreq_eb510_ipi_data, u.addr.status_size) != 24);
	BUILD_BUG_ON(offsetof(struct gpufreq_eb510_ipi_data, u.addr.debug_size) != 28);
	BUILD_BUG_ON(offsetof(struct gpufreq_eb510_shared_status, opp_info) != 0x80);
	BUILD_BUG_ON(offsetof(struct gpufreq_eb510_shared_status, limit_info) != 0xdc);
	BUILD_BUG_ON(offsetof(struct gpufreq_eb510_shared_status, asensor_info) != 0xf4);
	BUILD_BUG_ON(sizeof(struct gpufreq_eb510_shared_status) != 0x158);
	BUILD_BUG_ON(sizeof(struct gpufreq_opp_info) != 24);
	BUILD_BUG_ON(sizeof(struct gpuppm_limit_info) != 44);

	if (!shmem_pa || !shmem_va ||
	    shmem_size <= GPUFREQ_EB510_STATUS_MEM_SZ ||
	    !ipi_lock || !out_shadow) {
		GPUFREQ_LOGE("invalid eb510 init args (pa=0x%llx size=%u)",
			     (unsigned long long)shmem_pa, shmem_size);
		return GPUFREQ_EINVAL;
	}

	shadow = vzalloc(sizeof(*shadow));
	if (!shadow)
		return GPUFREQ_ENOMEM;

	shadow->magic = GPUFREQ_MAGIC_NUMBER;
	shadow->dual_buck = dual_buck;
	shadow->active_sleep_control = 0;
	shadow->temperature = 30;
	strscpy(shadow->flavor, "mt6895-eb510", sizeof(shadow->flavor));

	g_eb510_ipi_ch = ipi_channel;
	g_eb510_dual_buck = dual_buck;
	g_eb510_status_va = (void __iomem *)shmem_va;
	g_eb510_debug_va = (void __iomem *)shmem_va + GPUFREQ_EB510_STATUS_MEM_SZ;
	g_eb510_debug_size = shmem_size - GPUFREQ_EB510_STATUS_MEM_SZ;
	g_eb510_ipi_lock = ipi_lock;
	g_eb510_shadow = shadow;

	ret = mtk_ipi_register(get_gpueb_ipidev(), g_eb510_ipi_ch, NULL, NULL,
			       (void *)&g_eb510_recv_msg);
	if (unlikely(ret != IPI_ACTION_DONE)) {
		GPUFREQ_LOGE("fail to register eb510 IPI ch:%d (%d)",
			     g_eb510_ipi_ch, ret);
		ret = GPUFREQ_EINVAL;
		goto err_free;
	}

	raw_spin_lock_irqsave(g_eb510_ipi_lock, flags);
	msg.cmd_id = EB510_CMD_INIT_SHARED_MEM;
	msg.u.addr.status_base = shmem_pa;
	msg.u.addr.debug_base = shmem_pa + GPUFREQ_EB510_STATUS_MEM_SZ;
	msg.u.addr.status_size = GPUFREQ_EB510_STATUS_MEM_SZ;
	msg.u.addr.debug_size = g_eb510_debug_size;
	ret = eb510_ipi_send_locked(&msg);
	if (!ret)
		ret = g_eb510_recv_msg.u.return_value;
	raw_spin_unlock_irqrestore(g_eb510_ipi_lock, flags);
	if (unlikely(ret)) {
		GPUFREQ_LOGE("eb510 CMD_INIT_SHARED_MEM failed (%d)", ret);
		ret = GPUFREQ_EINVAL;
		goto err_unreg;
	}

	gpufreq_eb510_sync_fast(shadow);

	raw_spin_lock_irqsave(g_eb510_ipi_lock, flags);
	eb510_copy_opp_table_locked(EB510_CMD_GET_WORKING_TABLE, TARGET_GPU,
				    shadow->opp_num_gpu,
				    shadow->working_table_gpu);
	if (dual_buck)
		eb510_copy_opp_table_locked(EB510_CMD_GET_WORKING_TABLE,
					    TARGET_STACK,
					    shadow->opp_num_stack,
					    shadow->working_table_stack);
	raw_spin_unlock_irqrestore(g_eb510_ipi_lock, flags);

	ret = gpufreq_eb510_update_debug_opp_info();
	if (unlikely(ret))
		GPUFREQ_LOGE("eb510 initial debug opp sync failed (%d)", ret);

	raw_spin_lock_irqsave(g_eb510_ipi_lock, flags);
	eb510_copy_opp_table_locked(EB510_CMD_GET_SIGNED_TABLE, TARGET_GPU,
				    shadow->signed_opp_num_gpu,
				    shadow->signed_table_gpu);
	if (dual_buck)
		eb510_copy_opp_table_locked(EB510_CMD_GET_SIGNED_TABLE,
					    TARGET_STACK,
					    shadow->signed_opp_num_stack,
					    shadow->signed_table_stack);
	raw_spin_unlock_irqrestore(g_eb510_ipi_lock, flags);

	*out_shadow = shadow;
	WRITE_ONCE(g_eb510_active, true);

	GPUFREQ_LOGI("eb510 adapter ready: pa=0x%llx opp_num=%d/%d signed=%d/%d seg=%u",
		     (unsigned long long)shmem_pa,
		     shadow->opp_num_gpu, shadow->opp_num_stack,
		     shadow->signed_opp_num_gpu, shadow->signed_opp_num_stack,
		     shadow->segment_id);

	return GPUFREQ_SUCCESS;

err_unreg:
	mtk_ipi_unregister(get_gpueb_ipidev(), g_eb510_ipi_ch);
err_free:
	g_eb510_status_va = NULL;
	g_eb510_debug_va = NULL;
	g_eb510_debug_size = 0;
	g_eb510_shadow = NULL;
	g_eb510_ipi_lock = NULL;
	g_eb510_ipi_ch = -1;
	vfree(shadow);
	return ret;
}

void gpufreq_eb510_exit(void)
{
	if (!xchg(&g_eb510_active, false))
		return;

	vfree(g_eb510_shadow);
	g_eb510_shadow = NULL;
	g_eb510_status_va = NULL;
	g_eb510_debug_va = NULL;
	g_eb510_debug_size = 0;
	g_eb510_ipi_lock = NULL;
	g_eb510_ipi_ch = -1;
}

int gpufreq_eb510_get_limit_idx(enum gpufreq_target target,
				enum gpuppm_limit_type limit)
{
	struct gpufreq_eb510_fast_header hw = {};

	if (unlikely(!g_eb510_status_va))
		return -1;

	memcpy_fromio(&hw, g_eb510_status_va, sizeof(hw));

	if (target == TARGET_STACK)
		return (limit == GPUPPM_CEILING) ?
		       (int)hw.cur_ceiling_stack : (int)hw.cur_floor_stack;

	return (limit == GPUPPM_CEILING) ?
	       (int)hw.cur_ceiling_gpu : (int)hw.cur_floor_gpu;
}

unsigned int gpufreq_eb510_get_limiter(enum gpufreq_target target,
				       enum gpuppm_limit_type limit)
{
	struct gpufreq_eb510_fast_header hw = {};
	unsigned int wire;

	if (unlikely(!g_eb510_status_va))
		return LIMIT_NUM;

	memcpy_fromio(&hw, g_eb510_status_va, sizeof(hw));

	if (target == TARGET_STACK)
		wire = (limit == GPUPPM_CEILING) ?
		       hw.cur_c_limiter_stack : hw.cur_f_limiter_stack;
	else
		wire = (limit == GPUPPM_CEILING) ?
		       hw.cur_c_limiter_gpu : hw.cur_f_limiter_gpu;

	return eb510_limiter_from_wire(wire);
}

static int eb510_send_and_sync(struct gpufreq_eb510_ipi_data *msg,
			       int *out_ret)
{
	unsigned long flags;
	int ret;

	if (unlikely(!g_eb510_ipi_lock))
		return GPUFREQ_ENODEV;

	raw_spin_lock_irqsave(g_eb510_ipi_lock, flags);
	ret = eb510_ipi_send_locked(msg);
	if (!ret && out_ret)
		*out_ret = g_eb510_recv_msg.u.return_value;
	raw_spin_unlock_irqrestore(g_eb510_ipi_lock, flags);

	gpufreq_eb510_sync_fast(g_eb510_shadow);
	return ret;
}

unsigned int gpufreq_eb510_get_freq_by_idx(enum gpufreq_target target,
					   int oppidx)
{
	struct gpufreq_eb510_ipi_data msg = {};
	unsigned long flags;
	unsigned int freq = 0;

	if (unlikely(!g_eb510_ipi_lock))
		return 0;

	raw_spin_lock_irqsave(g_eb510_ipi_lock, flags);
	msg.cmd_id = EB510_CMD_GET_FREQ_BY_IDX;
	msg.target = target;
	msg.u.oppidx = oppidx;
	if (!eb510_ipi_send_locked(&msg))
		freq = g_eb510_recv_msg.u.freq;
	raw_spin_unlock_irqrestore(g_eb510_ipi_lock, flags);

	return freq;
}

unsigned int gpufreq_eb510_get_power_by_idx(enum gpufreq_target target,
					    int oppidx)
{
	struct gpufreq_eb510_ipi_data msg = {};
	unsigned long flags;
	unsigned int power = 0;

	if (unlikely(!g_eb510_ipi_lock))
		return 0;

	raw_spin_lock_irqsave(g_eb510_ipi_lock, flags);
	msg.cmd_id = EB510_CMD_GET_POWER_BY_IDX;
	msg.target = target;
	msg.u.oppidx = oppidx;
	if (!eb510_ipi_send_locked(&msg))
		power = g_eb510_recv_msg.u.power;
	raw_spin_unlock_irqrestore(g_eb510_ipi_lock, flags);

	return power;
}

int gpufreq_eb510_get_oppidx_by_freq(enum gpufreq_target target,
				     unsigned int freq)
{
	struct gpufreq_eb510_ipi_data msg = {};
	unsigned long flags;
	int oppidx = -1;

	if (unlikely(!g_eb510_ipi_lock))
		return -1;

	raw_spin_lock_irqsave(g_eb510_ipi_lock, flags);
	msg.cmd_id = EB510_CMD_GET_OPPIDX_BY_FREQ;
	msg.target = target;
	msg.u.freq = freq;
	if (!eb510_ipi_send_locked(&msg))
		oppidx = g_eb510_recv_msg.u.oppidx;
	raw_spin_unlock_irqrestore(g_eb510_ipi_lock, flags);

	return oppidx;
}

unsigned int gpufreq_eb510_get_leakage_power(enum gpufreq_target target,
					     unsigned int volt)
{
	struct gpufreq_eb510_ipi_data msg = {};
	unsigned long flags;
	unsigned int p_leakage = 0;

	if (unlikely(!g_eb510_ipi_lock))
		return 0;

	raw_spin_lock_irqsave(g_eb510_ipi_lock, flags);
	msg.cmd_id = EB510_CMD_GET_LEAKAGE_POWER;
	msg.target = target;
	msg.u.volt = volt;
	if (!eb510_ipi_send_locked(&msg))
		p_leakage = g_eb510_recv_msg.u.power;
	raw_spin_unlock_irqrestore(g_eb510_ipi_lock, flags);

	return p_leakage;
}

int gpufreq_eb510_power_control(enum gpufreq_power_state power)
{
	struct gpufreq_eb510_ipi_data msg = {};
	int eb_ret = 0, ret;

	msg.cmd_id = EB510_CMD_POWER_CONTROL;
	msg.u.power_state = power;
	ret = eb510_send_and_sync(&msg, &eb_ret);

	return ret ? GPUFREQ_EINVAL : eb_ret;
}

int gpufreq_eb510_commit(enum gpufreq_target target, int oppidx)
{
	struct gpufreq_eb510_ipi_data msg = {};
	int eb_ret = 0, ret;

	msg.cmd_id = EB510_CMD_COMMIT;
	msg.target = target;
	msg.u.oppidx = oppidx;
	ret = eb510_send_and_sync(&msg, &eb_ret);

	return ret ? GPUFREQ_EINVAL : eb_ret;
}

int gpufreq_eb510_dual_commit(int gpu_oppidx, int stack_oppidx)
{
	int ret;

	if (g_eb510_dual_buck) {
		ret = gpufreq_eb510_commit(TARGET_STACK, stack_oppidx);
		if (!ret && gpu_oppidx >= 0 && gpu_oppidx != stack_oppidx)
			ret = gpufreq_eb510_commit(TARGET_GPU, gpu_oppidx);
		return ret;
	}

	return gpufreq_eb510_commit(TARGET_GPU, gpu_oppidx);
}

int gpufreq_eb510_set_limit(enum gpufreq_target target,
			    enum gpuppm_limiter limiter, int ceiling_info,
			    int floor_info)
{
	struct gpufreq_eb510_ipi_data msg = {};
	int wire_limiter = eb510_limiter_to_wire(limiter);
	int eb_ret = 0, ret;

	if (wire_limiter < 0)
		return GPUFREQ_SUCCESS;

	msg.cmd_id = EB510_CMD_SET_LIMIT;
	msg.target = target;
	msg.u.setlimit.limiter = (unsigned int)wire_limiter;
	msg.u.setlimit.ceiling_info = ceiling_info;
	msg.u.setlimit.floor_info = floor_info;
	ret = eb510_send_and_sync(&msg, &eb_ret);

	return ret ? GPUFREQ_EINVAL : eb_ret;
}

int gpufreq_eb510_switch_limit(enum gpufreq_target target,
			       enum gpuppm_limiter limiter, int c_enable,
			       int f_enable)
{
	struct gpufreq_eb510_ipi_data msg = {};
	int wire_limiter = eb510_limiter_to_wire(limiter);
	int eb_ret = 0, ret;

	if (wire_limiter < 0)
		return GPUFREQ_SUCCESS;

	msg.cmd_id = EB510_CMD_SWITCH_LIMIT;
	msg.target = target;
	msg.u.setlimit.limiter = (unsigned int)wire_limiter;
	msg.u.setlimit.ceiling_info = c_enable;
	msg.u.setlimit.floor_info = f_enable;
	ret = eb510_send_and_sync(&msg, &eb_ret);

	return ret ? GPUFREQ_EINVAL : eb_ret;
}

int gpufreq_eb510_fix_target_oppidx(enum gpufreq_target target, int oppidx)
{
	struct gpufreq_eb510_ipi_data msg = {};
	int eb_ret = 0, ret;

	msg.cmd_id = EB510_CMD_FIX_TARGET_OPPIDX;
	msg.target = target;
	msg.u.oppidx = oppidx;
	ret = eb510_send_and_sync(&msg, &eb_ret);

	return ret ? GPUFREQ_EINVAL : eb_ret;
}

int gpufreq_eb510_fix_dual_target_oppidx(int gpu_oppidx, int stack_oppidx)
{
	int ret;

	if (g_eb510_dual_buck) {
		ret = gpufreq_eb510_fix_target_oppidx(TARGET_STACK, stack_oppidx);
		if (!ret && gpu_oppidx != stack_oppidx)
			ret = gpufreq_eb510_fix_target_oppidx(TARGET_GPU,
							      gpu_oppidx);
		return ret;
	}

	return gpufreq_eb510_fix_target_oppidx(TARGET_GPU, gpu_oppidx);
}

int gpufreq_eb510_fix_custom_freq_volt(enum gpufreq_target target,
				       unsigned int freq, unsigned int volt)
{
	struct gpufreq_eb510_ipi_data msg = {};
	int eb_ret = 0, ret;

	msg.cmd_id = EB510_CMD_FIX_CUSTOM_FREQ_VOLT;
	msg.target = target;
	msg.u.custom.freq = freq;
	msg.u.custom.volt = volt;
	ret = eb510_send_and_sync(&msg, &eb_ret);

	return ret ? GPUFREQ_EINVAL : eb_ret;
}

int gpufreq_eb510_fix_dual_custom_freq_volt(unsigned int fgpu,
					    unsigned int vgpu,
					    unsigned int fstack,
					    unsigned int vstack)
{
	int ret;

	if (g_eb510_dual_buck) {
		ret = gpufreq_eb510_fix_custom_freq_volt(TARGET_STACK,
							 fstack, vstack);
		if (!ret && (fgpu != fstack || vgpu != vstack))
			ret = gpufreq_eb510_fix_custom_freq_volt(TARGET_GPU,
								 fgpu, vgpu);
		return ret;
	}

	return gpufreq_eb510_fix_custom_freq_volt(TARGET_GPU, fgpu, vgpu);
}

int gpufreq_eb510_set_mfgsys_config(enum gpufreq_config_target target,
				    enum gpufreq_config_value val)
{
	struct gpufreq_eb510_ipi_data msg = {};
	bool check_reply = false;
	int eb_ret = 0, ret;

	switch (target) {
	case CONFIG_TEST_MODE:
		msg.cmd_id = EB510_CMD_SET_TEST_MODE;
		check_reply = true;
		break;
	case CONFIG_STRESS_TEST:
		msg.cmd_id = EB510_CMD_SET_STRESS_TEST;
		break;
	case CONFIG_MARGIN:
		msg.cmd_id = EB510_CMD_SET_AGING_MODE;
		check_reply = true;
		break;
	case CONFIG_GPM1:
		msg.cmd_id = EB510_CMD_SET_GPM_MODE;
		break;
	default:
		return GPUFREQ_SUCCESS;
	}

	msg.u.mode = (unsigned int)val;
	ret = eb510_send_and_sync(&msg, &eb_ret);
	if (ret)
		return GPUFREQ_EINVAL;

	if (!check_reply)
		eb_ret = GPUFREQ_SUCCESS;

	if (!eb_ret && target == CONFIG_TEST_MODE && g_eb510_shadow)
		g_eb510_shadow->test_mode = (unsigned int)val;
	if (!eb_ret && target == CONFIG_STRESS_TEST && g_eb510_shadow)
		g_eb510_shadow->stress_test = (unsigned int)val;

	return eb_ret;
}
