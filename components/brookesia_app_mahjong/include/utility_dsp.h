#pragma once
#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#ifdef __cplusplus
extern "C" {
#endif
/* Streaming linear resampler; preserves time across decoder frame boundaries. */
typedef struct { uint32_t rate; uint64_t input_count,next_output; int16_t previous; } utility_resampler_t;
size_t utility_resample(utility_resampler_t *s,const int16_t *pcm,size_t frames,int channels,int16_t *out,size_t capacity);
void utility_spectrum(const int16_t samples[256],uint8_t bars[16]);
/* MPEG layer III frame boundary; 1=complete, 0=need more bytes, -1=invalid. */
int utility_mp3_frame(const uint8_t *data,size_t length,size_t *frame_length);
bool utility_riichi_chime_needed(uint8_t before,uint8_t after);
#ifdef __cplusplus
}
#endif
