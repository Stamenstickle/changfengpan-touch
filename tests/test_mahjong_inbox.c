#include "mahjong_inbox.h"
#include <assert.h>
#include <string.h>
int main(void)
{
    mahjong_inbox_t b={0};mahjong_state_t s;mahjong_state_reset(&s);char command[160];
    assert(!mahjong_inbox_offer(&b,&s,1,"RON P1 P1 3900"));
    assert(!b.pending);
    assert(mahjong_inbox_offer(&b,&s,1,"RON P2 P4 3900"));
    assert(s.points[1]==25000); /* A tool never mutates scores. */
    assert(!mahjong_inbox_offer(&b,&s,1,"RESET")); /* Duplicate/concurrent request refused. */
    assert(!mahjong_inbox_take(&b,2,command)); /* Touch change invalidates stale tool output. */
    assert(!b.pending);
    assert(mahjong_inbox_offer(&b,&s,2,"DRAW P1 P3"));
    assert(mahjong_inbox_take(&b,2,command));
    assert(strcmp(command,"DRAW P1 P3")==0);
    assert(!mahjong_inbox_take(&b,2,command));
    assert(b.pending); /* Remains pending until a touch confirmation/cancellation. */
    mahjong_inbox_clear(&b);
    assert(!b.pending);
    return 0;
}
