#include "desktop_apps.hpp"
#include "mahjong_services.hpp"
#include "network_portal.hpp"
#include "bsp/esp-bsp.h"
#include "esp_mac.h"
#include "esp_app_desc.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
extern "C" {
extern const lv_font_t mahjong_font;
extern const lv_image_dsc_t settings_icon,photos_icon,music_icon,gravity_icon,spectrum_icon;
}
namespace esp_brookesia::apps {
namespace {
lv_obj_t *label(lv_obj_t *parent,const char *text,int x,int y,int width=224)
{
    auto l=lv_label_create(parent);lv_obj_set_pos(l,x,y);lv_obj_set_width(l,width);
    lv_obj_set_style_text_font(l,&mahjong_font,0);lv_obj_set_style_text_color(l,lv_color_hex(0xFFFFFF),0);
    lv_label_set_text(l,text);return l;
}
lv_obj_t *button(lv_obj_t *parent,const char *text,int x,int y,int w,int h,int action,lv_event_cb_t cb,void *app)
{
    auto b=lv_button_create(parent);lv_obj_set_pos(b,x,y);lv_obj_set_size(b,w,h);
    lv_obj_set_style_bg_color(b,lv_color_hex(0x167D73),0);lv_obj_set_style_pad_all(b,2,0);lv_obj_set_style_shadow_width(b,0,0);
    lv_obj_set_user_data(b,reinterpret_cast<void *>(static_cast<intptr_t>(action)));lv_obj_add_event_cb(b,cb,LV_EVENT_CLICKED,app);
    auto l=label(b,text,0,0,w-4);lv_obj_set_style_text_align(l,LV_TEXT_ALIGN_CENTER,0);lv_obj_center(l);return l;
}
int action(lv_event_t *e) {return static_cast<int>(reinterpret_cast<intptr_t>(lv_obj_get_user_data(static_cast<lv_obj_t *>(lv_event_get_current_target(e)))));}
void style(lv_obj_t *root)
{
    lv_obj_clean(root);lv_obj_remove_flag(root,LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_bg_color(root,lv_color_hex(0x101B25),0);lv_obj_set_style_text_font(root,&mahjong_font,0);
    lv_obj_set_style_text_color(root,lv_color_hex(0xFFFFFF),0);
}
const char *name(utilities::Kind k) {
    switch(k) {case utilities::Kind::PHOTOS:return "电子相册";case utilities::Kind::MUSIC:return "音乐";case utilities::Kind::GRAVITY:return "重力小球";default:return "麦克风频谱";}
}
const void *icon(utilities::Kind k) {
    switch(k) {case utilities::Kind::PHOTOS:return &photos_icon;case utilities::Kind::MUSIC:return &music_icon;case utilities::Kind::GRAVITY:return &gravity_icon;default:return &spectrum_icon;}
}
}
SettingsApp::SettingsApp():App("设置",&settings_icon,true,false,false) {}
bool SettingsApp::run() {
    root_=lv_screen_active();render(0);
    timer_=lv_timer_create([](lv_timer_t *t){static_cast<SettingsApp *>(lv_timer_get_user_data(t))->refresh();},500,this);return true;
}
void SettingsApp::render(int page)
{
    page_=page;message_=value_=nullptr;style(root_);
    button(root_,page?"返回":"桌面",4,2,64,40,0,event,this);
    label(root_,page==1?"手机配网":page==2?"屏幕亮度":page==3?"播放音量":page==4?"设备信息":"设置",76,8,156);
    if(!page) {
        button(root_,"Wi-Fi / 手机配网",8,44,224,42,1,event,this);
        button(root_,"屏幕亮度",8,92,108,42,2,event,this);
        button(root_,"播放音量",124,92,108,42,3,event,this);
        button(root_,"设备信息 / 电池",8,140,224,42,4,event,this);
        message_=label(root_,"",8,193);
    } else if(page==1) {
        message_=label(root_,"",8,43);
        button(root_,"开启配网",8,190,108,42,10,event,this);
        button(root_,"关闭配网",124,190,108,42,11,event,this);
    } else if(page==2 || page==3) {
        value_=label(root_,"",8,55);lv_obj_set_style_text_align(value_,LV_TEXT_ALIGN_CENTER,0);
        auto slider=lv_slider_create(root_);lv_obj_set_pos(slider,28,115);lv_obj_set_size(slider,184,16);
        lv_slider_set_range(slider,page==2?10:0,100);
        lv_slider_set_value(slider,page==2?mahjong::display_brightness():mahjong::speaker_volume(),LV_ANIM_OFF);
        lv_obj_set_ext_click_area(slider,18);lv_obj_add_event_cb(slider,event,LV_EVENT_VALUE_CHANGED,this);
        label(root_,page==2?"拖动调节，自动保存\n最低保留亮度以便操作":"拖动调节，自动保存\n0 为静音，作用于小智和音乐",8,164);
    } else message_=label(root_,"",8,43);
    refresh();
}
void SettingsApp::refresh()
{
    char text[512];auto net=mahjong::network_status();
    if(!page_) {
        int mv=utilities::battery_mv();
        if(mv>=0) snprintf(text,sizeof(text),"Wi-Fi %s  电池 %.2fV",net.online?"已连接":"未连接",mv/1000.0);
        else snprintf(text,sizeof(text),"Wi-Fi %s",net.online?"已连接":"未连接");
        lv_label_set_text(message_,text);
    } else if(page_==1) {
        if(net.portal) snprintf(text,sizeof(text),"手机连接热点：\n%s\n访问 192.168.4.1\n选择 Wi-Fi 后输入密码\n%s",net.hotspot.c_str(),net.online?"已连接，热点即将关闭":"热点将在十分钟后关闭");
        else snprintf(text,sizeof(text),"%s\n%s\n\n开启后使用手机配网",net.message.c_str(),mahjong::configured_ssid().c_str());
        lv_label_set_text(message_,text);
    } else if(page_==2 || page_==3) {
        snprintf(text,sizeof(text),"%d%%",page_==2?mahjong::display_brightness():mahjong::speaker_volume());lv_label_set_text(value_,text);
    } else {
        uint8_t mac[6];esp_read_mac(mac,ESP_MAC_WIFI_STA);int mv=utilities::battery_mv();char voltage[32];
        if(mv>=0) snprintf(voltage,sizeof(voltage),"%.3f V",mv/1000.0);else snprintf(voltage,sizeof(voltage),"读取不可用");
        snprintf(text,sizeof(text),"ESP32-S3  240x240\nMAC %02X:%02X:%02X:%02X:%02X:%02X\n电池 ADC %s\nSD 卡：%s\n固件 %s\n%s %s",mac[0],mac[1],mac[2],mac[3],mac[4],mac[5],voltage,bsp_sdcard_get_handle()?"已挂载":"未挂载",esp_app_get_description()->version,__DATE__,__TIME__);
        lv_label_set_text(message_,text);
    }
    if(mahjong::save_failed() && value_) lv_label_set_text(value_,"保存失败，请重试");
}
void SettingsApp::event(lv_event_t *e)
{
    auto app=static_cast<SettingsApp *>(lv_event_get_user_data(e));
    if(lv_event_get_code(e)==LV_EVENT_VALUE_CHANGED) {
        int value=lv_slider_get_value(static_cast<lv_obj_t *>(lv_event_get_target(e)));
        if(app->page_==2) mahjong::set_display_brightness(value);else mahjong::set_speaker_volume(value);
        app->refresh();return;
    }
    int a=action(e);if(a==0) app->back();else if(a==10) mahjong::phone_setup_start();else if(a==11) mahjong::phone_setup_stop();else app->render(a);
}
bool SettingsApp::back() {if(page_) {render(0);return true;}return notifyCoreClosed();}
bool SettingsApp::close() {if(timer_) lv_timer_pause(timer_);timer_=nullptr;root_=message_=value_=nullptr;return true;}
bool SettingsApp::pause() {if(timer_) lv_timer_pause(timer_);return true;}
bool SettingsApp::resume() {if(timer_) lv_timer_resume(timer_);refresh();return true;}

UtilityApp::UtilityApp(utilities::Kind kind):App(name(kind),icon(kind),true,false,false),kind_(kind) {}
bool UtilityApp::run()
{
    root_=lv_screen_active();style(root_);x_=y_=vx_=vy_=0;
    button(root_,"桌面",4,2,64,40,0,event,this);label(root_,name(kind_),76,8,156);
    if(kind_==utilities::Kind::GRAVITY) {
        auto field=lv_obj_create(root_);lv_obj_set_pos(field,16,45);lv_obj_set_size(field,208,155);
        lv_obj_remove_flag(field,LV_OBJ_FLAG_SCROLLABLE);lv_obj_set_style_bg_color(field,lv_color_hex(0x203341),0);
        ball_=lv_obj_create(root_);lv_obj_set_size(ball_,24,24);lv_obj_set_style_radius(ball_,LV_RADIUS_CIRCLE,0);
        lv_obj_set_style_bg_color(ball_,lv_color_hex(0x32DEC1),0);lv_obj_remove_flag(ball_,LV_OBJ_FLAG_SCROLLABLE);
        message_=label(root_,"正在读取",8,207);
    } else if(kind_==utilities::Kind::SPECTRUM) {
        message_=label(root_,"正在读取",8,45);
        for(int i=0;i<16;i++) {
            bars_[i]=lv_obj_create(root_);lv_obj_set_size(bars_[i],10,2);lv_obj_set_pos(bars_[i],10+i*14,199);
            lv_obj_set_style_radius(bars_[i],2,0);lv_obj_set_style_border_width(bars_[i],0,0);
            lv_obj_set_style_bg_color(bars_[i],lv_color_hex(0x32DEC1),0);lv_obj_remove_flag(bars_[i],LV_OBJ_FLAG_SCROLLABLE);
        }
        label(root_,"125Hz                  7750Hz",8,211);
    } else {
        if(kind_==utilities::Kind::PHOTOS) {
            image_=lv_image_create(root_);lv_obj_set_pos(image_,36,37);lv_obj_add_flag(image_,LV_OBJ_FLAG_HIDDEN);
            message_=label(root_,"正在读取",8,69);
        } else message_=label(root_,"正在读取",8,68);
        counter_=label(root_,"",8,kind_==utilities::Kind::PHOTOS?178:130);
        lv_label_set_long_mode(counter_,LV_LABEL_LONG_SCROLL_CIRCULAR);
        button(root_,kind_==utilities::Kind::PHOTOS?"上一张":"上一首",6,195,74,40,1,event,this);
        play_=button(root_,kind_==utilities::Kind::PHOTOS?"刷新":"暂停",84,195,72,40,2,event,this);
        button(root_,kind_==utilities::Kind::PHOTOS?"下一张":"下一首",160,195,74,40,3,event,this);
    }
    utilities::select(kind_);
    timer_=lv_timer_create([](lv_timer_t *t){static_cast<UtilityApp *>(lv_timer_get_user_data(t))->refresh();},80,this);return true;
}
void UtilityApp::refresh()
{
    auto s=utilities::snapshot();if(s.kind!=kind_) return;
    lv_label_set_text(message_,s.message.c_str());
    if(kind_==utilities::Kind::GRAVITY) {
        vx_=(vx_+s.x*2.0f)*0.91f;vy_=(vy_+s.y*2.0f)*0.91f;x_+=vx_;y_+=vy_;
        if(x_<-89 || x_>89) {x_=std::clamp(x_,-89.0f,89.0f);vx_*=-0.7f;}
        if(y_<-62 || y_>62) {y_=std::clamp(y_,-62.0f,62.0f);vy_*=-0.7f;}
        lv_obj_set_pos(ball_,108+static_cast<int>(x_),110+static_cast<int>(y_));
    } else if(kind_==utilities::Kind::SPECTRUM) {
        for(int i=0;i<16;i++) {int h=std::max(2,s.bars[i]*120/100);lv_obj_set_height(bars_[i],h);lv_obj_set_y(bars_[i],201-h);}
    } else {
        char text[320];snprintf(text,sizeof(text),"%d/%d %s",s.count?s.index+1:0,s.count,s.filename.c_str());lv_label_set_text(counter_,text);
        if(kind_==utilities::Kind::MUSIC) lv_label_set_text(play_,s.playing?"暂停":"播放");
        if(image_ && photo_!=s.photo) {
            // Remove the previous source/cache before releasing its pixel buffer.
            lv_obj_add_flag(image_,LV_OBJ_FLAG_HIDDEN);lv_image_set_src(image_,nullptr);lv_image_cache_drop(&image_data_);
            photo_=s.photo;image_data_={};
            if(photo_) {
                image_data_.header.magic=LV_IMAGE_HEADER_MAGIC;image_data_.header.cf=LV_COLOR_FORMAT_RGB565;
                image_data_.header.w=240;image_data_.header.h=240;image_data_.header.stride=480;
                image_data_.data_size=photo_->bytes;image_data_.data=photo_->pixels;
                lv_image_set_src(image_,&image_data_);lv_image_set_scale(image_,144);
                lv_obj_set_pos(image_,-1,-15); // Scaled visible image: (52,38)..(187,173).
                lv_obj_remove_flag(image_,LV_OBJ_FLAG_HIDDEN);
            }
        }
    }
}
void UtilityApp::event(lv_event_t *e)
{
    auto app=static_cast<UtilityApp *>(lv_event_get_user_data(e));int a=action(e);
    if(a==0) app->back();else if(a==1) utilities::step(-1);else if(a==3) utilities::step(1);
    else if(app->kind_==utilities::Kind::MUSIC) utilities::toggle_music();else utilities::select(app->kind_);
}
bool UtilityApp::back() {return notifyCoreClosed();}
bool UtilityApp::pause() {utilities::stop(kind_);if(timer_) lv_timer_pause(timer_);return true;}
bool UtilityApp::resume() {utilities::select(kind_);if(timer_) lv_timer_resume(timer_);return true;}
bool UtilityApp::close() {
    utilities::stop(kind_);if(timer_) lv_timer_pause(timer_);timer_=nullptr;
    if(image_) {lv_image_set_src(image_,nullptr);lv_image_cache_drop(&image_data_);}photo_.reset();
    root_=message_=counter_=ball_=image_=play_=nullptr;return true;
}
}
