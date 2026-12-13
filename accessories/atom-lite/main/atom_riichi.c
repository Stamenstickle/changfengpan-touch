#include <string.h>
#include "sdkconfig.h"
#include "riichi_radio.h"
#include "driver/gpio.h"
#include "driver/rmt_tx.h"
#include "esp_event.h"
#include "esp_netif.h"
#include "esp_now.h"
#include "esp_random.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "esp_log.h"
#include "nvs_flash.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"

static const char *TAG="atom_riichi";
static const int pins[4]={CONFIG_ATOM_P1_GPIO,CONFIG_ATOM_P2_GPIO,
                          CONFIG_ATOM_P3_GPIO,CONFIG_ATOM_P4_GPIO};
static uint8_t target[6];
static QueueHandle_t acknowledgements;
static rmt_channel_handle_t led_channel;
static rmt_encoder_handle_t led_encoder;
typedef struct {rr_packet_t packet;uint8_t channel;} response_t;

// Atom Lite's single SK6812 on G27. Copy encoder sends complete GRB symbols.
static void led(uint8_t r,uint8_t g,uint8_t b)
{
    if(!led_channel)return;
    uint8_t bytes[]={g,r,b};rmt_symbol_word_t symbols[25]={0};
    for(unsigned i=0;i<24;i++) {
        bool one=(bytes[i/8]&(0x80>>(i%8)))!=0;
        symbols[i].level0=1;symbols[i].duration0=one?6:3;
        symbols[i].level1=0;symbols[i].duration1=one?6:9;
    }
    symbols[24].duration0=500;symbols[24].duration1=500;
    rmt_transmit_config_t config={0};
    if(rmt_transmit(led_channel,led_encoder,symbols,sizeof(symbols),&config)==ESP_OK)
        rmt_tx_wait_all_done(led_channel,20);
}
static void led_init(void)
{
    rmt_tx_channel_config_t config={.gpio_num=27,.clk_src=RMT_CLK_SRC_DEFAULT,
        .resolution_hz=10000000,.mem_block_symbols=64,.trans_queue_depth=1};
    rmt_copy_encoder_config_t encoder={0};
    if(rmt_new_tx_channel(&config,&led_channel)!=ESP_OK)return;
    if(rmt_new_copy_encoder(&encoder,&led_encoder)!=ESP_OK || rmt_enable(led_channel)!=ESP_OK) {
        led_channel=NULL;return;
    }
    led(0,0,10);
}
static void received(const esp_now_recv_info_t *info,const uint8_t *data,int length)
{
    rr_packet_t p={0};
    if(!info || !info->src_addr || !info->rx_ctrl || memcmp(info->src_addr,target,6) ||
       !rr_decode(&p,data,length) || (p.type!=RR_ACK && p.type!=RR_PROBE_ACK))return;
    response_t response={.packet=p,.channel=info->rx_ctrl->channel};
    xQueueSend(acknowledgements,&response,0);
}

static bool select_channel(uint8_t channel)
{
    esp_err_t e=esp_wifi_set_channel(channel,WIFI_SECOND_CHAN_NONE);
    if(e!=ESP_OK)ESP_LOGW(TAG,"Cannot select channel %u: %s",channel,esp_err_to_name(e));
    return e==ESP_OK;
}
static void send_packet(const rr_packet_t *packet)
{
    uint8_t bytes[RR_PACKET_SIZE];rr_encode(bytes,packet);
    esp_err_t e=esp_now_send(target,bytes,sizeof(bytes));
    if(e!=ESP_OK)ESP_LOGW(TAG,"Radio send failed: %s",esp_err_to_name(e));
}
void app_main(void)
{
    led_init();
    if(!rr_parse_mac(CONFIG_ATOM_SCOREBOARD_MAC,target)) {
        ESP_LOGE(TAG,"Set the target station MAC in menuconfig");led(20,0,0);return;
    }
    rr_reed_t reeds[4];
    for(unsigned i=0;i<4;i++) {
        if(pins[i]<0)continue;
        // Reserve boot/flash/UART/LED pins; only exposed spare Atom GPIOs allowed.
        bool allowed=pins[i]==19 || pins[i]==21 || pins[i]==22 || pins[i]==23 ||
                     pins[i]==25 || pins[i]==26 || pins[i]==32 || pins[i]==33;
        for(unsigned j=0;j<i;j++)if(pins[j]==pins[i])allowed=false;
        if(!allowed) {ESP_LOGE(TAG,"Unsafe or repeated GPIO for P%u",i+1);led(20,0,0);return;}
        gpio_config_t c={.pin_bit_mask=1ULL<<pins[i],.mode=GPIO_MODE_INPUT,
            .pull_up_en=GPIO_PULLUP_ENABLE,.pull_down_en=GPIO_PULLDOWN_DISABLE,
            .intr_type=GPIO_INTR_DISABLE};
        ESP_ERROR_CHECK(gpio_config(&c));
        bool closed=gpio_get_level(pins[i])==0;
        rr_reed_init(&reeds[i],closed,(uint32_t)(esp_timer_get_time()/1000));
        ESP_LOGI(TAG,"P%u GPIO%d = %s; must see stable OPEN before next CLOSE",i+1,pins[i],closed?"CLOSED":"OPEN");
    }
    // Never erase NVS automatically on startup failure.
    ESP_ERROR_CHECK(nvs_flash_init());
    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    wifi_init_config_t config=WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&config));
    ESP_ERROR_CHECK(esp_wifi_set_storage(WIFI_STORAGE_RAM));
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
    // The installed kit is in China; permit discovery on local channels 1-13.
    ESP_ERROR_CHECK(esp_wifi_set_country_code("CN",false));
    ESP_ERROR_CHECK(esp_wifi_start());
    ESP_ERROR_CHECK(esp_wifi_set_ps(WIFI_PS_NONE));
    ESP_ERROR_CHECK(esp_wifi_set_channel(1,WIFI_SECOND_CHAN_NONE));
    ESP_ERROR_CHECK(esp_now_init());
    esp_now_peer_info_t peer={.ifidx=WIFI_IF_STA,.channel=0};
    memcpy(peer.peer_addr,target,6);
    ESP_ERROR_CHECK(esp_now_add_peer(&peer));
    acknowledgements=xQueueCreate(8,sizeof(response_t));
    ESP_ERROR_CHECK(acknowledgements?ESP_OK:ESP_ERR_NO_MEM);
    ESP_ERROR_CHECK(esp_now_register_recv_cb(received));
    uint32_t boot=0,sequence=0;while(!boot)boot=esp_random();
    uint8_t local[6];ESP_ERROR_CHECK(esp_wifi_get_mac(WIFI_IF_STA,local));
    ESP_LOGI(TAG,"Ready: Atom %02x:%02x:%02x:%02x:%02x:%02x -> %s; four-player reed sender",
        local[0],local[1],local[2],local[3],local[4],local[5],CONFIG_ATOM_SCOREBOARD_MAC);
    rr_queue_t jobs={0};
    bool sending=false;rr_event_t current={0};
    unsigned attempt=0;uint8_t channel=1,last_channel=0,event_channel=1,search_channel=1;
    uint32_t next_send=0,led_until=0,next_probe=0,last_contact=0,next_input_log=0;
    rr_packet_t probe={.boot=boot,.type=RR_PROBE,.player=0};
    while(true) {
        uint32_t now=(uint32_t)(esp_timer_get_time()/1000);
        if((int32_t)(now-next_input_log)>=0) {
            unsigned raw=0,stable=0;
            for(unsigned i=0;i<4;i++)if(pins[i]>=0) {
                if(gpio_get_level(pins[i])==0)raw|=1U<<i;
                if(reeds[i].stable)stable|=1U<<i;
            }
            ESP_LOGI(TAG,"INPUT raw_closed=0x%x stable_closed=0x%x (P1 bit0 ... P4 bit3)",raw,stable);
            next_input_log=now+2000;
        }
        for(unsigned i=0;i<4;i++) {
            if(pins[i]<0)continue;
            unsigned edge=rr_reed_update(&reeds[i],gpio_get_level(pins[i])==0,now);
            if(edge==RR_NO_EDGE)continue;
            if(++sequence==0)sequence++;
            rr_event_t event={.packet={.boot=boot,.sequence=sequence,
                .type=edge==RR_CLOSED?RR_REQUEST:RR_CANCEL,.player=i+1},.at=now};
            ESP_LOGI(TAG,"%s P%u GPIO%d event=%lu",edge==RR_CLOSED?"CLOSE":"OPEN",i+1,pins[i],(unsigned long)sequence);
            rr_queue_put(&jobs,event);
        }
        if(!sending && rr_queue_take(&jobs,now,&current)) {
            sending=true;attempt=0;event_channel=last_channel?last_channel:channel;next_send=now;led(15,6,0);
        }
        response_t response;
        while(xQueueReceive(acknowledgements,&response,0)==pdTRUE) {
            rr_packet_t ack=response.packet;
            if(ack.type==RR_PROBE_ACK) {
                if(!sending && rr_same_event(&ack,&probe)) {
                    if(last_channel!=response.channel)ESP_LOGI(TAG,"LINK channel %u",response.channel);
                    last_channel=response.channel;channel=last_channel;
                    select_channel(channel);last_contact=now;next_probe=now+500;
                }
                continue;
            }
            if(!sending || !rr_same_event(&ack,&current.packet))continue;
            sending=false;last_channel=response.channel;channel=last_channel;
            select_channel(channel);last_contact=now;next_probe=now+500;
            ESP_LOGI(TAG,"ACK %s P%u event=%lu result=%u (%s), %lu ms",
                current.packet.type==RR_CANCEL?"CANCEL":"DECLARE",ack.player,(unsigned long)ack.sequence,ack.status,
                ack.status==RR_APPLIED?"APPLIED":ack.status==RR_ALREADY?"ALREADY":ack.status==RR_BUSY?"BUSY_OPEN_TABLE":"REJECTED",
                (unsigned long)(now-current.at));
            if(ack.status==RR_APPLIED)led(0,18,0);
            else if(ack.status==RR_ALREADY)led(0,10,12);
            else led(20,0,0);
            led_until=now+2000;
        }
        if(sending && (int32_t)(now-next_send)>=0) {
            // Start on the live link, then sweep if it moved. Same event ID on all retries.
            if(attempt>=56 || (uint32_t)(now-current.at)>=3000) {
                sending=false;led(20,0,0);led_until=now+2000;
                last_channel=0;next_probe=now;
                ESP_LOGW(TAG,"NO ACK P%u: open paired scoreboard HOME, remove magnet and retry",current.packet.player);
            } else {
                uint8_t next=rr_retry_channel(event_channel,attempt);
                if(next!=channel || attempt==0) {channel=next;select_channel(channel);}
                send_packet(&current.packet);attempt++;next_send=now+40;
            }
        }
        // Discover before a magnet is placed, and retain the channel while idle.
        // Probes have player=0 and cannot be interpreted as declarations.
        if(!sending && !jobs.count && (int32_t)(now-next_probe)>=0) {
            if(last_channel && (uint32_t)(now-last_contact)>=1500) {
                last_channel=0;search_channel=channel%13+1;
                ESP_LOGW(TAG,"Link lost; seeking scoreboard channel");
            }
            channel=last_channel?last_channel:search_channel;
            select_channel(channel);
            if(++sequence==0)sequence++;
            probe.sequence=sequence;send_packet(&probe);
            next_probe=now+(last_channel?500:50);
            if(!last_channel)search_channel=search_channel%13+1;
        }
        if(!sending && !jobs.count && led_until && (int32_t)(now-led_until)>=0) {
            led_until=0;led(0,0,10);
        }
        vTaskDelay(pdMS_TO_TICKS(10));
    }
}
