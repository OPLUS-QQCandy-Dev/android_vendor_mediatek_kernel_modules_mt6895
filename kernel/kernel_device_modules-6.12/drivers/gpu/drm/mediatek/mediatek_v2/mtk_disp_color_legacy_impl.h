/* SPDX-License-Identifier: GPL-2.0 */
/* Included by mtk_disp_color.c after its private implementation. */
#ifndef __MTK_DISP_COLOR_LEGACY_IMPL_H__
#define __MTK_DISP_COLOR_LEGACY_IMPL_H__

/* Reuses COLOR's real split-window register path without nested CRTC locking. */
int disp_color_legacy_set_window(struct drm_crtc *crtc,
	struct cmdq_pkt *handle, void *data)
{
	struct mtk_drm_private *priv;
	struct mtk_ddp_comp *comp;
	struct mtk_disp_color *color;
	struct mtk_disp_color_primary *primary;
	const struct DISP_PQ_WIN_PARAM *window = data;

	if (!crtc || !crtc->dev || !handle || !window)
		return -EINVAL;
	priv = crtc->dev->dev_private;
	if (!priv || !priv->data || priv->data->mmsys_id != MMSYS_MT6895)
		return -EOPNOTSUPP;
	comp = mtk_ddp_comp_sel_in_cur_crtc_path(to_mtk_crtc(crtc), MTK_DISP_COLOR, 0);
	if (!comp)
		return -ENODEV;
	color = comp_to_color(comp);
	primary = color->primary_data;
	if (comp->mtk_crtc->is_dual_pipe && !color->companion)
		return -ENODEV;
	mutex_lock(&primary->data_lock);
	disp_color_set_window(comp, (struct DISP_PQ_WIN_PARAM *)data, handle);
	if (comp->mtk_crtc->is_dual_pipe)
		disp_color_set_window(color->companion, (struct DISP_PQ_WIN_PARAM *)data, handle);
	mutex_unlock(&primary->data_lock);
	return 0;
}
#endif
