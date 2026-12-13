#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "mahjong_spoken_limit.h"
#include "mahjong_score.h"

int main(void)
{
    const struct {const char *text;const char *token;int base;} examples[]={
        {"P4荣胡P3倍满","baiman",4000},
        {"P4荣胡P3三倍满","sanbaiman",6000},
        {"四号玩家荣和三号玩家三倍滿","sanbaiman",6000},
        {"P4自摸3倍满","sanbaiman",6000},
        {"P4 ron P3 SANBAIMAN","sanbaiman",6000},
        {"P4 ron P3 baiman","baiman",4000},
        {"P1荣胡P4跳满","haneman",3000},
        {"P1荣胡P4满贯","mangan",2000},
        {"P1六倍役满自摸","sextuple_yakuman",48000},
        {"P1三倍役满自摸","triple_yakuman",24000},
        {"double_yakuman","double_yakuman",16000},
        {"倍满，就是倍满","baiman",4000},
    };
    for(size_t i=0;i<sizeof(examples)/sizeof(examples[0]);++i) {
        const char *token=mahjong_spoken_limit_token(mahjong_spoken_limit(examples[i].text));
        if(strcmp(token,examples[i].token)) fprintf(stderr,"case %u: expected %s, got %s\n",(unsigned)i,examples[i].token,token);
        assert(!strcmp(token,examples[i].token));
        for(int dealer=0;dealer<2;++dealer) {
            mahjong_score_t score;
            int multiplier=mahjong_score_named_yakuman_multiplier(token);
            assert(multiplier ? mahjong_score_calculate_yakuman(multiplier,dealer,&score) :
                mahjong_score_calculate(mahjong_score_named_limit_han(token),30,dealer,&score));
            assert(score.base_points==examples[i].base);
            assert(score.ron_points==examples[i].base*(dealer?6:4));
        }
    }
    assert(mahjong_spoken_limit(NULL)==0);
    assert(mahjong_spoken_limit("P4荣胡P31000点")==0);
    assert(mahjong_spoken_limit("不是倍满，是三倍满")==0);
    assert(mahjong_spoken_limit("倍满还是三倍满")==0);
    assert(mahjong_spoken_limit("notbaiman")==0);
    assert(!strcmp(mahjong_spoken_limit_token(999),""));
    puts("PASS spoken tiers: longest name, ambiguity, dealer/nondealer amounts");
    return 0;
}
