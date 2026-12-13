#pragma once
#include "systems/phone/esp_brookesia_phone_app.hpp"
#include "utility_service.hpp"
namespace esp_brookesia::apps {
class SettingsApp final : public systems::phone::App {
public:
    SettingsApp();
protected:
    bool run() override;
    bool back() override;
    bool close() override;
    bool pause() override;
    bool resume() override;
private:
    int page_=0;
    lv_obj_t *root_=nullptr,*message_=nullptr,*value_=nullptr;
    lv_timer_t *timer_=nullptr;
    void render(int page);
    void refresh();
    static void event(lv_event_t *e);
};
class UtilityApp final : public systems::phone::App {
public:
    explicit UtilityApp(utilities::Kind kind);
protected:
    bool run() override;
    bool back() override;
    bool close() override;
    bool pause() override;
    bool resume() override;
private:
    utilities::Kind kind_;
    lv_obj_t *root_=nullptr,*message_=nullptr,*counter_=nullptr,*ball_=nullptr,*bars_[16]{},*image_=nullptr,*play_=nullptr;
    lv_timer_t *timer_=nullptr;
    std::shared_ptr<utilities::Photo> photo_;
    lv_image_dsc_t image_data_{};
    float x_=0,y_=0,vx_=0,vy_=0;
    void refresh();
    static void event(lv_event_t *e);
};
}
