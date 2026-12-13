#pragma once
#include <string>
namespace xiaozhi {
enum class State { OFF, CONNECTING, ACTIVATION, READY, LISTENING, REPLY, ERROR };
struct Status { State state; std::string message; };
bool start_service();
void connect();
void listen();
void stop_listening();
void disconnect();
bool continuous_mode();
void set_continuous_mode(bool enabled);
Status status();
void set_app_ids(int mahjong_id,int xiaozhi_id);
int mahjong_app_id();
int xiaozhi_app_id();
}
