#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "mahjong_inbox.h"
#include "mahjong_score.h"

static struct { mahjong_state_t state; } saved;
static mahjong_inbox_t inbox;
static uint32_t revision=7;
#include "ron_service_under_test.h"

int main(void)
{
    for(int dealer=0;dealer<4;dealer++) {
        for(int winner=1;winner<=4;winner++) {
            mahjong_state_reset(&saved.state);
            saved.state.dealer_seat=(uint8_t)dealer;
            mahjong_state_t before=saved.state;
            bool is_dealer=false;
            int32_t points=0;
            uint8_t dealer_player=0;
            const uint8_t loser=(uint8_t)(winner==4?1:winner+1);
            assert(tool_submit_ron_score(winner,loser,2,80,0,
                &is_dealer,&points,&dealer_player));
            assert(is_dealer==(winner==dealer+1));
            assert(dealer_player==dealer+1);
            assert(points==(is_dealer?7700:5200));
            char expected[64];
            snprintf(expected,sizeof(expected),"RON P%d P%d %ld",winner,loser,(long)points);
            assert(!strcmp(inbox.command,expected));
            assert(!memcmp(&saved.state,&before,sizeof(before)));
            /* Duplicate requests cannot replace an awaiting touch preview. */
            assert(!tool_submit_ron_score(winner,loser,3,50,0,
                &is_dealer,&points,&dealer_player));
            assert(!strcmp(inbox.command,expected));
            mahjong_inbox_clear(&inbox);
            for(int multiplier=1;multiplier<=6;multiplier++) {
                assert(tool_submit_ron_score(winner,loser,13,30,multiplier,
                    &is_dealer,&points,&dealer_player));
                assert(points==(winner==dealer+1?48000:32000)*multiplier);
                assert(!memcmp(&saved.state,&before,sizeof(before)));
                mahjong_inbox_clear(&inbox);
            }
        }
    }
    bool is_dealer=false;
    int32_t points=0;
    uint8_t dealer_player=0;
    assert(!tool_submit_ron_score(1,1,2,80,0,&is_dealer,&points,&dealer_player));
    assert(!tool_submit_ron_score(0,2,2,80,0,&is_dealer,&points,&dealer_player));
    assert(!tool_submit_ron_score(1,2,2,0,0,&is_dealer,&points,&dealer_player));
    assert(!tool_submit_ron_score(1,2,2,20,0,&is_dealer,&points,&dealer_player));
    assert(!tool_submit_ron_score(1,2,2,80,2,&is_dealer,&points,&dealer_player));
    assert(!tool_submit_ron_score(1,2,13,30,7,&is_dealer,&points,&dealer_player));
    assert(!inbox.pending);
    puts("PASS actual ron service: han/fu, dealer seats, 1x-6x yakuman, preview-only, invalid inputs");
    return 0;
}
