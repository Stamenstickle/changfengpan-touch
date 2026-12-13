#include "mahjong_score.h"

#include <assert.h>

int main(void)
{
    mahjong_score_t score;

    /* Spoken limit words resolve to fixed han bands in firmware, rather than
     * trusting the assistant to invent a han number. */
    static const struct {
        const char *name;
        int han;
        int multiplier;
        int base;
    } named_limits[] = {
        {"mangan",5,0,2000}, {"haneman",6,0,3000},
        {"baiman",8,0,4000}, {"sanbaiman",11,0,6000},
        {"yakuman",13,1,8000}, {"double_yakuman",13,2,16000},
        {"triple_yakuman",13,3,24000},
        {"quadruple_yakuman",13,4,32000},
        {"quintuple_yakuman",13,5,40000},
        {"sextuple_yakuman",13,6,48000},
        {"\xe6\xbb\xa1\xe8\xb4\xaf",5,0,2000},
        {"\xe8\xb7\xb3\xe6\xbb\xa1",6,0,3000},
        {"\xe5\x80\x8d\xe6\xbb\xa1",8,0,4000},
        {"\xe4\xb8\x89\xe5\x80\x8d\xe6\xbb\xa1",11,0,6000},
        {"\xe4\xba\x8c\xe5\x80\x8d\xe5\xbd\xb9\xe6\xbb\xa1",13,2,16000},
        {"\xe4\xb8\x89\xe5\x80\x8d\xe5\xbd\xb9\xe6\xbb\xa1",13,3,24000},
        {"\xe5\x9b\x9b\xe5\x80\x8d\xe5\xbd\xb9\xe6\xbb\xa1",13,4,32000},
        {"\xe4\xba\x94\xe5\x80\x8d\xe5\xbd\xb9\xe6\xbb\xa1",13,5,40000},
        {"\xe5\x85\xad\xe5\x80\x8d\xe5\xbd\xb9\xe6\xbb\xa1",13,6,48000},
    };
    for (size_t i=0;i<sizeof(named_limits)/sizeof(named_limits[0]);i++) {
        const int han=mahjong_score_named_limit_han(named_limits[i].name);
        const int multiplier=
            mahjong_score_named_yakuman_multiplier(named_limits[i].name);
        assert(han==named_limits[i].han);
        assert(multiplier==named_limits[i].multiplier);
        for (int dealer=0;dealer<=1;dealer++) {
            const bool valid=multiplier>0 ?
                mahjong_score_calculate_yakuman(multiplier,dealer!=0,&score) :
                mahjong_score_calculate(han,30,dealer!=0,&score);
            assert(valid && score.base_points==named_limits[i].base);
            assert(score.ron_points==named_limits[i].base*(dealer?6:4));
            if(dealer) {
                assert(score.nondealer_tsumo_payment==named_limits[i].base*2);
                assert(score.tsumo_total==named_limits[i].base*6);
            } else {
                assert(score.dealer_tsumo_payment==named_limits[i].base*2);
                assert(score.nondealer_tsumo_payment==named_limits[i].base);
                assert(score.tsumo_total==named_limits[i].base*4);
            }
        }
    }
    assert(mahjong_score_named_limit_han("baimann")==0);
    assert(mahjong_score_named_limit_han("sanbaimann")==0);

    /* Cross-check every 30–110 fu row for 1, 2 and 3 han against the
     * standard Japanese riichi table, for both dealer and non-dealer. */
    static const int fu_rows[] = {30,40,50,60,70,80,90,100,110};
    static const int expected_base[3][9] = {
        {240,320,400,480,560,640,720,800,880},
        {480,640,800,960,1120,1280,1440,1600,1760},
        {960,1280,1600,1920,2000,2000,2000,2000,2000},
    };
    static const int expected_dealer_ron[3][9] = {
        {1500,2000,2400,2900,3400,3900,4400,4800,5300},
        {2900,3900,4800,5800,6800,7700,8700,9600,10600},
        {5800,7700,9600,11600,12000,12000,12000,12000,12000},
    };
    static const int expected_child_ron[3][9] = {
        {1000,1300,1600,2000,2300,2600,2900,3200,3600},
        {2000,2600,3200,3900,4500,5200,5800,6400,7100},
        {3900,5200,6400,7700,8000,8000,8000,8000,8000},
    };
    static const int expected_dealer_winner_tsumo[3][9] = {
        {500,700,800,1000,1200,1300,1500,1600,1800},
        {1000,1300,1600,2000,2300,2600,2900,3200,3600},
        {2000,2600,3200,3900,4000,4000,4000,4000,4000},
    };
    static const int expected_child_dealer_tsumo[3][9] = {
        {500,700,800,1000,1200,1300,1500,1600,1800},
        {1000,1300,1600,2000,2300,2600,2900,3200,3600},
        {2000,2600,3200,3900,4000,4000,4000,4000,4000},
    };
    static const int expected_child_child_tsumo[3][9] = {
        {300,400,400,500,600,700,800,800,900},
        {500,700,800,1000,1200,1300,1500,1600,1800},
        {1000,1300,1600,2000,2000,2000,2000,2000,2000},
    };
    for (int han = 1; han <= 3; han++) {
        for (size_t row = 0; row < sizeof(fu_rows)/sizeof(fu_rows[0]); row++) {
            assert(mahjong_score_calculate(han,fu_rows[row],true,&score));
            assert(score.base_points == expected_base[han-1][row]);
            assert(score.ron_points == expected_dealer_ron[han-1][row]);
            assert(score.nondealer_tsumo_payment ==
                   expected_dealer_winner_tsumo[han-1][row]);
            assert(score.tsumo_total ==
                   expected_dealer_winner_tsumo[han-1][row] * 3);

            assert(mahjong_score_calculate(han,fu_rows[row],false,&score));
            assert(score.base_points == expected_base[han-1][row]);
            assert(score.ron_points == expected_child_ron[han-1][row]);
            assert(score.dealer_tsumo_payment ==
                   expected_child_dealer_tsumo[han-1][row]);
            assert(score.nondealer_tsumo_payment ==
                   expected_child_child_tsumo[han-1][row]);
            assert(score.tsumo_total == score.dealer_tsumo_payment +
                   2 * score.nondealer_tsumo_payment);
        }
    }

    /* Every named limit band, both sides of each multi-han tier, and
     * counted yakuman use the published mangan/haneman/baiman/sanbaiman
     * /yakuman base points and are checked for dealer and child winners. */
    static const int limit_han[] = {5,6,7,8,9,10,11,12,13,14};
    static const int limit_base[] = {2000,3000,3000,4000,4000,4000,
                                     6000,6000,8000,8000};
    for (size_t i = 0; i < sizeof(limit_han)/sizeof(limit_han[0]); i++) {
        assert(mahjong_score_calculate(limit_han[i],30,true,&score));
        assert(score.base_points == limit_base[i]);
        assert(score.ron_points == limit_base[i] * 6);
        assert(score.nondealer_tsumo_payment == limit_base[i] * 2);
        assert(score.tsumo_total == limit_base[i] * 6);
        assert(mahjong_score_calculate(limit_han[i],30,false,&score));
        assert(score.base_points == limit_base[i]);
        assert(score.ron_points == limit_base[i] * 4);
        assert(score.dealer_tsumo_payment == limit_base[i] * 2);
        assert(score.nondealer_tsumo_payment == limit_base[i]);
        assert(score.tsumo_total == limit_base[i] * 4);
    }

    /* The reported error: dealer, three han, fifty fu is 9,600 ron. */
    assert(mahjong_score_calculate(3, 50, true, &score));
    assert(score.base_points == 1600);
    assert(score.ron_valid && score.ron_points == 9600);
    assert(score.nondealer_tsumo_payment == 3200);
    assert(score.tsumo_total == 9600);

    assert(mahjong_score_calculate(3, 50, false, &score));
    assert(score.ron_points == 6400);
    assert(score.dealer_tsumo_payment == 3200);
    assert(score.nondealer_tsumo_payment == 1600);
    assert(score.tsumo_total == 6400);

    /* Non-dealer 1 han 30 fu: 300 from each non-dealer and 500 from dealer. */
    assert(mahjong_score_calculate(1, 30, false, &score));
    assert(score.base_points == 240);
    assert(score.dealer_tsumo_payment == 500);
    assert(score.nondealer_tsumo_payment == 300);
    assert(score.tsumo_total == 1100);

    /* Individual payments round up separately to the next 100 points. */
    assert(mahjong_score_calculate(4, 30, false, &score));
    assert(score.base_points == 1920);
    assert(score.ron_points == 7700);
    assert(score.dealer_tsumo_payment == 3900);
    assert(score.nondealer_tsumo_payment == 2000);
    assert(score.tsumo_total == 7900);

    /* Below the mangan thresholds, do not round 3 han/60 fu to mangan. */
    assert(mahjong_score_calculate(3, 60, true, &score));
    assert(score.base_points == 1920 && score.ron_points == 11600);
    assert(mahjong_score_calculate(3, 60, false, &score));
    assert(score.base_points == 1920 && score.ron_points == 7700);

    /* Limit hands use the standard mangan/haneman/baiman tiers. */
    assert(mahjong_score_calculate(3, 70, true, &score));
    assert(score.base_points == 2000 && score.ron_points == 12000);
    assert(mahjong_score_calculate(4, 40, false, &score));
    assert(score.base_points == 2000 && score.ron_points == 8000);
    assert(mahjong_score_calculate(6, 30, true, &score));
    assert(score.base_points == 3000 && score.ron_points == 18000);
    assert(mahjong_score_calculate(8, 30, false, &score));
    assert(score.base_points == 4000 && score.ron_points == 16000);
    assert(mahjong_score_calculate(11, 30, true, &score));
    assert(score.base_points == 6000 && score.ron_points == 36000);
    assert(mahjong_score_calculate(13, 30, false, &score));
    assert(score.base_points == 8000 && score.ron_points == 32000);

    /* Pinfu-tsumo 20 fu needs at least two han and has no ron value. */
    assert(mahjong_score_calculate(2, 20, false, &score));
    assert(!score.ron_valid && score.ron_points == 0);
    assert(score.dealer_tsumo_payment == 700);
    assert(score.nondealer_tsumo_payment == 400);
    assert(score.tsumo_total == 1500);
    assert(mahjong_score_calculate(2, 25, true, &score));
    assert(score.base_points == 400 && score.ron_points == 2400);
    assert(mahjong_score_calculate(99, 30, false, &score));
    assert(score.base_points == 8000 && score.ron_points == 32000);

    /* Explicit named yakuman multipliers are separate from counted han:
     * verify single through sextuple for both dealer statuses and both win
     * types, including each individual tsumo payment. */
    for (int multiplier = 1; multiplier <= 6; multiplier++) {
        const int base = 8000 * multiplier;
        assert(mahjong_score_calculate_yakuman(multiplier, true, &score));
        assert(score.base_points == base);
        assert(score.ron_valid && score.ron_points == base * 6);
        assert(score.nondealer_tsumo_payment == base * 2);
        assert(score.tsumo_total == base * 6);

        assert(mahjong_score_calculate_yakuman(multiplier, false, &score));
        assert(score.base_points == base);
        assert(score.ron_valid && score.ron_points == base * 4);
        assert(score.dealer_tsumo_payment == base * 2);
        assert(score.nondealer_tsumo_payment == base);
        assert(score.tsumo_total == base * 4);
    }
    assert(!mahjong_score_calculate_yakuman(0, false, &score));
    assert(!mahjong_score_calculate_yakuman(7, false, &score));
    assert(!mahjong_score_calculate_yakuman(2, false, NULL));

    assert(!mahjong_score_calculate(0, 30, false, &score));
    assert(!mahjong_score_calculate(100, 30, false, &score));
    assert(!mahjong_score_calculate(1, 20, false, &score));
    assert(!mahjong_score_calculate(1, 25, false, &score));
    assert(!mahjong_score_calculate(3, 55, true, &score));
    assert(!mahjong_score_calculate(3, 120, true, &score));
    assert(!mahjong_score_calculate(3, 30, true, NULL));
    return 0;
}
