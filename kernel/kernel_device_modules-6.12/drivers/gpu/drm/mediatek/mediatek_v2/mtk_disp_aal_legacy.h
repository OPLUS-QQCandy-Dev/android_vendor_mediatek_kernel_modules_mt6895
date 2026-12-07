/* SPDX-License-Identifier: GPL-2.0 */
/* Frozen 5.10 AAL userspace layout; private to the MT6895 adapter. */
#ifndef __MTK_DISP_AAL_LEGACY_H__
#define __MTK_DISP_AAL_LEGACY_H__

struct mtk_legacy_disp_aal_initreg {
	/* DRE */
	int dre_map_bypass;
	/* ESS */
	int cabc_gainlmt[33];
	/* DRE 3.0 Reg. */
	int dre_s_lower;
	int dre_s_upper;
	int dre_y_lower;
	int dre_y_upper;
	int dre_h_lower;
	int dre_h_upper;
	int dre_h_slope;
	int dre_s_slope;
	int dre_y_slope;
	int dre_x_alpha_base;
	int dre_x_alpha_shift_bit;
	int dre_y_alpha_base;
	int dre_y_alpha_shift_bit;
	int act_win_x_end;
	int dre_blk_x_num;
	int dre_blk_y_num;
	int dre_blk_height;
	int dre_blk_width;
	int dre_blk_area;
	int dre_blk_area_min;
	int hist_bin_type;
	int dre_flat_length_slope;
	int dre_flat_length_th;
	int act_win_y_start;
	int act_win_y_end;
	int blk_num_x_start;
	int blk_num_x_end;
	int dre0_blk_num_x_start;
	int dre0_blk_num_x_end;
	int dre1_blk_num_x_start;
	int dre1_blk_num_x_end;
	int blk_cnt_x_start;
	int blk_cnt_x_end;
	int blk_num_y_start;
	int blk_num_y_end;
	int blk_cnt_y_start;
	int blk_cnt_y_end;
	int last_tile_x_flag;
	int last_tile_y_flag;
	bool isdual;
	int width;
	int height;
};

struct mtk_legacy_disp_aal_param {
	int DREGainFltStatus[AAL_DRE_POINT_NUM];
	int cabc_fltgain_force;	/* 10-bit ; [0,1023] */
	int cabc_gainlmt[33];
	int FinalBacklight;	/* 10-bit ; [0,1023] */
	int silky_bright_flag;
	int allowPartial;
	int refreshLatency;	/* DISP_AAL_REFRESH_LATENCY */
	unsigned int silky_bright_gain[3];    /* 13-bit ; [1,8192] */
	unsigned long long dre30_gain;
};

struct mtk_legacy_disp_aal_hist {
	unsigned int serviceFlags;
	int backlight;
	int aal0_colorHist;
	int aal1_colorHist;
	unsigned int aal0_maxHist[AAL_HIST_BIN];
	unsigned int aal1_maxHist[AAL_HIST_BIN];
	int requestPartial;
	unsigned long long dre30_hist;
	unsigned int panel_type;
	int essStrengthIndex;
	int ess_enable;
	int dre_enable;
	unsigned int aal0_yHist[AAL_HIST_BIN];
	unsigned int aal1_yHist[AAL_HIST_BIN];
	unsigned int MaxHis_denominator_pipe0[AAL_DRE_BLK_NUM];
	unsigned int MaxHis_denominator_pipe1[AAL_DRE_BLK_NUM];
	int srcWidth;
	int srcHeight;
	int pipeLineNum;
	bool need_config;
};

struct mtk_legacy_disp_dre30_init {
	/* DRE 3.0 SW */
	unsigned long long dre30_hist_addr;
};

struct mtk_legacy_disp_aal_display_size {
	int width;
	int height;
	bool isdualpipe;
};

_Static_assert(sizeof(struct mtk_legacy_disp_aal_initreg) == 304, "5.10 DISP_AAL_INITREG layout");
_Static_assert(sizeof(struct mtk_legacy_disp_aal_param) == 288, "5.10 DISP_AAL_PARAM layout");
_Static_assert(sizeof(struct mtk_legacy_disp_aal_hist) == 720, "5.10 DISP_AAL_HIST layout");
_Static_assert(sizeof(struct mtk_legacy_disp_dre30_init) == 8, "5.10 DISP_DRE30_INIT layout");
_Static_assert(sizeof(struct mtk_legacy_disp_aal_display_size) == 12, "5.10 DISP_AAL_DISPLAY_SIZE layout");

#define MTK_AAL_LEGACY_INIT_REG DRM_IOWR(0x70, struct mtk_legacy_disp_aal_initreg)
#define MTK_AAL_LEGACY_GET_HIST DRM_IOWR(0x71, struct mtk_legacy_disp_aal_hist)
#define MTK_AAL_LEGACY_SET_PARAM DRM_IOWR(0x72, struct mtk_legacy_disp_aal_param)
#define MTK_AAL_LEGACY_EVENTCTL DRM_IOWR(0x73, unsigned int)
#define MTK_AAL_LEGACY_INIT_DRE30 DRM_IOWR(0x74, struct mtk_legacy_disp_dre30_init)
#define MTK_AAL_LEGACY_GET_SIZE DRM_IOWR(0x75, struct mtk_legacy_disp_aal_display_size)
#define MTK_AAL_LEGACY_TRIGGER DRM_IOWR(0x9f, unsigned int)

static inline void mtk_aal_legacy_init_to_new(
        const struct mtk_legacy_disp_aal_initreg *old,
        struct DISP_AAL_INITREG *new)
{
	memset(new, 0, sizeof(*new));
	new->dre_map_bypass = old->dre_map_bypass;
	memcpy(new->cabc_gainlmt, old->cabc_gainlmt, sizeof(old->cabc_gainlmt));
	new->dre_s_lower = old->dre_s_lower;
	new->dre_s_upper = old->dre_s_upper;
	new->dre_y_lower = old->dre_y_lower;
	new->dre_y_upper = old->dre_y_upper;
	new->dre_h_lower = old->dre_h_lower;
	new->dre_h_upper = old->dre_h_upper;
	new->dre_h_slope = old->dre_h_slope;
	new->dre_s_slope = old->dre_s_slope;
	new->dre_y_slope = old->dre_y_slope;
	new->dre_x_alpha_base = old->dre_x_alpha_base;
	new->dre_x_alpha_shift_bit = old->dre_x_alpha_shift_bit;
	new->dre_y_alpha_base = old->dre_y_alpha_base;
	new->dre_y_alpha_shift_bit = old->dre_y_alpha_shift_bit;
	new->act_win_x_end = old->act_win_x_end;
	new->dre_blk_x_num = old->dre_blk_x_num;
	new->dre_blk_y_num = old->dre_blk_y_num;
	new->dre_blk_height = old->dre_blk_height;
	new->dre_blk_width = old->dre_blk_width;
	new->dre_blk_area = old->dre_blk_area;
	new->dre_blk_area_min = old->dre_blk_area_min;
	new->hist_bin_type = old->hist_bin_type;
	new->dre_flat_length_slope = old->dre_flat_length_slope;
	new->dre_flat_length_th = old->dre_flat_length_th;
	new->act_win_y_start = old->act_win_y_start;
	new->act_win_y_end = old->act_win_y_end;
	new->blk_num_x_start = old->blk_num_x_start;
	new->blk_num_x_end = old->blk_num_x_end;
	new->dre0_blk_num_x_start = old->dre0_blk_num_x_start;
	new->dre0_blk_num_x_end = old->dre0_blk_num_x_end;
	new->dre1_blk_num_x_start = old->dre1_blk_num_x_start;
	new->dre1_blk_num_x_end = old->dre1_blk_num_x_end;
	new->blk_cnt_x_start = old->blk_cnt_x_start;
	new->blk_cnt_x_end = old->blk_cnt_x_end;
	new->blk_num_y_start = old->blk_num_y_start;
	new->blk_num_y_end = old->blk_num_y_end;
	new->blk_cnt_y_start = old->blk_cnt_y_start;
	new->blk_cnt_y_end = old->blk_cnt_y_end;
	new->last_tile_x_flag = old->last_tile_x_flag;
	new->last_tile_y_flag = old->last_tile_y_flag;
	new->isdual = old->isdual;
	new->width = old->width;
	new->height = old->height;
}

static inline void mtk_aal_legacy_param_to_new(
        const struct mtk_legacy_disp_aal_param *old,
        struct DISP_AAL_PARAM *new)
{
	memset(new, 0, sizeof(*new));
	memcpy(new->DREGainFltStatus, old->DREGainFltStatus, sizeof(old->DREGainFltStatus));
	new->cabc_fltgain_force = old->cabc_fltgain_force;
	memcpy(new->cabc_gainlmt, old->cabc_gainlmt, sizeof(old->cabc_gainlmt));
	new->FinalBacklight = old->FinalBacklight;
	new->silky_bright_flag = old->silky_bright_flag;
	new->allowPartial = old->allowPartial;
	new->refreshLatency = old->refreshLatency;
	memcpy(new->silky_bright_gain, old->silky_bright_gain, sizeof(old->silky_bright_gain));
	new->dre30_gain = old->dre30_gain;
	/* The old service supplies 13-bit gain and updates both curves each call. */
	new->silky_gain_range = 8192;
	new->global_curve_trigger = true;
	new->cabc_trigger = true;
	/* This candidate supports the installed DRE3-disabled DT only. */
	new->local_curve_trigger = false;
}

static inline void mtk_aal_legacy_hist_from_new(const struct DISP_AAL_HIST *new,
        struct mtk_legacy_disp_aal_hist *old, bool need_config)
{
	memset(old, 0, sizeof(*old));
	old->serviceFlags = new->serviceFlags;
	old->backlight = new->backlight;
	old->aal0_colorHist = new->aal0_colorHist;
	old->aal1_colorHist = new->aal1_colorHist;
	memcpy(old->aal0_maxHist, new->aal0_maxHist, sizeof(old->aal0_maxHist));
	memcpy(old->aal1_maxHist, new->aal1_maxHist, sizeof(old->aal1_maxHist));
	old->requestPartial = new->requestPartial;
	old->dre30_hist = new->dre30_hist;
	old->panel_type = new->panel_type;
	old->essStrengthIndex = new->essStrengthIndex;
	old->ess_enable = new->ess_enable;
	old->dre_enable = new->dre_enable;
	memcpy(old->aal0_yHist, new->aal0_yHist, sizeof(old->aal0_yHist));
	memcpy(old->aal1_yHist, new->aal1_yHist, sizeof(old->aal1_yHist));
	memcpy(old->MaxHis_denominator_pipe0, new->MaxHis_denominator_pipe0, sizeof(old->MaxHis_denominator_pipe0));
	memcpy(old->MaxHis_denominator_pipe1, new->MaxHis_denominator_pipe1, sizeof(old->MaxHis_denominator_pipe1));
	old->srcWidth = new->srcWidth;
	old->srcHeight = new->srcHeight;
	old->pipeLineNum = new->pipeLineNum;
	old->need_config = need_config;
}

#endif
