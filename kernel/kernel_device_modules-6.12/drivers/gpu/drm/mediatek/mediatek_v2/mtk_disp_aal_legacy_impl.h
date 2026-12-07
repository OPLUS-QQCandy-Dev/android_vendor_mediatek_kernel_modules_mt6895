
/* Legacy 5.10 AAL service adapter: MT6895 and DRE3-disabled DT only. */
struct mtk_aal_legacy_request {
	unsigned int cmd;
	union {
		struct mtk_legacy_disp_aal_initreg init;
		struct mtk_legacy_disp_aal_param param;
		struct mtk_legacy_disp_aal_hist hist;
		struct mtk_legacy_disp_dre30_init dre;
		struct mtk_legacy_disp_aal_display_size size;
		unsigned int value;
	} data;
};

bool mtk_drm_is_aal_legacy_ioctl(unsigned int cmd)
{
	switch (cmd) {
	case MTK_AAL_LEGACY_INIT_REG:
	case MTK_AAL_LEGACY_GET_HIST:
	case MTK_AAL_LEGACY_SET_PARAM:
	case MTK_AAL_LEGACY_EVENTCTL:
	case MTK_AAL_LEGACY_INIT_DRE30:
	case MTK_AAL_LEGACY_GET_SIZE:
	case MTK_AAL_LEGACY_TRIGGER:
		return true;
	default:
		return false;
	}
}

static struct mtk_ddp_comp *mtk_aal_legacy_comp(struct drm_device *dev)
{
	struct mtk_drm_private *priv = dev->dev_private;
	struct mtk_ddp_comp *comp;
	struct mtk_disp_aal *aal;

	if (!priv || !priv->data || priv->data->mmsys_id != MMSYS_MT6895)
		return ERR_PTR(-EOPNOTSUPP);
	comp = priv->ddp_comp[DDP_COMPONENT_AAL0];
	if (!comp || !comp->mtk_crtc || !comp->mtk_crtc->pq_data)
		return ERR_PTR(-EAGAIN);
	if (atomic_read(&comp->mtk_crtc->pq_data->pipe_info_filled) != 1)
		return ERR_PTR(-EAGAIN);
	aal = comp_to_aal(comp);
	if (!aal->primary_data || !aal->primary_data->aal_fo)
		return ERR_PTR(-EAGAIN);
	if (!aal->primary_data->aal_fo->mtk_aal_support)
		return ERR_PTR(-EOPNOTSUPP);
	/* Do not silently activate the unadapted DRE3 pointer/tiling protocol. */
	if (aal->primary_data->aal_fo->mtk_dre30_support)
		return ERR_PTR(-EOPNOTSUPP);
	if (comp->mtk_crtc->is_dual_pipe && !aal->companion)
		return ERR_PTR(-EAGAIN);
	return comp;
}

static int mtk_aal_legacy_submit(struct mtk_ddp_comp *comp,
		struct DISP_AAL_INITREG *init, struct DISP_AAL_PARAM *param)
{
	struct mtk_drm_crtc *crtc = comp->mtk_crtc;
	struct mtk_disp_aal *aal = comp_to_aal(comp);
	struct cmdq_pkt *pkt;
	union {
		struct DISP_AAL_INITREG init;
		struct DISP_AAL_PARAM param;
	} previous;
	int previous_valid;
	int ret;

	DDP_MUTEX_LOCK_CONDITION(&crtc->lock, __func__, __LINE__, false);
	if (!crtc->enabled || comp->blank_mode) {
		ret = -EAGAIN;
		goto unlock;
	}
	if (init && init->isdual != crtc->is_dual_pipe) {
		ret = -EINVAL;
		goto unlock;
	}
	mtk_drm_idlemgr_kick(__func__, &crtc->base, 0);
	ret = mtk_vidle_user_power_keep(DISP_VIDLE_USER_CRTC);
	if (ret) {
		ret = ret < 0 ? ret : -EIO;
		goto release_power;
	}
	pkt = cmdq_pkt_create(crtc->gce_obj.client[CLIENT_CFG]);
	if (IS_ERR_OR_NULL(pkt)) {
		ret = pkt ? PTR_ERR(pkt) : -ENOMEM;
		goto release_power;
	}
	mtk_vidle_user_power_keep_by_gce(DISP_VIDLE_USER_DISP_CMDQ, pkt, 0);
	mtk_crtc_wait_frame_done(crtc, pkt,
		mtk_crtc_with_sub_path(&crtc->base, crtc->ddp_mode) ?
		DDP_SECOND_PATH : DDP_FIRST_PATH, 0);
	if (init) {
		previous.init = aal->primary_data->init_regs;
		previous_valid = atomic_read(&aal->primary_data->is_init_regs_valid);
		ret = disp_aal_set_init_reg(comp, pkt, init);
	} else {
		previous.param = aal->primary_data->aal_param;
		previous_valid = aal->primary_data->aal_param_valid;
		memcpy(&aal->primary_data->aal_param, param, sizeof(*param));
		ret = disp_aal_set_param(comp, pkt, param);
	}
	mtk_vidle_user_power_release_by_gce(DISP_VIDLE_USER_DISP_CMDQ, pkt);
	if (!ret)
		ret = cmdq_pkt_flush(pkt);
	if (ret > 0)
		ret = -EIO;
	cmdq_pkt_destroy(pkt);
	if (ret) {
		if (init) {
			aal->primary_data->init_regs = previous.init;
			atomic_set(&aal->primary_data->is_init_regs_valid, previous_valid);
		} else {
			aal->primary_data->aal_param = previous.param;
			aal->primary_data->aal_param_valid = previous_valid;
		}
	} else if (init) {
		/* Publish success before modeset can take the CRTC lock. */
		aal->primary_data->legacy_aal_active = true;
		atomic_set(&aal->primary_data->legacy_need_config,
			init->width != aal->primary_data->size.width ||
			init->height != aal->primary_data->size.height);
	}
release_power:
	mtk_vidle_user_power_release(DISP_VIDLE_USER_CRTC);
unlock:
	DDP_MUTEX_UNLOCK_CONDITION(&crtc->lock, __func__, __LINE__, false);
	return ret;
}

static int mtk_aal_legacy_set_param(struct mtk_ddp_comp *comp,
		struct mtk_legacy_disp_aal_param *old)
{
	struct mtk_disp_aal *aal = comp_to_aal(comp);
	struct mtk_disp_aal_primary *pdata = aal->primary_data;
	struct pq_common_data *pq = comp->mtk_crtc->pq_data;
	struct mtk_ddp_comp *output;
	struct DISP_AAL_PARAM param;
	unsigned int connector_id = 0;
	int backlight, ret;
	bool ccorr_silky = pq->new_persist_property[DISP_PQ_CCORR_SILKY_BRIGHTNESS];
	bool gamma_silky = pq->new_persist_property[DISP_PQ_GAMMA_SILKY_BRIGHTNESS];
	bool set_backlight = ccorr_silky ? !old->silky_bright_flag : !gamma_silky;

	if (old->FinalBacklight < 0 || old->allowPartial < 0 || old->allowPartial > 1)
		return -EINVAL;
	/* Preserve the original off/DRE-custom + CCORR-silky early return. */
	if (!((pdata->dre_en & 1) && pdata->dre_en != DRE_EN_BY_CUSTOM_LIB) &&
		ccorr_silky && old->silky_bright_flag)
		return 0;
	/* The old gamma-silky branch had its gamma/LED call under #if 0.
	 * Keep its curve update, without adding a gamma or backlight update. */
	if (set_backlight) {
#if !IS_ENABLED(CONFIG_LEDS_MTK_MODULE)
		return -EOPNOTSUPP;
#endif
		output = mtk_ddp_comp_request_output(comp->mtk_crtc);
		if (!output)
			return -ENODEV;
		ret = mtk_ddp_comp_io_cmd(output, NULL, GET_CONNECTOR_ID, &connector_id);
		if (ret < 0 || !connector_id)
			return ret < 0 ? ret : -ENODEV;
	}

	mtk_aal_legacy_param_to_new(old, &param);
	ret = mtk_aal_legacy_submit(comp, NULL, &param);
	if (ret)
		return ret;
	atomic_set(&pdata->allowPartial, param.allowPartial);
	backlight = atomic_read(&pdata->backlight_notified) ? param.FinalBacklight : 0;
	if (set_backlight) {
#if IS_ENABLED(CONFIG_LEDS_MTK_MODULE)
		ret = mtk_leds_brightness_set(connector_id, backlight, 0,
				1U << SET_BACKLIGHT_LEVEL);
#else
		ret = -EOPNOTSUPP;
#endif
		if (!ret)
			pdata->backlight_set = backlight;
	}
	mtk_crtc_check_trigger(comp->mtk_crtc, param.refreshLatency == 33, true);
	return ret;
}

static bool mtk_aal_legacy_hist_ready(struct mtk_ddp_comp *comp)
{
	struct mtk_disp_aal *aal = comp_to_aal(comp);
	struct mtk_ddp_comp *right;

	if (!atomic_read(&aal->hist_available) ||
		!READ_ONCE(comp->mtk_crtc->enabled) ||
		atomic_read(&aal->primary_data->should_stop))
		return false;
	if (!READ_ONCE(comp->mtk_crtc->is_dual_pipe))
		return true;
	/* Component objects persist; topology is revalidated under CRTC lock. */
	right = READ_ONCE(aal->companion);
	return right && atomic_read(&comp_to_aal(right)->hist_available);
}

static int mtk_aal_legacy_get_hist(struct mtk_ddp_comp *comp,
		struct mtk_legacy_disp_aal_hist *old)
{
	struct mtk_disp_aal *aal = comp_to_aal(comp);
	struct mtk_disp_aal *right;
	struct mtk_disp_aal_primary *pdata = aal->primary_data;
	struct DISP_AAL_HIST *hist;
	unsigned long flags;
	int ret;

	hist = kzalloc(sizeof(*hist), GFP_KERNEL);
	if (!hist)
		return -ENOMEM;
	for (;;) {
		/* Suspend keeps the old blocking contract; signals remain errors. */
		ret = wait_event_interruptible(pdata->hist_wq,
			mtk_aal_legacy_hist_ready(comp));
		if (ret)
			break;
		DDP_MUTEX_LOCK_CONDITION(&comp->mtk_crtc->lock, __func__, __LINE__, false);
		right = NULL;
		if (comp->mtk_crtc->is_dual_pipe) {
			if (!aal->companion ||
				aal->companion->mtk_crtc != comp->mtk_crtc ||
				comp_to_aal(aal->companion)->primary_data != pdata) {
				DDP_MUTEX_UNLOCK_CONDITION(&comp->mtk_crtc->lock, __func__, __LINE__, false);
				ret = -EAGAIN;
				break;
			}
			right = comp_to_aal(aal->companion);
		}
		spin_lock_irqsave(&pdata->hist_lock, flags);
		/* Another consumer or a modeset may have consumed/reset it. */
		if (!atomic_read(&aal->hist_available) ||
			(right && !atomic_read(&right->hist_available)) ||
			!READ_ONCE(comp->mtk_crtc->enabled) ||
			atomic_read(&pdata->should_stop)) {
			spin_unlock_irqrestore(&pdata->hist_lock, flags);
			DDP_MUTEX_UNLOCK_CONDITION(&comp->mtk_crtc->lock, __func__, __LINE__, false);
			continue;
		}
		/* DRE3 is off: no nested usercopy and no retained user pointer. */
		*hist = pdata->hist;
		hist->dre30_hist = 0;
		hist->panel_type = atomic_read(&pdata->panel_type);
		hist->essStrengthIndex = pdata->ess_level;
		hist->ess_enable = pdata->ess_en;
		hist->dre_enable = pdata->dre_en;
		hist->fps = pdata->fps;
		hist->pipeLineNum = right ? 2 : 1;
		hist->srcWidth = right ? pdata->dual_size.width : pdata->size.width;
		hist->srcHeight = right ? pdata->dual_size.height : pdata->size.height;
		if (atomic_xchg(&pdata->hal_force_update, 0))
			hist->serviceFlags |= AAL_SERVICE_FORCE_UPDATE;
		pdata->hist.serviceFlags = 0;
		atomic_set(&aal->hist_available, 0);
		atomic_set(&aal->dre20_hist_is_ready, 0);
		if (right) {
			atomic_set(&right->hist_available, 0);
			atomic_set(&right->dre20_hist_is_ready, 0);
		}
		atomic_xchg(&pdata->force_event_en, 0);
		mtk_aal_legacy_hist_from_new(hist, old,
			atomic_read(&pdata->legacy_need_config));
		spin_unlock_irqrestore(&pdata->hist_lock, flags);
		DDP_MUTEX_UNLOCK_CONDITION(&comp->mtk_crtc->lock, __func__, __LINE__, false);
		break;
	}
	kfree(hist);
	return ret;
}

static int mtk_aal_legacy_dispatch(struct drm_device *dev, void *data,
		struct drm_file *file_priv)
{
	struct mtk_aal_legacy_request *request = data;
	struct mtk_ddp_comp *comp = mtk_aal_legacy_comp(dev);
	struct mtk_disp_aal *aal;
	struct DISP_AAL_INITREG init;
	struct DISP_AAL_DISPLAY_SIZE size = {};
	unsigned int events;
	int ret;

	if (IS_ERR(comp))
		return PTR_ERR(comp);
	aal = comp_to_aal(comp);
	switch (request->cmd) {
	case MTK_AAL_LEGACY_INIT_REG:
		mtk_aal_legacy_init_to_new(&request->data.init, &init);
		if (init.width <= 0 || init.height <= 0 ||
			init.isdual != comp->mtk_crtc->is_dual_pipe)
			return -EINVAL;
		return mtk_aal_legacy_submit(comp, &init, NULL);
	case MTK_AAL_LEGACY_GET_HIST:
		return mtk_aal_legacy_get_hist(comp, &request->data.hist);
	case MTK_AAL_LEGACY_SET_PARAM:
		return mtk_aal_legacy_set_param(comp, &request->data.param);
	case MTK_AAL_LEGACY_EVENTCTL:
		events = request->data.value ? AAL_EVENT_EN : 0;
		return disp_aal_act_eventctl(comp, &events);
	case MTK_AAL_LEGACY_INIT_DRE30:
	case MTK_AAL_LEGACY_TRIGGER:
		/* Exact old no-op when mtk_dre30_support is false. */
		return 0;
	case MTK_AAL_LEGACY_GET_SIZE:
		ret = wait_event_interruptible(aal->primary_data->size_wq,
			aal->primary_data->get_size_available);
		if (ret)
			return ret;
		DDP_MUTEX_LOCK_CONDITION(&comp->mtk_crtc->lock, __func__, __LINE__, false);
		size = comp->mtk_crtc->is_dual_pipe ?
			aal->primary_data->dual_size : aal->primary_data->size;
		DDP_MUTEX_UNLOCK_CONDITION(&comp->mtk_crtc->lock, __func__, __LINE__, false);
		memset(&request->data.size, 0, sizeof(request->data.size));
		request->data.size.width = size.width;
		request->data.size.height = size.height;
		request->data.size.isdualpipe = size.isdualpipe;
		return 0;
	default:
		return -ENOTTY;
	}
}

long mtk_drm_aal_legacy_ioctl(struct file *filp, unsigned int cmd,
		unsigned long arg)
{
	struct mtk_aal_legacy_request *request;
	int ret;

	if (!mtk_drm_is_aal_legacy_ioctl(cmd))
		return -ENOTTY;
	request = kzalloc(sizeof(*request), GFP_KERNEL);
	if (!request)
		return -ENOMEM;
	request->cmd = cmd;
	if (copy_from_user(&request->data, (void __user *)arg, _IOC_SIZE(cmd))) {
		ret = -EFAULT;
		goto out;
	}
	/* Old descriptors used only DRM_UNLOCKED (now implicit), flags = 0. */
	ret = drm_ioctl_kernel(filp, mtk_aal_legacy_dispatch, request, 0);
	if (!ret && copy_to_user((void __user *)arg, &request->data, _IOC_SIZE(cmd)))
		ret = -EFAULT;
out:
	kfree(request);
	return ret;
}
