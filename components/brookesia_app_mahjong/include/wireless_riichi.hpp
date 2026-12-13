#pragma once
#include "riichi_radio.h"
namespace mahjong {
// The network worker owns ESP-NOW and sends ACK only after the UI has committed.
void wireless_riichi_poll();
void wireless_riichi_ready(bool ready);
bool wireless_riichi_take(rr_packet_t &request);
void wireless_riichi_finish(const rr_packet_t &request, unsigned status);
}
