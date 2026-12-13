#pragma once

#include "mahjong_state.h"

#include <stdbool.h>
#include <stdint.h>

typedef enum {
    MAHJONG_VOICE_NONE = 0,
    MAHJONG_VOICE_TRANSFER,
    MAHJONG_VOICE_RON,
    MAHJONG_VOICE_MULTI_RON,
    MAHJONG_VOICE_TSUMO,
    MAHJONG_VOICE_TSUMO_PAYMENTS,
    MAHJONG_VOICE_EXHAUSTIVE_DRAW,
    MAHJONG_VOICE_WIN,
    MAHJONG_VOICE_DRAW,
    MAHJONG_VOICE_COLLECT_RIICHI,
    MAHJONG_VOICE_RIICHI,
    MAHJONG_VOICE_SET_ROUND,
    MAHJONG_VOICE_SET_HONBA,
    MAHJONG_VOICE_SET_RIICHI_STICKS,
    MAHJONG_VOICE_SET_STATE,
    MAHJONG_VOICE_ADD_POINTS,
    MAHJONG_VOICE_SET_POINTS,
    MAHJONG_VOICE_SET_DEALER,
    MAHJONG_VOICE_RESET_GAME,
} mahjong_voice_type_t;

typedef struct {
    mahjong_voice_type_t type;
    mahjong_seat_t from;
    mahjong_seat_t to;
    mahjong_seat_t seat;
    uint8_t mask;
    uint8_t value;
    uint8_t state_fields;
    uint8_t round_index;
    uint8_t honba;
    uint8_t riichi_sticks;
    int32_t points;
    int32_t points_by_seat[MAHJONG_PLAYER_COUNT];
} mahjong_voice_command_t;

enum {
    MAHJONG_VOICE_STATE_ROUND = 1U << 0,
    MAHJONG_VOICE_STATE_HONBA = 1U << 1,
    MAHJONG_VOICE_STATE_STICKS = 1U << 2,
};

/*
 * Parse a normalized command produced by a companion ASR client.
 * Accepted examples:
 *   TRANSFER P1 P2 1200 (legacy payer/receiver form, treated as ron)
 *   RON P2 P4 3900
 *   RONMULTI P4 P1 7700 P2 3900
 *   TSUMO P1 12000
 *   TSUMO P2 3900 2000 (explicit dealer/child payments)
 *   DRAW P1 P3
 *   RIICHI P4
 *   ADD P2 -1000
 *   SET ROUND 3
 *   SET HONBA 1
 *   SET RIICHI 2
 *   SET STATE ROUND 2 HONBA 1 (atomic combined settings)
 *   SET POINTS P1 25000
 *   SET DEALER P2
 *   RESET
 *   WIN EAST
 *   COLLECT EAST
 */
bool mahjong_voice_parse(const char *text, mahjong_voice_command_t *command);
