#include "mahjong_spoken_limit.h"
#include <stddef.h>
#include <string.h>
#include <ctype.h>

static const char *const tokens[]={"", "mangan", "haneman", "baiman",
    "sanbaiman", "yakuman", "double_yakuman", "triple_yakuman",
    "quadruple_yakuman", "quintuple_yakuman", "sextuple_yakuman"};

const char *mahjong_spoken_limit_token(int id)
{
    return id>0 && (size_t)id<sizeof(tokens)/sizeof(tokens[0]) ? tokens[id] : "";
}

int mahjong_spoken_limit(const char *text)
{
    static const struct {const char *word;int id;} names[]={
        {"三倍满",4},{"三倍滿",4},{"3倍满",4},{"3倍滿",4},
        {"六倍役满",10},{"六倍役滿",10},{"6倍役满",10},
        {"五倍役满",9},{"五倍役滿",9},{"5倍役满",9},
        {"四倍役满",8},{"四倍役滿",8},{"4倍役满",8},
        {"三倍役满",7},{"三倍役滿",7},{"3倍役满",7},
        {"二倍役满",6},{"二倍役滿",6},{"两倍役满",6},
        {"双倍役满",6},{"雙倍役滿",6},{"2倍役满",6},
        {"满贯",1},{"滿貫",1},{"跳满",2},{"跳滿",2},
        {"倍满",3},{"倍滿",3},{"役满",5},{"役滿",5},
        {"sanbaiman",4},{"san-baiman",4},{"baiman",3},
        {"mangan",1},{"haneman",2},
        {"sextuple_yakuman",10},{"quintuple_yakuman",9},
        {"quadruple_yakuman",8},{"triple_yakuman",7},
        {"double_yakuman",6},{"yakuman",5},
    };
    if(!text) return 0;
    int found=0;
    for(const char *p=text;*p;) {
        size_t longest=0;
        int matched=0;
        for(size_t i=0;i<sizeof(names)/sizeof(names[0]);++i) {
            size_t length=strlen(names[i].word),j=0;
            /* ASCII names must be whole words; Chinese names may adjoin IDs. */
            if((unsigned char)names[i].word[0]<128 && isalpha((unsigned char)names[i].word[0]) &&
               p!=text && isalpha((unsigned char)p[-1])) continue;
            /* P3倍满 means P3 + baiman, not the numeric alias 3倍满. */
            if(isdigit((unsigned char)names[i].word[0]) && p!=text &&
               isalnum((unsigned char)p[-1])) continue;
            while(j<length && p[j] &&
                  tolower((unsigned char)p[j])==tolower((unsigned char)names[i].word[j])) ++j;
            if(j==length && length>longest) {
                if((unsigned char)names[i].word[0]<128 && isalpha((unsigned char)names[i].word[0]) &&
                   isalpha((unsigned char)p[j])) continue;
                longest=length;matched=names[i].id;
            }
        }
        if(matched) {
            if(found && found!=matched) return 0;
            found=matched;p+=longest;
        } else ++p;
    }
    return found;
}
