#pragma once
#include "mahjong_voice.h"

/* UI and voice share one transactional entry point. No hardware dependencies. */
typedef struct {
    mahjong_state_t current, preview, previous;
    bool pending, can_undo;
} mahjong_session_t;

void mahjong_session_init(mahjong_session_t *session);
bool mahjong_session_stage(mahjong_session_t *session, const mahjong_voice_command_t *command);
bool mahjong_session_stage_text(mahjong_session_t *session, const char *text);
bool mahjong_session_stage_cancel_riichi(mahjong_session_t *session, mahjong_seat_t seat);
bool mahjong_session_confirm(mahjong_session_t *session);
void mahjong_session_cancel(mahjong_session_t *session);
bool mahjong_session_undo(mahjong_session_t *session);
/* Remote declaration is idempotent; never toggles or overwrites a preview.
 * Returns 0 applied, 1 already declared, 2 busy, 3 invalid/rejected. */
unsigned mahjong_session_remote_riichi(mahjong_session_t *session, unsigned player);
/* Idempotent withdrawal: refund only a declaration still marked in this hand. */
unsigned mahjong_session_remote_cancel_riichi(mahjong_session_t *session, unsigned player);
