#include <assert.h>
#include <string.h>
#include "mahjong_session.h"
int main(void)
{
    for(unsigned player=1;player<=4;player++) {
        mahjong_session_t s;mahjong_session_init(&s);
        mahjong_state_t original=s.current;
        assert(mahjong_session_remote_riichi(&s,player)==0);
        assert(s.current.points[player-1]==24000);
        assert(s.current.riichi_sticks==1);
        assert(s.current.riichi_declared_mask==(1U<<(player-1)));
        assert(s.current.round_index==original.round_index && s.current.dealer_seat==original.dealer_seat);
        mahjong_state_t applied=s.current;
        for(unsigned i=0;i<100;i++)assert(mahjong_session_remote_riichi(&s,player)==1);
        assert(!memcmp(&applied,&s.current,sizeof(applied)));
        assert(mahjong_session_undo(&s));assert(!memcmp(&original,&s.current,sizeof(original)));

        assert(mahjong_session_remote_riichi(&s,player)==0);
        assert(mahjong_session_remote_cancel_riichi(&s,player)==0);
        assert(!memcmp(&original,&s.current,sizeof(original)));
        mahjong_session_t cancelled=s;
        for(unsigned i=0;i<100;i++)assert(mahjong_session_remote_cancel_riichi(&s,player)==1);
        assert(!memcmp(&cancelled,&s,sizeof(s))); // No extra refund or undo overwrite.
        assert(mahjong_session_undo(&s));assert(!memcmp(&applied,&s.current,sizeof(applied)));
        assert(mahjong_session_remote_cancel_riichi(&s,player)==0);
        assert(mahjong_session_remote_riichi(&s,player)==0); // Replace magnet.
        assert(!memcmp(&applied,&s.current,sizeof(applied)));
    }
    mahjong_session_t s;mahjong_session_init(&s);
    assert(mahjong_session_stage_text(&s,"RON P2 P1 1000"));
    mahjong_session_t preview=s;
    assert(mahjong_session_remote_riichi(&s,3)==2);
    assert(mahjong_session_remote_cancel_riichi(&s,3)==2);
    assert(!memcmp(&preview,&s,sizeof(s)));
    mahjong_session_cancel(&s);
    s.current.points[0]=900;
    assert(mahjong_session_remote_riichi(&s,1)==3);assert(s.current.points[0]==900);
    s.current.riichi_sticks=99;
    assert(mahjong_session_remote_riichi(&s,2)==3);
    s.current.riichi_sticks=0;s.current.round_index=MAHJONG_MATCH_END_INDEX;
    assert(mahjong_session_remote_riichi(&s,2)==3);
    assert(mahjong_session_remote_riichi(&s,0)==3);
    assert(mahjong_session_remote_riichi(&s,5)==3);
    assert(mahjong_session_remote_riichi(0,1)==3);
    assert(mahjong_session_remote_cancel_riichi(0,1)==3);
    assert(mahjong_session_remote_cancel_riichi(&s,0)==3);
    assert(mahjong_session_remote_cancel_riichi(&s,5)==3);
    assert(mahjong_session_remote_cancel_riichi(&s,2)==3); // Ended game.
    mahjong_session_init(&s);
    for(unsigned p=1;p<=3;p++)assert(mahjong_session_remote_riichi(&s,p)==0);
    assert(s.current.riichi_sticks==3 && s.current.riichi_declared_mask==7);
    assert(mahjong_session_remote_cancel_riichi(&s,2)==0);
    assert(s.current.riichi_sticks==2 && s.current.riichi_declared_mask==5);
    assert(s.current.points[0]==24000 && s.current.points[1]==25000 && s.current.points[2]==24000);
    // Draw keeps pooled sticks but clears this hand's declarations. Removing a
    // magnet afterwards must never withdraw a previous hand's stick.
    assert(mahjong_session_stage_text(&s,"DRAW"));assert(mahjong_session_confirm(&s));
    mahjong_session_t settled=s;
    for(unsigned p=1;p<=4;p++)assert(mahjong_session_remote_cancel_riichi(&s,p)==1);
    assert(!memcmp(&settled,&s,sizeof(s)));
    // Holding a magnet produces no edges; only a fresh CLOSE can redeclare.
    assert(mahjong_session_remote_riichi(&s,1)==0);
    assert(s.current.riichi_sticks==3 && s.current.points[0]==settled.current.points[0]-1000);
    assert(mahjong_session_remote_cancel_riichi(&s,1)==0);
    assert(s.current.riichi_sticks==2 && s.current.points[0]==settled.current.points[0]);
    return 0;
}
