#ifndef RESAMPLE_H
#define RESAMPLE_H

enum af_sample_fmt {
    AF_S16LE = 0,
    AF_FLOAT = 1,
};

struct af_resample_s;

typedef struct af_resample_s af_resample_t;

extern int af_resample(af_resample_t *s, void *in_buf, int in_buf_size, void *out_buf, int out_buf_size);

extern int af_resample_get_out_buf_size(af_resample_t *s, int in_buf_size);

extern struct af_resample_s *af_resample_init(
    enum af_sample_fmt sample_fmt,
    int channels,
    int in_samplerate,
    int out_samplerate,
    int fir_order);

extern void af_resample_uninit(struct af_resample_s *resample);


#endif	/* RESAMPLE_H */
