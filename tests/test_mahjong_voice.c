#include "mahjong_voice.h"

#include <assert.h>

int main(void)
{
    mahjong_voice_command_t command;

    assert(mahjong_voice_parse("TRANSFER EAST SOUTH 1200", &command));
    assert(command.type == MAHJONG_VOICE_TRANSFER);
    assert(command.from == MAHJONG_SEAT_EAST);
    assert(command.to == MAHJONG_SEAT_SOUTH);
    assert(command.points == 1200);

    assert(mahjong_voice_parse("RON SOUTH EAST 3900", &command));
    assert(command.type == MAHJONG_VOICE_RON);
    assert(command.seat == MAHJONG_SEAT_SOUTH);
    assert(command.from == MAHJONG_SEAT_EAST);
    assert(command.to == MAHJONG_SEAT_SOUTH);
    assert(command.points == 3900);

    /* Spoken convention: "P1 荣胡 P2" means P1 wins, P2 discards.
     * The RON command encodes winner first and discarder second. */
    assert(mahjong_voice_parse("RON P1 P2 3000", &command));
    assert(command.type == MAHJONG_VOICE_RON);
    assert(command.to == MAHJONG_SEAT_EAST);
    assert(command.from == MAHJONG_SEAT_SOUTH);
    assert(command.points == 3000);
    assert(mahjong_voice_parse("RON P2 P1 3000", &command));
    assert(command.to == MAHJONG_SEAT_SOUTH);
    assert(command.from == MAHJONG_SEAT_EAST);

    assert(mahjong_voice_parse("RON P2 P4 7700", &command));
    assert(command.type == MAHJONG_VOICE_RON);
    assert(command.seat == MAHJONG_SEAT_SOUTH);
    assert(command.from == MAHJONG_SEAT_NORTH);
    assert(command.points == 7700);

    assert(mahjong_voice_parse("TSUMO P1 12000", &command));
    assert(command.type == MAHJONG_VOICE_TSUMO);
    assert(command.seat == MAHJONG_SEAT_EAST);
    assert(command.points == 12000);
    assert(mahjong_voice_parse("TSUMO P2 1000", &command));
    assert(command.type == MAHJONG_VOICE_TSUMO);
    assert(command.seat == MAHJONG_SEAT_SOUTH);
    assert(command.points == 1000);
    assert(mahjong_voice_parse("TSUMO P4 1000", &command));
    assert(command.type == MAHJONG_VOICE_TSUMO);
    assert(command.seat == MAHJONG_SEAT_NORTH);
    assert(command.points == 1000);
    assert(mahjong_voice_parse("TSUMO P2 500 300", &command));
    assert(command.type == MAHJONG_VOICE_TSUMO_PAYMENTS);
    assert(command.seat == MAHJONG_SEAT_SOUTH);
    assert(command.points == 500);
    assert(command.points_by_seat[MAHJONG_SEAT_EAST] == 300);
    assert(mahjong_voice_parse("TSUMO P1 0 3200", &command));
    assert(command.type == MAHJONG_VOICE_TSUMO_PAYMENTS);
    assert(command.seat == MAHJONG_SEAT_EAST);
    assert(command.points == 0);
    assert(command.points_by_seat[MAHJONG_SEAT_EAST] == 3200);

    assert(mahjong_voice_parse("WIN N", &command));
    assert(command.type == MAHJONG_VOICE_WIN);
    assert(command.seat == MAHJONG_SEAT_NORTH);

    assert(mahjong_voice_parse("DRAW P1 P3", &command));
    assert(command.type == MAHJONG_VOICE_EXHAUSTIVE_DRAW);
    assert(command.mask == ((1U << MAHJONG_SEAT_EAST) |
                            (1U << MAHJONG_SEAT_WEST)));
    assert(mahjong_voice_parse("RIICHI P4", &command));
    assert(command.type == MAHJONG_VOICE_RIICHI);
    assert(command.seat == MAHJONG_SEAT_NORTH);
    assert(mahjong_voice_parse("ADD P3 -1000", &command));
    assert(command.type == MAHJONG_VOICE_ADD_POINTS);
    assert(command.seat == MAHJONG_SEAT_WEST);
    assert(command.points == -1000);
    assert(mahjong_voice_parse("SET ROUND 3", &command));
    assert(command.type == MAHJONG_VOICE_SET_ROUND);
    assert(command.value == 3);
    assert(mahjong_voice_parse("SET ROUND 10", &command));
    assert(command.type == MAHJONG_VOICE_SET_ROUND);
    assert(command.value == 10);
    assert(mahjong_voice_parse("SET HONBA 2", &command));
    assert(command.type == MAHJONG_VOICE_SET_HONBA);
    assert(command.value == 2);
    assert(mahjong_voice_parse("SET STICKS 1", &command));
    assert(command.type == MAHJONG_VOICE_SET_RIICHI_STICKS);
    assert(command.value == 1);
    assert(mahjong_voice_parse("SET RIICHI 3", &command));
    assert(command.type == MAHJONG_VOICE_SET_RIICHI_STICKS);
    assert(command.value == 3);
    assert(mahjong_voice_parse("SET STATE ROUND 2 HONBA 1", &command));
    assert(command.type == MAHJONG_VOICE_SET_STATE);
    assert(command.state_fields == (MAHJONG_VOICE_STATE_ROUND |
                                    MAHJONG_VOICE_STATE_HONBA));
    assert(command.round_index == 2 && command.honba == 1);
    assert(mahjong_voice_parse("SET STATE ROUND 2 HONBA 1 STICKS 3", &command));
    assert(command.state_fields == (MAHJONG_VOICE_STATE_ROUND |
                                    MAHJONG_VOICE_STATE_HONBA |
                                    MAHJONG_VOICE_STATE_STICKS));
    assert(command.round_index == 2 && command.honba == 1 &&
           command.riichi_sticks == 3);
    assert(!mahjong_voice_parse("SET STATE ROUND 2 ROUND 4 HONBA 1", &command));
    assert(mahjong_voice_parse("SET POINTS P2 32100", &command));
    assert(command.type == MAHJONG_VOICE_SET_POINTS);
    assert(command.seat == MAHJONG_SEAT_SOUTH);
    assert(command.points == 32100);
    assert(mahjong_voice_parse("SET DEALER P3", &command));
    assert(command.type == MAHJONG_VOICE_SET_DEALER);
    assert(command.seat == MAHJONG_SEAT_WEST);
    assert(mahjong_voice_parse("DRAW", &command));
    assert(command.type == MAHJONG_VOICE_EXHAUSTIVE_DRAW);
    assert(command.mask == 0);
    assert(mahjong_voice_parse("RESET", &command));
    assert(command.type == MAHJONG_VOICE_RESET_GAME);
    assert(mahjong_voice_parse("COLLECT WEST", &command));
    assert(command.type == MAHJONG_VOICE_COLLECT_RIICHI);
    assert(mahjong_voice_parse("RONMULTI P4 P1 7700 P2 3900", &command));
    assert(command.type == MAHJONG_VOICE_MULTI_RON);
    assert(command.from == MAHJONG_SEAT_NORTH);
    assert(command.mask == ((1U << MAHJONG_SEAT_EAST) |
                            (1U << MAHJONG_SEAT_SOUTH)));
    assert(command.points_by_seat[MAHJONG_SEAT_EAST] == 7700);
    assert(command.points_by_seat[MAHJONG_SEAT_SOUTH] == 3900);
    assert(!mahjong_voice_parse("RONMULTI P4 P1 7700 P1 3900", &command));
    assert(!mahjong_voice_parse("RONMULTI P4 P4 7700", &command));

    assert(!mahjong_voice_parse("TRANSFER EAST SOUTH 1250", &command));
    assert(!mahjong_voice_parse("TRANSFER EAST EAST 1000", &command));
    assert(!mahjong_voice_parse("TRANSFER EAST SOUTH -100", &command));
    assert(!mahjong_voice_parse("SET POINTS P2 32150", &command));
    return 0;
}
