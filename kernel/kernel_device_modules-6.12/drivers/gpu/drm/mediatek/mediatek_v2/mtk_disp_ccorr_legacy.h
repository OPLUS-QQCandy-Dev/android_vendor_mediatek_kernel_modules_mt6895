/* SPDX-License-Identifier: GPL-2.0 */
/* Included by mtk_disp_ccorr.c after its private implementation. */
#ifndef __MTK_DISP_CCORR_LEGACY_IMPL_H__
#define __MTK_DISP_CCORR_LEGACY_IMPL_H__

static int disp_ccorr_legacy_check(struct drm_crtc *crtc)
{
	struct mtk_drm_private *priv;

	if (!crtc || !crtc->dev)
		return -EINVAL;
	priv = crtc->dev->dev_private;
	if (!priv || !priv->data || priv->data->mmsys_id != MMSYS_MT6895)
		return -EOPNOTSUPP;
	return 0;
}

struct disp_ccorr_legacy_coef_request {
	const struct DRM_DISP_CCORR_COEF_T *legacy;
#ifdef CONFIG_LEDS_BRIGHTNESS_CHANGED
	unsigned int connector_id;
	unsigned int backlight;
	bool set_backlight;
#endif
};

/* Caller holds the CRTC lock through mtk_pq_legacy_run(). */
static int disp_ccorr_legacy_config_coef(struct drm_crtc *crtc,
	struct cmdq_pkt *handle, void *data)
{
	struct disp_ccorr_legacy_coef_request *request = data;
	const struct DRM_DISP_CCORR_COEF_T *legacy = request->legacy;
	struct DRM_DISP_CCORR_COEF_T converted;
	struct mtk_ddp_comp *comp;
	struct mtk_disp_ccorr *ccorr;
	int ret = disp_ccorr_legacy_check(crtc);

	if (ret)
		return ret;
	if (!legacy || !handle || (u32)legacy->hw_id >= DRM_DISP_CCORR_TOTAL)
		return -EINVAL;
	comp = mtk_ddp_comp_sel_in_cur_crtc_path(to_mtk_crtc(crtc),
		MTK_DISP_CCORR, legacy->hw_id);
	if (!comp)
		return -ENODEV;
	ccorr = comp_to_ccorr(comp);
	if (ccorr->is_linear != DRM_DISP_LINEAR &&
	    ccorr->is_linear != DRM_DISP_NONLINEAR)
		return -EINVAL;
	if (comp->mtk_crtc->is_dual_pipe && !ccorr->companion)
		return -ENODEV;
	converted = *legacy;
	/* The old first word is a hardware index, not a linear selector. */
	converted.linear = ccorr->is_linear;
#ifdef CONFIG_LEDS_BRIGHTNESS_CHANGED
	if (to_mtk_crtc(crtc)->pq_data->new_persist_property[DISP_PQ_CCORR_SILKY_BRIGHTNESS] &&
	    legacy->silky_bright_flag == 1 && legacy->FinalBacklight != 0) {
		struct mtk_ddp_comp *output = mtk_ddp_comp_request_output(to_mtk_crtc(crtc));

		if (!output)
			return -ENODEV;
		ret = mtk_ddp_comp_io_cmd(output, NULL, GET_CONNECTOR_ID,
			&request->connector_id);
		if (ret < 0 || !request->connector_id)
			return ret < 0 ? ret : -ENODEV;
		request->backlight = legacy->FinalBacklight;
		request->set_backlight = true;
	}
#endif
	/* The LED callback re-enters the CRTC lock; defer it until after flush. */
	converted.silky_bright_flag = 0;
	return disp_ccorr_cfg_set_ccorr(comp, handle, &converted,
		sizeof(converted));
}

int disp_ccorr_legacy_set_coef(struct drm_crtc *crtc,
	const struct DRM_DISP_CCORR_COEF_T *coef)
{
	struct disp_ccorr_legacy_coef_request request = { .legacy = coef };
	int ret;

	if (!coef)
		return -EINVAL;
	ret = mtk_pq_legacy_run(crtc, disp_ccorr_legacy_config_coef, &request);
	if (ret)
		return ret;
#ifdef CONFIG_LEDS_BRIGHTNESS_CHANGED
	if (request.set_backlight)
		return mtk_leds_brightness_set(request.connector_id, request.backlight,
			0, 1U << SET_BACKLIGHT_LEVEL);
#endif
	return 0;
}

static int disp_ccorr_legacy_collect_caps(struct drm_crtc *crtc,
	struct drm_mtk_ccorr_caps *caps)
{
	struct mtk_drm_crtc *mtk_crtc = to_mtk_crtc(crtc);
	struct mtk_ddp_comp *comp;
	struct mtk_disp_ccorr *ccorr;
	unsigned int i;

	comp = mtk_ddp_comp_sel_in_cur_crtc_path(mtk_crtc, MTK_DISP_CCORR, 0);
	if (!comp)
		return -ENODEV;
	ccorr = comp_to_ccorr(comp);
	*caps = ccorr->primary_data->disp_ccorr_caps;
	if (!caps->ccorr_number || caps->ccorr_number > 2)
		return -EINVAL;
	caps->ccorr_linear = 0;
	for (i = 0; i < caps->ccorr_number; ++i) {
		comp = mtk_ddp_comp_sel_in_cur_crtc_path(mtk_crtc, MTK_DISP_CCORR, i);
		if (!comp)
			return -ENODEV;
		ccorr = comp_to_ccorr(comp);
		if (ccorr->is_linear != DRM_DISP_NONLINEAR &&
		    ccorr->is_linear != DRM_DISP_LINEAR)
			return -EINVAL;
		caps->ccorr_linear |= ccorr->is_linear << (i * 4);
	}
	return 0;
}

int disp_ccorr_legacy_get_caps(struct drm_crtc *crtc,
	struct drm_mtk_ccorr_caps *caps)
{
	struct mtk_drm_crtc *mtk_crtc;
	int ret = disp_ccorr_legacy_check(crtc);

	if (ret)
		return ret;
	if (!caps)
		return -EINVAL;
	mtk_crtc = to_mtk_crtc(crtc);
	mutex_lock(&mtk_crtc->lock);
	ret = disp_ccorr_legacy_collect_caps(crtc, caps);
	mutex_unlock(&mtk_crtc->lock);
	return ret;
}

/* Old SET_CAPS only changes the linear mask; bit depth/count stay hardware data. */
int disp_ccorr_legacy_set_caps(struct drm_crtc *crtc,
	struct cmdq_pkt *handle, void *data)
{
	const struct drm_mtk_ccorr_caps *requested = data;
	struct drm_mtk_ccorr_caps current;
	struct mtk_ddp_comp *comp;
	struct mtk_disp_ccorr *ccorr;
	unsigned int i, mask;
	int ret = disp_ccorr_legacy_check(crtc);

	(void)handle;
	if (ret)
		return ret;
	if (!requested)
		return -EINVAL;
	ret = disp_ccorr_legacy_collect_caps(crtc, &current);
	if (ret)
		return ret;
	mask = requested->ccorr_linear;
	if (mask & ~(current.ccorr_number == 2 ? 0x11U : 0x1U))
		return -EINVAL;
	/* Validate both pipes before changing any component. */
	for (i = 0; i < current.ccorr_number; ++i) {
		comp = mtk_ddp_comp_sel_in_cur_crtc_path(to_mtk_crtc(crtc), MTK_DISP_CCORR, i);
		ccorr = comp_to_ccorr(comp);
		if (comp->mtk_crtc->is_dual_pipe && !ccorr->companion)
			return -ENODEV;
	}
	for (i = 0; i < current.ccorr_number; ++i) {
		comp = mtk_ddp_comp_sel_in_cur_crtc_path(to_mtk_crtc(crtc), MTK_DISP_CCORR, i);
		ccorr = comp_to_ccorr(comp);
		mutex_lock(&ccorr->primary_data->data_lock);
		ccorr->is_linear = (mask >> (i * 4)) & 1;
		ccorr->primary_data->disp_ccorr_caps.ccorr_linear = mask;
		if (comp->mtk_crtc->is_dual_pipe)
			comp_to_ccorr(ccorr->companion)->is_linear = ccorr->is_linear;
		mutex_unlock(&ccorr->primary_data->data_lock);
	}
	comp = mtk_ddp_comp_sel_in_cur_crtc_path(to_mtk_crtc(crtc), MTK_DISP_CCORR, 0);
	return disp_ccorr_update_dispsys_helper(comp, crtc->dev);
}

/* Blocking IRQ waits must be called without the CRTC lock. */
int disp_ccorr_legacy_get_irq(struct drm_crtc *crtc, int *backlight)
{
	int ret = disp_ccorr_legacy_check(crtc);
#ifdef CONFIG_LEDS_BRIGHTNESS_CHANGED
	struct mtk_ddp_comp *comp;
	struct mtk_disp_ccorr_primary *primary;
	struct mtk_pq_disp_info info = {0};
	struct mtk_panel_params *params;
#endif

	if (ret)
		return ret;
	if (!backlight)
		return -EINVAL;
#ifdef CONFIG_LEDS_BRIGHTNESS_CHANGED
	comp = mtk_ddp_comp_sel_in_cur_crtc_path(to_mtk_crtc(crtc), MTK_DISP_CCORR, 0);
	if (!comp)
		return -ENODEV;
	primary = comp_to_ccorr(comp)->primary_data;
	atomic_set(&primary->ccorr_is_init_valid, 1);
	ret = disp_ccorr_wait_irq(comp);
	if (ret)
		return ret;
	ret = disp_ccorr_copy_backlight_to_user(comp, &info);
	if (ret)
		return ret;
	*backlight = info.backlight;
	params = mtk_drm_get_lcm_ext_params(crtc);
	if (params && params->f_high_pwm_en)
		*backlight += 10 << 16;
	/* The legacy RM692E5-only FPS flag has no modern state on this target. */
	return 0;
#else
	return -EOPNOTSUPP;
#endif
}
#endif
