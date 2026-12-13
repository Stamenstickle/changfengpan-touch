#pragma once
#ifdef __cplusplus
extern "C" {
#endif

/* Recognize an unambiguous named limit in the current STT text, not audio.
 * Zero means absent or conflicting names. Positive IDs map to static tokens.
 * The scan consumes the longest name, so sanbaiman never matches baiman.
 */
int mahjong_spoken_limit(const char *text);
const char *mahjong_spoken_limit_token(int id);

#ifdef __cplusplus
}
#endif
