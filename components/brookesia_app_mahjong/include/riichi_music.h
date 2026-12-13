#pragma once
#include <stdbool.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
/* The UI writes commands under the service mutex; the worker polls snapshots. */
typedef struct { uint32_t generation; int64_t deadline; bool pending; } riichi_music_command_t;
typedef struct { uint32_t generation; bool active; } riichi_music_player_t;
enum { RIICHI_MUSIC_INTERRUPT=1, RIICHI_MUSIC_PLAY=2, RIICHI_MUSIC_EXPIRED=4 };
void riichi_music_request(riichi_music_command_t *command,int64_t now);
void riichi_music_stop(riichi_music_command_t *command);
/* A completed old operation must never clear a newer start/stop command. */
bool riichi_music_finish(riichi_music_command_t *command,uint32_t generation);
unsigned riichi_music_poll(riichi_music_player_t *player,
                          const riichi_music_command_t *command,int64_t now,bool blocked);
#ifdef __cplusplus
}
#endif
