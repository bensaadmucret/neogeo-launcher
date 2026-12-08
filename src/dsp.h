/* Output audio chain used between the YM2610 and the host. See dsp.c. */
#ifndef NGL_DSP_H
#define NGL_DSP_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

void dsp_init(double in_rate, double out_rate, double lp_hz, int raw);
void dsp_reset(void);
int dsp_needs_input(void);
void dsp_put(int32_t l, int32_t r);

/* Resampled stereo chip output, normalized to full scale 1.0, before the
 * common output gain. Returns the number of stereo frames produced. */
size_t dsp_get_float(float *out, size_t max_frames);

/* Apply the common output gain, mix optional already host-rate CD audio,
 * soft-limit and convert to signed 16-bit stereo. cd_gain is relative to
 * the CD samples' own full scale. */
void dsp_mix_output(int16_t *out, const float *chip, const int16_t *cd,
                    size_t frames, float cd_gain);

#ifdef __cplusplus
}
#endif
#endif
