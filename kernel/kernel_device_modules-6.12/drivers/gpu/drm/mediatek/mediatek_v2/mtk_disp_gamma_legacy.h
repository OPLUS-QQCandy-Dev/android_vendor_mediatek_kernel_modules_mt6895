/* SPDX-License-Identifier: GPL-2.0 */
/* Included by mtk_disp_gamma.c after its private implementation. */
#ifndef __MTK_DISP_GAMMA_LEGACY_IMPL_H__
#define __MTK_DISP_GAMMA_LEGACY_IMPL_H__

#include <linux/slab.h>

struct disp_gamma_legacy_request {
	const struct DISP_GAMMA_12BIT_LUT_T *lut;
	struct DISP_GAMMA_12BIT_LUT_T old_lut;
	struct mtk_ddp_comp *comp;
	unsigned int old_out;
	unsigned int old_config;
	unsigned int old_relay;
	int old_hw_init;
	bool old_lut_updated;
	bool old_right_updated;
	bool snapshot;
	bool sram_attempted;
	bool clock_held;
	bool power_held;
};

/* Never select an inactive SRAM bank from a cache left by a failed flush. */
static int disp_gamma_legacy_read_bank(struct mtk_ddp_comp *comp, u32 *bank)
{
	struct mtk_disp_gamma *gamma = comp_to_gamma(comp);

	*bank = readl(comp->regs + DISP_GAMMA_SHADOW_SRAM) & 3;
	if (comp->mtk_crtc->is_dual_pipe &&
	    ((readl(gamma->companion->regs + DISP_GAMMA_SHADOW_SRAM) ^ *bank) & 1))
		return -EIO;
	return 0;
}

/* Caller holds CRTC lock and the PQ cfg_done token. MT6895 uses manual flip. */
static int disp_gamma_legacy_config_12bit_lut(struct drm_crtc *crtc,
	struct cmdq_pkt *handle, void *data)
{
	struct disp_gamma_legacy_request *request = data;
	const struct DISP_GAMMA_12BIT_LUT_T *lut = request->lut;
	struct mtk_drm_private *priv;
	struct mtk_ddp_comp *comp;
	struct mtk_disp_gamma *gamma;
	struct mtk_disp_gamma_primary *primary;
	struct cmdq_pkt *sram;
	u32 bank;
	int ret;

	if (!crtc || !crtc->dev || !handle || !lut || (u32)lut->hw_id >= DISP_GAMMA_TOTAL)
		return -EINVAL;
	priv = crtc->dev->dev_private;
	if (!priv || !priv->data || priv->data->mmsys_id != MMSYS_MT6895)
		return -EOPNOTSUPP;
	comp = mtk_ddp_comp_sel_in_cur_crtc_path(to_mtk_crtc(crtc), MTK_DISP_GAMMA, 0);
	if (!comp)
		return -ENODEV;
	gamma = comp_to_gamma(comp);
	primary = gamma->primary_data;
	if (gamma->auto_flip != 0 ||
	    (primary->data_mode != HW_12BIT_MODE_IN_8BIT &&
	     primary->data_mode != HW_12BIT_MODE_IN_10BIT))
		return -EOPNOTSUPP;
	if (comp->mtk_crtc->is_dual_pipe && !gamma->companion)
		return -ENODEV;
	sram = primary->sram_pkt[GAMMA_USERSPACE];
	if (!sram)
		return -ENODEV;
	request->comp = comp;
	ret = disp_gamma_acquire_clock(comp);
	if (ret)
		return ret < 0 ? ret : -EIO;
	request->clock_held = true;
	ret = mtk_vidle_pq_power_get(__func__);
	if (ret)
		return ret < 0 ? ret : -EIO;
	request->power_held = true;

	mutex_lock(&primary->data_lock);
	ret = disp_gamma_legacy_read_bank(comp, &bank);
	if (ret)
		goto unlock_data;
	request->old_lut = primary->gamma_12b_lut;
	request->old_out = bank & 1;
	request->old_config = (bank >> 1) & 1;
	request->old_relay = primary->relay_state;
	request->old_hw_init = atomic_read(&primary->gamma_sram_hw_init);
	request->old_lut_updated = gamma->lut_updated;
	if (comp->mtk_crtc->is_dual_pipe)
		request->old_right_updated = comp_to_gamma(gamma->companion)->lut_updated;
	request->snapshot = true;
	primary->table_out_sel = request->old_out;
	primary->table_config_sel = request->old_config;
	disp_pq_set_test_flag(TEST_FLAG_GAMMALUT);
	primary->gamma_12b_lut = *lut;
	ret = disp_gamma_write_sram(comp, 0, GAMMA_USERSPACE);
	if (ret)
		goto unlock_data;
	if (comp->mtk_crtc->is_dual_pipe) {
		ret = disp_gamma_write_sram(gamma->companion, 0, GAMMA_USERSPACE);
		if (ret)
			goto unlock_data;
	}
	primary->table_out_sel = primary->table_config_sel;
	cmdq_pkt_refinalize(sram);
	request->sram_attempted = true;
	ret = cmdq_pkt_flush(sram);
	if (ret)
		goto unlock_data;

	disp_gamma_flip_sram(comp, handle);
	cmdq_pkt_write(handle, comp->cmdq_base, comp->regs_pa + DISP_GAMMA_CFG,
		GAMMA_LUT_EN, GAMMA_LUT_EN);
	if (comp->mtk_crtc->is_dual_pipe) {
		disp_gamma_flip_sram(gamma->companion, handle);
		cmdq_pkt_write(handle, gamma->companion->cmdq_base,
			gamma->companion->regs_pa + DISP_GAMMA_CFG, GAMMA_LUT_EN, GAMMA_LUT_EN);
	}
	ret = 0;
unlock_data:
	mutex_unlock(&primary->data_lock);
	if (!ret && !atomic_read(&primary->gamma_sram_hw_init)) {
		atomic_set(&primary->gamma_sram_hw_init, 1);
		disp_gamma_bypass(comp, 0, PQ_FEATURE_DEFAULT, handle);
	}
	return ret < 0 ? ret : ret ? -EIO : 0;
}

/* The outer packet has completed; clocks remain held while reading hardware. */
static void disp_gamma_legacy_complete(struct drm_crtc *crtc, void *data, int ret)
{
	struct disp_gamma_legacy_request *request = data;
	struct mtk_ddp_comp *comp = request->comp;
	struct mtk_disp_gamma *gamma;
	struct mtk_disp_gamma_primary *primary;
	u32 bank;

	(void)crtc;
	if (ret && request->snapshot) {
		gamma = comp_to_gamma(comp);
		primary = gamma->primary_data;
		mutex_lock(&primary->data_lock);
		primary->gamma_12b_lut = request->old_lut;
		primary->table_out_sel = request->old_out;
		primary->table_config_sel = request->old_config;
		primary->relay_state = request->old_relay;
		atomic_set(&primary->gamma_sram_hw_init, request->old_hw_init);
		gamma->lut_updated = request->old_lut_updated;
		if (comp->mtk_crtc->is_dual_pipe)
			comp_to_gamma(gamma->companion)->lut_updated = request->old_right_updated;
		if (request->sram_attempted) {
			/* A failed CMDQ may have executed partly; resync, not undo it. */
			if (disp_gamma_legacy_read_bank(comp, &bank))
				atomic_set(&primary->gamma_sram_hw_init, 0);
			primary->table_out_sel = bank & 1;
			primary->table_config_sel = (bank >> 1) & 1;
		}
		mutex_unlock(&primary->data_lock);
	}
	if (request->power_held)
		mtk_vidle_pq_power_put(__func__);
	if (request->clock_held)
		disp_gamma_release_clock(comp);
}

int disp_gamma_legacy_set_12bit_lut(struct drm_crtc *crtc,
	const struct DISP_GAMMA_12BIT_LUT_T *lut)
{
	struct disp_gamma_legacy_request *request;
	int ret;

	if (!lut)
		return -EINVAL;
	request = kzalloc(sizeof(*request), GFP_KERNEL);
	if (!request)
		return -ENOMEM;
	request->lut = lut;
	ret = mtk_pq_legacy_run_complete(crtc, disp_gamma_legacy_config_12bit_lut,
		disp_gamma_legacy_complete, request);
	kfree(request);
	return ret;
}
#endif
