#include "mahjong_voice.h"

#include <ctype.h>
#include <stdlib.h>
#include <string.h>

static void upper_copy(char *dst, size_t dst_size, const char *src)
{
    if (dst_size == 0) return;
    size_t i = 0;
    while (src[i] != '\0' && i + 1 < dst_size) {
        dst[i] = (char)toupper((unsigned char)src[i]);
        i++;
    }
    dst[i] = '\0';
}

static bool parse_seat(const char *text, mahjong_seat_t *seat)
{
    char token[8];
    upper_copy(token, sizeof(token), text);
    if (strcmp(token, "E") == 0 || strcmp(token, "EAST") == 0 ||
        strcmp(token, "P1") == 0 || strcmp(token, "1") == 0) {
        *seat = MAHJONG_SEAT_EAST;
    } else if (strcmp(token, "S") == 0 || strcmp(token, "SOUTH") == 0 ||
               strcmp(token, "P2") == 0 || strcmp(token, "2") == 0) {
        *seat = MAHJONG_SEAT_SOUTH;
    } else if (strcmp(token, "W") == 0 || strcmp(token, "WEST") == 0 ||
               strcmp(token, "P3") == 0 || strcmp(token, "3") == 0) {
        *seat = MAHJONG_SEAT_WEST;
    } else if (strcmp(token, "N") == 0 || strcmp(token, "NORTH") == 0 ||
               strcmp(token, "P4") == 0 || strcmp(token, "4") == 0) {
        *seat = MAHJONG_SEAT_NORTH;
    } else {
        return false;
    }
    return true;
}

static bool parse_i32(const char *text, int32_t min, int32_t max,
                      int32_t *value)
{
    char *end = NULL;
    long parsed = strtol(text, &end, 10);
    if (end == text || *end != '\0' || parsed < min || parsed > max) {
        return false;
    }
    *value = (int32_t)parsed;
    return true;
}

static bool parse_u8(const char *text, uint8_t max, uint8_t *value)
{
    int32_t parsed = 0;
    if (!parse_i32(text, 0, max, &parsed)) return false;
    *value = (uint8_t)parsed;
    return true;
}

static bool next_token(const char **cursor, char *token, size_t token_size)
{
    const char *text = *cursor;
    while (*text != '\0' && isspace((unsigned char)*text)) text++;
    if (*text == '\0') return false;

    size_t i = 0;
    while (*text != '\0' && !isspace((unsigned char)*text)) {
        if (i + 1 < token_size) token[i++] = *text;
        text++;
    }
    token[i] = '\0';
    *cursor = text;
    return i > 0;
}

static bool no_extra_tokens(const char *cursor)
{
    while (*cursor != '\0') {
        if (!isspace((unsigned char)*cursor)) return false;
        cursor++;
    }
    return true;
}

bool mahjong_voice_parse(const char *text, mahjong_voice_command_t *command)
{
    if (!text || !command) return false;
    memset(command, 0, sizeof(*command));

    const char *cursor = text;
    char verb[16];
    char first[16];
    char second[16];
    char amount[16];
    if (!next_token(&cursor, verb, sizeof(verb))) return false;

    char upper_verb[16];
    upper_copy(upper_verb, sizeof(upper_verb), verb);
    if (strcmp(upper_verb, "DRAW") == 0) {
        command->type = MAHJONG_VOICE_EXHAUSTIVE_DRAW;
        command->mask = 0;
        while (next_token(&cursor, first, sizeof(first))) {
            mahjong_seat_t seat;
            if (!parse_seat(first, &seat)) return false;
            command->mask |= (uint8_t)(1U << seat);
        }
        return true;
    }
    if (strcmp(upper_verb, "RESET") == 0) {
        command->type = MAHJONG_VOICE_RESET_GAME;
        return no_extra_tokens(cursor);
    }

    if (!next_token(&cursor, first, sizeof(first))) return false;

    if (strcmp(upper_verb, "SET") == 0) {
        char target[16];
        upper_copy(target, sizeof(target), first);
        if (!next_token(&cursor, second, sizeof(second))) {
            return false;
        }
        if (strcmp(target, "ROUND") == 0) {
            if (!no_extra_tokens(cursor)) return false;
            command->type = MAHJONG_VOICE_SET_ROUND;
            return parse_u8(second, MAHJONG_ROUND_COUNT - 1, &command->value);
        }
        if (strcmp(target, "STATE") == 0) {
            char field[16];
            char field_value[16];
            command->type = MAHJONG_VOICE_SET_STATE;
            upper_copy(field, sizeof(field), second);
            for (;;) {
                if (!next_token(&cursor, field_value, sizeof(field_value))) {
                    return false;
                }
                upper_copy(target, sizeof(target), field);
                if (strcmp(target, "ROUND") == 0) {
                    if ((command->state_fields & MAHJONG_VOICE_STATE_ROUND) ||
                        !parse_u8(field_value, MAHJONG_ROUND_COUNT - 1,
                                  &command->round_index)) return false;
                    command->state_fields |= MAHJONG_VOICE_STATE_ROUND;
                } else if (strcmp(target, "HONBA") == 0) {
                    if ((command->state_fields & MAHJONG_VOICE_STATE_HONBA) ||
                        !parse_u8(field_value, 99, &command->honba)) return false;
                    command->state_fields |= MAHJONG_VOICE_STATE_HONBA;
                } else if (strcmp(target, "STICKS") == 0 ||
                           strcmp(target, "RIICHI") == 0) {
                    if ((command->state_fields & MAHJONG_VOICE_STATE_STICKS) ||
                        !parse_u8(field_value, 99, &command->riichi_sticks)) return false;
                    command->state_fields |= MAHJONG_VOICE_STATE_STICKS;
                } else {
                    return false;
                }
                if (!next_token(&cursor, field, sizeof(field))) break;
            }
            return command->state_fields != 0 && no_extra_tokens(cursor);
        }
        if (strcmp(target, "HONBA") == 0) {
            if (!no_extra_tokens(cursor)) return false;
            command->type = MAHJONG_VOICE_SET_HONBA;
            return parse_u8(second, 99, &command->value);
        }
        if (strcmp(target, "RIICHI") == 0 ||
            strcmp(target, "STICKS") == 0) {
            if (!no_extra_tokens(cursor)) return false;
            command->type = MAHJONG_VOICE_SET_RIICHI_STICKS;
            return parse_u8(second, 99, &command->value);
        }
        if (strcmp(target, "POINTS") == 0 ||
            strcmp(target, "SCORE") == 0) {
            if (!next_token(&cursor, amount, sizeof(amount)) ||
                !parse_seat(second, &command->seat) ||
                !parse_i32(amount, -999900, 999900, &command->points) ||
                command->points % MAHJONG_POINT_UNIT != 0 ||
                !no_extra_tokens(cursor)) {
                return false;
            }
            command->type = MAHJONG_VOICE_SET_POINTS;
            return true;
        }
        if (strcmp(target, "DEALER") == 0 ||
            strcmp(target, "EAST") == 0) {
            command->type = MAHJONG_VOICE_SET_DEALER;
            return parse_seat(second, &command->seat) &&
                   no_extra_tokens(cursor);
        }
        return false;
    }

    if (strcmp(upper_verb, "WIN") == 0) {
        command->type = MAHJONG_VOICE_WIN;
        return parse_seat(first, &command->seat) &&
               no_extra_tokens(cursor);
    }
    if (strcmp(upper_verb, "RIICHI") == 0) {
        command->type = MAHJONG_VOICE_RIICHI;
        return parse_seat(first, &command->seat) &&
               no_extra_tokens(cursor);
    }
    if (strcmp(upper_verb, "COLLECT") == 0) {
        command->type = MAHJONG_VOICE_COLLECT_RIICHI;
        return parse_seat(first, &command->seat) &&
               no_extra_tokens(cursor);
    }
    if (strcmp(upper_verb, "ADD") == 0 || strcmp(upper_verb, "ADJUST") == 0) {
        if (!next_token(&cursor, second, sizeof(second)) ||
            !parse_seat(first, &command->seat) ||
            !parse_i32(second, -99900, 99900, &command->points) ||
            command->points % MAHJONG_POINT_UNIT != 0 ||
            !no_extra_tokens(cursor)) {
            return false;
        }
        command->type = MAHJONG_VOICE_ADD_POINTS;
        return true;
    }
    if (strcmp(upper_verb, "TSUMO") == 0) {
        if (!next_token(&cursor, second, sizeof(second)) ||
            !parse_seat(first, &command->seat) ||
            !parse_i32(second, 0, 99900, &command->points) ||
            command->points % MAHJONG_POINT_UNIT != 0) {
            return false;
        }
        if (!no_extra_tokens(cursor)) {
            if (!next_token(&cursor, amount, sizeof(amount)) ||
                !parse_i32(amount, 0, 99900,
                           &command->points_by_seat[MAHJONG_SEAT_EAST]) ||
                command->points_by_seat[MAHJONG_SEAT_EAST] % MAHJONG_POINT_UNIT != 0 ||
                !no_extra_tokens(cursor)) return false;
            command->type = MAHJONG_VOICE_TSUMO_PAYMENTS;
            return true;
        }
        if (command->points < MAHJONG_POINT_UNIT) return false;
        command->type = MAHJONG_VOICE_TSUMO;
        return true;
    }
    bool is_transfer = strcmp(upper_verb, "TRANSFER") == 0;
    bool is_ron = strcmp(upper_verb, "RON") == 0;
    if (strcmp(upper_verb, "RONMULTI") == 0) {
        mahjong_seat_t loser;
        if (!parse_seat(first, &loser)) return false;
        command->type = MAHJONG_VOICE_MULTI_RON;
        command->from = loser;
        command->mask = 0;
        while (next_token(&cursor, second, sizeof(second))) {
            if (!next_token(&cursor, amount, sizeof(amount))) return false;
            mahjong_seat_t winner;
            int32_t points = 0;
            if (!parse_seat(second, &winner) ||
                !parse_i32(amount, MAHJONG_POINT_UNIT, 99900, &points) ||
                points % MAHJONG_POINT_UNIT != 0 ||
                winner == loser ||
                (command->mask & (1U << winner))) {
                return false;
            }
            command->mask |= (uint8_t)(1U << winner);
            command->points_by_seat[winner] = points;
        }
        return command->mask != 0;
    }

    if (!is_transfer && !is_ron) return false;

    if (!next_token(&cursor, second, sizeof(second)) ||
        !next_token(&cursor, amount, sizeof(amount)) ||
        !parse_seat(first, &command->from) ||
        !parse_seat(second, &command->to)) {
        return false;
    }

    int32_t value = 0;
    /* Six yakuman dealer ron is 288000; transfer retains its own limit. */
    if (!parse_i32(amount, MAHJONG_POINT_UNIT, is_ron ? 288000 : 99900, &value) ||
        value % MAHJONG_POINT_UNIT != 0 ||
        command->from == command->to ||
        !no_extra_tokens(cursor)) {
        return false;
    }
    if (is_ron) {
        command->type = MAHJONG_VOICE_RON;
        command->seat = command->from;
        command->from = command->to;
        command->to = command->seat;
    } else {
        command->type = MAHJONG_VOICE_TRANSFER;
    }
    command->points = value;
    return true;
}
