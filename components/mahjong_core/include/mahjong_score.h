#pragma once

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    int32_t base_points;
    int32_t ron_points;
    int32_t dealer_tsumo_payment;
    int32_t nondealer_tsumo_payment;
    int32_t tsumo_total;
    bool ron_valid;
} mahjong_score_t;

/*
 * Calculate a standard Japanese riichi score from total han and rounded fu.
 * Han includes all yaku and dora; fu must already be rounded to ten, except
 * the fixed 25-fu seven-pairs score. Honba and riichi sticks are excluded.
 * A 20-fu hand represents pinfu tsumo (at least two han), so ron_points is
 * marked invalid. Han values 13 and above use single counted-yakuman points.
 */
bool mahjong_score_calculate(int han, int fu, bool dealer,
                             mahjong_score_t *score);

/* Calculate an explicitly named yakuman under a house rule that counts
 * double through sextuple yakuman. Multiplier must be 1 through 6. */
bool mahjong_score_calculate_yakuman(int multiplier, bool dealer,
                                     mahjong_score_t *score);

/* Resolve a spoken named-limit token without relying on model-supplied han.
 * Accepts canonical English IDs and their common Chinese names. */
int mahjong_score_named_limit_han(const char *name);
/* Returns 1..6 for an explicitly named single-to-sextuple yakuman, else 0. */
int mahjong_score_named_yakuman_multiplier(const char *name);

#ifdef __cplusplus
}
#endif
