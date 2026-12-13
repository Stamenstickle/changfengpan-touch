#include "wireless_riichi.hpp"
#include "sdkconfig.h"
#include "esp_now.h"
#include "esp_wifi.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include <atomic>
#include <cstring>

namespace mahjong {
namespace {
constexpr const char *TAG="riichi_radio";
struct Incoming { rr_packet_t packet; int64_t received_at; bool home; int8_t rssi; uint8_t channel; };
QueueHandle_t incoming=nullptr, to_ui=nullptr, completed=nullptr;
std::atomic<bool> ready{false}, initialized{false};
uint8_t remote[6]{};
bool pending=false;
rr_packet_t inflight{}, cache[16]{};
unsigned cursor=0;
int64_t expires=0;
int64_t received_at=0;
void process();
void radio_worker(void *)
{
    // Wi-Fi scan/NVS operations in the network worker must not stall ACKs.
    bool awake=false;
    wifi_ps_type_t previous=WIFI_PS_NONE;
    while(true) {
        if(ready && !awake) {
            if(esp_wifi_get_ps(&previous)==ESP_OK && esp_wifi_set_ps(WIFI_PS_NONE)==ESP_OK)awake=true;
        } else if(!ready && awake) {
            if(esp_wifi_set_ps(previous)==ESP_OK)awake=false;
        }
        process();
        vTaskDelay(pdMS_TO_TICKS(10));
    }
}
void received(const esp_now_recv_info_t *info,const uint8_t *data,int size)
{
    rr_packet_t p{};
    if(!info || !info->src_addr || !info->rx_ctrl || std::memcmp(info->src_addr,remote,6) ||
       !rr_decode(&p,data,size) || (p.type!=RR_REQUEST && p.type!=RR_CANCEL && p.type!=RR_PROBE)) return;
    Incoming item{p,esp_timer_get_time(),ready.load(),static_cast<int8_t>(info->rx_ctrl->rssi),
                  static_cast<uint8_t>(info->rx_ctrl->channel)};
    xQueueSend(incoming,&item,0); // No LVGL, flash, logging or radio sends in Wi-Fi task.
}
void reply(rr_packet_t p,unsigned status)
{
    p.type=p.type==RR_PROBE?RR_PROBE_ACK:RR_ACK;p.status=status;
    uint8_t bytes[RR_PACKET_SIZE];rr_encode(bytes,&p);
    esp_err_t e=esp_now_send(remote,bytes,sizeof(bytes));
    if(e!=ESP_OK)ESP_LOGW(TAG,"ACK send failed: %s",esp_err_to_name(e));
}
bool start()
{
    if(!rr_parse_mac(CONFIG_RIICHI_REMOTE_MAC,remote))return false;
    uint8_t channel;wifi_second_chan_t second;
    if(esp_wifi_get_channel(&channel,&second)!=ESP_OK)return false;
    if(!incoming)incoming=xQueueCreate(8,sizeof(Incoming));
    if(!to_ui)to_ui=xQueueCreate(1,sizeof(Incoming));
    if(!completed)completed=xQueueCreate(1,sizeof(rr_packet_t));
    if(!incoming || !to_ui || !completed)return false;
    if(esp_now_init()!=ESP_OK)return false;
    esp_now_peer_info_t peer{};std::memcpy(peer.peer_addr,remote,6);
    peer.ifidx=WIFI_IF_STA;peer.channel=0;
    if(esp_now_add_peer(&peer)!=ESP_OK || esp_now_register_recv_cb(received)!=ESP_OK) {
        esp_now_deinit();return false;
    }
    if(xTaskCreate(radio_worker,"riichi_radio",4096,nullptr,4,nullptr)!=pdPASS) {
        esp_now_deinit();return false;
    }
    initialized=true;
    ESP_LOGI(TAG,"paired reed receiver ready (channel follows existing Wi-Fi)");
    return true;
}
}
void wireless_riichi_ready(bool value) {ready=value;}
bool wireless_riichi_take(rr_packet_t &p)
{
    Incoming item{};
    if(!initialized || xQueueReceive(to_ui,&item,0)!=pdTRUE)return false;
    p=item.packet;
    // If the UI was busy/paused, discard this event instead of applying it late.
    if(esp_timer_get_time()-item.received_at>=500000) {wireless_riichi_finish(p,RR_BUSY);return false;}
    return true;
}
void wireless_riichi_finish(const rr_packet_t &p,unsigned status)
{
    rr_packet_t result=p;result.status=status;
    // One outstanding event only, so the result mailbox cannot lose a commit.
    xQueueOverwrite(completed,&result);
}
void wireless_riichi_poll()
{
    if(!initialized)start();
}
namespace {
void process()
{
    rr_packet_t p{};
    if(pending && xQueueReceive(completed,&p,0)==pdTRUE) {
        if(rr_same_event(&p,&inflight)) {
            cache[cursor++%16]=p;pending=false;
            reply(p,p.status);
            ESP_LOGI(TAG,"P%u reed event %lu result %u in %lld ms",p.player,(unsigned long)p.sequence,p.status,
                     (long long)((esp_timer_get_time()-received_at)/1000));
        }
    }
    // Never apply an input later just because the user has returned to HOME.
    if(pending && esp_timer_get_time()>=expires) {
        // Only cancel an event still in the mailbox, never one the UI took.
        // A taken event must finish before we can accept another event.
        Incoming expired{};
        if(xQueueReceive(to_ui,&expired,0)==pdTRUE) {
            p=expired.packet;
            p.status=RR_BUSY;cache[cursor++%16]=p;pending=false;reply(p,RR_BUSY);
            ESP_LOGW(TAG,"P%u event expired while UI unavailable",p.player);
        }
    }
    Incoming item{};
    for(unsigned n=0;n<8 && xQueueReceive(incoming,&item,0)==pdTRUE;n++) {
        p=item.packet;
        // Heartbeats discover/retain the channel even outside the scoreboard.
        // They never enter a score queue, history or the event duplicate cache.
        if(p.type==RR_PROBE) {reply(p,0);continue;}
        bool duplicate=false;
        for(const auto &old:cache)if(rr_same_event(&old,&p)) {
            reply(p,old.status);duplicate=true;break;
        }
        if(duplicate)continue;
        if(pending) {
            if(!rr_same_event(&p,&inflight))reply(p,RR_BUSY);
            continue;
        }
        if(!item.home || !ready || esp_timer_get_time()-item.received_at>=500000) {
            p.status=RR_BUSY;cache[cursor++%16]=p;reply(p,RR_BUSY);
            ESP_LOGW(TAG,"P%u event ignored: table not ready or input stale",p.player);continue;
        }
        ESP_LOGI(TAG,"RX P%u event %lu ch%u RSSI %d",p.player,(unsigned long)p.sequence,item.channel,item.rssi);
        inflight=p;pending=true;received_at=item.received_at;expires=item.received_at+500000;
        xQueueOverwrite(to_ui,&item);
    }
}
}
}
