/* SPDX-License-Identifier: GPL-2.0 */
/* Exact 5.10 PQ ioctls for MT6895 vendor services. Included by mtk_drm_drv.c. */
#ifndef __MTK_DISP_COLOR_LEGACY_H__
#define __MTK_DISP_COLOR_LEGACY_H__

#include <linux/slab.h>
#include <linux/uaccess.h>
#include <drm/drm_ioctl.h>

#include "mtk_disp_color.h"
#include "mtk_disp_ccorr.h"
#include "mtk_disp_gamma.h"
#include "mtk_disp_pq_helper.h"

#define MTK_COLOR_510_GAMMA12 _IOWR(DRM_IOCTL_BASE, 0x5d, struct DISP_GAMMA_12BIT_LUT_T)
#define MTK_COLOR_510_CCORR _IOWR(DRM_IOCTL_BASE, 0x60, struct DRM_DISP_CCORR_COEF_T)
#define MTK_COLOR_510_EVENT _IOWR(DRM_IOCTL_BASE, 0x61, unsigned int)
#define MTK_COLOR_510_IRQ _IOWR(DRM_IOCTL_BASE, 0x62, unsigned int)
#define MTK_COLOR_510_GAMMA _IOWR(DRM_IOCTL_BASE, 0x63, struct DISP_GAMMA_LUT_T)
#define MTK_COLOR_510_INDEX _IOWR(DRM_IOCTL_BASE, 0x65, struct DISPLAY_PQ_T)
#define MTK_COLOR_510_REG _IOWR(DRM_IOCTL_BASE, 0x66, struct DISPLAY_COLOR_REG)
#define MTK_COLOR_510_BYPASS _IOWR(DRM_IOCTL_BASE, 0x6a, unsigned int)
#define MTK_COLOR_510_WINDOW _IOWR(DRM_IOCTL_BASE, 0x6b, struct DISP_PQ_WIN_PARAM)
#define MTK_COLOR_510_GAMMA_BYPASS _IOWR(DRM_IOCTL_BASE, 0x89, unsigned int)
#define MTK_COLOR_510_GET_CAPS _IOWR(DRM_IOCTL_BASE, 0x94, struct mtk_drm_pq_caps_info)
#define MTK_COLOR_510_SET_CAPS _IOWR(DRM_IOCTL_BASE, 0x95, struct mtk_drm_pq_caps_info)
#define MTK_COLOR_510_AIBLD _IOWR(DRM_IOCTL_BASE, 0x98, bool)

struct mtk_color_510_request {
	unsigned int cmd;
	void *data;
};

static bool mtk_drm_is_color_legacy_ioctl(unsigned int cmd)
{
	switch (cmd) {
	case MTK_COLOR_510_GAMMA12:
	case MTK_COLOR_510_CCORR:
	case MTK_COLOR_510_EVENT:
	case MTK_COLOR_510_IRQ:
	case MTK_COLOR_510_GAMMA:
	case MTK_COLOR_510_INDEX:
	case MTK_COLOR_510_REG:
	case MTK_COLOR_510_BYPASS:
	case MTK_COLOR_510_WINDOW:
	case MTK_COLOR_510_GAMMA_BYPASS:
	case MTK_COLOR_510_GET_CAPS:
	case MTK_COLOR_510_SET_CAPS:
	case MTK_COLOR_510_AIBLD:
		return true;
	default:
		return false;
	}
}

static int mtk_color_510_index(struct drm_crtc *crtc,
	struct cmdq_pkt *handle, void *data)
{
	struct mtk_ddp_comp *comp = mtk_ddp_comp_sel_in_cur_crtc_path(
		to_mtk_crtc(crtc), MTK_DISP_COLOR, 0);
	struct mtk_disp_color *color;
	int ret;

	(void)handle;
	if (!comp)
		return -ENODEV;
	if (!comp->funcs || !comp->funcs->pq_ioctl_transact)
		return -EOPNOTSUPP;
	color = container_of(comp, struct mtk_disp_color, ddp_comp);
	mutex_lock(&color->primary_data->data_lock);
	ret = mtk_ddp_comp_pq_ioctl_transact(comp, PQ_COLOR_SET_PQINDEX,
		data, sizeof(struct DISPLAY_PQ_T));
	mutex_unlock(&color->primary_data->data_lock);
	return ret;
}

static int mtk_color_510_dispatch(struct drm_device *dev, void *data,
	struct drm_file *file_priv)
{
	struct mtk_color_510_request *request = data;
	struct mtk_drm_private *priv = dev->dev_private;
	struct drm_crtc *crtc;
	struct mtk_ddp_comp *comp;
	struct mtk_drm_crtc *mtk_crtc;
	void *payload = request->data;
	bool aibld;

	(void)file_priv;
	if (!priv || !priv->data || priv->data->mmsys_id != MMSYS_MT6895)
		return -EOPNOTSUPP;
	crtc = priv->crtc[0];
	if (!crtc || !payload)
		return -EINVAL;
	mtk_crtc = to_mtk_crtc(crtc);
	if (!mtk_crtc->pq_data || atomic_read(&mtk_crtc->pq_data->pipe_info_filled) != 1)
		return -EAGAIN;

	switch (request->cmd) {
	case MTK_COLOR_510_CCORR:
		return disp_ccorr_legacy_set_coef(crtc, payload);
	case MTK_COLOR_510_GAMMA12:
		return disp_gamma_legacy_set_12bit_lut(crtc, payload);
	case MTK_COLOR_510_GAMMA:
		if ((u32)((struct DISP_GAMMA_LUT_T *)payload)->hw_id >= DISP_GAMMA_TOTAL)
			return -EINVAL;
		return mtk_pq_legacy_config(crtc, MTK_DISP_PQ_GAMMA,
			PQ_GAMMA_SET_GAMMALUT, payload, sizeof(struct DISP_GAMMA_LUT_T));
	case MTK_COLOR_510_INDEX:
		return mtk_pq_legacy_run(crtc, mtk_color_510_index, payload);
	case MTK_COLOR_510_REG:
		return mtk_pq_legacy_config(crtc, MTK_DISP_PQ_COLOR,
			PQ_COLOR_SET_COLOR_REG, payload, sizeof(struct DISPLAY_COLOR_REG));
	case MTK_COLOR_510_WINDOW:
		return mtk_pq_legacy_run(crtc, disp_color_legacy_set_window, payload);
	case MTK_COLOR_510_BYPASS:
		return mtk_pq_legacy_bypass(crtc, MTK_DISP_PQ_COLOR,
			!!*(unsigned int *)payload, PQ_FEATURE_HAL_FEATURE_SWITCH);
	case MTK_COLOR_510_GAMMA_BYPASS:
		return mtk_pq_legacy_bypass(crtc, MTK_DISP_PQ_GAMMA,
			!!*(unsigned int *)payload, PQ_FEATURE_HAL_FEATURE_SWITCH);
	case MTK_COLOR_510_GET_CAPS:
		return disp_ccorr_legacy_get_caps(crtc,
			&((struct mtk_drm_pq_caps_info *)payload)->ccorr_caps);
	case MTK_COLOR_510_SET_CAPS:
		return mtk_pq_legacy_run(crtc, disp_ccorr_legacy_set_caps, payload);
	case MTK_COLOR_510_IRQ:
		return disp_ccorr_legacy_get_irq(crtc, payload);
	case MTK_COLOR_510_EVENT:
	case MTK_COLOR_510_AIBLD:
		comp = mtk_ddp_comp_sel_in_cur_crtc_path(mtk_crtc, MTK_DISP_CCORR, 0);
		if (!comp)
			return -ENODEV;
		if (!comp->funcs || !comp->funcs->pq_ioctl_transact)
			return -EOPNOTSUPP;
		if (request->cmd == MTK_COLOR_510_EVENT)
			return mtk_ddp_comp_pq_ioctl_transact(comp, PQ_CCORR_EVENTCTL,
				payload, sizeof(unsigned int));
		aibld = !!*(u8 *)payload;
		return mtk_ddp_comp_pq_ioctl_transact(comp, PQ_CCORR_AIBLD_CV_MODE,
			&aibld, sizeof(aibld));
	default:
		return -ENOTTY;
	}
}

static long mtk_drm_color_legacy_ioctl(struct file *filp, unsigned int cmd,
	unsigned long arg)
{
	struct mtk_color_510_request request;
	unsigned int size;
	int ret;

	if (!mtk_drm_is_color_legacy_ioctl(cmd))
		return -ENOTTY;
	size = _IOC_SIZE(cmd);
	request.cmd = cmd;
	request.data = memdup_user((void __user *)arg, size);
	if (IS_ERR(request.data))
		return PTR_ERR(request.data);
	ret = drm_ioctl_kernel(filp, mtk_color_510_dispatch, &request, 0);
	if (!ret && copy_to_user((void __user *)arg, request.data, size))
		ret = -EFAULT;
	kfree(request.data);
	return ret;
}
#endif
