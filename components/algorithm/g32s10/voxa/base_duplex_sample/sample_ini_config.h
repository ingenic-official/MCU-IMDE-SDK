#ifndef SAMPLE_INI_CONFIG_H_
#define SAMPLE_INI_CONFIG_H_

#include "voxa.h"

typedef struct sample_ini_config {
  voxa_config_t config;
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
} sample_ini_config_t;

int sample_ini_parse_file(const char* path, sample_ini_config_t* config);

#endif  /* SAMPLE_INI_CONFIG_H_ */
