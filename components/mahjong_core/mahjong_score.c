#include "mahjong_score.h"

#include <ctype.h>
#include <stddef.h>
#include <string.h>

static bool valid_fu(int fu)
{
    switch (fu) {
    case 20:
    case 25:
    case 30:
    case 40:
    case 50:
    case 60:
    case 70:
    case 80:
    case 90:
    case 100:
    case 110:
        return true;
    default:
        return false;
    }
}

static int32_t round_up_100(int32_t points)
{
    return ((points + 99) / 100) * 100;
}

static int32_t base_points(int han, int fu)
{
    if (han >= 13) return 8000; /* counted yakuman */
    if (han >= 11) return 6000; /* sanbaiman */
    if (han >= 8) return 4000;  /* baiman */
    if (han >= 6) return 3000;  /* haneman */
    if (han == 5 || (han == 4 && fu >= 40) ||
        (han == 3 && fu >= 70)) {
        return 2000; /* mangan */
    }

    /* Below mangan, han is at most four, so this shift is bounded. */
    return (int32_t)fu * (1 << (han + 2));
}

bool mahjong_score_calculate(int han, int fu, bool dealer,
                             mahjong_score_t *score)
{
    if (!score || han < 1 || han > 99 || !valid_fu(fu) ||
        ((fu == 20 || fu == 25) && han < 2)) {
        return false;
    }

    int32_t base = base_points(han, fu);
    score->base_points = base;
    score->ron_valid = fu != 20;
    score->ron_points = score->ron_valid ?
        round_up_100(base * (dealer ? 6 : 4)) : 0;

    if (dealer) {
        score->dealer_tsumo_payment = 0;
        score->nondealer_tsumo_payment = round_up_100(base * 2);
        score->tsumo_total = score->nondealer_tsumo_payment * 3;
    } else {
        score->dealer_tsumo_payment = round_up_100(base * 2);
        score->nondealer_tsumo_payment = round_up_100(base);
        score->tsumo_total = score->dealer_tsumo_payment +
                             score->nondealer_tsumo_payment * 2;
    }
    return true;
}

bool mahjong_score_calculate_yakuman(int multiplier, bool dealer,
                                     mahjong_score_t *score)
{
    if (!score || multiplier < 1 || multiplier > 6) return false;

    const int32_t base = 8000 * multiplier;
    score->base_points = base;
    score->ron_valid = true;
    score->ron_points = base * (dealer ? 6 : 4);
    if (dealer) {
        score->dealer_tsumo_payment = 0;
        score->nondealer_tsumo_payment = base * 2;
        score->tsumo_total = score->nondealer_tsumo_payment * 3;
    } else {
        score->dealer_tsumo_payment = base * 2;
        score->nondealer_tsumo_payment = base;
        score->tsumo_total = score->dealer_tsumo_payment +
                             score->nondealer_tsumo_payment * 2;
    }
    return true;
}

int mahjong_score_named_limit_han(const char *name)
{
    if (!name) return 0;
    if (mahjong_score_named_yakuman_multiplier(name) > 0) return 13;

    char token[24];
    size_t length = 0;
    while (*name == ' ' || *name == '\t') name++;
    while (*name && *name != ' ' && *name != '\t' && length < sizeof(token)-1) {
        token[length++] = (char)tolower((unsigned char)*name++);
    }
    token[length] = '\0';
    while (*name == ' ' || *name == '\t') name++;
    if (*name) return 0;

    if (!strcmp(token, "mangan") || !strcmp(token, "man-gann") ||
        !strcmp(token, "\xe6\xbb\xa1\xe8\xb4\xaf")) return 5;
    if (!strcmp(token, "haneman") || !strcmp(token, "hane-man") ||
        !strcmp(token, "\xe8\xb7\xb3\xe6\xbb\xa1")) return 6;
    if (!strcmp(token, "baiman") || !strcmp(token, "bai-man") ||
        !strcmp(token, "\xe5\x80\x8d\xe6\xbb\xa1")) return 8;
    if (!strcmp(token, "sanbaiman") || !strcmp(token, "san-baiman") ||
        !strcmp(token, "\xe4\xb8\x89\xe5\x80\x8d\xe6\xbb\xa1")) return 11;
    if (!strcmp(token, "yakuman") || !strcmp(token, "\xe5\xbd\xb9\xe6\xbb\xa1")) return 13;
    return 0;
}

int mahjong_score_named_yakuman_multiplier(const char *name)
{
    if (!name) return 0;
    if (!strcmp(name, "yakuman") ||
        !strcmp(name, "\xe5\xbd\xb9\xe6\xbb\xa1")) return 1;
    if (!strcmp(name, "double_yakuman") ||
        !strcmp(name, "2x_yakuman") ||
        !strcmp(name, "\xe4\xba\x8c\xe5\x80\x8d\xe5\xbd\xb9\xe6\xbb\xa1")) return 2;
    if (!strcmp(name, "triple_yakuman") ||
        !strcmp(name, "3x_yakuman") ||
        !strcmp(name, "\xe4\xb8\x89\xe5\x80\x8d\xe5\xbd\xb9\xe6\xbb\xa1")) return 3;
    if (!strcmp(name, "quadruple_yakuman") ||
        !strcmp(name, "4x_yakuman") ||
        !strcmp(name, "\xe5\x9b\x9b\xe5\x80\x8d\xe5\xbd\xb9\xe6\xbb\xa1")) return 4;
    if (!strcmp(name, "quintuple_yakuman") ||
        !strcmp(name, "5x_yakuman") ||
        !strcmp(name, "\xe4\xba\x94\xe5\x80\x8d\xe5\xbd\xb9\xe6\xbb\xa1")) return 5;
    if (!strcmp(name, "sextuple_yakuman") ||
        !strcmp(name, "6x_yakuman") ||
        !strcmp(name, "\xe5\x85\xad\xe5\x80\x8d\xe5\xbd\xb9\xe6\xbb\xa1")) return 6;
    return 0;
}

