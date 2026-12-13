#pragma once
#include "systems/phone/esp_brookesia_phone_app.hpp"
extern "C" {
#include "mahjong_session.h"
}
#include <string>

namespace esp_brookesia::apps {
class MahjongApp final : public systems::phone::App {
public:
    MahjongApp();
    // Hardware shortcuts are only active on the score table's main page.
    bool is_home_page() const { return page_ == HOME; }
protected:
    bool run() override;
    bool back() override;
    bool close() override;
    bool pause() override;
    bool resume() override;
private:
    enum Page { HOME, PLAYER, MENU, LOSER, WINNERS, AMOUNT, TENPAI, PREVIEW, SETTINGS, ROUND_MENU, NUMBER, CONFIG };
    enum Action { NAV_BACK=1, EXIT, SELECT_PLAYER=10, RON=20, TSUMO, DRAW, RIICHI, EDIT_POINTS,
        DEALER, UNDO, RESET, CORRECT, ROUND, HONBA, STICKS, SELECT_LOSER=40, SELECT_WINNER=50,
        NEXT=60, NUMKEY=70, ACCEPT=90, CONFIRM, RECORD, STOP, SETUP, START_SETUP, STOP_SETUP, ROTATE, STOP_RIICHI_MUSIC };
    mahjong_session_t session_{};
    Page page_=HOME;
    int player_=0, loser_=0, mask_=0, amount_seat_=0;
    bool tsumo_=false, negative_=false;
    Action number_action_=EDIT_POINTS;
    int32_t amounts_[4]{};
    std::string number_, proposed_, notice_;
    std::string network_display_;
    lv_obj_t *root_=nullptr, *body_=nullptr, *number_label_=nullptr;
    lv_obj_t *network_label_=nullptr;
    lv_timer_t *timer_=nullptr;
    bool tool_preview_=false;
    bool active_=false;
    void render(Page page);
    void header(const char *title);
    void text(const char *s, int x, int y, int w=224);
    lv_obj_t *button(const char *s, int x, int y, int w, int h, int action, bool selected=false);
    void handle(int action);
    void propose(const std::string &command);
    void keypad();
    void refresh_number();
    void persist();
    void poll();
    static void event(lv_event_t *e);
    static void tick(lv_timer_t *t);
};
}
