/* SPDX-License-Identifier: GPL-2.0 */
#include <drm/drm_ioctl.h>
#include <linux/vmalloc.h>
#include "mtk_disp_pq_aux_legacy.h"

static struct mtk_ddp_comp *mtk_c3d_legacy_comp(struct mtk_drm_crtc *crtc)
{
    struct mtk_ddp_comp *comp = mtk_ddp_comp_sel_in_cur_crtc_path(
        crtc, MTK_DISP_C3D, 0);
    struct mtk_disp_c3d *c3d, *right;
    int words;

    if (!comp || comp->mtk_crtc != crtc)
        return ERR_PTR(-ENODEV);
    c3d = comp_to_c3d(comp);
    if (!c3d->primary_data)
        return ERR_PTR(-EAGAIN);
    if ((c3d->bin_num != 9 && c3d->bin_num != 17) ||
        c3d->lut_bit != 10 || c3d->auto_flip != 0)
        return ERR_PTR(-EOPNOTSUPP);
    words = c3d->bin_num * c3d->bin_num * c3d->bin_num;
    if (c3d->c3dlut_size != words * 3 || c3d->sram_start_addr != 0 ||
        c3d->sram_end_addr != (words - 1) * 4)
        return ERR_PTR(-EOPNOTSUPP);
    if (crtc->is_dual_pipe) {
        if (!c3d->companion || c3d->companion->mtk_crtc != crtc)
            return ERR_PTR(-EAGAIN);
        right = comp_to_c3d(c3d->companion);
        if (right->primary_data != c3d->primary_data ||
            right->bin_num != c3d->bin_num || right->lut_bit != 10 ||
            right->auto_flip != 0 || right->sram_start_addr != 0 ||
            right->sram_end_addr != c3d->sram_end_addr ||
            right->c3dlut_size != c3d->c3dlut_size)
            return ERR_PTR(-EOPNOTSUPP);
    }
    return comp;
}

static void mtk_c3d_legacy_sof(struct mtk_ddp_comp *comp)
{
    struct mtk_disp_c3d *c3d = comp_to_c3d(comp);
    struct mtk_disp_c3d_primary *primary = c3d->primary_data;
    unsigned long flags;
    bool wake;

    if (!primary || c3d->is_right_pipe || !comp->mtk_crtc ||
        !comp->mtk_crtc->pq_data ||
        atomic_read(&comp->mtk_crtc->pq_data->pipe_info_filled) != 1)
        return;
    spin_lock_irqsave(&primary->legacy_irq_lock, flags);
    primary->legacy_irq_available = true;
    wake = primary->legacy_event_enabled;
    spin_unlock_irqrestore(&primary->legacy_irq_lock, flags);
    if (wake)
        wake_up_interruptible(&primary->legacy_irq_wq);
}

static void mtk_c3d_legacy_eof(struct mtk_ddp_comp *comp)
{
    struct mtk_disp_c3d *c3d = comp_to_c3d(comp);
    struct mtk_disp_c3d_primary *primary = c3d->primary_data;
    unsigned long flags;

    if (!primary || c3d->is_right_pipe || !comp->mtk_crtc ||
        !comp->mtk_crtc->pq_data ||
        atomic_read(&comp->mtk_crtc->pq_data->pipe_info_filled) != 1)
        return;
    spin_lock_irqsave(&primary->legacy_irq_lock, flags);
    primary->legacy_irq_available = false;
    spin_unlock_irqrestore(&primary->legacy_irq_lock, flags);
}

static bool mtk_c3d_legacy_consume_irq(struct mtk_disp_c3d_primary *primary)
{
    unsigned long flags;
    bool ready;

    spin_lock_irqsave(&primary->legacy_irq_lock, flags);
    ready = primary->legacy_irq_available && primary->legacy_event_enabled;
    if (ready)
        primary->legacy_irq_available = false;
    spin_unlock_irqrestore(&primary->legacy_irq_lock, flags);
    return ready;
}

struct mtk_c3d_legacy_lut_request {
    struct mtk_legacy_disp_c3d_lut old;
    unsigned int *lut3d;
    struct mtk_ddp_comp *comp;
    unsigned int target_int[2];
    int bins, count;
    bool clock_held, power_held, touched;
};

static int mtk_c3d_legacy_write_lut(struct drm_crtc *crtc,
        struct cmdq_pkt *handle, void *data)
{
    struct mtk_c3d_legacy_lut_request *request = data;
    struct mtk_drm_crtc *mtk_crtc = to_mtk_crtc(crtc);
    struct mtk_disp_c3d *c3d;
    struct cmdq_pkt *sram;
    struct cmdq_client *client;
    struct mtk_ddp_comp *pipes[2];
    unsigned int cfg, active, packed, relay;
    int ret, i, pipe;

    request->comp = mtk_c3d_legacy_comp(mtk_crtc);
    if (IS_ERR(request->comp))
        return PTR_ERR(request->comp);
    if (request->comp->blank_mode)
        return -EAGAIN;
    c3d = comp_to_c3d(request->comp);
    if (c3d->bin_num != request->bins)
        return -EAGAIN;
    pipes[0] = request->comp;
    pipes[1] = c3d->companion;
    request->count = mtk_crtc->is_dual_pipe ? 2 : 1;
    ret = disp_c3d_acquire_clock(request->comp);
    if (ret)
        return ret == -1 ? -EAGAIN : ret;
    request->clock_held = true;
    ret = mtk_vidle_pq_power_get(__func__);
    if (ret)
        return ret < 0 ? ret : -EIO;
    request->power_held = true;
    client = mtk_crtc->gce_obj.client[CLIENT_PQ];
    if (!client)
        client = mtk_crtc->gce_obj.client[CLIENT_CFG];
    sram = cmdq_pkt_create(client);
    if (IS_ERR_OR_NULL(sram))
        return sram ? PTR_ERR(sram) : -ENOMEM;

    /* A private packet never overwrites native persistent SRAM/reuse state. */
    for (pipe = 0; pipe < request->count; pipe++) {
        cfg = readl(pipes[pipe]->regs + C3D_SRAM_CFG);
        active = (cfg >> 6) & 1;
        request->target_int[pipe] = !active;
        request->touched = true;
        if (((cfg >> 5) & 1) == active)
            mtk_ddp_write_mask_cpu(pipes[pipe],
                (active << 6) | (!active << 5) | BIT(4),
                C3D_SRAM_CFG, 0x7 << 4);
        cfg = readl(pipes[pipe]->regs + C3D_SRAM_CFG);
        if (((cfg >> 5) & 1) == ((cfg >> 6) & 1)) {
            ret = -EIO;
            goto destroy;
        }
        ret = cmdq_pkt_write(sram, pipes[pipe]->cmdq_base,
            pipes[pipe]->regs_pa + C3D_SRAM_RW_IF_0, 0, ~0U);
        if (ret)
            goto destroy;
        for (i = 0; i < c3d->c3dlut_size; i += 3) {
            packed = request->lut3d[i] | (request->lut3d[i + 1] << 10) |
                (request->lut3d[i + 2] << 20);
            ret = cmdq_pkt_write(sram, pipes[pipe]->cmdq_base,
                pipes[pipe]->regs_pa + C3D_SRAM_RW_IF_1, packed, ~0U);
            if (ret)
                goto destroy;
        }
    }
    ret = cmdq_pkt_flush(sram);
    if (ret)
        goto destroy;
    relay = c3d->primary_data->relay_state & ~(1U << PQ_FEATURE_DEFAULT);
    for (pipe = 0; pipe < request->count; pipe++) {
        ret = cmdq_pkt_write(handle, pipes[pipe]->cmdq_base,
            pipes[pipe]->regs_pa + C3D_CFG,
            C3D_ENGINE_EN | (relay ? C3D_RELAY_MODE : 0),
            C3D_ENGINE_EN | C3D_RELAY_MODE);
        if (ret)
            goto destroy;
        for (i = 0; i < 32; i += 2) {
            ret = cmdq_pkt_write(handle, pipes[pipe]->cmdq_base,
                pipes[pipe]->regs_pa + C3D_C1D_000_001 + i * 2,
                (request->old.lut1d[i] << 16) | request->old.lut1d[i + 1], ~0U);
            if (ret)
                goto destroy;
        }
        active = request->target_int[pipe];
        ret = cmdq_pkt_write(handle, pipes[pipe]->cmdq_base,
            pipes[pipe]->regs_pa + C3D_SRAM_CFG,
            (active << 6) | (!active << 5) | BIT(4), 0x7 << 4);
        if (ret)
            goto destroy;
    }
destroy:
    cmdq_pkt_destroy(sram);
    return ret > 0 ? -EIO : ret;
}

static void mtk_c3d_legacy_lut_complete(struct drm_crtc *crtc, void *data, int ret)
{
    struct mtk_c3d_legacy_lut_request *request = data;
    struct mtk_disp_c3d *c3d;
    struct mtk_disp_c3d_primary *primary;
    struct mtk_ddp_comp *pipes[2];
    unsigned int cfg;
    int i, pipe;

    if (IS_ERR_OR_NULL(request->comp))
        return;
    c3d = comp_to_c3d(request->comp);
    primary = c3d->primary_data;
    pipes[0] = request->comp;
    pipes[1] = c3d->companion;
    mutex_lock(&primary->data_lock);
    if (!ret) {
        memcpy(primary->c3d_reg.lut3d_reg, request->lut3d,
            c3d->c3dlut_size * sizeof(*request->lut3d));
        memcpy(primary->c3d_lut1d, request->old.lut1d,
            sizeof(primary->c3d_lut1d));
        for (i = 0; i < c3d->c3dlut_size; i += 3)
            primary->c3d_sram_cfg[i / 3] = request->lut3d[i] |
                (request->lut3d[i + 1] << 10) | (request->lut3d[i + 2] << 20);
        primary->relay_state &= ~(1U << PQ_FEATURE_DEFAULT);
        primary->set_lut_flag = false;
        primary->skip_update_sram = false;
        primary->update_sram_ignore = false;
        atomic_set(&primary->c3d_sram_hw_init, 1);
        for (pipe = 0; pipe < request->count; pipe++) {
            struct mtk_disp_c3d *current = comp_to_c3d(pipes[pipe]);

            current->has_set_1dlut = true;
            current->c3dlut_updated = true;
            atomic_set(&current->c3d_force_sram_apb, request->target_int[pipe]);
        }
    } else if (request->touched) {
        /* A failed parent flush may have executed part of the packet. */
        atomic_set(&primary->c3d_sram_hw_init, 0);
        primary->relay_state |= 1U << PQ_FEATURE_DEFAULT;
        for (pipe = 0; pipe < request->count; pipe++) {
            cfg = readl(pipes[pipe]->regs + C3D_SRAM_CFG);
            atomic_set(&comp_to_c3d(pipes[pipe])->c3d_force_sram_apb,
                (cfg >> 6) & 1);
            mtk_ddp_write_mask_cpu(pipes[pipe], C3D_RELAY_MODE,
                C3D_CFG, C3D_RELAY_MODE);
        }
    }
    mutex_unlock(&primary->data_lock);
    if (request->power_held)
        mtk_vidle_pq_power_put("mtk_c3d_legacy_write_lut");
    if (request->clock_held)
        disp_c3d_release_clock(request->comp);
}

static int mtk_c3d_legacy_set_lut(struct drm_crtc *crtc,
        const struct mtk_legacy_disp_c3d_lut *old)
{
    struct mtk_ddp_comp *comp = mtk_c3d_legacy_comp(to_mtk_crtc(crtc));
    struct mtk_c3d_legacy_lut_request request = { .old = *old };
    struct mtk_disp_c3d *c3d;
    unsigned int bytes;
    int i, ret;

    if (IS_ERR(comp))
        return PTR_ERR(comp);
    c3d = comp_to_c3d(comp);
    request.bins = c3d->bin_num;
    bytes = c3d->c3dlut_size * sizeof(*request.lut3d);
    for (i = 0; i < 32; i++)
        if (old->lut1d[i] > 0xffff)
            return -EINVAL;
    request.lut3d = kvmalloc(bytes, GFP_KERNEL);
    if (!request.lut3d)
        return -ENOMEM;
    if (copy_from_user(request.lut3d, u64_to_user_ptr(old->lut3d), bytes)) {
        ret = -EFAULT;
        goto out;
    }
    for (i = 0; i < c3d->c3dlut_size; i++) {
        if (request.lut3d[i] > 1023) {
            ret = -EINVAL;
            goto out;
        }
    }
    ret = mtk_pq_legacy_run_complete(crtc, mtk_c3d_legacy_write_lut,
        mtk_c3d_legacy_lut_complete, &request);
out:
    kvfree(request.lut3d);
    return ret;
}

struct mtk_c3d_legacy_bypass_request {
    int bypass;
    unsigned int relay;
    struct mtk_ddp_comp *comp;
};

static int mtk_c3d_legacy_bypass_config(struct drm_crtc *crtc,
        struct cmdq_pkt *handle, void *data)
{
    struct mtk_c3d_legacy_bypass_request *request = data;
    struct mtk_disp_c3d *c3d;
    int ret;

    request->comp = mtk_c3d_legacy_comp(to_mtk_crtc(crtc));
    if (IS_ERR(request->comp))
        return PTR_ERR(request->comp);
    c3d = comp_to_c3d(request->comp);
    request->relay = c3d->primary_data->relay_state;
    if (request->bypass)
        request->relay |= 1U << PQ_FEATURE_HAL_FEATURE_SWITCH;
    else
        request->relay &= ~(1U << PQ_FEATURE_HAL_FEATURE_SWITCH);
    ret = cmdq_pkt_write(handle, request->comp->cmdq_base,
        request->comp->regs_pa + C3D_CFG,
        request->relay ? C3D_RELAY_MODE : 0, C3D_RELAY_MODE);
    if (!ret && to_mtk_crtc(crtc)->is_dual_pipe)
        ret = cmdq_pkt_write(handle, c3d->companion->cmdq_base,
            c3d->companion->regs_pa + C3D_CFG,
            request->relay ? C3D_RELAY_MODE : 0, C3D_RELAY_MODE);
    return ret;
}

static void mtk_c3d_legacy_bypass_complete(struct drm_crtc *crtc, void *data, int ret)
{
    struct mtk_c3d_legacy_bypass_request *request = data;
    struct mtk_disp_c3d_primary *primary;

    if (ret)
        return;
    primary = comp_to_c3d(request->comp)->primary_data;
    mutex_lock(&primary->data_lock);
    primary->relay_state = request->relay;
    mutex_unlock(&primary->data_lock);
}

struct mtk_pq_aux_legacy_request {
    unsigned int cmd;
    union {
        struct mtk_legacy_disp_c3d_lut lut;
        struct mtk_legacy_disp_tdshp_reg tdshp;
        struct mtk_legacy_disp_dither_param dither;
        struct DISP_TDSHP_DISPLAY_SIZE size;
        unsigned int value;
    } data;
};

bool mtk_drm_is_pq_aux_legacy_ioctl(unsigned int cmd)
{
    switch (cmd) {
    case MTK_C3D_LEGACY_GET_BIN:
    case MTK_C3D_LEGACY_GET_IRQ:
    case MTK_C3D_LEGACY_EVENTCTL:
    case MTK_DITHER_LEGACY_SET_PARAM:
    case MTK_C3D_LEGACY_SET_LUT:
    case MTK_C3D_LEGACY_BYPASS:
    case MTK_TDSHP_LEGACY_SET_REG:
    case MTK_TDSHP_LEGACY_GET_SIZE:
        return true;
    default:
        return false;
    }
}

static int mtk_pq_aux_legacy_dispatch(struct drm_device *dev,
        void *data, struct drm_file *file_priv)
{
    struct mtk_pq_aux_legacy_request *request = data;
    struct mtk_drm_private *priv = dev->dev_private;
    struct drm_crtc *crtc = drm_crtc_from_index(dev, 0);
    struct mtk_drm_crtc *mtk_crtc;
    struct mtk_ddp_comp *comp;
    struct mtk_disp_c3d_primary *primary;
    struct mtk_c3d_legacy_bypass_request bypass = {};
    unsigned long flags;
    bool wake;

    if (!priv || !priv->data || priv->data->mmsys_id != MMSYS_MT6895)
        return -EOPNOTSUPP;
    if (!crtc)
        return -ENODEV;
    mtk_crtc = to_mtk_crtc(crtc);
    if (!mtk_crtc->pq_data || atomic_read(&mtk_crtc->pq_data->pipe_info_filled) != 1)
        return -EAGAIN;
    switch (request->cmd) {
    case MTK_DITHER_LEGACY_SET_PARAM:
        return mtk_disp_dither_legacy_set(crtc, &request->data.dither);
    case MTK_TDSHP_LEGACY_SET_REG:
        return mtk_disp_tdshp_legacy_set(crtc, &request->data.tdshp);
    case MTK_TDSHP_LEGACY_GET_SIZE:
        return mtk_disp_tdshp_legacy_size(crtc, &request->data.size);
    default:
        break;
    }
    comp = mtk_c3d_legacy_comp(mtk_crtc);
    if (IS_ERR(comp))
        return PTR_ERR(comp);
    primary = comp_to_c3d(comp)->primary_data;
    switch (request->cmd) {
    case MTK_C3D_LEGACY_GET_BIN:
        request->data.value = comp_to_c3d(comp)->bin_num;
        return 0;
    case MTK_C3D_LEGACY_GET_IRQ:
        return wait_event_interruptible(primary->legacy_irq_wq,
            mtk_c3d_legacy_consume_irq(primary));
    case MTK_C3D_LEGACY_EVENTCTL:
        spin_lock_irqsave(&primary->legacy_irq_lock, flags);
        primary->legacy_event_enabled = !!request->data.value;
        wake = primary->legacy_event_enabled && primary->legacy_irq_available;
        spin_unlock_irqrestore(&primary->legacy_irq_lock, flags);
        if (wake)
            wake_up_interruptible(&primary->legacy_irq_wq);
        if (request->data.value)
            mtk_crtc_check_trigger(mtk_crtc, false, true);
        return 0;
    case MTK_C3D_LEGACY_SET_LUT:
        return mtk_c3d_legacy_set_lut(crtc, &request->data.lut);
    case MTK_C3D_LEGACY_BYPASS:
        bypass.bypass = !!request->data.value;
        return mtk_pq_legacy_run_complete(crtc, mtk_c3d_legacy_bypass_config,
            mtk_c3d_legacy_bypass_complete, &bypass);
    default:
        return -ENOTTY;
    }
}

long mtk_drm_pq_aux_legacy_ioctl(struct file *filp, unsigned int cmd,
        unsigned long arg)
{
    struct mtk_pq_aux_legacy_request *request;
    int ret;

    if (!mtk_drm_is_pq_aux_legacy_ioctl(cmd))
        return -ENOTTY;
    request = kzalloc(sizeof(*request), GFP_KERNEL);
    if (!request)
        return -ENOMEM;
    request->cmd = cmd;
    if (copy_from_user(&request->data, (void __user *)arg, _IOC_SIZE(cmd))) {
        ret = -EFAULT;
        goto out;
    }
    ret = drm_ioctl_kernel(filp, mtk_pq_aux_legacy_dispatch, request, 0);
    if (!ret && copy_to_user((void __user *)arg, &request->data, _IOC_SIZE(cmd)))
        ret = -EFAULT;
out:
    kfree(request);
    return ret;
}
