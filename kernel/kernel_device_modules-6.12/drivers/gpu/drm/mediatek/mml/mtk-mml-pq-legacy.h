/* SPDX-License-Identifier: GPL-2.0 */
/* 64-bit MT6895 Android 5.10 PQ userspace ABI. */
#ifndef __MTK_MML_PQ_LEGACY_H__
#define __MTK_MML_PQ_LEGACY_H__

#include "mtk-mml-pq.h"

struct mml_pq_legacy_video_param {
	uint32_t video_id;
	uint32_t time_stamp;
	bool ishdr2sdr:1;
	uint32_t param_table;
	int32_t xml_mode_id;
	int32_t buffer_fd;
	int32_t qpsum;
};

struct mml_pq_legacy_param {
	uint32_t enable;
	uint32_t time_stamp;
	uint32_t scenario;
	uint32_t layer_id;
	uint32_t disp_id;
	uint32_t src_gamut;
	uint32_t dst_gamut;
	uint32_t src_hdr_video_mode;
	uint32_t metadata_mem_id;
	struct mml_pq_legacy_video_param video_param;
	uint32_t user_info;
	uint32_t app_hint;
	uint32_t connector_id;
};

struct mml_pq_legacy_config {
	bool en:1;
	bool en_sharp:1;
	bool en_ur:1;
	bool en_dc:1;
	bool en_color:1;
	bool en_hdr:1;
	bool en_ccorr:1;
	bool en_dre:1;
	bool hfg_en:1;
};

struct mml_pq_legacy_frame_data {
	uint32_t width;
	uint32_t height;
	uint32_t y_stride;
	uint32_t uv_stride;
	uint32_t vert_stride;
	uint32_t format;
	uint64_t modifier;
	uint16_t profile;
	uint32_t plane_offset[MML_MAX_PLANES];
	uint8_t plane_cnt;
	bool secure;
};

struct mml_pq_legacy_frame_dest {
	struct mml_pq_legacy_frame_data data;
	struct mml_crop crop;
	struct mml_rect compose;
	uint16_t rotate;
	bool flip:1;
	struct mml_pq_legacy_config pq_config;
};

struct mml_pq_legacy_frame_info {
	struct mml_pq_legacy_frame_data src;
	struct mml_pq_legacy_frame_dest dest[MML_MAX_OUTPUTS];
	uint32_t act_time;
	uint8_t dest_cnt;
	int8_t mode;
	uint8_t layer_id;
	bool alpha;
};

/* All four legacy commands have the same input prefix. */
struct mml_pq_legacy_job_input {
	u32 result_job_id;
	void __user *result;
};

struct mml_pq_legacy_tile_init_result {
	u8 rsz_param_cnt;
	struct mml_pq_rsz_tile_init_param rsz_param[MML_MAX_OUTPUTS];
	uint32_t rsz_reg_cnt[MML_MAX_OUTPUTS];
	struct mml_pq_reg __user *rsz_regs[MML_MAX_OUTPUTS];
};

struct mml_pq_legacy_comp_config_result {
	u8 param_cnt;
	u32 hdr_reg_cnt;
	struct mml_pq_reg __user *hdr_regs;
	u32 __user *hdr_curve;
	bool is_hdr_need_readback;
	struct mml_pq_aal_config_param __user *aal_param;
	u32 aal_reg_cnt;
	struct mml_pq_reg __user *aal_regs;
	u32 __user *aal_curve;
	bool is_aal_need_readback;
	u32 ds_reg_cnt;
	struct mml_pq_reg __user *ds_regs;
	u32 color_reg_cnt;
	struct mml_pq_reg __user *color_regs;
};

struct mml_pq_legacy_tile_init_job {
	u32 result_job_id;
	struct mml_pq_legacy_tile_init_result __user *result;
	u32 new_job_id;
	struct mml_pq_legacy_frame_info info;
	struct mml_frame_size dst[MML_MAX_OUTPUTS];
	struct mml_pq_legacy_param param[MML_MAX_OUTPUTS];
};

struct mml_pq_legacy_comp_config_job {
	u32 result_job_id;
	struct mml_pq_legacy_comp_config_result __user *result;
	u32 new_job_id;
	struct mml_pq_legacy_frame_info info;
	struct mml_frame_size dst[MML_MAX_OUTPUTS];
	struct mml_pq_legacy_param param[MML_MAX_OUTPUTS];
};

/* The AAL/HDR result structures are unchanged; their enclosing jobs are not. */
struct mml_pq_legacy_readback_job {
	u32 result_job_id;
	void __user *result;
	u32 new_job_id;
	struct mml_pq_legacy_frame_info info;
	struct mml_pq_legacy_param param[MML_MAX_OUTPUTS];
};

struct mml_pq_legacy_rsz_callback_job {
	u32 result_job_id;
	u32 new_job_id;
	struct mml_pq_legacy_frame_info info;
	struct mml_pq_legacy_param param[MML_MAX_OUTPUTS];
};

#define MML_PQ_LEGACY_TILE_INIT _IOWR('W', 0, struct mml_pq_legacy_tile_init_job)
#define MML_PQ_LEGACY_COMP_CONFIG _IOWR('W', 1, struct mml_pq_legacy_comp_config_job)
#define MML_PQ_LEGACY_AAL_READBACK _IOWR('W', 2, struct mml_pq_legacy_readback_job)
#define MML_PQ_LEGACY_HDR_READBACK _IOWR('W', 3, struct mml_pq_legacy_readback_job)
#define MML_PQ_LEGACY_RSZ_CALLBACK _IOWR('W', 4, struct mml_pq_legacy_rsz_callback_job)

#define MML_PQ_LEGACY_AAL_HIST_WORDS 784
#define MML_PQ_LEGACY_HDR_HIST_WORDS 58

static_assert(sizeof(struct mml_pq_legacy_job_input) == 16);
static_assert(offsetof(struct mml_pq_legacy_tile_init_job, new_job_id) == 16);
static_assert(offsetof(struct mml_pq_legacy_comp_config_job, new_job_id) == 16);
static_assert(offsetof(struct mml_pq_legacy_readback_job, new_job_id) == 16);
static_assert(sizeof(struct mml_pq_legacy_rsz_callback_job) == 0x1c0);
static_assert(offsetof(struct mml_pq_legacy_rsz_callback_job, new_job_id) == 4);
static_assert(offsetof(struct mml_pq_legacy_rsz_callback_job, info) == 8);
static_assert(offsetof(struct mml_pq_legacy_rsz_callback_job, param) == 0x128);
static_assert(offsetof(struct mml_pq_legacy_frame_data, plane_offset) == 36);
static_assert(sizeof(struct mml_pq_legacy_frame_info) == 288);
static_assert(sizeof(struct mml_pq_legacy_param) == 76);
static_assert(sizeof(struct mml_pq_legacy_tile_init_result) == 144);
static_assert(sizeof(struct mml_pq_legacy_comp_config_result) == 96);
static_assert(sizeof(struct mml_pq_aal_readback_result) == 32);
static_assert(sizeof(struct mml_pq_hdr_readback_result) == 32);
static_assert(MML_PQ_LEGACY_TILE_INIT == 0xc1e05700UL);
static_assert(MML_PQ_LEGACY_COMP_CONFIG == 0xc1e05701UL);
static_assert(MML_PQ_LEGACY_AAL_READBACK == 0xc1d05702UL);
static_assert(MML_PQ_LEGACY_HDR_READBACK == 0xc1d05703UL);
static_assert(MML_PQ_LEGACY_RSZ_CALLBACK == 0xc1c05704UL);

#endif /* __MTK_MML_PQ_LEGACY_H__ */
