/* SPDX-License-Identifier: GPL-2.0 */
#include "mtk_disp_pq_aux_legacy.h"

static struct mtk_ddp_comp *mtk_tdshp_legacy_comp(struct mtk_drm_crtc *crtc)
{
    struct mtk_ddp_comp *comp = mtk_ddp_comp_sel_in_cur_crtc_path(
        crtc, MTK_DISP_TDSHP, 0);
    struct mtk_disp_tdshp *tdshp, *right;

    if (!comp || comp->mtk_crtc != crtc)
        return ERR_PTR(-ENODEV);
    tdshp = comp_to_tdshp(comp);
    if (!tdshp->primary_data)
        return ERR_PTR(-EAGAIN);
    if (crtc->is_dual_pipe) {
        if (!tdshp->companion || tdshp->companion->mtk_crtc != crtc)
            return ERR_PTR(-EAGAIN);
        right = comp_to_tdshp(tdshp->companion);
        if (right->primary_data != tdshp->primary_data)
            return ERR_PTR(-EAGAIN);
    }
    return comp;
}

struct mtk_tdshp_legacy_request {
    struct TDSHP_CLARITY_REG *next;
    struct mtk_ddp_comp *comp;
};

static int mtk_tdshp_legacy_config(struct drm_crtc *crtc,
        struct cmdq_pkt *handle, void *data)
{
    struct mtk_tdshp_legacy_request *request = data;
    struct mtk_disp_tdshp *tdshp;
    struct mtk_disp_tdshp_primary *primary;
    struct TDSHP_CLARITY_REG *previous;
    int ret;

    request->comp = mtk_tdshp_legacy_comp(to_mtk_crtc(crtc));
    if (IS_ERR(request->comp))
        return PTR_ERR(request->comp);
    tdshp = comp_to_tdshp(request->comp);
    primary = tdshp->primary_data;
    mutex_lock(&primary->data_lock);
    previous = primary->tdshp_regs;
    if (previous)
        request->next->disp_clarity_regs = previous->disp_clarity_regs;
    /* The real register writer consumes kernel data through this cache. */
    primary->tdshp_regs = request->next;
    ret = disp_tdshp_write_tdshp_reg(request->comp, handle, 0);
    if (!ret && to_mtk_crtc(crtc)->is_dual_pipe)
        ret = disp_tdshp_write_tdshp_reg(tdshp->companion, handle, 0);
    primary->tdshp_regs = previous;
    if (!ret && primary->tdshp_reg_valid == DIRTY_NONE) {
        unsigned int relay = primary->relay_state & ~(1U << PQ_FEATURE_DEFAULT);

        ret = cmdq_pkt_write(handle, request->comp->cmdq_base,
            request->comp->regs_pa + DISP_TDSHP_CFG,
            relay ? TDSHP_RELAY_MODE : 0, TDSHP_RELAY_MODE);
        if (!ret && to_mtk_crtc(crtc)->is_dual_pipe)
            ret = cmdq_pkt_write(handle, tdshp->companion->cmdq_base,
                tdshp->companion->regs_pa + DISP_TDSHP_CFG,
                relay ? TDSHP_RELAY_MODE : 0, TDSHP_RELAY_MODE);
    }
    mutex_unlock(&primary->data_lock);
    return ret;
}

static void mtk_tdshp_legacy_complete(struct drm_crtc *crtc, void *data, int ret)
{
    struct mtk_tdshp_legacy_request *request = data;
    struct mtk_disp_tdshp_primary *primary;
    struct TDSHP_CLARITY_REG *previous;

    if (ret)
        return;
    primary = comp_to_tdshp(request->comp)->primary_data;
    mutex_lock(&primary->data_lock);
    previous = primary->tdshp_regs;
    primary->tdshp_regs = request->next;
    request->next = NULL;
    if (primary->tdshp_reg_valid == DIRTY_NONE)
        primary->relay_state &= ~(1U << PQ_FEATURE_DEFAULT);
    primary->tdshp_reg_valid |= TDSHP_REG_DIRTY;
    mutex_unlock(&primary->data_lock);
    kfree(previous);
}

int mtk_disp_tdshp_legacy_set(struct drm_crtc *crtc,
        const struct mtk_legacy_disp_tdshp_reg *old)
{
    struct mtk_tdshp_legacy_request request = {};
    int ret;

    if (!old)
        return -EINVAL;
    request.next = kzalloc(sizeof(*request.next), GFP_KERNEL);
    if (!request.next)
        return -ENOMEM;
    mtk_tdshp_legacy_convert(old, request.next);
    ret = mtk_pq_legacy_run_complete(crtc, mtk_tdshp_legacy_config,
        mtk_tdshp_legacy_complete, &request);
    kfree(request.next);
    return ret;
}

int mtk_disp_tdshp_legacy_size(struct drm_crtc *crtc,
        struct DISP_TDSHP_DISPLAY_SIZE *size)
{
    struct mtk_drm_crtc *mtk_crtc = to_mtk_crtc(crtc);
    struct mtk_ddp_comp *comp = mtk_tdshp_legacy_comp(mtk_crtc);
    struct mtk_disp_tdshp_primary *primary;
    u32 width = 0, height = 0;
    int ret;

    if (IS_ERR(comp))
        return PTR_ERR(comp);
    primary = comp_to_tdshp(comp)->primary_data;
    ret = wait_event_interruptible(primary->size_wq,
        READ_ONCE(primary->get_size_available));
    if (ret)
        return ret;
    DDP_MUTEX_LOCK_CONDITION(&mtk_crtc->lock, __func__, __LINE__, false);
    mtk_drm_crtc_get_panel_original_size(crtc, &width, &height);
    if (!width || !height) {
        width = crtc->mode.hdisplay;
        height = crtc->mode.vdisplay;
    }
    *size = primary->tdshp_size;
    size->lcm_width = width;
    size->lcm_height = height;
    DDP_MUTEX_UNLOCK_CONDITION(&mtk_crtc->lock, __func__, __LINE__, false);
    return 0;
}
