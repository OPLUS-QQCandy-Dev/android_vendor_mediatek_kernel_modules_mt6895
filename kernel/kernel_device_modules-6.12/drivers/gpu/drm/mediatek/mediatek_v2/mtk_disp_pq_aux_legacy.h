/* SPDX-License-Identifier: GPL-2.0 */
#ifndef __MTK_DISP_PQ_AUX_LEGACY_H__
#define __MTK_DISP_PQ_AUX_LEGACY_H__

/* Frozen 5.10 userspace layouts, deliberately separate from modern UAPI. */
struct mtk_legacy_disp_tdshp_reg {
	uint32_t tdshp_softcoring_gain;
	uint32_t tdshp_gain_high;
	uint32_t tdshp_gain_mid;
	uint32_t tdshp_ink_sel;
	uint32_t tdshp_bypass_high;
	uint32_t tdshp_bypass_mid;
	uint32_t tdshp_en;
	uint32_t tdshp_limit_ratio;
	uint32_t tdshp_gain;
	uint32_t tdshp_coring_zero;
	uint32_t tdshp_coring_thr;
	uint32_t tdshp_coring_value;
	uint32_t tdshp_bound;
	uint32_t tdshp_limit;
	uint32_t tdshp_sat_proc;
	uint32_t tdshp_ac_lpf_coe;
	uint32_t tdshp_clip_thr;
	uint32_t tdshp_clip_ratio;
	uint32_t tdshp_clip_en;
	uint32_t tdshp_ylev_p048;
	uint32_t tdshp_ylev_p032;
	uint32_t tdshp_ylev_p016;
	uint32_t tdshp_ylev_p000;
	uint32_t tdshp_ylev_p112;
	uint32_t tdshp_ylev_p096;
	uint32_t tdshp_ylev_p080;
	uint32_t tdshp_ylev_p064;
	uint32_t tdshp_ylev_p176;
	uint32_t tdshp_ylev_p160;
	uint32_t tdshp_ylev_p144;
	uint32_t tdshp_ylev_p128;
	uint32_t tdshp_ylev_p240;
	uint32_t tdshp_ylev_p224;
	uint32_t tdshp_ylev_p208;
	uint32_t tdshp_ylev_p192;
	uint32_t tdshp_ylev_en;
	uint32_t tdshp_ylev_alpha;
	uint32_t tdshp_ylev_256;
	uint32_t pbc1_radius_r;
	uint32_t pbc1_theta_r;
	uint32_t pbc1_rslope_1;
	uint32_t pbc1_gain;
	uint32_t pbc1_lpf_en;
	uint32_t pbc1_en;
	uint32_t pbc1_lpf_gain;
	uint32_t pbc1_tslope;
	uint32_t pbc1_radius_c;
	uint32_t pbc1_theta_c;
	uint32_t pbc1_edge_slope;
	uint32_t pbc1_edge_thr;
	uint32_t pbc1_edge_en;
	uint32_t pbc1_conf_gain;
	uint32_t pbc1_rslope;
	uint32_t pbc2_radius_r;
	uint32_t pbc2_theta_r;
	uint32_t pbc2_rslope_1;
	uint32_t pbc2_gain;
	uint32_t pbc2_lpf_en;
	uint32_t pbc2_en;
	uint32_t pbc2_lpf_gain;
	uint32_t pbc2_tslope;
	uint32_t pbc2_radius_c;
	uint32_t pbc2_theta_c;
	uint32_t pbc2_edge_slope;
	uint32_t pbc2_edge_thr;
	uint32_t pbc2_edge_en;
	uint32_t pbc2_conf_gain;
	uint32_t pbc2_rslope;
	uint32_t pbc3_radius_r;
	uint32_t pbc3_theta_r;
	uint32_t pbc3_rslope_1;
	uint32_t pbc3_gain;
	uint32_t pbc3_lpf_en;
	uint32_t pbc3_en;
	uint32_t pbc3_lpf_gain;
	uint32_t pbc3_tslope;
	uint32_t pbc3_radius_c;
	uint32_t pbc3_theta_c;
	uint32_t pbc3_edge_slope;
	uint32_t pbc3_edge_thr;
	uint32_t pbc3_edge_en;
	uint32_t pbc3_conf_gain;
	uint32_t pbc3_rslope;
	uint32_t tdshp_mid_softlimit_ratio;
	uint32_t tdshp_mid_coring_zero;
	uint32_t tdshp_mid_coring_thr;
	uint32_t tdshp_mid_softcoring_gain;
	uint32_t tdshp_mid_coring_value;
	uint32_t tdshp_mid_bound;
	uint32_t tdshp_mid_limit;
	uint32_t tdshp_high_softlimit_ratio;
	uint32_t tdshp_high_coring_zero;
	uint32_t tdshp_high_coring_thr;
	uint32_t tdshp_high_softcoring_gain;
	uint32_t tdshp_high_coring_value;
	uint32_t tdshp_high_bound;
	uint32_t tdshp_high_limit;
	uint32_t edf_clip_ratio_inc;
	uint32_t edf_edge_gain;
	uint32_t edf_detail_gain;
	uint32_t edf_flat_gain;
	uint32_t edf_gain_en;
	uint32_t edf_edge_th;
	uint32_t edf_detail_fall_th;
	uint32_t edf_detail_rise_th;
	uint32_t edf_flat_th;
	uint32_t edf_edge_slope;
	uint32_t edf_detail_fall_slope;
	uint32_t edf_detail_rise_slope;
	uint32_t edf_flat_slope;
	uint32_t edf_edge_mono_slope;
	uint32_t edf_edge_mono_th;
	uint32_t edf_edge_mag_slope;
	uint32_t edf_edge_mag_th;
	uint32_t edf_edge_trend_flat_mag;
	uint32_t edf_edge_trend_slope;
	uint32_t edf_edge_trend_th;
	uint32_t edf_bld_wgt_mag;
	uint32_t edf_bld_wgt_mono;
	uint32_t edf_bld_wgt_trend;
	uint32_t tdshp_cboost_lmt_u;
	uint32_t tdshp_cboost_lmt_l;
	uint32_t tdshp_cboost_en;
	uint32_t tdshp_cboost_gain;
	uint32_t tdshp_cboost_yconst;
	uint32_t tdshp_cboost_yoffset_sel;
	uint32_t tdshp_cboost_yoffset;
	uint32_t tdshp_post_ylev_p048;
	uint32_t tdshp_post_ylev_p032;
	uint32_t tdshp_post_ylev_p016;
	uint32_t tdshp_post_ylev_p000;
	uint32_t tdshp_post_ylev_p112;
	uint32_t tdshp_post_ylev_p096;
	uint32_t tdshp_post_ylev_p080;
	uint32_t tdshp_post_ylev_p064;
	uint32_t tdshp_post_ylev_p176;
	uint32_t tdshp_post_ylev_p160;
	uint32_t tdshp_post_ylev_p144;
	uint32_t tdshp_post_ylev_p128;
	uint32_t tdshp_post_ylev_p240;
	uint32_t tdshp_post_ylev_p224;
	uint32_t tdshp_post_ylev_p208;
	uint32_t tdshp_post_ylev_p192;
	uint32_t tdshp_post_ylev_en;
	uint32_t tdshp_post_ylev_alpha;
	uint32_t tdshp_post_ylev_256;
};

struct mtk_legacy_disp_c3d_lut {
    __u32 lut1d[32];
    __u64 lut3d;
};

/* Do not load a userspace byte into C _Bool before validating it. */
struct mtk_legacy_disp_dither_param {
    __u8 relay;
    __u8 padding[3];
    __u32 mode;
};

_Static_assert(sizeof(struct mtk_legacy_disp_tdshp_reg) == 584, "old TDSHP layout");
_Static_assert(sizeof(struct mtk_legacy_disp_c3d_lut) == 136, "old C3D layout");
_Static_assert(sizeof(struct mtk_legacy_disp_dither_param) == 8, "old DITHER layout");
_Static_assert(sizeof(struct DISP_TDSHP_DISPLAY_SIZE) == 16, "old display size layout");

#define MTK_C3D_LEGACY_GET_BIN DRM_IOWR(0x80, __u32)
#define MTK_C3D_LEGACY_GET_IRQ DRM_IOWR(0x81, __u32)
#define MTK_C3D_LEGACY_EVENTCTL DRM_IOWR(0x82, __u32)
#define MTK_DITHER_LEGACY_SET_PARAM DRM_IOWR(0x83, struct mtk_legacy_disp_dither_param)
#define MTK_C3D_LEGACY_SET_LUT DRM_IOWR(0x84, struct mtk_legacy_disp_c3d_lut)
#define MTK_C3D_LEGACY_BYPASS DRM_IOWR(0x85, __u32)
#define MTK_TDSHP_LEGACY_SET_REG DRM_IOWR(0x90, struct mtk_legacy_disp_tdshp_reg)
#define MTK_TDSHP_LEGACY_GET_SIZE DRM_IOWR(0x91, struct DISP_TDSHP_DISPLAY_SIZE)

static inline void mtk_tdshp_legacy_convert(
        const struct mtk_legacy_disp_tdshp_reg *old,
        struct TDSHP_CLARITY_REG *new)
{
    memset(new, 0, sizeof(*new));
    new->dirty_flg = TDSHP_REG_DIRTY;
    new->disp_tdshp_regs.tdshp_softcoring_gain = old->tdshp_softcoring_gain;
    new->disp_tdshp_regs.tdshp_gain_high = old->tdshp_gain_high;
    new->disp_tdshp_regs.tdshp_gain_mid = old->tdshp_gain_mid;
    new->disp_tdshp_regs.tdshp_ink_sel = old->tdshp_ink_sel;
    new->disp_tdshp_regs.tdshp_bypass_high = old->tdshp_bypass_high;
    new->disp_tdshp_regs.tdshp_bypass_mid = old->tdshp_bypass_mid;
    new->disp_tdshp_regs.tdshp_en = old->tdshp_en;
    new->disp_tdshp_regs.tdshp_limit_ratio = old->tdshp_limit_ratio;
    new->disp_tdshp_regs.tdshp_gain = old->tdshp_gain;
    new->disp_tdshp_regs.tdshp_coring_zero = old->tdshp_coring_zero;
    new->disp_tdshp_regs.tdshp_coring_thr = old->tdshp_coring_thr;
    new->disp_tdshp_regs.tdshp_coring_value = old->tdshp_coring_value;
    new->disp_tdshp_regs.tdshp_bound = old->tdshp_bound;
    new->disp_tdshp_regs.tdshp_limit = old->tdshp_limit;
    new->disp_tdshp_regs.tdshp_sat_proc = old->tdshp_sat_proc;
    new->disp_tdshp_regs.tdshp_ac_lpf_coe = old->tdshp_ac_lpf_coe;
    new->disp_tdshp_regs.tdshp_clip_thr = old->tdshp_clip_thr;
    new->disp_tdshp_regs.tdshp_clip_ratio = old->tdshp_clip_ratio;
    new->disp_tdshp_regs.tdshp_clip_en = old->tdshp_clip_en;
    new->disp_tdshp_regs.tdshp_ylev_p048 = old->tdshp_ylev_p048;
    new->disp_tdshp_regs.tdshp_ylev_p032 = old->tdshp_ylev_p032;
    new->disp_tdshp_regs.tdshp_ylev_p016 = old->tdshp_ylev_p016;
    new->disp_tdshp_regs.tdshp_ylev_p000 = old->tdshp_ylev_p000;
    new->disp_tdshp_regs.tdshp_ylev_p112 = old->tdshp_ylev_p112;
    new->disp_tdshp_regs.tdshp_ylev_p096 = old->tdshp_ylev_p096;
    new->disp_tdshp_regs.tdshp_ylev_p080 = old->tdshp_ylev_p080;
    new->disp_tdshp_regs.tdshp_ylev_p064 = old->tdshp_ylev_p064;
    new->disp_tdshp_regs.tdshp_ylev_p176 = old->tdshp_ylev_p176;
    new->disp_tdshp_regs.tdshp_ylev_p160 = old->tdshp_ylev_p160;
    new->disp_tdshp_regs.tdshp_ylev_p144 = old->tdshp_ylev_p144;
    new->disp_tdshp_regs.tdshp_ylev_p128 = old->tdshp_ylev_p128;
    new->disp_tdshp_regs.tdshp_ylev_p240 = old->tdshp_ylev_p240;
    new->disp_tdshp_regs.tdshp_ylev_p224 = old->tdshp_ylev_p224;
    new->disp_tdshp_regs.tdshp_ylev_p208 = old->tdshp_ylev_p208;
    new->disp_tdshp_regs.tdshp_ylev_p192 = old->tdshp_ylev_p192;
    new->disp_tdshp_regs.tdshp_ylev_en = old->tdshp_ylev_en;
    new->disp_tdshp_regs.tdshp_ylev_alpha = old->tdshp_ylev_alpha;
    new->disp_tdshp_regs.tdshp_ylev_256 = old->tdshp_ylev_256;
    new->disp_tdshp_regs.pbc1_radius_r = old->pbc1_radius_r;
    new->disp_tdshp_regs.pbc1_theta_r = old->pbc1_theta_r;
    new->disp_tdshp_regs.pbc1_rslope_1 = old->pbc1_rslope_1;
    new->disp_tdshp_regs.pbc1_gain = old->pbc1_gain;
    new->disp_tdshp_regs.pbc1_lpf_en = old->pbc1_lpf_en;
    new->disp_tdshp_regs.pbc1_en = old->pbc1_en;
    new->disp_tdshp_regs.pbc1_lpf_gain = old->pbc1_lpf_gain;
    new->disp_tdshp_regs.pbc1_tslope = old->pbc1_tslope;
    new->disp_tdshp_regs.pbc1_radius_c = old->pbc1_radius_c;
    new->disp_tdshp_regs.pbc1_theta_c = old->pbc1_theta_c;
    new->disp_tdshp_regs.pbc1_edge_slope = old->pbc1_edge_slope;
    new->disp_tdshp_regs.pbc1_edge_thr = old->pbc1_edge_thr;
    new->disp_tdshp_regs.pbc1_edge_en = old->pbc1_edge_en;
    new->disp_tdshp_regs.pbc1_conf_gain = old->pbc1_conf_gain;
    new->disp_tdshp_regs.pbc1_rslope = old->pbc1_rslope;
    new->disp_tdshp_regs.pbc2_radius_r = old->pbc2_radius_r;
    new->disp_tdshp_regs.pbc2_theta_r = old->pbc2_theta_r;
    new->disp_tdshp_regs.pbc2_rslope_1 = old->pbc2_rslope_1;
    new->disp_tdshp_regs.pbc2_gain = old->pbc2_gain;
    new->disp_tdshp_regs.pbc2_lpf_en = old->pbc2_lpf_en;
    new->disp_tdshp_regs.pbc2_en = old->pbc2_en;
    new->disp_tdshp_regs.pbc2_lpf_gain = old->pbc2_lpf_gain;
    new->disp_tdshp_regs.pbc2_tslope = old->pbc2_tslope;
    new->disp_tdshp_regs.pbc2_radius_c = old->pbc2_radius_c;
    new->disp_tdshp_regs.pbc2_theta_c = old->pbc2_theta_c;
    new->disp_tdshp_regs.pbc2_edge_slope = old->pbc2_edge_slope;
    new->disp_tdshp_regs.pbc2_edge_thr = old->pbc2_edge_thr;
    new->disp_tdshp_regs.pbc2_edge_en = old->pbc2_edge_en;
    new->disp_tdshp_regs.pbc2_conf_gain = old->pbc2_conf_gain;
    new->disp_tdshp_regs.pbc2_rslope = old->pbc2_rslope;
    new->disp_tdshp_regs.pbc3_radius_r = old->pbc3_radius_r;
    new->disp_tdshp_regs.pbc3_theta_r = old->pbc3_theta_r;
    new->disp_tdshp_regs.pbc3_rslope_1 = old->pbc3_rslope_1;
    new->disp_tdshp_regs.pbc3_gain = old->pbc3_gain;
    new->disp_tdshp_regs.pbc3_lpf_en = old->pbc3_lpf_en;
    new->disp_tdshp_regs.pbc3_en = old->pbc3_en;
    new->disp_tdshp_regs.pbc3_lpf_gain = old->pbc3_lpf_gain;
    new->disp_tdshp_regs.pbc3_tslope = old->pbc3_tslope;
    new->disp_tdshp_regs.pbc3_radius_c = old->pbc3_radius_c;
    new->disp_tdshp_regs.pbc3_theta_c = old->pbc3_theta_c;
    new->disp_tdshp_regs.pbc3_edge_slope = old->pbc3_edge_slope;
    new->disp_tdshp_regs.pbc3_edge_thr = old->pbc3_edge_thr;
    new->disp_tdshp_regs.pbc3_edge_en = old->pbc3_edge_en;
    new->disp_tdshp_regs.pbc3_conf_gain = old->pbc3_conf_gain;
    new->disp_tdshp_regs.pbc3_rslope = old->pbc3_rslope;
    new->disp_tdshp_regs.tdshp_mid_softlimit_ratio = old->tdshp_mid_softlimit_ratio;
    new->disp_tdshp_regs.tdshp_mid_coring_zero = old->tdshp_mid_coring_zero;
    new->disp_tdshp_regs.tdshp_mid_coring_thr = old->tdshp_mid_coring_thr;
    new->disp_tdshp_regs.tdshp_mid_softcoring_gain = old->tdshp_mid_softcoring_gain;
    new->disp_tdshp_regs.tdshp_mid_coring_value = old->tdshp_mid_coring_value;
    new->disp_tdshp_regs.tdshp_mid_bound = old->tdshp_mid_bound;
    new->disp_tdshp_regs.tdshp_mid_limit = old->tdshp_mid_limit;
    new->disp_tdshp_regs.tdshp_high_softlimit_ratio = old->tdshp_high_softlimit_ratio;
    new->disp_tdshp_regs.tdshp_high_coring_zero = old->tdshp_high_coring_zero;
    new->disp_tdshp_regs.tdshp_high_coring_thr = old->tdshp_high_coring_thr;
    new->disp_tdshp_regs.tdshp_high_softcoring_gain = old->tdshp_high_softcoring_gain;
    new->disp_tdshp_regs.tdshp_high_coring_value = old->tdshp_high_coring_value;
    new->disp_tdshp_regs.tdshp_high_bound = old->tdshp_high_bound;
    new->disp_tdshp_regs.tdshp_high_limit = old->tdshp_high_limit;
    new->disp_tdshp_regs.edf_clip_ratio_inc = old->edf_clip_ratio_inc;
    new->disp_tdshp_regs.edf_edge_gain = old->edf_edge_gain;
    new->disp_tdshp_regs.edf_detail_gain = old->edf_detail_gain;
    new->disp_tdshp_regs.edf_flat_gain = old->edf_flat_gain;
    new->disp_tdshp_regs.edf_gain_en = old->edf_gain_en;
    new->disp_tdshp_regs.edf_edge_th = old->edf_edge_th;
    new->disp_tdshp_regs.edf_detail_fall_th = old->edf_detail_fall_th;
    new->disp_tdshp_regs.edf_detail_rise_th = old->edf_detail_rise_th;
    new->disp_tdshp_regs.edf_flat_th = old->edf_flat_th;
    new->disp_tdshp_regs.edf_edge_slope = old->edf_edge_slope;
    new->disp_tdshp_regs.edf_detail_fall_slope = old->edf_detail_fall_slope;
    new->disp_tdshp_regs.edf_detail_rise_slope = old->edf_detail_rise_slope;
    new->disp_tdshp_regs.edf_flat_slope = old->edf_flat_slope;
    new->disp_tdshp_regs.edf_edge_mono_slope = old->edf_edge_mono_slope;
    new->disp_tdshp_regs.edf_edge_mono_th = old->edf_edge_mono_th;
    new->disp_tdshp_regs.edf_edge_mag_slope = old->edf_edge_mag_slope;
    new->disp_tdshp_regs.edf_edge_mag_th = old->edf_edge_mag_th;
    new->disp_tdshp_regs.edf_bld_wgt_mag = old->edf_bld_wgt_mag;
    new->disp_tdshp_regs.edf_bld_wgt_mono = old->edf_bld_wgt_mono;
    new->disp_tdshp_regs.tdshp_cboost_gain = old->tdshp_cboost_gain;
    new->disp_tdshp_regs.tdshp_cboost_en = old->tdshp_cboost_en;
    new->disp_tdshp_regs.tdshp_cboost_lmt_l = old->tdshp_cboost_lmt_l;
    new->disp_tdshp_regs.tdshp_cboost_lmt_u = old->tdshp_cboost_lmt_u;
    new->disp_tdshp_regs.tdshp_cboost_yoffset = old->tdshp_cboost_yoffset;
    new->disp_tdshp_regs.tdshp_cboost_yoffset_sel = old->tdshp_cboost_yoffset_sel;
    new->disp_tdshp_regs.tdshp_cboost_yconst = old->tdshp_cboost_yconst;
    new->disp_tdshp_regs.tdshp_post_ylev_p048 = old->tdshp_post_ylev_p048;
    new->disp_tdshp_regs.tdshp_post_ylev_p032 = old->tdshp_post_ylev_p032;
    new->disp_tdshp_regs.tdshp_post_ylev_p016 = old->tdshp_post_ylev_p016;
    new->disp_tdshp_regs.tdshp_post_ylev_p000 = old->tdshp_post_ylev_p000;
    new->disp_tdshp_regs.tdshp_post_ylev_p112 = old->tdshp_post_ylev_p112;
    new->disp_tdshp_regs.tdshp_post_ylev_p096 = old->tdshp_post_ylev_p096;
    new->disp_tdshp_regs.tdshp_post_ylev_p080 = old->tdshp_post_ylev_p080;
    new->disp_tdshp_regs.tdshp_post_ylev_p064 = old->tdshp_post_ylev_p064;
    new->disp_tdshp_regs.tdshp_post_ylev_p176 = old->tdshp_post_ylev_p176;
    new->disp_tdshp_regs.tdshp_post_ylev_p160 = old->tdshp_post_ylev_p160;
    new->disp_tdshp_regs.tdshp_post_ylev_p144 = old->tdshp_post_ylev_p144;
    new->disp_tdshp_regs.tdshp_post_ylev_p128 = old->tdshp_post_ylev_p128;
    new->disp_tdshp_regs.tdshp_post_ylev_p240 = old->tdshp_post_ylev_p240;
    new->disp_tdshp_regs.tdshp_post_ylev_p224 = old->tdshp_post_ylev_p224;
    new->disp_tdshp_regs.tdshp_post_ylev_p208 = old->tdshp_post_ylev_p208;
    new->disp_tdshp_regs.tdshp_post_ylev_p192 = old->tdshp_post_ylev_p192;
    new->disp_tdshp_regs.tdshp_post_ylev_en = old->tdshp_post_ylev_en;
    new->disp_tdshp_regs.tdshp_post_ylev_alpha = old->tdshp_post_ylev_alpha;
    new->disp_tdshp_regs.tdshp_post_ylev_256 = old->tdshp_post_ylev_256;
    /* Old EDF trend fields were not written by the display driver. */
    /* New adaptive-luma bypass and clarity state stay zero. */
}

int mtk_disp_tdshp_legacy_set(struct drm_crtc *crtc,
        const struct mtk_legacy_disp_tdshp_reg *old);
int mtk_disp_tdshp_legacy_size(struct drm_crtc *crtc,
        struct DISP_TDSHP_DISPLAY_SIZE *size);
int mtk_disp_dither_legacy_set(struct drm_crtc *crtc,
        const struct mtk_legacy_disp_dither_param *old);
int mtk_disp_dither_legacy_color_detect(struct mtk_drm_crtc *crtc,
        struct cmdq_pkt *handle, int enable);
bool mtk_drm_is_pq_aux_legacy_ioctl(unsigned int cmd);
long mtk_drm_pq_aux_legacy_ioctl(struct file *filp,
        unsigned int cmd, unsigned long arg);

#endif
