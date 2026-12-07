#ifndef IM_AF_CAP_3A_INI_CFG_H_
#define IM_AF_CAP_3A_INI_CFG_H_

#include "voxa.h"

typedef enum im_af_cap_3a_ini_section {
    IM_AF_CAP_3A_INI_SECTION_NONE = 0,
    IM_AF_CAP_3A_INI_SECTION_VOXA,
    IM_AF_CAP_3A_INI_SECTION_HPF,
    IM_AF_CAP_3A_INI_SECTION_HDR,
    IM_AF_CAP_3A_INI_SECTION_AEC,
    IM_AF_CAP_3A_INI_SECTION_ANR,
    IM_AF_CAP_3A_INI_SECTION_FPN,
    IM_AF_CAP_3A_INI_SECTION_AGC,
    IM_AF_CAP_3A_INI_SECTION_VAD,
    IM_AF_CAP_3A_INI_SECTION_PNR,
    IM_AF_CAP_3A_INI_SECTION_DRC,
    IM_AF_CAP_3A_INI_SECTION_EQ,
    IM_AF_CAP_3A_INI_SECTION_HOWLING_SUPPRESSION
} im_af_cap_3a_ini_section_t;

typedef struct im_af_cap_3a_ini_cfg {
    voxa_config_t cfg;
    voxa_hpf_param_t hpf;
    voxa_hdr_param_t hdr;
    voxa_aec_param_t aec;
    voxa_anr_param_t anr;
    voxa_fpn_param_t fpn;
    voxa_agc_param_t agc;
    voxa_vad_param_t vad;
    voxa_pnr_param_t pnr;
    voxa_drc_param_t drc;
    voxa_eq_param_t eq;
    voxa_hs_param_t howling;
    int with_vad;
    int loaded;
} im_af_cap_3a_ini_cfg_t;

int im_af_cap_3a_ini_parse_file(const char* path, im_af_cap_3a_ini_cfg_t* cfg);

#endif  /* IM_AF_CAP_3A_INI_CFG_H_ */
