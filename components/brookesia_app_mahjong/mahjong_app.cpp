#include "mahjong_app.hpp"
#include "mahjong_services.hpp"
#include "network_portal.hpp"
#include "xiaozhi_service.hpp"
#include "utility_service.hpp"
#include "utility_dsp.h"
#include "wireless_riichi.hpp"
#include "esp_brookesia.hpp"
#include <cstdio>
#include <cstdlib>
#include <cstring>

extern "C" { extern const lv_font_t mahjong_font; extern const lv_image_dsc_t mahjong_icon; }
namespace esp_brookesia::apps {
static const char *winds[] = {"\u4E1C","\u5357","\u897F","\u5317"};
static const char *rounds[] = {"\u4E1C\u4E00\u5C40","\u4E1C\u4E8C\u5C40","\u4E1C\u4E09\u5C40","\u4E1C\u56DB\u5C40","\u5357\u4E00\u5C40","\u5357\u4E8C\u5C40","\u5357\u4E09\u5C40","\u5357\u56DB\u5C40","\u897F\u4E00\u5C40","\u897F\u4E8C\u5C40","\u897F\u4E09\u5C40","\u897F\u56DB\u5C40"};
static const char *round_label(uint8_t index)
{
    return index == MAHJONG_MATCH_END_INDEX ? "\u7EC8\u5C40" :
           index < MAHJONG_ROUND_COUNT ? rounds[index] : "\u672A\u77E5\u5C40\u6570";
}
static constexpr uint32_t BG=0x101B25, CARD=0x203341, ACCENT=0x167D73;

MahjongApp::MahjongApp() : App("场风盘", &mahjong_icon, true, false, false)
{
    mahjong_session_init(&session_);
    mahjong::load_session(session_);
}
bool MahjongApp::run()
{
    active_=true;
    root_=lv_screen_active();
    lv_obj_set_style_bg_color(root_,lv_color_hex(BG),0);
    lv_obj_set_style_text_color(root_,lv_color_hex(0xF0F5F8),0);
    lv_obj_set_style_text_font(root_,&mahjong_font,0);
    lv_obj_remove_flag(root_,LV_OBJ_FLAG_SCROLLABLE);
    timer_=lv_timer_create(tick,100,this); // Created during run: core owns its lifetime.
    render(HOME);
    return true;
}
bool MahjongApp::close()
{
    mahjong::wireless_riichi_ready(false);
    active_=false;
    mahjong_session_cancel(&session_);
    if(tool_preview_) {mahjong::tool_resolve();tool_preview_=false;}
    if (timer_) { lv_timer_pause(timer_); timer_=nullptr; } // Core recycles recorded timers.
    root_=body_=number_label_=nullptr;
    return true;
}
bool MahjongApp::pause() { mahjong::wireless_riichi_ready(false); if(timer_) lv_timer_pause(timer_); return true; }
bool MahjongApp::resume() { if(timer_) lv_timer_resume(timer_); render(session_.pending?PREVIEW:HOME); return true; }
bool MahjongApp::back()
{
    if(page_==HOME) return notifyCoreClosed();
    if(page_==PREVIEW && tool_preview_) {mahjong::tool_resolve();tool_preview_=false;}
    mahjong_session_cancel(&session_);
    notice_.clear();
    render(HOME);
    return true;
}
void MahjongApp::text(const char *s,int x,int y,int w)
{
    auto o=lv_label_create(body_);
    lv_obj_set_pos(o,x,y); lv_obj_set_width(o,w);
    lv_obj_set_style_text_color(o,lv_color_hex(0xFFFFFF),0);
    lv_obj_set_style_text_opa(o,LV_OPA_COVER,0);
    lv_label_set_text(o,s);
}
lv_obj_t *MahjongApp::button(const char *s,int x,int y,int w,int h,int action,bool selected)
{
    auto b=lv_button_create(body_);
    lv_obj_set_pos(b,x,y); lv_obj_set_size(b,w,h);
    lv_obj_set_style_radius(b,9,0);
    lv_obj_set_style_pad_all(b,2,0);
    lv_obj_set_style_bg_color(b,lv_color_hex(selected?ACCENT:CARD),0);
    lv_obj_set_style_bg_opa(b,LV_OPA_COVER,0);
    lv_obj_set_style_text_color(b,lv_color_hex(0xFFFFFF),0);
    lv_obj_set_style_text_font(b,&mahjong_font,0);
    lv_obj_set_style_text_color(b,lv_color_hex(0xD3DFE8),LV_STATE_DISABLED);
    lv_obj_set_style_bg_color(b,lv_color_hex(0x354754),LV_STATE_DISABLED);
    lv_obj_set_style_shadow_width(b,0,0);
    lv_obj_set_user_data(b,reinterpret_cast<void *>(static_cast<intptr_t>(action)));
    lv_obj_add_event_cb(b,event,LV_EVENT_CLICKED,this);
    auto label=lv_label_create(b);
    lv_obj_set_style_text_color(label,lv_color_hex(0xFFFFFF),0);
    lv_obj_set_style_text_opa(label,LV_OPA_COVER,0);
    lv_label_set_text(label,s);
    if(w==52 && h==52) lv_obj_set_style_text_line_space(label,-2,0);
    lv_obj_center(label);
    return b;
}
void MahjongApp::header(const char *title)
{
    // Header shares helper functions, then body switches to the content panel.
    body_=root_;
    const bool has_back=page_!=HOME && page_!=SETTINGS && page_!=PREVIEW && page_!=MENU && page_!=PLAYER;
    if(has_back) button("返回",4,2,60,38,NAV_BACK);
    text(title,has_back?70:4,8,has_back?166:232);
    auto label=lv_obj_get_child(body_,-1);
    lv_label_set_long_mode(label,LV_LABEL_LONG_SCROLL_CIRCULAR);
}
void MahjongApp::render(Page page)
{
    page_=page;
    mahjong::wireless_riichi_ready(active_ && page==HOME);
    number_label_=network_label_=nullptr;
    lv_obj_clean(root_);
    char buf[160];
    if(page!=HOME) snprintf(buf,sizeof(buf),"%s",page==PREVIEW?"结算预览":page==MENU?"结算":page==PLAYER?"玩家操作":page==CONFIG?"网络设置":page==SETTINGS?"设置":page==ROUND_MENU?"牌局设置":"场风盘");
    if(page!=HOME) header(buf);
    body_=lv_obj_create(root_);
    lv_obj_set_pos(body_,0,page==HOME?0:36); lv_obj_set_size(body_,240,page==HOME?240:204);
    lv_obj_set_style_bg_opa(body_,LV_OPA_TRANSP,0); lv_obj_set_style_border_width(body_,0,0);
    lv_obj_set_style_text_font(body_,&mahjong_font,0);
    lv_obj_set_style_text_color(body_,lv_color_hex(0xFFFFFF),0);
    lv_obj_set_style_pad_all(body_,0,0);
    // These pages fit their viewport. Scrolling can cancel LV_EVENT_CLICKED
    // when a finger drifts slightly during a tap.
    lv_obj_remove_flag(body_,LV_OBJ_FLAG_SCROLLABLE);
    auto &s=session_.current;
    switch(page) {
    case HOME: {
        // Players follow the four sides; square shortcuts occupy the corners.
        static const int positions[4][2]={{75,0},{-18,93},{75,186},{168,93}};
        static const int rotations[4]={1800,900,0,-900};
        for(int i=0;i<4;i++) {
            constexpr int card_width=90;
            int card_pad=(card_width-76)/2;
            auto card=button("",positions[i][0],positions[i][1],card_width,54,SELECT_PLAYER+i,i==s.dealer_seat);
            lv_obj_set_style_transform_pivot_x(card,card_width/2,0);
            lv_obj_set_style_transform_pivot_y(card,27,0);
            lv_obj_set_style_transform_rotation(card,rotations[i],0);
            lv_obj_set_style_pad_all(card,0,0);
            lv_obj_set_style_border_width(card,0,0);
            lv_obj_clean(card);
            snprintf(buf,sizeof(buf),"P%d %s",i+1,winds[(i+4-s.dealer_seat)%4]);
            auto wind=lv_label_create(card); lv_label_set_text(wind,buf); lv_obj_set_size(wind,54,20); lv_obj_align(wind,LV_ALIGN_TOP_LEFT,card_pad,0);
            lv_obj_set_style_text_color(wind,lv_color_hex(0xFFFFFF),0);
            if(s.riichi_declared_mask&(1<<i)) {
                auto riichi=lv_label_create(card); lv_label_set_text(riichi,"\u7ACB");
                lv_obj_set_size(riichi,20,22); lv_obj_align(riichi,LV_ALIGN_TOP_RIGHT,-2,0);
                lv_obj_set_style_text_font(riichi,&mahjong_font,0);
                lv_obj_set_style_text_color(riichi,lv_color_hex(0xFFE08A),0);
            }
            auto score=lv_label_create(card); snprintf(buf,sizeof(buf),"%ld",(long)s.points[i]); lv_label_set_text(score,buf);
            // Use the card's lower band for a larger centered score. Keep a
            // visible gap below the name/riichi row and a 3 px horizontal
            // inset so five/six digit values stay inside every rotated card.
            lv_obj_set_size(score,card_width-6,29);
            lv_obj_align(score,LV_ALIGN_BOTTOM_MID,0,-1);
            lv_label_set_long_mode(score,LV_LABEL_LONG_CLIP);
            lv_obj_set_style_text_align(score,LV_TEXT_ALIGN_CENTER,0);
            lv_obj_set_style_text_font(score,&lv_font_montserrat_24,0);
            lv_obj_set_style_text_color(score,lv_color_hex(0xFFFFFF),0);
        }
        auto center=lv_obj_create(body_);
        lv_obj_set_pos(center,76,76); lv_obj_set_size(center,88,88);
        lv_obj_set_style_radius(center,12,0);
        lv_obj_set_style_bg_color(center,lv_color_hex(CARD),0);
        lv_obj_set_style_bg_opa(center,LV_OPA_COVER,0);
        lv_obj_set_style_border_width(center,0,0);
        lv_obj_set_style_pad_all(center,0,0);
        lv_obj_remove_flag(center,LV_OBJ_FLAG_SCROLLABLE);
        auto add_center_line=[&](const char *value,int y,uint32_t color) {
            auto label=lv_label_create(center);
            lv_label_set_text(label,value); lv_obj_set_pos(label,0,y); lv_obj_set_size(label,88,24);
            lv_obj_set_style_text_font(label,&mahjong_font,0);
            lv_obj_set_style_text_color(label,lv_color_hex(color),0);
            lv_obj_set_style_text_align(label,LV_TEXT_ALIGN_CENTER,0);
            lv_label_set_long_mode(label,LV_LABEL_LONG_CLIP);
        };
        char center_value[32];
        add_center_line(round_label(s.round_index),2,0xFFE08A);
        snprintf(center_value,sizeof(center_value),"\u672C\u573A%d",s.honba);
        add_center_line(center_value,32,0xF0F5F8);
        snprintf(center_value,sizeof(center_value),"\u4F9B\u6258%d",s.riichi_sticks);
        add_center_line(center_value,62,0xF0F5F8);
        if(!notice_.empty()) {
            text(notice_.c_str(),40,164,160);
            auto note=lv_obj_get_child(body_,-1);
            lv_obj_set_height(note,22);
            lv_obj_set_style_text_align(note,LV_TEXT_ALIGN_CENTER,0);
            lv_label_set_long_mode(note,LV_LABEL_LONG_SCROLL_CIRCULAR);
        }
        button("\u684C\n\u9762",0,0,52,52,NAV_BACK);
        button("\u7ED3\n\u7B97",188,0,52,52,RON+200);
        button("\u8BED\n\u97F3",0,188,52,52,RECORD+200);
        button("\u8BBE\n\u7F6E",188,188,52,52,CORRECT+200);
        break;
    }
    case PLAYER:
        button(s.riichi_declared_mask&(1<<player_)?"取消立直":"立直",8,0,224,36,RIICHI);
        button("设为庄家",8,40,224,36,DEALER);
        button("修正分数",8,80,224,36,EDIT_POINTS);
        button("停止音乐",8,120,224,36,STOP_RIICHI_MUSIC);
        button("返回",8,160,224,36,NAV_BACK);
        break;
    case MENU:
        button("荣和/多家荣和",8,4,224,44,RON);
        button("自摸",8,54,224,44,TSUMO);
        button("荒牌流局",8,104,224,44,DRAW);
        button("返回",8,154,224,44,NAV_BACK);
        break;
    case LOSER:
        text(tsumo_?"选择自摸玩家":"选择放铳玩家",8,4);
        for(int i=0;i<4;i++) {snprintf(buf,sizeof(buf),"P%d",i+1); button(buf,8+(i%2)*116,34+(i/2)*60,108,52,SELECT_LOSER+i,i==loser_);}
        break;
    case WINNERS:
        snprintf(buf,sizeof(buf),"P%d 放铳 / 选择和牌者",loser_+1); text(buf,8,4);
        for(int i=0;i<4;i++) {
            snprintf(buf,sizeof(buf),"P%d%s",i+1,i==loser_?" 放铳":"");
            /* Keep the selected discarder clickable so tapping it again
               cancels the selection and returns to the discarder page. */
            auto b=button(buf,8+(i%2)*116,32+(i/2)*54,108,48,
                          i==loser_?SELECT_LOSER+i:SELECT_WINNER+i,
                          mask_&(1<<i));
        }
        button("下一步",8,148,224,44,NEXT);
        break;
    case TENPAI:
        text("选择听牌者  立直者自动听牌",8,2);
        for(int i=0;i<4;i++) {
            snprintf(buf,sizeof(buf),"P%d%s",i+1,s.riichi_declared_mask&(1<<i)?" 立直":"");
            auto b=button(buf,8+(i%2)*116,32+(i/2)*54,108,48,SELECT_WINNER+i,(mask_|s.riichi_declared_mask)&(1<<i));
            if(s.riichi_declared_mask&(1<<i)) lv_obj_add_state(b,LV_STATE_DISABLED);
        }
        button("下一步",8,148,224,44,NEXT);
        break;
    case AMOUNT: case NUMBER: keypad(); break;
    case PREVIEW:
        text(proposed_.c_str(),8,2);
        for(int i=0;i<4;i++) {
            snprintf(buf,sizeof(buf),"P%d  %ld  (%+ld)",i+1,(long)session_.preview.points[i],(long)(session_.preview.points[i]-s.points[i])); text(buf,10,28+i*23);
        }
        snprintf(buf,sizeof(buf),"%s 本场%d 供托%d",round_label(session_.preview.round_index),session_.preview.honba,session_.preview.riichi_sticks); text(buf,10,124);
        button("返回",8,154,106,44,NAV_BACK); button("确认",124,154,108,44,CONFIRM,true);
        break;
    case SETTINGS:
        button("撤销上一步",8,0,224,36,UNDO);
        button("修正牌局信息",8,40,224,36,CORRECT);
        button("联网和语音设置",8,80,224,36,SETUP);
        button("新牌局（需确认）",8,120,224,36,RESET);
        button("返回",8,160,224,36,NAV_BACK);
        break;
    case ROUND_MENU:
        button("局数",8,8,224,44,ROUND);
        button("本场",8,62,224,44,HONBA);
        button("供托",8,116,224,44,STICKS);
        break;
    case CONFIG:
        text("用手机连接设备热点后开启配网",8,0);
        network_label_=lv_label_create(body_);lv_obj_set_pos(network_label_,8,28);lv_obj_set_size(network_label_,224,124);
        lv_obj_set_style_text_color(network_label_,lv_color_hex(0xFFFFFF),0);
        network_display_.clear();
        button("开启配网",8,158,108,40,START_SETUP,true);
        button("关闭热点",124,158,108,40,STOP_SETUP);
        break;
    }
}
void MahjongApp::keypad()
{
    char b[128];
    if(page_==AMOUNT) snprintf(b,sizeof(b),"P%d \u548c\u724c\u70b9\u6570",amount_seat_+1);
    else snprintf(b,sizeof(b),"%s",number_action_==ROUND?"局数0-11":number_action_==HONBA?"本场0-99":number_action_==STICKS?"供托0-99":"修正分数");
    text(b,8,0);
    number_label_=lv_label_create(body_); lv_obj_set_pos(number_label_,8,19);lv_obj_set_size(number_label_,224,30);
    lv_obj_set_style_text_font(number_label_,&lv_font_montserrat_24,0);
    lv_obj_set_style_text_color(number_label_,lv_color_hex(0xFFFFFF),0);
    lv_obj_set_style_bg_color(number_label_,lv_color_hex(0x071019),0);lv_obj_set_style_bg_opa(number_label_,LV_OPA_COVER,0);
    refresh_number();
    for(int i=0;i<9;i++) { snprintf(b,sizeof(b),"%d",i+1); button(b,8+(i%3)*76,50+(i/3)*38,70,34,NUMKEY+i); }
    button("删除",8,164,70,38,NUMKEY+11); button("0",84,164,70,38,NUMKEY+10); button("下一步",160,164,70,38,ACCEPT,true);
}
void MahjongApp::refresh_number()
{
    lv_obj_set_style_text_font(number_label_,&lv_font_montserrat_24,0);
    std::string n=negative_?"-":""; n+=number_.empty()?"0":number_; lv_label_set_text(number_label_,n.c_str());
}
void MahjongApp::propose(const std::string &command)
{
    if(!mahjong_session_stage_text(&session_,command.c_str())) { if(tool_preview_) {mahjong::tool_resolve();tool_preview_=false;} notice_="指令或分数无效,请重试"; render(HOME); return; }
    mahjong_voice_command_t c{};
    mahjong_voice_parse(command.c_str(),&c);
    char label[96];
    switch(c.type) {
    case MAHJONG_VOICE_RON: snprintf(label,sizeof(label),"P%d 荣和 P%d %ld",c.to+1,c.from+1,(long)c.points);break;
    case MAHJONG_VOICE_MULTI_RON: snprintf(label,sizeof(label),"P%d 多家荣和",c.from+1);break;
    case MAHJONG_VOICE_TSUMO: snprintf(label,sizeof(label),"P%d 自摸 %ld",c.seat+1,(long)c.points);break;
    case MAHJONG_VOICE_EXHAUSTIVE_DRAW: snprintf(label,sizeof(label),"荒牌流局请选择听牌");break;
    case MAHJONG_VOICE_RIICHI: snprintf(label,sizeof(label),"P%d 立直",c.seat+1);break;
    case MAHJONG_VOICE_COLLECT_RIICHI: snprintf(label,sizeof(label),"P%d 收取供托",c.seat+1);break;
    case MAHJONG_VOICE_TRANSFER: snprintf(label,sizeof(label),"P%d 给 P%ld 点至 P%d",c.from+1,(long)c.points,c.to+1);break;
    case MAHJONG_VOICE_RESET_GAME: snprintf(label,sizeof(label),"新牌局重置分数");break;
    case MAHJONG_VOICE_SET_DEALER: snprintf(label,sizeof(label),"设置庄家 P%d",c.seat+1);break;
    case MAHJONG_VOICE_SET_ROUND: snprintf(label,sizeof(label),"设置局数: %s",round_label(c.value));break;
    case MAHJONG_VOICE_SET_HONBA: snprintf(label,sizeof(label),"设置本场: %d",c.value);break;
    case MAHJONG_VOICE_SET_RIICHI_STICKS: snprintf(label,sizeof(label),"设置供托: %d",c.value);break;
    default: snprintf(label,sizeof(label),"分数修正请核对");break;
    }
    proposed_=label; render(PREVIEW);
}
void MahjongApp::persist() { mahjong::save_session(session_); }
void MahjongApp::handle(int a)
{
    char b[200];
    if(a==NAV_BACK) { back(); return; }
    if(a>=SELECT_PLAYER && a<SELECT_PLAYER+4) {player_=a-SELECT_PLAYER; render(PLAYER); return;}
    if(a>=SELECT_LOSER && a<SELECT_LOSER+4) {
        const int selected_loser=a-SELECT_LOSER;
        if(!tsumo_ && loser_==selected_loser) {
            loser_=-1;
            mask_=0;
            render(LOSER);
            return;
        }
        loser_=selected_loser;
        if(tsumo_) { amount_seat_=loser_; number_.clear(); render(AMOUNT); }
        else {mask_=0; render(WINNERS);}
        return;
    }
    if(a>=SELECT_WINNER && a<SELECT_WINNER+4) { mask_^=1<<(a-SELECT_WINNER); render(page_); return; }
    if(a>=NUMKEY && a<=NUMKEY+11) {
        int k=a-NUMKEY;
        if(k<9 && number_.size()<6) number_+=char('1'+k);
        if(k==10 && number_.size()<6) number_+='0';
        if(k==11 && !number_.empty()) number_.pop_back();
        refresh_number(); return;
    }
    switch(a) {
    case RON+200: render(MENU); break;
    case RECORD+200: {
        systems::base::Context::AppEventData event{.id=xiaozhi::xiaozhi_app_id(),.type=systems::base::Context::AppEventType::START,.data=nullptr};
        getSystem()->sendAppEvent(&event);break;
    }
    case CORRECT+200: render(SETTINGS); break;
    case RON: case TSUMO: tsumo_=a==TSUMO; loser_=-1; mask_=0; std::memset(amounts_,0,sizeof(amounts_)); negative_=false; render(LOSER); break;
    case DRAW: mask_=0; render(TENPAI); break;
    case RIICHI: {
        bool staged=false;
        const uint8_t riichi_before=session_.current.riichi_declared_mask;
        const auto seat=static_cast<mahjong_seat_t>(player_);
        if(session_.current.riichi_declared_mask&(1<<player_)) {
            staged=mahjong_session_stage_cancel_riichi(&session_,seat);
        } else {
            snprintf(b,sizeof(b),"RIICHI P%d",player_+1);
            staged=mahjong_session_stage_text(&session_,b);
        }
        if(staged && mahjong_session_confirm(&session_)) {
            persist();
            if(utility_riichi_chime_needed(riichi_before,session_.current.riichi_declared_mask))
                utilities::request_riichi_chime();
            else if(riichi_before!=session_.current.riichi_declared_mask)
                utilities::stop_riichi_music();
            notice_.clear();
        } else {
            notice_="\u7ACB\u76F4\u5931\u8D25";
        }
        render(HOME);
        break;
    }
    case DEALER:
        snprintf(b,sizeof(b),"SET DEALER P%d",player_+1);
        if(mahjong_session_stage_text(&session_,b) && mahjong_session_confirm(&session_)) {
            persist();
            notice_.clear();
        } else {
            notice_="\u8BBE\u7F6E\u5E84\u5BB6\u5931\u8D25";
        }
        render(HOME);
        break;
    case STOP_RIICHI_MUSIC:
        utilities::stop_riichi_music();notice_.clear();render(HOME);break;
    case UNDO:
        notice_=mahjong_session_undo(&session_)?"已撤销":"没有可撤销的记录"; persist(); render(HOME); break;
    case RESET: propose("RESET"); break;
    case CORRECT: render(ROUND_MENU); break;
    case EDIT_POINTS: case ROUND: case HONBA: case STICKS: number_action_=static_cast<Action>(a); number_.clear(); negative_=false; render(NUMBER); break;
    case NEXT:
        if(page_==TENPAI) {
            std::string c="DRAW"; for(int i=0;i<4;i++) if(mask_&(1<<i)) c+=" P"+std::to_string(i+1); propose(c);
        } else if(mask_) { amount_seat_=0; while(!(mask_&(1<<amount_seat_))) amount_seat_++; number_.clear(); render(AMOUNT); }
        break;
    case ACCEPT: {
        int32_t n=std::strtol(number_.c_str(),nullptr,10)*(negative_?-1:1);
        if(page_==AMOUNT) {
            if(n<=0 || n%100 || n>99900) {lv_obj_set_style_text_font(number_label_,&mahjong_font,0);lv_label_set_text(number_label_,"请输入100的倍数"); break;}
            amounts_[amount_seat_]=n;
            if(tsumo_) {snprintf(b,sizeof(b),"TSUMO P%d %ld",amount_seat_+1,(long)n); propose(b);}
            else {
                int next=amount_seat_+1; while(next<4 && !(mask_&(1<<next))) next++;
                if(next<4) {amount_seat_=next; number_.clear(); render(AMOUNT);}
                else {std::string c="RONMULTI P"+std::to_string(loser_+1); for(int i=0;i<4;i++) if(mask_&(1<<i)) c+=" P"+std::to_string(i+1)+" "+std::to_string(amounts_[i]); propose(c);}
            }
        } else {
            if(number_action_==EDIT_POINTS) snprintf(b,sizeof(b),"SET POINTS P%d %ld",player_+1,(long)n);
            else snprintf(b,sizeof(b),"SET %s %ld",number_action_==ROUND?"ROUND":number_action_==HONBA?"HONBA":"RIICHI",(long)n);
            propose(b);
        }
        break;
    }
    case CONFIRM: {
        const uint8_t riichi_before=session_.current.riichi_declared_mask;
        if(mahjong_session_confirm(&session_)) {
            persist(); notice_.clear();
            if(utility_riichi_chime_needed(riichi_before,session_.current.riichi_declared_mask))
                utilities::request_riichi_chime();
        }
        mahjong::tool_resolve();tool_preview_=false;render(HOME); break;
    }
    case SETUP: render(CONFIG);break;
    case ROTATE: break;
    case START_SETUP: mahjong::phone_setup_start();break;
    case STOP_SETUP: mahjong::phone_setup_stop();break;
    default: break;
    }
}
void MahjongApp::event(lv_event_t *e)
{
    auto app=static_cast<MahjongApp *>(lv_event_get_user_data(e));
    int a=static_cast<int>(reinterpret_cast<intptr_t>(lv_obj_get_user_data(static_cast<lv_obj_t *>(lv_event_get_current_target(e)))));
    app->handle(a);
}
void MahjongApp::tick(lv_timer_t *t) { static_cast<MahjongApp *>(lv_timer_get_user_data(t))->poll(); }
void MahjongApp::poll()
{
    if(!active_) return;
    rr_packet_t request{};
    if(mahjong::wireless_riichi_take(request)) {
        unsigned result=RR_BUSY;
        if(page_==HOME && !mahjong::tool_pending() && !mahjong::save_failed()) {
            const auto before=session_.current.riichi_declared_mask;
            result=request.type==RR_CANCEL ?
                mahjong_session_remote_cancel_riichi(&session_,request.player) :
                mahjong_session_remote_riichi(&session_,request.player);
            if(result==RR_APPLIED) {
                persist();notice_.clear();
                if(utility_riichi_chime_needed(before,session_.current.riichi_declared_mask))
                    utilities::request_riichi_chime();
                else if(request.type==RR_CANCEL)
                    utilities::stop_riichi_music();
                render(HOME);
            }
        }
        mahjong::wireless_riichi_finish(request,result);
    }
    if(page_==CONFIG && network_label_) {
        auto s=mahjong::network_status();
        std::string display=s.portal?s.hotspot+"\nhttp://192.168.4.1/\n": "热点未开启\n";
        display+=s.message;
        if(display!=network_display_) {network_display_=display;lv_label_set_text(network_label_,display.c_str());}
    }
    if(page_==HOME) {
        std::string command;
        if(mahjong::tool_take(command)) {tool_preview_=true;propose(command);return;}
        if(mahjong::save_failed() && notice_!="保存失败") {notice_="保存失败";render(HOME);}
    }
}
}

