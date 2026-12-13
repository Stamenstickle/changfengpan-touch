#pragma once
#include "systems/phone/esp_brookesia_phone_app.hpp"
namespace esp_brookesia::apps {
class XiaozhiApp final : public systems::phone::App {
public:
    XiaozhiApp();
protected:
    bool run() override;
    bool back() override;
    bool close() override;
    bool pause() override;
    bool resume() override;
private:
    lv_obj_t *message_=nullptr,*talk_label_=nullptr,*mode_label_=nullptr;
    lv_timer_t *timer_=nullptr;
    void create_ui();
    void refresh();
    static void event(lv_event_t *e);
};
}
