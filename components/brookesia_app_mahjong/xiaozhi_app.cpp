#include "xiaozhi_app.hpp"
#include "xiaozhi_service.hpp"
#include "mahjong_services.hpp"
#include "utility_service.hpp"
#include "esp_brookesia.hpp"
extern "C" { extern const lv_font_t mahjong_font; }
namespace esp_brookesia::apps {
XiaozhiApp::XiaozhiApp() : App("小智",nullptr,true,false,false) {}
bool XiaozhiApp::run() {utilities::stop_riichi_music();create_ui();xiaozhi::connect();return true;}
void XiaozhiApp::create_ui()
{
    auto root=lv_screen_active();
    lv_obj_clean(root);lv_obj_remove_flag(root,LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_bg_color(root,lv_color_hex(0x101B25),0);
    lv_obj_set_style_text_color(root,lv_color_hex(0xF0F5F8),0);lv_obj_set_style_text_font(root,&mahjong_font,0);
    auto button=[&](const char *text,int x,int y,int w,int h,int action) {
        auto b=lv_button_create(root);lv_obj_set_pos(b,x,y);lv_obj_set_size(b,w,h);
        lv_obj_set_style_bg_color(b,lv_color_hex(0x167D73),0);lv_obj_set_style_pad_all(b,2,0);
        lv_obj_set_user_data(b,reinterpret_cast<void *>(static_cast<intptr_t>(action)));lv_obj_add_event_cb(b,event,LV_EVENT_CLICKED,this);
        auto l=lv_label_create(b);lv_label_set_text(l,text);lv_obj_center(l);return l;
    };
    button("桌面",4,2,52,34,0);
    auto title=lv_label_create(root);lv_label_set_text(title,"小智 · 语音结算");lv_obj_set_pos(title,68,8);
    message_=lv_label_create(root);lv_obj_set_pos(message_,10,46);lv_obj_set_width(message_,220);
    auto hint=lv_label_create(root);lv_label_set_text(hint,"报玩家和点数，触屏确认");lv_obj_set_pos(hint,10,122);
    mode_label_=button("连续对话：关",6,150,228,30,3);
    talk_label_=button("开始说话",6,186,110,48,1);button("场风盘",124,186,110,48,2);
    // Labels explicitly override the desktop theme's default text color.
    for(uint32_t i=0;i<lv_obj_get_child_count(root);i++) {
        auto child=lv_obj_get_child(root,i);lv_obj_set_style_text_color(child,lv_color_hex(0xFFFFFF),0);
        for(uint32_t j=0;j<lv_obj_get_child_count(child);j++) lv_obj_set_style_text_color(lv_obj_get_child(child,j),lv_color_hex(0xFFFFFF),0);
    }
    timer_=lv_timer_create([](lv_timer_t *t){static_cast<XiaozhiApp *>(lv_timer_get_user_data(t))->refresh();},100,this);
    refresh();
}
void XiaozhiApp::refresh()
{
    auto s=xiaozhi::status();
    lv_label_set_text(message_,mahjong::tool_pending()?"结算已就绪\n点击场风盘核对并确认":s.message.c_str());
    const bool continuous=xiaozhi::continuous_mode();
    lv_label_set_text(mode_label_,continuous?"连续对话：开":"连续对话：关");
    const bool talking=s.state==xiaozhi::State::LISTENING || s.state==xiaozhi::State::REPLY;
    lv_label_set_text(talk_label_,s.state==xiaozhi::State::ACTIVATION?"绑定后重试":continuous?(talking?"停止对话":"开始对话"):(s.state==xiaozhi::State::LISTENING?"结束录音":"开始说话"));
}
bool XiaozhiApp::back() {return notifyCoreClosed();}
bool XiaozhiApp::close() {xiaozhi::disconnect();if(timer_) lv_timer_pause(timer_);timer_=nullptr;message_=talk_label_=mode_label_=nullptr;return true;}
bool XiaozhiApp::pause() {xiaozhi::disconnect();if(timer_) lv_timer_pause(timer_);return true;}
bool XiaozhiApp::resume() {utilities::stop_riichi_music();if(timer_) lv_timer_resume(timer_);xiaozhi::connect();return true;}
void XiaozhiApp::event(lv_event_t *e)
{
    auto app=static_cast<XiaozhiApp *>(lv_event_get_user_data(e));
    int action=static_cast<int>(reinterpret_cast<intptr_t>(lv_obj_get_user_data(static_cast<lv_obj_t *>(lv_event_get_current_target(e)))));
    if(action==0) {app->back();return;}
    if(action==3) {xiaozhi::set_continuous_mode(!xiaozhi::continuous_mode());app->refresh();return;}
    if(action==2) {
        systems::base::Context::AppEventData event{.id=xiaozhi::mahjong_app_id(),.type=systems::base::Context::AppEventType::START,.data=nullptr};
        app->getSystem()->sendAppEvent(&event);return;
    }
    auto state=xiaozhi::status().state;
    if(xiaozhi::continuous_mode() && (state==xiaozhi::State::LISTENING || state==xiaozhi::State::REPLY)) xiaozhi::disconnect();
    else if(state==xiaozhi::State::LISTENING) xiaozhi::stop_listening();
    else xiaozhi::listen();
}
}
