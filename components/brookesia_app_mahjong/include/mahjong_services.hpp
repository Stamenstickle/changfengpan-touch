#pragma once
extern "C" {
#include "mahjong_session.h"
}
#include <string>
namespace mahjong {
/* Workers own flash, network and codecs. UI polls snapshots; never callback into LVGL. */
bool services_start();
bool load_session(mahjong_session_t &session); // Only before UI/task startup
void save_session(const mahjong_session_t &session);
bool configure(const char *ssid, const char *password);
std::string configured_ssid();
bool save_failed();
std::string scoreboard_status();
bool tool_submit(const char *command);
bool tool_submit_tsumo_score(uint8_t winner, int han, int fu,
                             int yakuman_multiplier,
                             bool *winner_is_dealer, int32_t *total_points,
                             int32_t *dealer_payment, int32_t *other_payment,
                             uint8_t *dealer_player);
bool tool_submit_tsumo_total(uint8_t winner, int32_t point_basis);
bool tool_submit_ron_score(uint8_t winner, uint8_t discarder,
                            int han, int fu, int yakuman_multiplier,
                            bool *winner_is_dealer, int32_t *ron_points,
                            uint8_t *dealer_player);
bool tool_submit_tsumo_named_limit(uint8_t winner,const char *limit_name,
                                   bool *winner_is_dealer,int *han,
                                   int32_t *total_points,
                                   int32_t *dealer_payment,
                                   int32_t *other_payment,
                                   uint8_t *dealer_player);
bool tool_submit_ron_named_limit(uint8_t winner, uint8_t discarder,
                                 const char *limit_name, bool *winner_is_dealer,
                                 int *han, int32_t *ron_points,
                                 uint8_t *dealer_player);
bool tool_take(std::string &command);
bool tool_pending();
void tool_resolve();
// Exclusive board audio lease: owner 2 is Xiaozhi.
bool audio_claim(int owner);
void audio_release(int owner);
bool audio_read(int16_t *samples, size_t count);
bool audio_play(const int16_t *samples, size_t count);
bool network_online();
int display_brightness();
int speaker_volume();
bool screen_flipped();
void set_screen_flipped(bool flipped);
void set_display_brightness(int percent);
void set_speaker_volume(int percent);
}
