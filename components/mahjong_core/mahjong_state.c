#include "mahjong_state.h"

#include <stddef.h>

static int32_t clamp_points(int32_t points)
{
    if (points < -999999) return -999999;
    if (points > 999999) return 999999;
    return points;
}

static uint8_t clamp_counter(int value)
{
    if (value < 0) return 0;
    if (value > 99) return 99;
    return (uint8_t)value;
}

static bool valid_seat(mahjong_seat_t seat)
{
    return seat >= MAHJONG_SEAT_EAST && seat <= MAHJONG_SEAT_NORTH;
}

static bool valid_points(int32_t points)
{
    return points > 0 && points % MAHJONG_POINT_UNIT == 0;
}

static uint8_t count_mask_bits(uint8_t mask)
{
    uint8_t count = 0;
    for (size_t i = 0; i < MAHJONG_PLAYER_COUNT; i++) {
        if (mask & (1U << i)) count++;
    }
    return count;
}

static void clear_hand_flags(mahjong_state_t *state)
{
    if (state) state->riichi_declared_mask = 0;
}

static void advance_round_keep_honba(mahjong_state_t *state)
{
    if (state->round_index >= MAHJONG_MATCH_END_INDEX) return;

    int32_t leader_points = state->points[0];
    for (size_t i = 1; i < MAHJONG_PLAYER_COUNT; i++) {
        if (state->points[i] > leader_points) leader_points = state->points[i];
    }

    uint8_t next_round = (uint8_t)(state->round_index + 1);
    if (state->round_index == 7 && leader_points >= 30000) {
        /* South 4 is the scheduled end unless nobody has reached 30,000. */
        next_round = MAHJONG_MATCH_END_INDEX;
    } else if (state->round_index >= 8 &&
               (leader_points >= 30000 || state->round_index == 11)) {
        /* West ends after a hand when the target is met, or at West 4. */
        next_round = MAHJONG_MATCH_END_INDEX;
    }
    state->round_index = next_round;
    if (next_round == MAHJONG_MATCH_END_INDEX) return;
    /* Seat IDs follow the counterclockwise screen order. */
    state->dealer_seat = (uint8_t)(
        (state->dealer_seat + 1) %
        MAHJONG_PLAYER_COUNT);
}

void mahjong_state_reset(mahjong_state_t *state)
{
    if (!state) return;
    for (size_t i = 0; i < MAHJONG_PLAYER_COUNT; i++) {
        state->points[i] = MAHJONG_INITIAL_POINTS;
    }
    state->round_index = 0;
    state->dealer_seat = MAHJONG_SEAT_EAST;
    state->honba = 0;
    state->riichi_sticks = 0;
    state->riichi_declared_mask = 0;
    state->selected_seat = MAHJONG_SEAT_EAST;
}

void mahjong_state_select_next(mahjong_state_t *state)
{
    if (!state) return;
    state->selected_seat =
        (uint8_t)((state->selected_seat + 1) % MAHJONG_PLAYER_COUNT);
}

void mahjong_state_select_previous(mahjong_state_t *state)
{
    if (!state) return;
    state->selected_seat = (uint8_t)(
        (state->selected_seat + MAHJONG_PLAYER_COUNT - 1) %
        MAHJONG_PLAYER_COUNT);
}

void mahjong_state_add_points(mahjong_state_t *state, mahjong_seat_t seat,
                              int32_t delta)
{
    if (!state || !valid_seat(seat)) {
        return;
    }
    state->points[seat] = clamp_points(state->points[seat] + delta);
}

void mahjong_state_set_points(mahjong_state_t *state, mahjong_seat_t seat,
                              int32_t points)
{
    if (!state || !valid_seat(seat)) {
        return;
    }
    state->points[seat] = clamp_points(points);
}

void mahjong_state_set_dealer(mahjong_state_t *state, mahjong_seat_t seat)
{
    if (!state || !valid_seat(seat)) {
        return;
    }
    state->dealer_seat = (uint8_t)seat;
}

bool mahjong_state_transfer_points(mahjong_state_t *state,
                                   mahjong_seat_t from,
                                   mahjong_seat_t to,
                                   int32_t points)
{
    if (!state || !valid_seat(from) || !valid_seat(to) ||
        from == to || !valid_points(points)) {
        return false;
    }
    state->points[from] = clamp_points(state->points[from] - points);
    state->points[to] = clamp_points(state->points[to] + points);
    return true;
}

bool mahjong_state_apply_ron(mahjong_state_t *state,
                             mahjong_seat_t winner,
                             mahjong_seat_t loser,
                             int32_t points)
{
    if (!state || !valid_seat(winner) || !valid_seat(loser) ||
        winner == loser || !valid_points(points)) {
        return false;
    }
    int32_t payment = points + (int32_t)state->honba * 300;
    if (!mahjong_state_transfer_points(state, loser, winner, payment)) {
        return false;
    }
    mahjong_state_collect_riichi(state, winner);
    mahjong_state_record_win(state, winner);
    return true;
}

bool mahjong_state_apply_multi_ron(mahjong_state_t *state,
                                   uint8_t winners_mask,
                                   mahjong_seat_t loser,
                                   const int32_t points[MAHJONG_PLAYER_COUNT])
{
    if (!state || !valid_seat(loser) || !points) return false;

    uint8_t valid_mask = (uint8_t)(
        winners_mask & ((1U << MAHJONG_PLAYER_COUNT) - 1U));
    if ((valid_mask & (1U << loser)) != 0) return false;

    uint8_t winner_count = count_mask_bits(valid_mask);
    if (winner_count == 0 || winner_count >= MAHJONG_PLAYER_COUNT) {
        return false;
    }

    mahjong_seat_t priority = MAHJONG_SEAT_EAST;
    bool found_priority = false;
    for (size_t step = 1; step <= MAHJONG_PLAYER_COUNT; step++) {
        mahjong_seat_t seat = (mahjong_seat_t)(
            (loser + step) % MAHJONG_PLAYER_COUNT);
        if (valid_mask & (1U << seat)) {
            priority = seat;
            found_priority = true;
            break;
        }
    }
    if (!found_priority) return false;

    int32_t deltas[MAHJONG_PLAYER_COUNT] = { 0 };
    for (mahjong_seat_t seat = MAHJONG_SEAT_EAST;
         seat <= MAHJONG_SEAT_NORTH; seat++) {
        if ((valid_mask & (1U << seat)) == 0) continue;
        if (!valid_points(points[seat])) return false;

        /* Each ron winner receives the honba payment from the discarder. */
        int32_t payment = points[seat] + (int32_t)state->honba * 300;
        deltas[loser] -= payment;
        deltas[seat] += payment;
    }
    deltas[priority] += (int32_t)state->riichi_sticks * 1000;

    for (size_t i = 0; i < MAHJONG_PLAYER_COUNT; i++) {
        state->points[i] = clamp_points(state->points[i] + deltas[i]);
    }

    bool dealer_wins = (valid_mask & (1U << state->dealer_seat)) != 0;
    state->riichi_sticks = 0;
    clear_hand_flags(state);
    if (dealer_wins) {
        state->honba = clamp_counter((int)state->honba + 1);
    } else {
        mahjong_state_pass_dealer(state);
        state->honba = 0;
    }
    return true;
}

bool mahjong_state_apply_tsumo(mahjong_state_t *state,
                               mahjong_seat_t winner,
                               int32_t point_basis)
{
    if (!state || !valid_seat(winner) || !valid_points(point_basis)) {
        return false;
    }

    const bool winner_is_dealer = winner == state->dealer_seat;
    const int32_t dealer_payment = winner_is_dealer ? 0 :
        ((point_basis / 2 + 99) / 100) * 100;
    const int32_t child_payment = winner_is_dealer ?
        (((point_basis + 2) / 3 + 99) / 100) * 100 :
        (((point_basis + 3) / 4 + 99) / 100) * 100;
    return mahjong_state_apply_tsumo_payments(
        state, winner, dealer_payment, child_payment);
}

bool mahjong_state_apply_tsumo_payments(
    mahjong_state_t *state, mahjong_seat_t winner,
    int32_t dealer_payment, int32_t child_payment)
{
    if (!state || !valid_seat(winner) || dealer_payment < 0 ||
        child_payment <= 0 || dealer_payment % MAHJONG_POINT_UNIT != 0 ||
        child_payment % MAHJONG_POINT_UNIT != 0) return false;
    const bool winner_is_dealer = winner == state->dealer_seat;
    if ((winner_is_dealer && dealer_payment != 0) ||
        (!winner_is_dealer && dealer_payment <= 0)) return false;

    const int32_t honba_payment = (int32_t)state->honba * 100;
    int32_t deltas[MAHJONG_PLAYER_COUNT] = { 0 };
    for (mahjong_seat_t seat = MAHJONG_SEAT_EAST;
         seat <= MAHJONG_SEAT_NORTH; seat++) {
        if (seat == winner) continue;
        int32_t payment = winner_is_dealer || seat != state->dealer_seat ?
            child_payment : dealer_payment;
        payment += honba_payment;
        deltas[seat] -= payment;
        deltas[winner] += payment;
    }

    for (size_t i = 0; i < MAHJONG_PLAYER_COUNT; i++) {
        state->points[i] = clamp_points(state->points[i] + deltas[i]);
    }
    mahjong_state_collect_riichi(state, winner);
    mahjong_state_record_win(state, winner);
    return true;
}

bool mahjong_state_apply_exhaustive_draw(mahjong_state_t *state,
                                         uint8_t tenpai_mask)
{
    if (!state) return false;
    tenpai_mask = (uint8_t)(
        (tenpai_mask | state->riichi_declared_mask) &
        ((1U << MAHJONG_PLAYER_COUNT) - 1U));

    uint8_t tenpai_count = 0;
    for (size_t i = 0; i < MAHJONG_PLAYER_COUNT; i++) {
        if (tenpai_mask & (1U << i)) tenpai_count++;
    }

    if (tenpai_count > 0 && tenpai_count < MAHJONG_PLAYER_COUNT) {
        int32_t gain = 3000 / tenpai_count;
        int32_t loss = 3000 / (MAHJONG_PLAYER_COUNT - tenpai_count);
        for (size_t i = 0; i < MAHJONG_PLAYER_COUNT; i++) {
            if (tenpai_mask & (1U << i)) {
                state->points[i] = clamp_points(state->points[i] + gain);
            } else {
                state->points[i] = clamp_points(state->points[i] - loss);
            }
        }
    }

    bool dealer_tenpai = (tenpai_mask & (1U << state->dealer_seat)) != 0;
    state->honba = clamp_counter((int)state->honba + 1);
    if (!dealer_tenpai) {
        advance_round_keep_honba(state);
    }
    clear_hand_flags(state);
    return true;
}

bool mahjong_state_declare_riichi(mahjong_state_t *state,
                                  mahjong_seat_t seat)
{
    if (!state || !valid_seat(seat)) return false;
    uint8_t mask = (uint8_t)(1U << seat);
    if ((state->riichi_declared_mask & mask) != 0 ||
        state->points[seat] < 1000 || state->riichi_sticks >= 99) {
        return false;
    }
    state->points[seat] = clamp_points(state->points[seat] - 1000);
    state->riichi_sticks = clamp_counter((int)state->riichi_sticks + 1);
    state->riichi_declared_mask |= mask;
    return true;
}

bool mahjong_state_cancel_riichi(mahjong_state_t *state,
                                 mahjong_seat_t seat)
{
    if (!state || !valid_seat(seat)) return false;
    uint8_t mask = (uint8_t)(1U << seat);
    if ((state->riichi_declared_mask & mask) == 0 ||
        state->riichi_sticks == 0) {
        return false;
    }
    state->riichi_declared_mask &= (uint8_t)~mask;
    state->riichi_sticks = clamp_counter((int)state->riichi_sticks - 1);
    mahjong_state_add_points(state, seat, 1000);
    return true;
}

void mahjong_state_set_round(mahjong_state_t *state, uint8_t round_index)
{
    if (!state) return;
    state->round_index = (uint8_t)(round_index % MAHJONG_ROUND_COUNT);
    state->dealer_seat = (uint8_t)(
        state->round_index % MAHJONG_PLAYER_COUNT);
}

void mahjong_state_adjust_honba(mahjong_state_t *state, int delta)
{
    if (!state) return;
    state->honba = clamp_counter((int)state->honba + delta);
}

void mahjong_state_adjust_riichi(mahjong_state_t *state, int delta)
{
    if (!state) return;
    state->riichi_sticks = clamp_counter((int)state->riichi_sticks + delta);
}

void mahjong_state_collect_riichi(mahjong_state_t *state, mahjong_seat_t seat)
{
    if (!state || !valid_seat(seat)) {
        return;
    }
    mahjong_state_add_points(
        state, seat, (int32_t)state->riichi_sticks * 1000);
    state->riichi_sticks = 0;
}

void mahjong_state_record_win(mahjong_state_t *state, mahjong_seat_t winner)
{
    if (!state || !valid_seat(winner)) {
        return;
    }
    clear_hand_flags(state);
    if (winner == state->dealer_seat) {
        state->honba = clamp_counter((int)state->honba + 1);
        return;
    }

    mahjong_state_pass_dealer(state);
    state->honba = 0;
}

void mahjong_state_record_exhaustive_draw(mahjong_state_t *state,
                                          bool dealer_continues)
{
    if (!state) return;
    state->honba = clamp_counter((int)state->honba + 1);
    if (!dealer_continues) advance_round_keep_honba(state);
    clear_hand_flags(state);
}

void mahjong_state_pass_dealer(mahjong_state_t *state)
{
    if (!state) return;
    advance_round_keep_honba(state);
    state->honba = 0;
    clear_hand_flags(state);
}

const char *mahjong_seat_name(mahjong_seat_t seat)
{
    static const char *const names[MAHJONG_PLAYER_COUNT] = {
        "EAST", "SOUTH", "WEST", "NORTH",
    };
    if (seat < MAHJONG_SEAT_EAST || seat > MAHJONG_SEAT_NORTH) {
        return "----";
    }
    return names[seat];
}

const char *mahjong_wind_short_name(const mahjong_state_t *state,
                                    mahjong_seat_t seat)
{
    static const char *const names[MAHJONG_PLAYER_COUNT] = {
        "E", "S", "W", "N",
    };
    if (!state || !valid_seat(seat) ||
        state->dealer_seat >= MAHJONG_PLAYER_COUNT) {
        return "-";
    }
    uint8_t wind = (uint8_t)(
        (seat + MAHJONG_PLAYER_COUNT - state->dealer_seat) %
        MAHJONG_PLAYER_COUNT);
    return names[wind];
}

const char *mahjong_round_name(uint8_t round_index)
{
    static const char *const rounds[MAHJONG_ROUND_COUNT] = {
        "EAST 1", "EAST 2", "EAST 3", "EAST 4",
        "SOUTH 1", "SOUTH 2", "SOUTH 3", "SOUTH 4",
        "WEST 1", "WEST 2", "WEST 3", "WEST 4",
    };
    if (round_index == MAHJONG_MATCH_END_INDEX) return "FINAL";
    return rounds[round_index % MAHJONG_ROUND_COUNT];
}

bool mahjong_state_is_valid(const mahjong_state_t *state)
{
    if (!state) return false;
    if (state->round_index > MAHJONG_MATCH_END_INDEX) return false;
    if (state->dealer_seat >= MAHJONG_PLAYER_COUNT) return false;
    if (state->honba > 99 || state->riichi_sticks > 99) return false;
    if (state->riichi_declared_mask >= (1U << MAHJONG_PLAYER_COUNT)) {
        return false;
    }
    if (state->selected_seat >= MAHJONG_PLAYER_COUNT) return false;
    for (size_t i = 0; i < MAHJONG_PLAYER_COUNT; i++) {
        if (state->points[i] < -999999 || state->points[i] > 999999) {
            return false;
        }
    }
    return true;
}
