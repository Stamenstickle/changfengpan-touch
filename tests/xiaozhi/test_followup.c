#include "voice_followup.h"
#include <assert.h>
#include <stdio.h>
int main(void)
{
    voice_followup_t t={0};
    assert(!voice_followup_take(&t,1000,true,false));
    voice_followup_schedule(&t,1000,true,false);
    assert(!voice_followup_take(&t,1449,true,false));
    assert(voice_followup_take(&t,1450,true,false));
    assert(!voice_followup_take(&t,1900,true,false)); // exactly one follow-up
    voice_followup_schedule(&t,2000,true,true);
    assert(!voice_followup_take(&t,3000,true,false)); // preview prevents scheduling
    voice_followup_schedule(&t,4000,true,false);
    assert(!voice_followup_take(&t,4100,true,true)); // tool result arrives during delay
    assert(!voice_followup_take(&t,4600,true,false)); // cancellation does not restart mic
    voice_followup_schedule(&t,5000,true,false);
    voice_followup_cancel(&t);
    assert(!voice_followup_take(&t,6000,true,false)); // stop / app exit
    voice_followup_schedule(&t,6000,false,false);
    assert(!voice_followup_take(&t,7000,true,false)); // manual never rearms
    voice_followup_schedule(&t,8000,true,false);
    assert(!voice_followup_take(&t,8500,false,false)); // mode toggle cancels
    assert(!voice_followup_take(&t,9000,true,false));
    voice_followup_schedule(&t,UINT32_MAX-200,true,false);
    assert(!voice_followup_take(&t,100,true,false));
    assert(voice_followup_take(&t,250,true,false)); // clock wrap
    puts("PASS automatic follow-up delay, single delivery, preview and stop cancellation");
}
