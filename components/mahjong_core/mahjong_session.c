#include "mahjong_session.h"
#include <string.h>

static bool seat_ok(mahjong_seat_t seat) { return (unsigned)seat < 4; }
static bool points_ok(int32_t p) { return p >= -999900 && p <= 999900 && p % 100 == 0; }
static bool positive(int32_t p) { return points_ok(p) && p > 0; }

void mahjong_session_init(mahjong_session_t *s)
{
    memset(s, 0, sizeof(*s));
    mahjong_state_reset(&s->current);
}

bool mahjong_session_stage(mahjong_session_t *s, const mahjong_voice_command_t *c)
{
    if (!s) return false;
    s->pending = false; /* Invalid input must invalidate any previous proposal. */
    if (!c || !mahjong_state_is_valid(&s->current)) return false;
    mahjong_state_t n = s->current;
    bool ok = true;
    switch (c->type) {
    case MAHJONG_VOICE_TRANSFER:
        /* Spoken payer-to-receiver point payments are ron settlements here. */
        ok = positive(c->points) && mahjong_state_apply_ron(&n, c->to, c->from, c->points); break;
    case MAHJONG_VOICE_RON:
        ok = positive(c->points) && mahjong_state_apply_ron(&n, c->to, c->from, c->points); break;
    case MAHJONG_VOICE_MULTI_RON:
        ok = c->mask && !(c->mask & ~15) && seat_ok(c->from) && !(c->mask & (1U << c->from));
        for (int i = 0; i < 4; i++) if (c->mask & (1U << i)) ok = ok && positive(c->points_by_seat[i]);
        ok = ok && mahjong_state_apply_multi_ron(&n, c->mask, c->from, c->points_by_seat); break;
    case MAHJONG_VOICE_TSUMO:
        ok = positive(c->points) && mahjong_state_apply_tsumo(&n, c->seat, c->points); break;
    case MAHJONG_VOICE_TSUMO_PAYMENTS:
        ok = mahjong_state_apply_tsumo_payments(
            &n, c->seat, c->points,
            c->points_by_seat[MAHJONG_SEAT_EAST]); break;
    case MAHJONG_VOICE_EXHAUSTIVE_DRAW:
        ok = !(c->mask & ~15) && mahjong_state_apply_exhaustive_draw(&n, c->mask); break;
    case MAHJONG_VOICE_RIICHI:
        ok = mahjong_state_declare_riichi(&n, c->seat); break;
    case MAHJONG_VOICE_COLLECT_RIICHI:
        ok = seat_ok(c->seat); if (ok) mahjong_state_collect_riichi(&n, c->seat); break;
    case MAHJONG_VOICE_WIN:
        ok = seat_ok(c->seat); if (ok) mahjong_state_record_win(&n, c->seat); break;
    case MAHJONG_VOICE_DRAW:
        mahjong_state_record_exhaustive_draw(&n, true); break;
    case MAHJONG_VOICE_SET_ROUND:
        ok = c->value < MAHJONG_ROUND_COUNT; if (ok) mahjong_state_set_round(&n, c->value); break;
    case MAHJONG_VOICE_SET_HONBA:
        ok = c->value <= 99; if (ok) mahjong_state_adjust_honba(&n, c->value - n.honba); break;
    case MAHJONG_VOICE_SET_RIICHI_STICKS:
        ok = c->value <= 99; if (ok) mahjong_state_adjust_riichi(&n, c->value - n.riichi_sticks); break;
    case MAHJONG_VOICE_SET_STATE:
        ok = c->state_fields != 0 &&
             !(c->state_fields & ~(MAHJONG_VOICE_STATE_ROUND |
                                   MAHJONG_VOICE_STATE_HONBA |
                                   MAHJONG_VOICE_STATE_STICKS));
        if (ok && (c->state_fields & MAHJONG_VOICE_STATE_ROUND)) {
            ok = c->round_index < MAHJONG_ROUND_COUNT;
            if (ok) mahjong_state_set_round(&n, c->round_index);
        }
        if (ok && (c->state_fields & MAHJONG_VOICE_STATE_HONBA)) {
            ok = c->honba <= 99;
            if (ok) mahjong_state_adjust_honba(&n, c->honba - n.honba);
        }
        if (ok && (c->state_fields & MAHJONG_VOICE_STATE_STICKS)) {
            ok = c->riichi_sticks <= 99;
            if (ok) mahjong_state_adjust_riichi(&n, c->riichi_sticks - n.riichi_sticks);
        }
        break;
    case MAHJONG_VOICE_ADD_POINTS:
        ok = seat_ok(c->seat) && points_ok(c->points); if (ok) mahjong_state_add_points(&n, c->seat, c->points); break;
    case MAHJONG_VOICE_SET_POINTS:
        ok = seat_ok(c->seat) && points_ok(c->points); if (ok) mahjong_state_set_points(&n, c->seat, c->points); break;
    case MAHJONG_VOICE_SET_DEALER:
        ok = seat_ok(c->seat); if (ok) mahjong_state_set_dealer(&n, c->seat); break;
    case MAHJONG_VOICE_RESET_GAME:
        mahjong_state_reset(&n); break;
    default: ok = false; break;
    }
    if (!ok || !mahjong_state_is_valid(&n)) return false;
    s->preview = n;
    s->pending = true;
    return true;
}

bool mahjong_session_stage_text(mahjong_session_t *s, const char *text)
{
    mahjong_voice_command_t c;
    if (s) s->pending = false;
    return s && mahjong_voice_parse(text, &c) && mahjong_session_stage(s, &c);
}
bool mahjong_session_confirm(mahjong_session_t *s)
{
    if (!s || !s->pending) return false;
    s->previous = s->current;
    s->current = s->preview;
    s->pending = false;
    s->can_undo = true;
    return true;
}
bool mahjong_session_stage_cancel_riichi(mahjong_session_t *s, mahjong_seat_t seat)
{
    if (!s) return false;
    s->pending = false;
    if (!mahjong_state_is_valid(&s->current)) return false;
    s->preview = s->current;
    s->pending = mahjong_state_cancel_riichi(&s->preview, seat);
    return s->pending;
}
void mahjong_session_cancel(mahjong_session_t *s) { if (s) s->pending = false; }
bool mahjong_session_undo(mahjong_session_t *s)
{
    if (!s || !s->can_undo) return false;
    s->current = s->previous;
    s->pending = false;
    s->can_undo = false;
    return true;
}

unsigned mahjong_session_remote_riichi(mahjong_session_t *s, unsigned player)
{
    if(!s || player<1 || player>4 || !mahjong_state_is_valid(&s->current) ||
       s->current.round_index==MAHJONG_MATCH_END_INDEX) return 3;
    if(s->pending) return 2;
    if(s->current.riichi_declared_mask & (1U<<(player-1))) return 1;
    mahjong_voice_command_t c={0};
    c.type=MAHJONG_VOICE_RIICHI;c.seat=(mahjong_seat_t)(player-1);
    return mahjong_session_stage(s,&c) && mahjong_session_confirm(s) ? 0 : 3;
}

unsigned mahjong_session_remote_cancel_riichi(mahjong_session_t *s, unsigned player)
{
    if(!s || player<1 || player>4 || !mahjong_state_is_valid(&s->current) ||
       s->current.round_index==MAHJONG_MATCH_END_INDEX) return 3;
    if(s->pending) return 2;
    if(!(s->current.riichi_declared_mask & (1U<<(player-1)))) return 1;
    return mahjong_session_stage_cancel_riichi(s,(mahjong_seat_t)(player-1)) &&
           mahjong_session_confirm(s) ? 0 : 3;
}
