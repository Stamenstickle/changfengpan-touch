#include "mahjong_services.hpp"
#include "mahjong_score.h"
#include "network_portal.hpp"
#include "wireless_riichi.hpp"
#include "bsp/esp-bsp.h"
#include "esp_event.h"
#include "esp_netif.h"
#include "esp_netif_sntp.h"
#include "esp_wifi.h"
#include "esp_mac.h"
#include "esp_timer.h"
#include "esp_heap_caps.h"
#include "cJSON.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "nvs.h"
#include <atomic>
#include <algorithm>
#include <cstring>
#include <cstdlib>
#include <cstdio>
#include <mutex>
extern "C" {
#include "mahjong_inbox.h"
}

namespace mahjong {
namespace {
std::mutex mutex;
struct Configuration { char ssid[33]{}, password[64]{}; } settings;
struct Saved { uint32_t magic=0x4D4A0001; mahjong_state_t state{}, previous{}; bool can_undo=false; } saved;
bool has_saved=false, started=false, dirty=false, config_dirty=false;
bool screen_flipped_state=false, screen_flip_save_pending=false;
esp_codec_dev_handle_t microphone=nullptr, speaker=nullptr;
int16_t *stereo_buffer=nullptr;
std::atomic<bool> got_ip{false}, disconnected{false};
bool wifi_initialized=false, wifi_started=false, scan_requested=false;
int setup_request=0;
NetworkStatus net_status;
std::string scan_json="[]";
bool ap_active=false, connecting=false;
int64_t portal_deadline=0, connection_deadline=0, retry_at=0, close_ap_at=0;
bool storage_failed=false;
std::atomic<int> audio_owner{0};
struct Preferences { uint32_t version=1; int brightness=85,volume=55; } preferences;
std::atomic<int> volume{55};
int64_t preferences_save_at=0;
uint32_t revision=0;
mahjong_inbox_t inbox{};

bool store(const char *key,const void *data,size_t size)
{
    nvs_handle_t nvs;
    if(nvs_open("mahjong",NVS_READWRITE,&nvs)!=ESP_OK) return false;
    esp_err_t e=nvs_set_blob(nvs,key,data,size);
    if(e==ESP_OK) e=nvs_commit(nvs);
    nvs_close(nvs); return e==ESP_OK;
}
bool fetch(const char *key,void *data,size_t size)
{
    nvs_handle_t nvs;
    if(nvs_open("mahjong",NVS_READONLY,&nvs)!=ESP_OK) return false;
    size_t actual=size;
    esp_err_t e=nvs_get_blob(nvs,key,data,&actual);
    nvs_close(nvs); return e==ESP_OK && actual==size;
}
void wifi_event(void *,esp_event_base_t base,int32_t id,void *)
{
    if(base==WIFI_EVENT && id==WIFI_EVENT_STA_DISCONNECTED) {got_ip=false;disconnected=true;}
    if(base==IP_EVENT && id==IP_EVENT_STA_GOT_IP) got_ip=true;
}
void network_message(const char *message)
{
    std::lock_guard<std::mutex> lock(mutex);net_status.message=message;
}
bool wifi_init_once()
{
    if(wifi_initialized) return true;
    esp_err_t e=esp_netif_init(); if(e!=ESP_OK && e!=ESP_ERR_INVALID_STATE) return false;
    e=esp_event_loop_create_default(); if(e!=ESP_OK && e!=ESP_ERR_INVALID_STATE) return false;
    if(!esp_netif_get_handle_from_ifkey("WIFI_STA_DEF")) esp_netif_create_default_wifi_sta();
    if(!esp_netif_get_handle_from_ifkey("WIFI_AP_DEF")) esp_netif_create_default_wifi_ap();
    wifi_init_config_t init=WIFI_INIT_CONFIG_DEFAULT();
    if(esp_wifi_init(&init)!=ESP_OK) return false;
    if(esp_event_handler_register(WIFI_EVENT,WIFI_EVENT_STA_DISCONNECTED,wifi_event,nullptr)!=ESP_OK ||
       esp_event_handler_register(IP_EVENT,IP_EVENT_STA_GOT_IP,wifi_event,nullptr)!=ESP_OK ||
       esp_wifi_set_storage(WIFI_STORAGE_RAM)!=ESP_OK) return false;
    wifi_initialized=true;return true;
}
bool connect(const Configuration &c)
{
    if(!c.ssid[0] || !wifi_init_once()) return false;
    got_ip=false;connecting=false;
    if(wifi_started) esp_wifi_disconnect();
    wifi_config_t cfg{};
    std::memcpy(cfg.sta.ssid,c.ssid,std::strlen(c.ssid));
    std::memcpy(cfg.sta.password,c.password,std::strlen(c.password));
    if(esp_wifi_set_mode(ap_active?WIFI_MODE_APSTA:WIFI_MODE_STA)!=ESP_OK || esp_wifi_set_config(WIFI_IF_STA,&cfg)!=ESP_OK) return false;
    if(!wifi_started) {if(esp_wifi_start()!=ESP_OK) return false;wifi_started=true;}
    {
        esp_sntp_config_t time_config=ESP_NETIF_SNTP_DEFAULT_CONFIG("pool.ntp.org");
        // A network worker initializes this once, outside the GUI lock.
        static bool sntp_initialized=false;
        if(!sntp_initialized) sntp_initialized=esp_netif_sntp_init(&time_config)==ESP_OK;
    }
    disconnected=false;
    if(esp_wifi_connect()!=ESP_OK) return false;
    connecting=true;connection_deadline=esp_timer_get_time()+30000000;retry_at=0;close_ap_at=0;
    network_message("正在连接 Wi-Fi…");return true;
}
void stop_portal()
{
    portal_server_stop();
    if(wifi_initialized && wifi_started) esp_wifi_set_mode(WIFI_MODE_STA);
    ap_active=false;close_ap_at=0;
    std::lock_guard<std::mutex> lock(mutex);net_status.portal=false;
}
bool start_portal()
{
    if(!wifi_init_once()) return false;
    uint8_t mac[6];if(esp_read_mac(mac,ESP_MAC_WIFI_SOFTAP)!=ESP_OK) return false;
    char name[32];snprintf(name,sizeof(name),"Changfengpan-%02X%02X",mac[4],mac[5]);
    wifi_config_t ap{};std::strcpy(reinterpret_cast<char *>(ap.ap.ssid),name);
    ap.ap.ssid_len=std::strlen(name);ap.ap.channel=1;ap.ap.max_connection=2;ap.ap.authmode=WIFI_AUTH_OPEN;
    if(esp_wifi_set_mode(WIFI_MODE_APSTA)!=ESP_OK || esp_wifi_set_config(WIFI_IF_AP,&ap)!=ESP_OK) return false;
    if(!wifi_started) {if(esp_wifi_start()!=ESP_OK) return false;wifi_started=true;}
    if(!portal_server_start()) {esp_wifi_set_mode(WIFI_MODE_STA);return false;}
    ap_active=true;portal_deadline=esp_timer_get_time()+600000000;close_ap_at=0;
    {std::lock_guard<std::mutex> lock(mutex);net_status.portal=true;net_status.hotspot=name;scan_requested=true;net_status.message="请用手机连接热点配网";}
    return true;
}
void scan_networks()
{
    if(!ap_active || connecting) return;
    wifi_scan_config_t cfg{};cfg.scan_time.active.min=60;cfg.scan_time.active.max=120;
    if(esp_wifi_scan_start(&cfg,true)!=ESP_OK) return;
    wifi_ap_record_t records[24];uint16_t count=24;
    if(esp_wifi_scan_get_ap_records(&count,records)!=ESP_OK) return;
    auto array=cJSON_CreateArray();
    for(unsigned i=0;i<count;i++) {
        if(!records[i].ssid[0]) continue;
        bool duplicate=false;for(unsigned j=0;j<i;j++) if(!std::strcmp(reinterpret_cast<char *>(records[i].ssid),reinterpret_cast<char *>(records[j].ssid))) duplicate=true;
        if(duplicate) continue;
        auto item=cJSON_CreateObject();cJSON_AddStringToObject(item,"ssid",reinterpret_cast<char *>(records[i].ssid));cJSON_AddNumberToObject(item,"rssi",records[i].rssi);cJSON_AddItemToArray(array,item);
    }
    char *data=cJSON_PrintUnformatted(array);
    if(data) {std::lock_guard<std::mutex> lock(mutex);scan_json=data;}
    cJSON_free(data);cJSON_Delete(array);
}

bool prepare_microphone()
{
    // Playback conversion shares the serialized audio owner's buffer. Keep the
    // 7.5 KiB maximum frame off the voice task's call stack.
    if(!stereo_buffer) stereo_buffer=static_cast<int16_t *>(heap_caps_malloc(1920*2*sizeof(int16_t),MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT));
    if(!stereo_buffer) return false;
    // Factory BSP: ES8311 keeps the duplex clock active; ES7210 uses TDM slot 0.
    if(!speaker) speaker=bsp_audio_codec_speaker_init();
    if(!microphone) microphone=bsp_audio_codec_microphone_init();
    if(!speaker || !microphone) return false;
    esp_codec_dev_sample_info_t output{};
    // Stereo TX can expand to two 32-bit slots when RX needs four 16-bit slots.
    // Mono TX would require an unsupported 64-bit slot in the codec adapter.
    output.sample_rate=16000; output.channel=2; output.bits_per_sample=16;
    if(esp_codec_dev_open(speaker,&output)!=ESP_CODEC_DEV_OK) return false;
    esp_codec_dev_set_out_mute(speaker,true);
    esp_codec_dev_sample_info_t input{};
    input.sample_rate=16000; input.channel=4; input.bits_per_sample=16;
    input.channel_mask=ESP_CODEC_DEV_MAKE_CHANNEL_MASK(0);
    if(esp_codec_dev_open(microphone,&input)!=ESP_CODEC_DEV_OK) {esp_codec_dev_close(speaker); return false;}
    if(esp_codec_dev_set_in_channel_gain(microphone,ESP_CODEC_DEV_MAKE_CHANNEL_MASK(0),30)!=ESP_CODEC_DEV_OK) {
        esp_codec_dev_close(microphone);esp_codec_dev_close(speaker);return false;
    }
    return true;
}
void worker(void *)
{
    bool online_reported=false;
    while(true) {
        bool save=false,config=false,scan=false,save_preferences=false,save_orientation=false;int setup=0;
        Preferences prefs;
        Saved snapshot; Configuration c;
        { std::lock_guard<std::mutex> lock(mutex);
          save=dirty;dirty=false;config=config_dirty;config_dirty=false;
          snapshot=saved;c=settings;setup=setup_request;setup_request=0;scan=scan_requested;scan_requested=false;
          if(config) {net_status.online=false;net_status.connecting=true;}
          if(preferences_save_at && esp_timer_get_time()>=preferences_save_at) {
              prefs=preferences;preferences_save_at=0;save_preferences=true;
              save_orientation=screen_flip_save_pending;screen_flip_save_pending=false;
          } }
        if(save_preferences) {bool ok=store("device_v1",&prefs,sizeof(prefs));if(save_orientation) {uint8_t flipped;{std::lock_guard<std::mutex> lock(mutex);flipped=screen_flipped_state;} ok=store("orientation_v1",&flipped,sizeof(flipped))&&ok;}std::lock_guard<std::mutex> lock(mutex);storage_failed=!ok;}
        if(save) { bool ok=store("table_v1",&snapshot,sizeof(snapshot)); std::lock_guard<std::mutex> lock(mutex); storage_failed=!ok; }
        if(config) {
            bool ok=store("network_v2",&c,sizeof(c));
            if(!connect(c)) network_message("连接启动失败，请重新配网");
            std::lock_guard<std::mutex> lock(mutex); storage_failed=!ok;
        }
        if(setup==1 && !start_portal()) network_message("手机配网启动失败，请重试");
        if(setup==-1) {stop_portal();network_message(got_ip?"Wi-Fi 已连接":"手机配网已关闭");}
        int64_t now=esp_timer_get_time();
        if(got_ip) {
            if(connecting || !online_reported) {connecting=false;network_message("Wi-Fi 已连接");if(ap_active) close_ap_at=now+30000000;}
            online_reported=true;
            retry_at=0;
        } else {
            online_reported=false;
            if(connecting && now>connection_deadline) {
                esp_wifi_disconnect();
                connecting=false;network_message("连接失败，请检查密码和网络");retry_at=now+15000000;
            } else if(!connecting && !retry_at && c.ssid[0]) retry_at=now+15000000;
            if(retry_at && now>=retry_at && !config) {if(!connect(c)) retry_at=now+15000000;}
        }
        if(ap_active && ((close_ap_at && now>=close_ap_at)||now>=portal_deadline)) {stop_portal();network_message(got_ip?"Wi-Fi 已连接":"配网已超时，可重新开启");}
        if(scan) scan_networks();
        {std::lock_guard<std::mutex> lock(mutex);net_status.online=got_ip&&!config_dirty;net_status.connecting=connecting||config_dirty;}
        if(wifi_started) wireless_riichi_poll();
        vTaskDelay(pdMS_TO_TICKS(25));
    }
}
}
bool services_start()
{
    if(started) return true;
    mahjong_state_reset(&saved.state);
    Saved loaded;
    if(fetch("table_v1",&loaded,sizeof(loaded)) && loaded.magic==saved.magic && mahjong_state_is_valid(&loaded.state) && (!loaded.can_undo || mahjong_state_is_valid(&loaded.previous))) {saved=loaded;has_saved=true;}
    Configuration c;
    if(fetch("network_v2",&c,sizeof(c)) && c.ssid[32]==0 && c.password[63]==0) settings=c;
    config_dirty=settings.ssid[0]!=0;setup_request=settings.ssid[0]?0:1;
    Preferences prefs;
    if(fetch("device_v1",&prefs,sizeof(prefs)) && prefs.version==1 && prefs.brightness>=10 && prefs.brightness<=100 && prefs.volume>=0 && prefs.volume<=100) preferences=prefs;
    volume=preferences.volume;
    uint8_t flipped=0;if(fetch("orientation_v1",&flipped,sizeof(flipped))) screen_flipped_state=flipped==1;
    started=xTaskCreate(worker,"mahjong_service",6144,nullptr,4,nullptr)==pdPASS;
    return started;
}
bool load_session(mahjong_session_t &s)
{
    std::lock_guard<std::mutex> lock(mutex);
    if(!has_saved) return false;
    s.current=saved.state;s.previous=saved.previous;s.can_undo=saved.can_undo;s.pending=false;return true;
}
void save_session(const mahjong_session_t &s)
{
    std::lock_guard<std::mutex> lock(mutex);
    saved.state=s.current;saved.previous=s.previous;saved.can_undo=s.can_undo;has_saved=true;dirty=true;
    revision++;
}
bool configure(const char *ssid,const char *password)
{
    if(!ssid || !password || !ssid[0] || std::strlen(ssid)>32 || std::strlen(password)>63) return false;
    std::lock_guard<std::mutex> lock(mutex);
    if(!started) return false;
    std::strcpy(settings.ssid,ssid);std::strcpy(settings.password,password);
    net_status.online=false;net_status.connecting=true;net_status.message="正在连接 Wi-Fi…";
    config_dirty=true;return true;
}
std::string configured_ssid() {std::lock_guard<std::mutex> lock(mutex);return settings.ssid;}
bool save_failed() {std::lock_guard<std::mutex> lock(mutex);return storage_failed;}
std::string scoreboard_status()
{
    std::lock_guard<std::mutex> lock(mutex);
    char text[768];
    std::snprintf(text,sizeof(text),"{\"players\":[%ld,%ld,%ld,%ld],\"dealer_player\":%d,\"round_index\":%d,\"round_name\":\"%s\",\"honba\":%d,\"riichi_sticks\":%d,\"riichi_mask\":%d,\"revision\":%lu,\"requires_touch_confirmation\":%s}",
        (long)saved.state.points[0],(long)saved.state.points[1],(long)saved.state.points[2],(long)saved.state.points[3],saved.state.dealer_seat+1,saved.state.round_index,mahjong_round_name(saved.state.round_index),saved.state.honba,saved.state.riichi_sticks,saved.state.riichi_declared_mask,(unsigned long)revision,inbox.pending?"true":"false");
    return text;
}
bool tool_submit(const char *command) {std::lock_guard<std::mutex> lock(mutex);return mahjong_inbox_offer(&inbox,&saved.state,revision,command);}
bool tool_submit_tsumo_score(uint8_t winner,int han,int fu,
                             int yakuman_multiplier,bool *winner_is_dealer,
                             int32_t *total_points,int32_t *dealer_payment,
                             int32_t *other_payment,uint8_t *dealer_player)
{
    if(winner<1 || winner>4 || !winner_is_dealer || !total_points ||
       !dealer_payment || !other_payment || !dealer_player) return false;
    std::lock_guard<std::mutex> lock(mutex);
    if(!mahjong_state_is_valid(&saved.state)) return false;
    const bool dealer=(winner-1)==saved.state.dealer_seat;
    mahjong_score_t score{};
    const bool calculated=yakuman_multiplier>0 ?
        (han==13 && fu==30 && mahjong_score_calculate_yakuman(
            yakuman_multiplier,dealer,&score)) :
        mahjong_score_calculate(han,fu,dealer,&score);
    if(!calculated) return false;
    char command[48];
    std::snprintf(command,sizeof(command),"TSUMO P%u %ld %ld",winner,
        (long)score.dealer_tsumo_payment,
        (long)score.nondealer_tsumo_payment);
    if(!mahjong_inbox_offer(&inbox,&saved.state,revision,command)) return false;
    *winner_is_dealer=dealer;
    *total_points=score.tsumo_total;
    *dealer_payment=score.dealer_tsumo_payment;
    *other_payment=score.nondealer_tsumo_payment;
    *dealer_player=(uint8_t)(saved.state.dealer_seat+1);
    return true;
}
bool tool_submit_tsumo_total(uint8_t winner,int32_t point_basis)
{
    if(winner<1 || winner>4 || point_basis<100 || point_basis>99900 || point_basis%100!=0) return false;
    std::lock_guard<std::mutex> lock(mutex);
    if(!mahjong_state_is_valid(&saved.state)) return false;
    const bool dealer=(winner-1)==saved.state.dealer_seat;
    char command[48];
    std::snprintf(command,sizeof(command),"TSUMO P%u %ld",winner,(long)point_basis);
    return mahjong_inbox_offer(&inbox,&saved.state,revision,command);
}
bool tool_submit_tsumo_named_limit(uint8_t winner,const char *limit_name,
                                   bool *winner_is_dealer,int *han,
                                   int32_t *total_points,
                                   int32_t *dealer_payment,
                                   int32_t *other_payment,
                                   uint8_t *dealer_player)
{
    if(winner<1 || winner>4 || !limit_name || !winner_is_dealer || !han ||
       !total_points || !dealer_payment || !other_payment || !dealer_player)
        return false;
    const int named_han=mahjong_score_named_limit_han(limit_name);
    if(named_han==0) return false;
    const int multiplier=mahjong_score_named_yakuman_multiplier(limit_name);

    std::lock_guard<std::mutex> lock(mutex);
    if(!mahjong_state_is_valid(&saved.state)) return false;
    const bool dealer=(winner-1)==saved.state.dealer_seat;
    mahjong_score_t score{};
    const bool calculated=multiplier>0 ?
        mahjong_score_calculate_yakuman(multiplier,dealer,&score) :
        mahjong_score_calculate(named_han,30,dealer,&score);
    if(!calculated) return false;
    char command[48];
    std::snprintf(command,sizeof(command),"TSUMO P%u %ld %ld",winner,
        (long)score.dealer_tsumo_payment,(long)score.nondealer_tsumo_payment);
    if(!mahjong_inbox_offer(&inbox,&saved.state,revision,command)) return false;
    *winner_is_dealer=dealer;
    *han=named_han;
    *total_points=score.tsumo_total;
    *dealer_payment=score.dealer_tsumo_payment;
    *other_payment=score.nondealer_tsumo_payment;
    *dealer_player=(uint8_t)(saved.state.dealer_seat+1);
    return true;
}
bool tool_submit_ron_score(uint8_t winner,uint8_t discarder,
                            int han,int fu,int yakuman_multiplier,
                            bool *winner_is_dealer,int32_t *ron_points,
                            uint8_t *dealer_player)
{
    if(winner<1 || winner>4 || discarder<1 || discarder>4 || winner==discarder ||
       yakuman_multiplier<0 || yakuman_multiplier>6 ||
       !winner_is_dealer || !ron_points || !dealer_player) return false;
    std::lock_guard<std::mutex> lock(mutex);
    if(!mahjong_state_is_valid(&saved.state)) return false;
    const bool dealer=(winner-1)==saved.state.dealer_seat;
    mahjong_score_t score{};
    const bool calculated=yakuman_multiplier>0 ?
        (han==13 && fu==30 && mahjong_score_calculate_yakuman(
            yakuman_multiplier,dealer,&score)) :
        mahjong_score_calculate(han,fu,dealer,&score);
    if(!calculated || !score.ron_valid) return false;
    char command[48];
    std::snprintf(command,sizeof(command),"RON P%u P%u %ld",winner,discarder,
        (long)score.ron_points);
    if(!mahjong_inbox_offer(&inbox,&saved.state,revision,command)) return false;
    *winner_is_dealer=dealer;
    *ron_points=score.ron_points;
    *dealer_player=(uint8_t)(saved.state.dealer_seat+1);
    return true;
}
bool tool_submit_ron_named_limit(uint8_t winner,uint8_t discarder,
                                 const char *limit_name,bool *winner_is_dealer,
                                 int *han,int32_t *ron_points,
                                 uint8_t *dealer_player)
{
    if(winner<1 || winner>4 || discarder<1 || discarder>4 || winner==discarder ||
       !limit_name || !winner_is_dealer || !han || !ron_points || !dealer_player)
        return false;
    const int named_han=mahjong_score_named_limit_han(limit_name);
    if(named_han==0) return false;
    const int yakuman_multiplier=
        mahjong_score_named_yakuman_multiplier(limit_name);

    std::lock_guard<std::mutex> lock(mutex);
    if(!mahjong_state_is_valid(&saved.state)) return false;
    const bool dealer=(winner-1)==saved.state.dealer_seat;
    mahjong_score_t score{};
    const bool calculated=yakuman_multiplier>0 ?
        mahjong_score_calculate_yakuman(yakuman_multiplier,dealer,&score) :
        mahjong_score_calculate(named_han,30,dealer,&score);
    if(!calculated || !score.ron_valid) return false;
    char command[48];
    std::snprintf(command,sizeof(command),"RON P%u P%u %ld",winner,discarder,
        (long)score.ron_points);
    if(!mahjong_inbox_offer(&inbox,&saved.state,revision,command)) return false;
    *winner_is_dealer=dealer;
    *han=named_han;
    *ron_points=score.ron_points;
    *dealer_player=(uint8_t)(saved.state.dealer_seat+1);
    return true;
}
bool tool_take(std::string &command) {std::lock_guard<std::mutex> lock(mutex);char c[160];if(!mahjong_inbox_take(&inbox,revision,c)) return false;command=c;return true;}
bool tool_pending() {std::lock_guard<std::mutex> lock(mutex);return inbox.pending;}
void tool_resolve() {std::lock_guard<std::mutex> lock(mutex);mahjong_inbox_clear(&inbox);}
bool audio_claim(int owner)
{
    int empty=0;if(!audio_owner.compare_exchange_strong(empty,owner)) return false;
    if(!prepare_microphone()) {free(stereo_buffer);stereo_buffer=nullptr;audio_owner=0;return false;}
    return true;
}
void audio_release(int owner)
{
    if(audio_owner!=owner) return;
    if(microphone) esp_codec_dev_close(microphone);
    if(speaker) {esp_codec_dev_set_out_mute(speaker,true);esp_codec_dev_close(speaker);}
    free(stereo_buffer);stereo_buffer=nullptr;
    audio_owner=0;
}
bool audio_read(int16_t *samples,size_t count) {return microphone && esp_codec_dev_read(microphone,samples,count*2)==ESP_CODEC_DEV_OK;}
bool audio_play(const int16_t *samples,size_t count)
{
    if(!speaker || !stereo_buffer || count>1920) return false;
    for(size_t i=0;i<count;i++) stereo_buffer[i*2]=stereo_buffer[i*2+1]=samples[i];
    esp_codec_dev_set_out_vol(speaker,volume.load());esp_codec_dev_set_out_mute(speaker,volume.load()==0);
    return esp_codec_dev_write(speaker,stereo_buffer,count*4)==ESP_CODEC_DEV_OK;
}
bool network_online() {return got_ip;}
int display_brightness() {std::lock_guard<std::mutex> lock(mutex);return preferences.brightness;}
int speaker_volume() {return volume.load();}
bool screen_flipped() {std::lock_guard<std::mutex> lock(mutex);return screen_flipped_state;}
void set_screen_flipped(bool flipped) {
    if(bsp_display_set_orientation_180(flipped)!=ESP_OK) return;
    std::lock_guard<std::mutex> lock(mutex);screen_flipped_state=flipped;screen_flip_save_pending=true;preferences_save_at=esp_timer_get_time()+750000;
}
void set_display_brightness(int percent) {
    percent=std::max(10,std::min(100,percent));
    if(bsp_display_brightness_set(percent)!=ESP_OK) return;
    std::lock_guard<std::mutex> lock(mutex);preferences.brightness=percent;preferences_save_at=esp_timer_get_time()+750000;
}
void set_speaker_volume(int percent) {
    percent=std::max(0,std::min(100,percent));volume=percent;
    std::lock_guard<std::mutex> lock(mutex);preferences.volume=percent;preferences_save_at=esp_timer_get_time()+750000;
}
void phone_setup_start() {std::lock_guard<std::mutex> lock(mutex);setup_request=1;}
void phone_setup_stop() {std::lock_guard<std::mutex> lock(mutex);setup_request=-1;}
NetworkStatus network_status() {std::lock_guard<std::mutex> lock(mutex);return net_status;}
void request_network_scan() {std::lock_guard<std::mutex> lock(mutex);scan_requested=true;}
std::string scanned_networks_json() {std::lock_guard<std::mutex> lock(mutex);return scan_json;}
}
