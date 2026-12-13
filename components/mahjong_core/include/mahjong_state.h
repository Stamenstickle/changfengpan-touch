#pragma once

#include <stdbool.h>
#include <stdint.h>

#define MAHJONG_PLAYER_COUNT 4
#define MAHJONG_ROUND_COUNT 12
#define MAHJONG_MATCH_END_INDEX MAHJONG_ROUND_COUNT
#define MAHJONG_INITIAL_POINTS 25000
#define MAHJONG_POINT_UNIT 100

typedef enum {
    MAHJONG_SEAT_EAST = 0,
    MAHJONG_SEAT_SOUTH,
    MAHJONG_SEAT_WEST,
    MAHJONG_SEAT_NORTH,
} mahjong_seat_t;

typedef struct {
    int32_t points[MAHJONG_PLAYER_COUNT];
    uint8_t round_index;
    uint8_t dealer_seat;
    uint8_t honba;
    uint8_t riichi_sticks;
    uint8_t riichi_declared_mask;
    uint8_t selected_seat;
} mahjong_state_t;

void mahjong_state_reset(mahjong_state_t *state);
void mahjong_state_select_next(mahjong_state_t *state);
void mahjong_state_select_previous(mahjong_state_t *state);
void mahjong_state_add_points(mahjong_state_t *state, mahjong_seat_t seat,
                              int32_t delta);
void mahjong_state_set_points(mahjong_state_t *state, mahjong_seat_t seat,
                              int32_t points);
void mahjong_state_set_dealer(mahjong_state_t *state, mahjong_seat_t seat);
bool mahjong_state_transfer_points(mahjong_state_t *state,
                                   mahjong_seat_t from,
                                   mahjong_seat_t to,
                                   int32_t points);
bool mahjong_state_apply_ron(mahjong_state_t *state,
                             mahjong_seat_t winner,
                             mahjong_seat_t loser,
                             int32_t points);
bool mahjong_state_apply_multi_ron(mahjong_state_t *state,
                                   uint8_t winners_mask,
                                   mahjong_seat_t loser,
                                   const int32_t points[MAHJONG_PLAYER_COUNT]);
bool mahjong_state_apply_tsumo(mahjong_state_t *state,
                               mahjong_seat_t winner,
                               int32_t point_basis);
bool mahjong_state_apply_tsumo_payments(
    mahjong_state_t *state, mahjong_seat_t winner,
    int32_t dealer_payment, int32_t child_payment);
bool mahjong_state_apply_exhaustive_draw(mahjong_state_t *state,
                                         uint8_t tenpai_mask);
bool mahjong_state_declare_riichi(mahjong_state_t *state,
                                  mahjong_seat_t seat);
bool mahjong_state_cancel_riichi(mahjong_state_t *state,
                                 mahjong_seat_t seat);
void mahjong_state_set_round(mahjong_state_t *state, uint8_t round_index);
void mahjong_state_adjust_honba(mahjong_state_t *state, int delta);
void mahjong_state_adjust_riichi(mahjong_state_t *state, int delta);
void mahjong_state_collect_riichi(mahjong_state_t *state,
                                  mahjong_seat_t seat);
void mahjong_state_record_win(mahjong_state_t *state,
                              mahjong_seat_t winner);
void mahjong_state_record_exhaustive_draw(mahjong_state_t *state,
                                          bool dealer_continues);
void mahjong_state_pass_dealer(mahjong_state_t *state);
const char *mahjong_seat_name(mahjong_seat_t seat);
const char *mahjong_wind_short_name(const mahjong_state_t *state,
                                    mahjong_seat_t seat);
const char *mahjong_round_name(uint8_t round_index);
bool mahjong_state_is_valid(const mahjong_state_t *state);
