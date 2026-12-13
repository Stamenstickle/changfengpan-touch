#include "mahjong_inbox.h"
#include <string.h>
bool mahjong_inbox_offer(mahjong_inbox_t *b,const mahjong_state_t *current,uint32_t revision,const char *command)
{
    if(!b || !current || !command || b->pending || strlen(command)>=sizeof(b->command)) return false;
    mahjong_session_t test;
    mahjong_session_init(&test);test.current=*current;
    if(!mahjong_session_stage_text(&test,command)) return false;
    strcpy(b->command,command);b->revision=revision;b->pending=true;b->delivered=false;return true;
}
bool mahjong_inbox_take(mahjong_inbox_t *b,uint32_t revision,char command[160])
{
    if(!b || !b->pending || b->delivered || !command) return false;
    if(b->revision!=revision) {mahjong_inbox_clear(b);return false;}
    strcpy(command,b->command);b->delivered=true;return true;
}
void mahjong_inbox_clear(mahjong_inbox_t *b) {if(b) memset(b,0,sizeof(*b));}
