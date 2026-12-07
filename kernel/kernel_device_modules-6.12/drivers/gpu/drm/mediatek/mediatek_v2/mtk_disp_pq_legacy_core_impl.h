/* SPDX-License-Identifier: GPL-2.0 */
/* Kernel-data entry points for the MT6895 5.10 userspace contract. */

static int mtk_pq_legacy_ready(struct drm_crtc *crtc)
{
    struct mtk_drm_private *priv;
    struct mtk_drm_crtc *mtk_crtc;

    if (!crtc || !crtc->dev)
        return -EINVAL;
    priv = crtc->dev->dev_private;
    if (!priv || !priv->data || priv->data->mmsys_id != MMSYS_MT6895)
        return -EOPNOTSUPP;
    mtk_crtc = to_mtk_crtc(crtc);
    if (!mtk_crtc->pq_data ||
        atomic_read(&mtk_crtc->pq_data->pipe_info_filled) != 1 ||
        !mtk_crtc->gce_obj.client[CLIENT_CFG])
        return -EAGAIN;
    return 0;
}

/* The callback runs with the CRTC lock and must not wait for userspace/IRQs. */
int mtk_pq_legacy_run_complete(struct drm_crtc *crtc,
        int (*config)(struct drm_crtc *, struct cmdq_pkt *, void *),
        void (*complete)(struct drm_crtc *, void *, int),
        void *data)
{
    struct mtk_drm_crtc *mtk_crtc;
    struct pq_common_data *pq_data;
    struct cmdq_pkt *pkt;
    long waited;
    int ret;

    if (!config)
        return -EINVAL;
    ret = mtk_pq_legacy_ready(crtc);
    if (ret)
        return ret;
    mtk_crtc = to_mtk_crtc(crtc);
    pq_data = mtk_crtc->pq_data;
    /* Share the native SRAM-update token before acquiring the CRTC lock. */
    waited = wait_event_interruptible_timeout(pq_data->cfg_done_wq,
        atomic_cmpxchg(&pq_data->cfg_done, 1, 0) == 1,
        msecs_to_jiffies(1000));
    if (waited <= 0)
        return waited < 0 ? (int)waited : -ETIMEDOUT;

    DDP_MUTEX_LOCK_CONDITION(&mtk_crtc->lock, __func__, __LINE__, false);
    ret = mtk_pq_legacy_ready(crtc);
    if (ret)
        goto unlock;
    if (!mtk_crtc->enabled) {
        ret = -EAGAIN;
        goto unlock;
    }
    mtk_drm_idlemgr_kick(__func__, crtc, 0);
    ret = mtk_vidle_user_power_keep(DISP_VIDLE_USER_CRTC);
    if (ret) {
        ret = ret < 0 ? ret : -EIO;
        goto release_power;
    }
    pkt = cmdq_pkt_create(mtk_crtc->gce_obj.client[CLIENT_CFG]);
    if (IS_ERR_OR_NULL(pkt)) {
        ret = pkt ? PTR_ERR(pkt) : -ENOMEM;
        goto release_power;
    }
    mtk_vidle_user_power_keep_by_gce(DISP_VIDLE_USER_DISP_CMDQ, pkt,
        mtk_get_gpr(mtk_crtc, pkt));
    mtk_crtc_wait_frame_done(mtk_crtc, pkt,
        mtk_crtc_with_sub_path(crtc, mtk_crtc->ddp_mode) ?
        DDP_SECOND_PATH : DDP_FIRST_PATH, 0);
    ret = config(crtc, pkt, data);
    mtk_vidle_user_power_release_by_gce(DISP_VIDLE_USER_DISP_CMDQ, pkt);
    if (!ret) {
        ret = cmdq_pkt_flush(pkt);
        if (ret > 0)
            ret = -EIO;
        if (!ret)
            mtk_crtc_check_trigger(mtk_crtc, true, false);
    } else if (ret > 0) {
        ret = -EIO;
    }
    if (complete)
        complete(crtc, data, ret);
    cmdq_pkt_destroy(pkt);
release_power:
    mtk_vidle_user_power_release(DISP_VIDLE_USER_CRTC);
unlock:
    DDP_MUTEX_UNLOCK_CONDITION(&mtk_crtc->lock, __func__, __LINE__, false);
    atomic_set(&pq_data->cfg_done, 1);
    wake_up_interruptible(&pq_data->cfg_done_wq);
    return ret;
}

int mtk_pq_legacy_run(struct drm_crtc *crtc,
        int (*config)(struct drm_crtc *, struct cmdq_pkt *, void *), void *data)
{
    return mtk_pq_legacy_run_complete(crtc, config, NULL, data);
}

struct mtk_pq_legacy_config_data {
    unsigned int pq_type;
    unsigned int cmd;
    unsigned int size;
    void *data;
};

static int mtk_pq_legacy_config_cb(struct drm_crtc *crtc,
        struct cmdq_pkt *pkt, void *data)
{
    struct mtk_pq_legacy_config_data *request = data;
    struct mtk_ddp_comp *comp;
    int i, j, ret;
    bool found = false;

    for_each_comp_in_cur_crtc_path(comp, to_mtk_crtc(crtc), i, j) {
        if (!comp || !disp_pq_is_comp_for_pq_type(request->pq_type, comp))
            continue;
        if (!comp->funcs || !comp->funcs->pq_frame_config)
            return -EOPNOTSUPP;
        found = true;
        ret = mtk_ddp_comp_pq_frame_config(comp, pkt, request->cmd,
            request->data, request->size);
        if (ret)
            return ret < 0 ? ret : -EIO;
    }
    return found ? 0 : -ENODEV;
}

int mtk_pq_legacy_config(struct drm_crtc *crtc, unsigned int pq_type,
        unsigned int cmd, void *data, unsigned int size)
{
    const struct pq_cmd_prop *prop = disp_pq_get_pq_cmd_prop(cmd);
    struct mtk_pq_legacy_config_data request = {
        .pq_type = pq_type, .cmd = cmd, .size = size, .data = data,
    };

    if (pq_type >= ARRAY_SIZE(pq_module_matches) ||
        pq_type == MTK_DISP_VIRTUAL_TYPE || !prop ||
        prop->size != size || !size || !data || size > PQ_MAX_DATA_SIZE_EXT)
        return -EINVAL;
    /* 12-bit Gamma has a lock-aware adapter; do not recurse into its lock. */
    if (cmd == PQ_GAMMA_SET_12BIT_GAMMALUT)
        return -EOPNOTSUPP;
    return mtk_pq_legacy_run(crtc, mtk_pq_legacy_config_cb, &request);
}

struct mtk_pq_legacy_bypass_data {
    unsigned int pq_type;
    unsigned int caller;
    int bypass;
};

static int mtk_pq_legacy_bypass_cb(struct drm_crtc *crtc,
        struct cmdq_pkt *pkt, void *data)
{
    struct mtk_pq_legacy_bypass_data *request = data;
    struct mtk_ddp_comp *comp;
    int i, j;
    bool found = false;

    for_each_comp_in_cur_crtc_path(comp, to_mtk_crtc(crtc), i, j) {
        if (!comp || !disp_pq_is_comp_for_pq_type(request->pq_type, comp))
            continue;
        if (!comp->funcs || !comp->funcs->bypass)
            return -EOPNOTSUPP;
        found = true;
        mtk_ddp_comp_bypass(comp, request->bypass, request->caller, pkt);
    }
    return found ? 0 : -ENODEV;
}

int mtk_pq_legacy_bypass(struct drm_crtc *crtc, unsigned int pq_type,
        int bypass, unsigned int caller)
{
    struct mtk_pq_legacy_bypass_data request = {
        .pq_type = pq_type, .caller = caller, .bypass = !!bypass,
    };

    if (pq_type >= ARRAY_SIZE(pq_module_matches) ||
        pq_type == MTK_DISP_VIRTUAL_TYPE || caller >= 32)
        return -EINVAL;
    return mtk_pq_legacy_run(crtc, mtk_pq_legacy_bypass_cb, &request);
}

static const unsigned int mtk_pq_legacy_persist_types[7] = {
    MTK_DISP_PQ_COLOR, MTK_DISP_PQ_CCORR, MTK_DISP_PQ_GAMMA,
    MTK_DISP_PQ_DITHER, MTK_DISP_PQ_AAL, MTK_DISP_PQ_C3D,
    MTK_DISP_PQ_TDSHP,
};

struct mtk_pq_legacy_persist_request {
    unsigned int *property;
    unsigned int dither_color_detect_before;
    bool dither_restore_needed;
};

static int mtk_pq_legacy_persist_config(struct drm_crtc *crtc,
        struct cmdq_pkt *pkt, void *data)
{
    struct pq_common_data *pq_data = to_mtk_crtc(crtc)->pq_data;
    struct mtk_pq_legacy_persist_request *request = data;
    unsigned int *property = request->property;
    struct mtk_pq_legacy_bypass_data bypass = {
        .caller = PQ_FEATURE_HAL_PROPERTY_DEBUG,
    };
    int i, ret;

    for (i = 0; i < ARRAY_SIZE(mtk_pq_legacy_persist_types); i++) {
        if (!!pq_data->legacy_persist_property[i] == !!property[i])
            continue;
        bypass.pq_type = mtk_pq_legacy_persist_types[i];
        bypass.bypass = !!property[i];
        ret = mtk_pq_legacy_bypass_cb(crtc, pkt, &bypass);
        if (ret)
            return ret;
    }
    if (pq_data->new_persist_property[DISP_PQ_DITHER_COLOR_DETECT] != property[9]) {
        ret = mtk_disp_dither_legacy_color_detect_read(to_mtk_crtc(crtc),
            &request->dither_color_detect_before);
        if (ret)
            return ret;
        request->dither_restore_needed = true;
        return mtk_disp_dither_legacy_color_detect(to_mtk_crtc(crtc), pkt, property[9]);
    }
    return 0;
}

static void mtk_pq_legacy_persist_complete(struct drm_crtc *crtc,
        void *data, int ret)
{
    struct pq_common_data *pq_data = to_mtk_crtc(crtc)->pq_data;
    struct mtk_pq_legacy_persist_request *request = data;
    unsigned int *property = request->property;
    int i;

    if (ret) {
        if (request->dither_restore_needed)
            mtk_disp_dither_legacy_color_detect_restore(to_mtk_crtc(crtc),
                request->dither_color_detect_before);
        return;
    }
    memcpy(pq_data->legacy_persist_property, property,
        sizeof(pq_data->legacy_persist_property));
    /* Old [7..9] are the new [0..2]; old bypass slots are never copied here. */
    for (i = 0; i < DISP_PQ_PERSIST_PROPERTY_MAX; i++) {
        pq_data->old_persist_property[i] = pq_data->new_persist_property[i];
        pq_data->new_persist_property[i] = property[i + 7];
    }
}

static int mtk_pq_legacy_persist_dispatch(struct drm_device *dev,
        void *data, struct drm_file *file_priv)
{
    struct mtk_drm_private *priv = dev->dev_private;
    struct drm_crtc *crtc;
    struct mtk_pq_legacy_persist_request request = { .property = data };

    if (!priv || !priv->data || priv->data->mmsys_id != MMSYS_MT6895)
        return -EOPNOTSUPP;
    crtc = priv->crtc[0];
    return mtk_pq_legacy_run_complete(crtc, mtk_pq_legacy_persist_config,
        mtk_pq_legacy_persist_complete, &request);
}

#define MTK_PQ_LEGACY_PERSIST DRM_IOWR(0x5f, unsigned int[32])
static_assert(MTK_PQ_LEGACY_PERSIST == 0xc080645f);

bool mtk_drm_is_pq_persist_legacy_ioctl(unsigned int cmd)
{
    return cmd == MTK_PQ_LEGACY_PERSIST;
}

long mtk_drm_pq_persist_legacy_ioctl(struct file *filp, unsigned int cmd,
        unsigned long arg)
{
    unsigned int property[32];
    int ret;

    if (!mtk_drm_is_pq_persist_legacy_ioctl(cmd))
        return -ENOTTY;
    if (copy_from_user(property, (void __user *)arg, sizeof(property)))
        return -EFAULT;
    ret = drm_ioctl_kernel(filp, mtk_pq_legacy_persist_dispatch, property, 0);
    if (!ret && copy_to_user((void __user *)arg, property, sizeof(property)))
        return -EFAULT;
    return ret;
}
