#include "mahjong_state.h"
#include "mahjong_score.h"

#include <assert.h>
#include <string.h>

int main(void)
{
    mahjong_state_t state;
    mahjong_state_reset(&state);
    assert(mahjong_state_is_valid(&state));
    assert(state.points[MAHJONG_SEAT_EAST] == 25000);
    assert(state.round_index == 0);
    assert(state.dealer_seat == MAHJONG_SEAT_EAST);
    assert(state.riichi_declared_mask == 0);
    assert(strcmp(mahjong_wind_short_name(&state, MAHJONG_SEAT_EAST), "E") == 0);
    assert(strcmp(mahjong_wind_short_name(&state, MAHJONG_SEAT_SOUTH), "S") == 0);
    assert(strcmp(mahjong_wind_short_name(&state, MAHJONG_SEAT_WEST), "W") == 0);
    assert(strcmp(mahjong_wind_short_name(&state, MAHJONG_SEAT_NORTH), "N") == 0);

    mahjong_state_set_dealer(&state, MAHJONG_SEAT_SOUTH);
    assert(strcmp(mahjong_wind_short_name(&state, MAHJONG_SEAT_SOUTH), "E") == 0);
    assert(strcmp(mahjong_wind_short_name(&state, MAHJONG_SEAT_EAST), "N") == 0);
    assert(strcmp(mahjong_wind_short_name(&state, MAHJONG_SEAT_NORTH), "W") == 0);
    assert(strcmp(mahjong_wind_short_name(&state, MAHJONG_SEAT_WEST), "S") == 0);
    mahjong_state_reset(&state);

    mahjong_state_select_next(&state);
    assert(state.selected_seat == MAHJONG_SEAT_SOUTH);
    mahjong_state_select_previous(&state);
    assert(state.selected_seat == MAHJONG_SEAT_EAST);

    mahjong_state_add_points(&state, MAHJONG_SEAT_EAST, 5000);
    assert(state.points[MAHJONG_SEAT_EAST] == 30000);
    mahjong_state_add_points(&state, MAHJONG_SEAT_EAST, -1000);
    assert(state.points[MAHJONG_SEAT_EAST] == 29000);
    mahjong_state_set_points(&state, MAHJONG_SEAT_WEST, 32100);
    assert(state.points[MAHJONG_SEAT_WEST] == 32100);
    mahjong_state_set_dealer(&state, MAHJONG_SEAT_WEST);
    assert(state.dealer_seat == MAHJONG_SEAT_WEST);
    assert(mahjong_state_transfer_points(&state, MAHJONG_SEAT_EAST,
                                          MAHJONG_SEAT_SOUTH, 1200));
    assert(state.points[MAHJONG_SEAT_EAST] == 27800);
    assert(state.points[MAHJONG_SEAT_SOUTH] == 26200);
    assert(!mahjong_state_transfer_points(&state, MAHJONG_SEAT_EAST,
                                           MAHJONG_SEAT_SOUTH, 125));

    state.points[MAHJONG_SEAT_EAST] = 500;
    assert(mahjong_state_transfer_points(&state, MAHJONG_SEAT_EAST,
                                          MAHJONG_SEAT_SOUTH, 1200));
    assert(state.points[MAHJONG_SEAT_EAST] == -700);
    assert(state.points[MAHJONG_SEAT_SOUTH] == 27400);

    mahjong_state_set_round(&state, 13);
    assert(state.round_index == 1);
    assert(state.dealer_seat == MAHJONG_SEAT_SOUTH);
    mahjong_state_adjust_honba(&state, 4);
    mahjong_state_adjust_riichi(&state, 2);
    assert(state.honba == 4);
    assert(state.riichi_sticks == 2);
    assert(mahjong_state_is_valid(&state));

    mahjong_state_adjust_honba(&state, -10);
    mahjong_state_adjust_riichi(&state, -10);
    assert(state.honba == 0);
    assert(state.riichi_sticks == 0);
    mahjong_state_set_round(&state, 10);
    assert(state.round_index == 10);
    assert(strcmp(mahjong_round_name(state.round_index), "WEST 3") == 0);
    mahjong_state_set_round(&state, 6);
    assert(strcmp(mahjong_round_name(state.round_index), "SOUTH 3") == 0);

    /* South 4 only enters West when nobody reaches 30,000. */
    mahjong_state_reset(&state);
    mahjong_state_set_round(&state, 7);
    mahjong_state_pass_dealer(&state);
    assert(state.round_index == 8);
    assert(state.dealer_seat == MAHJONG_SEAT_EAST);

    mahjong_state_reset(&state);
    mahjong_state_set_round(&state, 7);
    state.points[MAHJONG_SEAT_WEST] = 30000;
    mahjong_state_pass_dealer(&state);
    assert(state.round_index == MAHJONG_MATCH_END_INDEX);
    assert(mahjong_state_is_valid(&state));

    /* A dealer continuation remains in the same West hand; once the dealer
     * passes with a 30,000-point leader, the match ends. */
    mahjong_state_reset(&state);
    mahjong_state_set_round(&state, 8);
    state.points[MAHJONG_SEAT_WEST] = 30000;
    mahjong_state_record_win(&state, (mahjong_seat_t)state.dealer_seat);
    assert(state.round_index == 8);
    mahjong_state_pass_dealer(&state);
    assert(state.round_index == MAHJONG_MATCH_END_INDEX);

    mahjong_state_reset(&state);
    mahjong_state_set_round(&state, 11);
    mahjong_state_pass_dealer(&state);
    assert(state.round_index == MAHJONG_MATCH_END_INDEX);
    assert(strcmp(mahjong_round_name(state.round_index), "FINAL") == 0);

    mahjong_state_reset(&state);
    state.points[MAHJONG_SEAT_EAST] = -700;
    state.points[MAHJONG_SEAT_SOUTH] = 27400;
    state.riichi_sticks = 2;

    /* Manual dealer selection is followed by one counterclockwise seat per
     * non-dealer win, regardless of the round index. */
    mahjong_state_set_round(&state, 0);
    mahjong_state_set_dealer(&state, MAHJONG_SEAT_NORTH);
    mahjong_state_record_win(&state, MAHJONG_SEAT_EAST);
    assert(state.round_index == 1);
    assert(state.dealer_seat == MAHJONG_SEAT_EAST);
    assert(state.honba == 0);

    mahjong_state_record_win(&state, MAHJONG_SEAT_SOUTH);
    assert(state.round_index == 2);
    assert(state.dealer_seat == MAHJONG_SEAT_SOUTH);
    assert(state.honba == 0);

    state.riichi_sticks = 2;
    mahjong_state_collect_riichi(&state, MAHJONG_SEAT_SOUTH);
    assert(state.riichi_sticks == 0);
    /* 27400 from the preceding transfer + two 1000-point sticks. */
    assert(state.points[MAHJONG_SEAT_SOUTH] == 29400);

    mahjong_state_reset(&state);
    mahjong_state_set_dealer(&state, MAHJONG_SEAT_NORTH);
    assert(mahjong_state_apply_ron(&state, MAHJONG_SEAT_EAST,
                                   MAHJONG_SEAT_SOUTH, 1000));
    assert(state.round_index == 1);
    assert(state.dealer_seat == MAHJONG_SEAT_EAST);
    assert(state.honba == 0);

    mahjong_state_reset(&state);
    state.riichi_sticks = 1;
    assert(mahjong_state_apply_ron(&state, MAHJONG_SEAT_SOUTH,
                                   MAHJONG_SEAT_EAST, 3900));
    assert(state.points[MAHJONG_SEAT_EAST] == 21100);
    assert(state.points[MAHJONG_SEAT_SOUTH] == 29900);
    assert(state.riichi_sticks == 0);
    assert(state.round_index == 1);
    assert(state.dealer_seat == MAHJONG_SEAT_SOUTH);
    assert(state.honba == 0);

    mahjong_state_reset(&state);
    assert(mahjong_state_apply_ron(&state, MAHJONG_SEAT_EAST,
                                   MAHJONG_SEAT_SOUTH, 5800));
    assert(state.points[MAHJONG_SEAT_EAST] == 30800);
    assert(state.points[MAHJONG_SEAT_SOUTH] == 19200);
    assert(state.round_index == 0);
    assert(state.dealer_seat == MAHJONG_SEAT_EAST);
    assert(state.honba == 1);
    assert(!mahjong_state_apply_ron(&state, MAHJONG_SEAT_EAST,
                                    MAHJONG_SEAT_EAST, 1000));
    state.honba = 1;
    assert(!mahjong_state_apply_ron(&state, MAHJONG_SEAT_EAST,
                                    MAHJONG_SEAT_SOUTH, 0));
    assert(!mahjong_state_apply_ron(&state, MAHJONG_SEAT_EAST,
                                    MAHJONG_SEAT_SOUTH, 125));

    mahjong_state_reset(&state);
    state.points[MAHJONG_SEAT_SOUTH] = 1000;
    assert(mahjong_state_apply_ron(&state, MAHJONG_SEAT_EAST,
                                   MAHJONG_SEAT_SOUTH, 5800));
    assert(state.points[MAHJONG_SEAT_EAST] == 30800);
    assert(state.points[MAHJONG_SEAT_SOUTH] == -4800);

    mahjong_state_reset(&state);
    assert(mahjong_state_apply_ron(&state, MAHJONG_SEAT_EAST,
                                   MAHJONG_SEAT_SOUTH, 144100));
    assert(state.points[MAHJONG_SEAT_EAST] == 169100);
    assert(state.points[MAHJONG_SEAT_SOUTH] == -119100);

    mahjong_state_reset(&state);
    state.honba = 2;
    state.riichi_sticks = 1;
    int32_t ron_points[MAHJONG_PLAYER_COUNT] = { 0 };
    ron_points[MAHJONG_SEAT_SOUTH] = 3900;
    ron_points[MAHJONG_SEAT_NORTH] = 8000;
    assert(mahjong_state_apply_multi_ron(
        &state,
        (1U << MAHJONG_SEAT_SOUTH) | (1U << MAHJONG_SEAT_NORTH),
        MAHJONG_SEAT_EAST, ron_points));
    assert(state.points[MAHJONG_SEAT_EAST] == 11900);
    assert(state.points[MAHJONG_SEAT_SOUTH] == 30500);
    assert(state.points[MAHJONG_SEAT_NORTH] == 33600);
    assert(state.riichi_sticks == 0);
    assert(state.round_index == 1);
    assert(state.dealer_seat == MAHJONG_SEAT_SOUTH);
    assert(state.honba == 0);

    mahjong_state_reset(&state);
    state.honba = 1;
    ron_points[MAHJONG_SEAT_EAST] = 5800;
    ron_points[MAHJONG_SEAT_WEST] = 3900;
    assert(mahjong_state_apply_multi_ron(
        &state,
        (1U << MAHJONG_SEAT_EAST) | (1U << MAHJONG_SEAT_WEST),
        MAHJONG_SEAT_SOUTH, ron_points));
    assert(state.points[MAHJONG_SEAT_EAST] == 31100);
    assert(state.points[MAHJONG_SEAT_SOUTH] == 14700);
    assert(state.points[MAHJONG_SEAT_WEST] == 29200);
    assert(state.round_index == 0);
    assert(state.dealer_seat == MAHJONG_SEAT_EAST);
    assert(state.honba == 2);

    mahjong_state_reset(&state);
    ron_points[MAHJONG_SEAT_EAST] = 1000;
    assert(!mahjong_state_apply_multi_ron(
        &state, (1U << MAHJONG_SEAT_EAST),
        MAHJONG_SEAT_EAST, ron_points));

    mahjong_state_reset(&state);
    assert(mahjong_state_declare_riichi(&state, MAHJONG_SEAT_WEST));
    assert(!mahjong_state_declare_riichi(&state, MAHJONG_SEAT_WEST));
    assert(state.points[MAHJONG_SEAT_WEST] == 24000);
    assert(state.riichi_sticks == 1);
    assert(state.riichi_declared_mask == (1U << MAHJONG_SEAT_WEST));
    assert(mahjong_state_cancel_riichi(&state, MAHJONG_SEAT_WEST));
    assert(!mahjong_state_cancel_riichi(&state, MAHJONG_SEAT_WEST));
    assert(state.points[MAHJONG_SEAT_WEST] == 25000);
    assert(state.riichi_sticks == 0);
    assert(state.riichi_declared_mask == 0);
    assert(mahjong_state_declare_riichi(&state, MAHJONG_SEAT_WEST));
    assert(mahjong_state_apply_tsumo(&state, MAHJONG_SEAT_SOUTH, 4000));
    assert(state.points[MAHJONG_SEAT_EAST] == 23000);
    assert(state.points[MAHJONG_SEAT_SOUTH] == 30000);
    assert(state.points[MAHJONG_SEAT_WEST] == 23000);
    assert(state.points[MAHJONG_SEAT_NORTH] == 24000);
    assert(state.riichi_sticks == 0);
    assert(state.riichi_declared_mask == 0);
    assert(state.round_index == 1);
    assert(state.dealer_seat == MAHJONG_SEAT_SOUTH);

    /* P2 is fixed seat 2. Direct tsumo points are split 2:1:1 and each
     * payer's share is rounded up independently to the next 100 points. */
    mahjong_state_reset(&state);
    assert(mahjong_state_apply_tsumo(&state, MAHJONG_SEAT_SOUTH, 1000));
    assert(state.points[MAHJONG_SEAT_EAST] == 24500);
    assert(state.points[MAHJONG_SEAT_SOUTH] == 26100);
    assert(state.points[MAHJONG_SEAT_WEST] == 24700);
    assert(state.points[MAHJONG_SEAT_NORTH] == 24700);

    /* Each share rounds upward separately, so rounded payments may exceed
     * the unrounded split basis. */
    mahjong_state_reset(&state);
    assert(mahjong_state_apply_tsumo(&state, MAHJONG_SEAT_SOUTH, 300));
    assert(state.points[MAHJONG_SEAT_EAST] == 24800);
    assert(state.points[MAHJONG_SEAT_SOUTH] == 25400);
    assert(state.points[MAHJONG_SEAT_WEST] == 24900);
    assert(state.points[MAHJONG_SEAT_NORTH] == 24900);

    mahjong_state_reset(&state);
    assert(mahjong_state_apply_tsumo(&state, MAHJONG_SEAT_SOUTH, 500));
    assert(state.points[MAHJONG_SEAT_EAST] == 24700);
    assert(state.points[MAHJONG_SEAT_SOUTH] == 25700);
    assert(state.points[MAHJONG_SEAT_WEST] == 24800);
    assert(state.points[MAHJONG_SEAT_NORTH] == 24800);

    /* Dealer tsumo equally splits the basis and rounds every payer upward. */
    mahjong_state_reset(&state);
    assert(mahjong_state_apply_tsumo(&state, MAHJONG_SEAT_EAST, 1000));
    assert(state.points[MAHJONG_SEAT_EAST] == 26200);
    assert(state.points[MAHJONG_SEAT_SOUTH] == 24600);
    assert(state.points[MAHJONG_SEAT_WEST] == 24600);
    assert(state.points[MAHJONG_SEAT_NORTH] == 24600);

    mahjong_state_reset(&state);
    assert(mahjong_state_apply_tsumo(&state, MAHJONG_SEAT_EAST, 500));
    assert(state.points[MAHJONG_SEAT_EAST] == 25600);
    assert(state.points[MAHJONG_SEAT_SOUTH] == 24800);
    assert(state.points[MAHJONG_SEAT_WEST] == 24800);
    assert(state.points[MAHJONG_SEAT_NORTH] == 24800);

    mahjong_state_reset(&state);
    mahjong_state_adjust_honba(&state, 1);
    assert(mahjong_state_apply_tsumo(&state, MAHJONG_SEAT_EAST, 6000));
    assert(state.points[MAHJONG_SEAT_EAST] == 31300);
    assert(state.points[MAHJONG_SEAT_SOUTH] == 22900);
    assert(state.points[MAHJONG_SEAT_WEST] == 22900);
    assert(state.points[MAHJONG_SEAT_NORTH] == 22900);
    assert(state.round_index == 0);
    assert(state.dealer_seat == MAHJONG_SEAT_EAST);
    assert(state.honba == 2);

    mahjong_state_reset(&state);
    /* A direct 7900 basis is split by 2:1:1 and rounded per payer;
     * han/fu settlement below uses the exact calculator payments instead. */
    assert(mahjong_state_apply_tsumo(&state, MAHJONG_SEAT_SOUTH, 7900));
    assert(state.points[MAHJONG_SEAT_EAST] == 21000);
    assert(state.points[MAHJONG_SEAT_SOUTH] == 33000);
    assert(state.points[MAHJONG_SEAT_WEST] == 23000);
    assert(state.points[MAHJONG_SEAT_NORTH] == 23000);
    assert(state.round_index == 1);
    assert(state.dealer_seat == MAHJONG_SEAT_SOUTH);
    assert(state.honba == 0);

    mahjong_state_reset(&state);
    state.points[MAHJONG_SEAT_EAST] = 1000;
    assert(mahjong_state_apply_tsumo(&state, MAHJONG_SEAT_SOUTH, 7900));
    assert(state.points[MAHJONG_SEAT_EAST] == -3000);
    assert(state.points[MAHJONG_SEAT_SOUTH] == 33000);

    mahjong_state_reset(&state);
    state.honba = 1;
    assert(mahjong_state_apply_tsumo(&state, MAHJONG_SEAT_SOUTH, 7900));
    assert(state.points[MAHJONG_SEAT_EAST] == 20900);
    assert(state.points[MAHJONG_SEAT_SOUTH] == 33300);
    assert(state.points[MAHJONG_SEAT_WEST] == 22900);
    assert(state.points[MAHJONG_SEAT_NORTH] == 22900);

    mahjong_state_reset(&state);
    /* Exhaustive-draw transfers are a fixed 3,000-point pool for every
     * non-empty/non-full tenpai split; dealer continuation follows the
     * dealer's actual tenpai bit, not the tenpai count. */
    for (uint8_t tenpai_count = 0; tenpai_count <= 4; tenpai_count++) {
        mahjong_state_reset(&state);
        uint8_t mask = 0;
        if (tenpai_count == 1) {
            mask = (uint8_t)(1U << MAHJONG_SEAT_SOUTH); /* dealer noten */
        } else if (tenpai_count == 2) {
            mask = (uint8_t)((1U << MAHJONG_SEAT_EAST) |
                             (1U << MAHJONG_SEAT_WEST)); /* dealer tenpai */
        } else if (tenpai_count == 3) {
            mask = (uint8_t)((1U << MAHJONG_SEAT_EAST) |
                             (1U << MAHJONG_SEAT_SOUTH) |
                             (1U << MAHJONG_SEAT_WEST)); /* dealer tenpai */
        } else if (tenpai_count == 4) {
            mask = 0x0f;
        }

        assert(mahjong_state_apply_exhaustive_draw(&state, mask));
        int32_t gain = tenpai_count > 0 && tenpai_count < 4 ?
            3000 / tenpai_count : 0;
        int32_t loss = tenpai_count > 0 && tenpai_count < 4 ?
            3000 / (4 - tenpai_count) : 0;
        int32_t total = 0;
        for (uint8_t seat = 0; seat < MAHJONG_PLAYER_COUNT; seat++) {
            int32_t expected = 25000;
            if (mask & (1U << seat)) expected += gain;
            else expected -= loss;
            assert(state.points[seat] == expected);
            total += state.points[seat];
        }
        assert(total == 100000);
        assert(state.honba == 1);
        bool dealer_tenpai = (mask & (1U << MAHJONG_SEAT_EAST)) != 0;
        assert(state.round_index == (dealer_tenpai ? 0 : 1));
        assert(state.dealer_seat == (dealer_tenpai ?
               MAHJONG_SEAT_EAST : MAHJONG_SEAT_SOUTH));
    }

    /* End-of-South-4 and West target checks use scores after noten payments. */
    mahjong_state_reset(&state);
    mahjong_state_set_round(&state, 7);
    state.points[MAHJONG_SEAT_EAST] = 30000;
    state.points[MAHJONG_SEAT_SOUTH] = 25000;
    state.points[MAHJONG_SEAT_WEST] = 25000;
    state.points[MAHJONG_SEAT_NORTH] = 20000;
    assert(mahjong_state_apply_exhaustive_draw(
        &state, (uint8_t)(1U << MAHJONG_SEAT_SOUTH)));
    assert(state.points[MAHJONG_SEAT_EAST] == 29000);
    assert(state.points[MAHJONG_SEAT_SOUTH] == 28000);
    assert(state.round_index == 8); /* no one is at 30,000 after the draw */
    assert(state.dealer_seat == MAHJONG_SEAT_EAST);
    assert(state.honba == 1);

    mahjong_state_reset(&state);
    mahjong_state_set_round(&state, 7);
    state.points[MAHJONG_SEAT_EAST] = 25000;
    state.points[MAHJONG_SEAT_SOUTH] = 30000;
    state.points[MAHJONG_SEAT_WEST] = 25000;
    state.points[MAHJONG_SEAT_NORTH] = 20000;
    assert(mahjong_state_apply_exhaustive_draw(
        &state, (uint8_t)(1U << MAHJONG_SEAT_SOUTH)));
    assert(state.points[MAHJONG_SEAT_SOUTH] == 33000);
    assert(state.round_index == MAHJONG_MATCH_END_INDEX);

    mahjong_state_reset(&state);
    mahjong_state_set_round(&state, 8);
    state.points[MAHJONG_SEAT_EAST] = 30000;
    state.points[MAHJONG_SEAT_SOUTH] = 25000;
    state.points[MAHJONG_SEAT_WEST] = 25000;
    state.points[MAHJONG_SEAT_NORTH] = 20000;
    assert(mahjong_state_apply_exhaustive_draw(
        &state, (uint8_t)(1U << MAHJONG_SEAT_SOUTH)));
    assert(state.round_index == 9); /* noten payment drops the leader below 30,000 */
    assert(state.dealer_seat == MAHJONG_SEAT_SOUTH);

    mahjong_state_reset(&state);
    assert(mahjong_state_apply_exhaustive_draw(
        &state, (1U << MAHJONG_SEAT_EAST) | (1U << MAHJONG_SEAT_WEST)));
    assert(state.points[MAHJONG_SEAT_EAST] == 26500);
    assert(state.points[MAHJONG_SEAT_SOUTH] == 23500);
    assert(state.points[MAHJONG_SEAT_WEST] == 26500);
    assert(state.points[MAHJONG_SEAT_NORTH] == 23500);
    assert(state.round_index == 0);
    assert(state.dealer_seat == MAHJONG_SEAT_EAST);
    assert(state.honba == 1);

    mahjong_state_reset(&state);
    assert(mahjong_state_declare_riichi(&state, MAHJONG_SEAT_SOUTH));
    assert(mahjong_state_apply_exhaustive_draw(&state, 0));
    assert(state.riichi_sticks == 1);
    assert(state.points[MAHJONG_SEAT_EAST] == 24000);
    assert(state.points[MAHJONG_SEAT_SOUTH] == 27000);
    assert(state.points[MAHJONG_SEAT_WEST] == 24000);
    assert(state.points[MAHJONG_SEAT_NORTH] == 24000);
    assert(state.round_index == 1);
    assert(state.dealer_seat == MAHJONG_SEAT_SOUTH);
    assert(state.honba == 1);
    assert(state.riichi_declared_mask == 0);

    mahjong_state_set_round(&state, 0);
    state.honba = 0;
    mahjong_state_record_exhaustive_draw(&state, true);
    assert(state.honba == 1);
    mahjong_state_record_win(&state, MAHJONG_SEAT_EAST);
    assert(state.honba == 2);
    mahjong_state_record_win(&state, MAHJONG_SEAT_SOUTH);
    assert(state.round_index == 1);
    assert(state.dealer_seat == MAHJONG_SEAT_SOUTH);
    assert(state.honba == 0);

    mahjong_state_record_exhaustive_draw(&state, false);
    assert(state.round_index == 2);
    assert(state.dealer_seat == MAHJONG_SEAT_WEST);
    assert(state.honba == 1);

    /* Every han/fu lookup result must survive settlement with exactly the
     * per-payer values returned by the scoring table. */
    static const int fu_values[] = {20,25,30,40,50,60,70,80,90,100,110};
    for (int han = 1; han <= 13; han++) {
        for (size_t i = 0; i < sizeof(fu_values) / sizeof(fu_values[0]); i++) {
            mahjong_score_t score;
            for (int winner_is_dealer = 0; winner_is_dealer <= 1;
                 winner_is_dealer++) {
                if (!mahjong_score_calculate(han, fu_values[i],
                                             winner_is_dealer, &score)) {
                    continue;
                }
                mahjong_state_reset(&state);
                mahjong_seat_t winner = winner_is_dealer ?
                    MAHJONG_SEAT_EAST : MAHJONG_SEAT_SOUTH;
                assert(mahjong_state_apply_tsumo_payments(
                    &state, winner, score.dealer_tsumo_payment,
                    score.nondealer_tsumo_payment));
                for (mahjong_seat_t seat = MAHJONG_SEAT_EAST;
                     seat <= MAHJONG_SEAT_NORTH; seat++) {
                    if (seat == winner) {
                        assert(state.points[seat] ==
                               MAHJONG_INITIAL_POINTS + score.tsumo_total);
                    } else {
                        int32_t expected = winner_is_dealer ?
                            score.nondealer_tsumo_payment :
                            (seat == MAHJONG_SEAT_EAST ?
                             score.dealer_tsumo_payment :
                             score.nondealer_tsumo_payment);
                        assert(state.points[seat] ==
                               MAHJONG_INITIAL_POINTS - expected);
                    }
                }

                /* Ron is a single payment from the discarder; all han/fu
                 * rows and both dealer statuses must preserve that amount. */
                if (score.ron_valid) {
                    mahjong_state_reset(&state);
                    mahjong_seat_t loser = winner_is_dealer ?
                        MAHJONG_SEAT_SOUTH : MAHJONG_SEAT_EAST;
                    assert(mahjong_state_apply_ron(
                        &state, winner, loser, score.ron_points));
                    for (mahjong_seat_t seat = MAHJONG_SEAT_EAST;
                         seat <= MAHJONG_SEAT_NORTH; seat++) {
                        int32_t expected = MAHJONG_INITIAL_POINTS;
                        if (seat == winner) expected += score.ron_points;
                        if (seat == loser) expected -= score.ron_points;
                        assert(state.points[seat] == expected);
                    }
                }
            }
        }
    }

    /* Explicit double-through-sextuple yakuman payments must also be applied
     * unchanged: ron is one full payer; tsumo uses the exact 2:1 shares. */
    for (int multiplier = 2; multiplier <= 6; multiplier++) {
        for (int dealer_winner = 0; dealer_winner <= 1; dealer_winner++) {
            mahjong_score_t score;
            assert(mahjong_score_calculate_yakuman(
                multiplier, dealer_winner != 0, &score));
            mahjong_state_reset(&state);
            const mahjong_seat_t winner = dealer_winner ?
                MAHJONG_SEAT_EAST : MAHJONG_SEAT_SOUTH;
            assert(mahjong_state_apply_tsumo_payments(
                &state, winner, score.dealer_tsumo_payment,
                score.nondealer_tsumo_payment));
            assert(state.points[winner] ==
                   MAHJONG_INITIAL_POINTS + score.tsumo_total);
            for (mahjong_seat_t seat = MAHJONG_SEAT_EAST;
                 seat <= MAHJONG_SEAT_NORTH; seat++) {
                if (seat == winner) continue;
                const int32_t payment = dealer_winner ?
                    score.nondealer_tsumo_payment :
                    (seat == MAHJONG_SEAT_EAST ?
                     score.dealer_tsumo_payment :
                     score.nondealer_tsumo_payment);
                assert(state.points[seat] == MAHJONG_INITIAL_POINTS - payment);
            }

            mahjong_state_reset(&state);
            const mahjong_seat_t loser = dealer_winner ?
                MAHJONG_SEAT_SOUTH : MAHJONG_SEAT_EAST;
            assert(mahjong_state_apply_ron(
                &state, winner, loser, score.ron_points));
            assert(state.points[winner] ==
                   MAHJONG_INITIAL_POINTS + score.ron_points);
            assert(state.points[loser] ==
                   MAHJONG_INITIAL_POINTS - score.ron_points);
        }
    }

    return 0;
}
