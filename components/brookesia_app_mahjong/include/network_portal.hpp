#pragma once
#include <string>
namespace mahjong {
struct NetworkStatus {
    bool portal=false, online=false, connecting=false;
    std::string hotspot, message;
};
void phone_setup_start();
void phone_setup_stop();
NetworkStatus network_status();
void request_network_scan();
std::string scanned_networks_json();
// These two functions are called only by the network worker.
bool portal_server_start();
void portal_server_stop();
}
