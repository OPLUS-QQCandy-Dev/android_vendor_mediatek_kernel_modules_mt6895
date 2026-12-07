/* SPDX-License-Identifier: GPL-2.0 */
#include "mtk_disp_pq_aux_legacy.h"

static struct mtk_ddp_comp *mtk_dither_legacy_comp(struct mtk_drm_crtc *crtc,
        bool color_detect)
{
    struct mtk_ddp_comp *comp;
    struct mtk_disp_dither *dither, *right;
    int num = mtk_ddp_comp_get_total_num_by_type(crtc, MTK_DISP_DITHER);

    comp = mtk_ddp_comp_sel_in_cur_crtc_path(crtc, MTK_DISP_DITHER,
        color_detect && num == 2 ? 1 : 0);
    if (!comp || comp->mtk_crtc != crtc)
        return ERR_PTR(-ENODEV);
    dither = comp_to_dither(comp);
    if (!dither->primary_data ||
        (color_detect && !dither->primary_data->pure_clr_param))
        return ERR_PTR(-EAGAIN);
    if (crtc->is_dual_pipe) {
        if (!dither->companion || dither->companion->mtk_crtc != crtc)
            return ERR_PTR(-EAGAIN);
        right = comp_to_dither(dither->companion);
        if (right->primary_data != dither->primary_data)
            return ERR_PTR(-EAGAIN);
    }
    return comp;
}

int mtk_disp_dither_legacy_color_detect_read(struct mtk_drm_crtc *crtc,
        unsigned int *value)
{
    struct mtk_ddp_comp *comp;

    if (!crtc || !value)
        return -EINVAL;
    comp = mtk_dither_legacy_comp(crtc, true);
    if (IS_ERR(comp))
        return PTR_ERR(comp);
    *value = comp_to_dither(comp)->primary_data->pure_clr_param->pure_clr_det;
    return 0;
}

int mtk_disp_dither_legacy_color_detect_restore(struct mtk_drm_crtc *crtc,
        unsigned int value)
{
    struct mtk_ddp_comp *comp;

    if (!crtc)
        return -EINVAL;
    comp = mtk_dither_legacy_comp(crtc, true);
    if (IS_ERR(comp))
        return PTR_ERR(comp);
    comp_to_dither(comp)->primary_data->pure_clr_param->pure_clr_det = value;
    return 0;
}

/* Called with the CRTC lock in the caller's existing CMDQ transaction. */
int mtk_disp_dither_legacy_color_detect(struct mtk_drm_crtc *crtc,
        struct cmdq_pkt *handle, int enable)
{
    struct mtk_ddp_comp *comp;
    unsigned int previous;
    int ret;

    if (!crtc || !handle || (enable != 0 && enable != 1))
        return -EINVAL;
    comp = mtk_dither_legacy_comp(crtc, true);
    if (IS_ERR(comp))
        return PTR_ERR(comp);
    if (!comp->funcs || !comp->funcs->user_cmd)
        return -EOPNOTSUPP;
    previous = comp_to_dither(comp)->primary_data->pure_clr_param->pure_clr_det;
    ret = comp->funcs->user_cmd(comp, handle, SET_COLOR_DETECT, &enable);
    if (!ret)
        ret = comp->funcs->user_cmd(comp, handle, SET_INTERRUPT, &enable);
    if (ret)
        comp_to_dither(comp)->primary_data->pure_clr_param->pure_clr_det = previous;
    return ret > 0 ? -EIO : ret;
}

struct mtk_dither_legacy_request {
    struct DISP_DITHER_PARAM param;
    struct mtk_ddp_comp *comp;
    unsigned int mode, relay;
    bool started;
};

static int mtk_dither_legacy_config(struct drm_crtc *crtc,
        struct cmdq_pkt *handle, void *data)
{
    struct mtk_dither_legacy_request *request = data;
    struct mtk_disp_dither_primary *primary;

    request->comp = mtk_dither_legacy_comp(to_mtk_crtc(crtc), false);
    if (IS_ERR(request->comp))
        return PTR_ERR(request->comp);
    primary = comp_to_dither(request->comp)->primary_data;
    request->mode = primary->dither_mode;
    request->relay = primary->relay_state;
    request->started = true;
    return disp_dither_cfg_set_dither_param(request->comp, handle,
        &request->param, sizeof(request->param));
}

static void mtk_dither_legacy_complete(struct drm_crtc *crtc, void *data, int ret)
{
    struct mtk_dither_legacy_request *request = data;
    struct mtk_disp_dither_primary *primary;

    if (!ret || !request->started)
        return;
    primary = comp_to_dither(request->comp)->primary_data;
    primary->dither_mode = request->mode;
    primary->relay_state = request->relay;
}

int mtk_disp_dither_legacy_set(struct drm_crtc *crtc,
        const struct mtk_legacy_disp_dither_param *old)
{
    struct mtk_dither_legacy_request request = {};

    if (!old || old->relay > 1 || old->mode >= 32)
        return -EINVAL;
    request.param.relay = old->relay;
    request.param.mode = old->mode;
    return mtk_pq_legacy_run_complete(crtc, mtk_dither_legacy_config,
        mtk_dither_legacy_complete, &request);
}
