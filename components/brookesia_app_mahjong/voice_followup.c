#include "voice_followup.h"
void voice_followup_cancel(voice_followup_t *t) {t->pending=false;}
void voice_followup_schedule(voice_followup_t *t,uint32_t now,bool continuous,bool preview_pending)
{t->pending=continuous && !preview_pending;t->finished_ms=now;}
bool voice_followup_take(voice_followup_t *t,uint32_t now,bool continuous,bool preview_pending)
{
    if(!continuous || preview_pending) t->pending=false;
    if(!t->pending || (uint32_t)(now-t->finished_ms)<450) return false;
    t->pending=false;
    return true;
}
