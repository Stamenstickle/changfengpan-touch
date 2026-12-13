#pragma once
#include "mahjong_session.h"
/* Caller serializes access. A tool can offer one preview, never commit a score. */
typedef struct { char command[160]; uint32_t revision; bool pending, delivered; } mahjong_inbox_t;
bool mahjong_inbox_offer(mahjong_inbox_t *box, const mahjong_state_t *current, uint32_t revision, const char *command);
bool mahjong_inbox_take(mahjong_inbox_t *box, uint32_t revision, char command[160]);
void mahjong_inbox_clear(mahjong_inbox_t *box);
