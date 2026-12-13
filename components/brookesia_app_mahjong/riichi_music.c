#include "riichi_music.h"
void riichi_music_request(riichi_music_command_t *c,int64_t now)
{
    c->generation++;c->pending=true;c->deadline=now+5000000;
}
void riichi_music_stop(riichi_music_command_t *c)
{
    c->generation++;c->pending=false;c->deadline=0;
}
bool riichi_music_finish(riichi_music_command_t *c,uint32_t generation)
{
    if(c->generation!=generation)return false;
    c->pending=false;return true;
}
unsigned riichi_music_poll(riichi_music_player_t *p,const riichi_music_command_t *c,
                          int64_t now,bool blocked)
{
    unsigned actions=0;
    if(p->generation!=c->generation) {
        p->generation=c->generation;
        if(p->active)actions|=RIICHI_MUSIC_INTERRUPT;
        p->active=false;
    }
    if(c->pending) {
        if(now>=c->deadline)actions|=RIICHI_MUSIC_EXPIRED;
        else if(!blocked && !p->active)actions|=RIICHI_MUSIC_PLAY;
    }
    return actions;
}
