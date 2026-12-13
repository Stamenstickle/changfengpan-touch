#ifndef VOICE_FOLLOWUP_H
#define VOICE_FOLLOWUP_H
#include <stdbool.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
typedef struct {bool pending;uint32_t finished_ms;} voice_followup_t;
void voice_followup_cancel(voice_followup_t *turn);
void voice_followup_schedule(voice_followup_t *turn,uint32_t now,bool continuous,bool preview_pending);
bool voice_followup_take(voice_followup_t *turn,uint32_t now,bool continuous,bool preview_pending);
#ifdef __cplusplus
}
#endif
#endif
