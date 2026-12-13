#include "riichi_music.h"
#include "utility_dsp.h"
#include <assert.h>
#include <stdio.h>

int main(void)
{
    riichi_music_command_t c={0};riichi_music_player_t p={0};
    unsigned mask=0;
    for(unsigned player=0;player<4;player++) {
        unsigned next=mask|(1u<<player);
        assert(utility_riichi_chime_needed(mask,next));
        riichi_music_request(&c,10000000*player);
        assert(riichi_music_poll(&p,&c,10000000*player,false)==
               (RIICHI_MUSIC_PLAY|(player?RIICHI_MUSIC_INTERRUPT:0)));
        p.active=true;
        assert(riichi_music_finish(&c,p.generation));
        assert(!riichi_music_poll(&p,&c,10000000*player+9000000,false));
        assert(p.active); /* Deadline applies to pending starts, not looping music. */
        assert(!utility_riichi_chime_needed(next,mask)); /* Cancellation never starts music. */
        mask=next;
    }
    uint32_t old=p.generation;
    riichi_music_stop(&c);
    assert(!riichi_music_finish(&c,old));
    assert(riichi_music_poll(&p,&c,50000000,false)==RIICHI_MUSIC_INTERRUPT);
    assert(!p.active && !c.pending);
    assert(!riichi_music_poll(&p,&c,60000000,false)); /* EOF cannot restart a stop. */
    riichi_music_request(&c,60000000);
    assert(!riichi_music_poll(&p,&c,60000001,true)); /* Busy app. */
    assert(riichi_music_poll(&p,&c,64000000,false)==RIICHI_MUSIC_PLAY);
    old=c.generation;
    riichi_music_request(&c,64000001);
    assert(!riichi_music_finish(&c,old) && c.pending); /* Concurrent new request wins. */
    assert(riichi_music_poll(&p,&c,69000001,false)==RIICHI_MUSIC_EXPIRED);
    assert(riichi_music_finish(&c,c.generation));
    assert(!riichi_music_poll(&p,&c,70000000,false));
    /* Successful cancellation stops even with other players still in riichi.
       Re-declaring the very same player must start music again. */
    for(unsigned player=0;player<4;player++) {
        unsigned after=mask&~(1u<<player);
        assert(!utility_riichi_chime_needed(mask,after));
        riichi_music_stop(&c);
        assert(!(riichi_music_poll(&p,&c,70000001+player,false)&RIICHI_MUSIC_PLAY));
        assert(!p.active && !c.pending);
        assert(utility_riichi_chime_needed(after,mask));
        riichi_music_request(&c,70000002+player);
        assert(riichi_music_poll(&p,&c,70000002+player,false)==RIICHI_MUSIC_PLAY);
        p.active=true;assert(riichi_music_finish(&c,p.generation));
    }
    for(unsigned i=0;i<1000;i++) {
        riichi_music_request(&c,80000000+i);
        old=c.generation;
        riichi_music_stop(&c);
        assert(!riichi_music_finish(&c,old));
        assert(!(riichi_music_poll(&p,&c,80000000+i,false)&RIICHI_MUSIC_PLAY));
        riichi_music_request(&c,80000000+i);
        assert(riichi_music_poll(&p,&c,80000000+i,false)==RIICHI_MUSIC_PLAY);
        p.active=true;
        assert(riichi_music_finish(&c,p.generation));
    }
    puts("PASS riichi music interruption, cancellation, stop, restart and stale commands");
    return 0;
}
