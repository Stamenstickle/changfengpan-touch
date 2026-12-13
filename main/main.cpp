/*
 * SPDX-FileCopyrightText: 2023-2025 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: CC0-1.0
 */
#include "esp_ota_ops.h"
#include "esp_netif_sntp.h"
#include "esp_sntp.h"
#include "esp_wifi.h"
#include "nvs_flash.h"
#include "bsp/esp-bsp.h"
#include "esp_brookesia.hpp"
#include "boost/thread.hpp"
#ifdef ESP_UTILS_LOG_TAG
#   undef ESP_UTILS_LOG_TAG
#endif
#define ESP_UTILS_LOG_TAG "Main"
#include "esp_lib_utils.h"

#include "./dark/stylesheet.hpp"


#include "esp_brookesia_app_squareline_demo.hpp"
#include "mahjong_app.hpp"
#include "mahjong_services.hpp"
#include "xiaozhi_app.hpp"
#include "xiaozhi_service.hpp"
#include "desktop_apps.hpp"

#include "driver/gpio.h"

using namespace esp_brookesia;
using namespace esp_brookesia::gui;
using namespace esp_brookesia::systems::phone;
using namespace esp_brookesia::apps;

#define TAG   "main"

constexpr bool EXAMPLE_SHOW_MEM_INFO = true;
static SemaphoreHandle_t xSemaphore = NULL;
static Phone *g_phone = nullptr;
static button_handle_t g_key_button = nullptr;
static button_handle_t g_boot_button = nullptr;
static button_handle_t g_pwr_button = nullptr;
/*
 * The PWR key is also the hardware start signal.  If it is held while the
 * board is starting, the button driver will eventually report a long press.
 * Do not interpret that boot-time press as a shutdown request.
 */
static bool g_pwr_shutdown_armed = true;
static bool g_pwr_dimmed = false;

static void handle_pwr_single_click(void)
{
    if (!g_phone) return;

    auto *active = g_phone->getManager().getActiveApp();
    if (active && active->getId() == xiaozhi::xiaozhi_app_id()) {
        /* Match the touch control: PWR toggles the manual recording state. */
        const auto state = xiaozhi::status().state;
        if (xiaozhi::continuous_mode() &&
            (state == xiaozhi::State::LISTENING || state == xiaozhi::State::REPLY)) {
            xiaozhi::disconnect();
        } else if (state == xiaozhi::State::LISTENING) {
            xiaozhi::stop_listening();
        } else {
            xiaozhi::listen();
        }
        return;
    }

    /* The launcher has no active app; the table's HOME page is also a
       supported quick-settlement entry point.  Other apps and sub-pages stay
       isolated so PWR cannot start recording accidentally. */
    if (active) {
        auto *mahjong_app = dynamic_cast<esp_brookesia::apps::MahjongApp *>(active);
        if (!mahjong_app || !mahjong_app->is_home_page()) return;
    }

    /* Quick settlement: open Xiaozhi without touching the other applications. */
    systems::base::Context::AppEventData event{
        .id = xiaozhi::xiaozhi_app_id(),
        .type = systems::base::Context::AppEventType::START,
        .data = nullptr,
    };
    if (bsp_display_lock(100) == ESP_OK) {
        g_phone->sendAppEvent(&event);
        bsp_display_unlock();
    }
}

static void adjust_volume(int delta)
{
    const int before = mahjong::speaker_volume();
    mahjong::set_speaker_volume(before + delta);
    ESP_LOGI(TAG, "hardware volume: %d%% -> %d%%", before, mahjong::speaker_volume());
}

static void navigate_from_button(Manager::NavigateType type)
{
    if (!g_phone) return;
    if (bsp_display_lock(100) == ESP_OK) {
        g_phone->sendNavigateEvent(type);
        bsp_display_unlock();
    }
}

static void hardware_button_callback(void *arg, void *)
{
    auto button = static_cast<button_handle_t>(arg);
    auto event = iot_button_get_event(button);
    if (button == g_pwr_button) {
        if (event == BUTTON_PRESS_UP) {
            /* A newly powered board must release PWR before shutdown is armed. */
            g_pwr_shutdown_armed = true;
            ESP_LOGI(TAG, "PWR released: shutdown armed");
        } else if (event == BUTTON_LONG_PRESS_START && g_pwr_shutdown_armed) {
            ESP_LOGI(TAG, "PWR long press: power off (hold PWR to start again)");
            g_pwr_shutdown_armed = false;
            /* GPIO2 (BAT_EN) releases the hardware power latch. */
            bsp_display_backlight_off();
            gpio_set_level(GPIO_NUM_2, 0);
        } else if (event == BUTTON_DOUBLE_CLICK) {
            static int previous_brightness = 85;
            if (!g_pwr_dimmed) {
                previous_brightness = mahjong::display_brightness();
                bsp_display_brightness_set(0);
                g_pwr_dimmed = true;
            } else {
                bsp_display_brightness_set(previous_brightness > 0 ? previous_brightness : 80);
                g_pwr_dimmed = false;
            }
            ESP_LOGI(TAG, "PWR double press: brightness %s", g_pwr_dimmed ? "off" : "on");
        } else if (event == BUTTON_SINGLE_CLICK) {
            handle_pwr_single_click();
        }
    } else if (button == g_boot_button) {
        if (event == BUTTON_SINGLE_CLICK) navigate_from_button(Manager::NavigateType::BACK);
        else if (event == BUTTON_DOUBLE_CLICK) navigate_from_button(Manager::NavigateType::HOME);
        else if (event == BUTTON_LONG_PRESS_START || event == BUTTON_LONG_PRESS_HOLD) adjust_volume(-5);
    } else if (button == g_key_button) {
        if (event == BUTTON_SINGLE_CLICK) {
            navigate_from_button(Manager::NavigateType::RECENTS_SCREEN);
        } else if (event == BUTTON_LONG_PRESS_START || event == BUTTON_LONG_PRESS_HOLD) {
            adjust_volume(+5);
        }
    }
}

static void hardware_buttons_init(void)
{
    button_config_t config = {};
    button_gpio_config_t gpio = {.gpio_num = GPIO_NUM_4, .active_level = 0, .enable_power_save = true};
    ESP_ERROR_CHECK(iot_button_new_gpio_device(&config, &gpio, &g_key_button));
    gpio.gpio_num = GPIO_NUM_0;
    ESP_ERROR_CHECK(iot_button_new_gpio_device(&config, &gpio, &g_boot_button));
    gpio.gpio_num = GPIO_NUM_5;
    ESP_ERROR_CHECK(iot_button_new_gpio_device(&config, &gpio, &g_pwr_button));
    /* See the boot-time PWR comment above. */
    g_pwr_shutdown_armed = gpio_get_level(GPIO_NUM_5) != 0;
    ESP_ERROR_CHECK(iot_button_register_cb(g_key_button, BUTTON_SINGLE_CLICK, nullptr, hardware_button_callback, nullptr));
    ESP_ERROR_CHECK(iot_button_register_cb(g_key_button, BUTTON_LONG_PRESS_START, nullptr, hardware_button_callback, nullptr));
    ESP_ERROR_CHECK(iot_button_register_cb(g_key_button, BUTTON_LONG_PRESS_HOLD, nullptr, hardware_button_callback, nullptr));
    ESP_ERROR_CHECK(iot_button_register_cb(g_boot_button, BUTTON_SINGLE_CLICK, nullptr, hardware_button_callback, nullptr));
    ESP_ERROR_CHECK(iot_button_register_cb(g_boot_button, BUTTON_DOUBLE_CLICK, nullptr, hardware_button_callback, nullptr));
    ESP_ERROR_CHECK(iot_button_register_cb(g_boot_button, BUTTON_LONG_PRESS_START, nullptr, hardware_button_callback, nullptr));
    ESP_ERROR_CHECK(iot_button_register_cb(g_boot_button, BUTTON_LONG_PRESS_HOLD, nullptr, hardware_button_callback, nullptr));
    ESP_ERROR_CHECK(iot_button_register_cb(g_pwr_button, BUTTON_PRESS_UP, nullptr, hardware_button_callback, nullptr));
    ESP_ERROR_CHECK(iot_button_register_cb(g_pwr_button, BUTTON_SINGLE_CLICK, nullptr, hardware_button_callback, nullptr));
    ESP_ERROR_CHECK(iot_button_register_cb(g_pwr_button, BUTTON_DOUBLE_CLICK, nullptr, hardware_button_callback, nullptr));
    ESP_ERROR_CHECK(iot_button_register_cb(g_pwr_button, BUTTON_LONG_PRESS_START, nullptr, hardware_button_callback, nullptr));
    ESP_LOGI(TAG, "Hardware buttons ready: KEY_PLUS=GPIO4 KEY_MINUS/BOOT=GPIO0 PWR=GPIO5 shutdown_armed=%d", g_pwr_shutdown_armed);
}

static void initialize_sntp_and_sync(void)
{
    esp_sntp_config_t config = ESP_NETIF_SNTP_DEFAULT_CONFIG("pool.ntp.org");
    esp_netif_sntp_init(&config); 

    if (esp_netif_sntp_sync_wait(pdMS_TO_TICKS(10000)) != ESP_OK) {
        printf("Failed to update system time within 10s timeout\n");
    } else {
        setenv("TZ", "CST-8", 1);
        tzset(); 
        printf("Timezone set to China Standard Time.\n");
    }
}

static void power_init(void)
{
    gpio_config_t io_conf = {};
    io_conf.intr_type = GPIO_INTR_DISABLE;
    io_conf.mode = GPIO_MODE_OUTPUT;
    io_conf.pin_bit_mask = (1ULL << GPIO_NUM_2);
    io_conf.pull_down_en = GPIO_PULLDOWN_DISABLE;
    io_conf.pull_up_en = GPIO_PULLUP_DISABLE;
    gpio_config(&io_conf);
    /*power on*/
    gpio_set_level(GPIO_NUM_2, 1);
}


extern "C" void app_main(void)
{
    power_init();

    esp_err_t ret = nvs_flash_init();
    // Never erase the shared system NVS as an application recovery strategy.
    ESP_ERROR_CHECK(ret);
    ESP_ERROR_CHECK(mahjong::services_start() ? ESP_OK : ESP_ERR_NO_MEM);
    ESP_ERROR_CHECK(xiaozhi::start_service() ? ESP_OK : ESP_ERR_NO_MEM);

    xSemaphore = xSemaphoreCreateBinary();
    //bsp_io_expander_init();
    ESP_UTILS_LOGI("Display ESP-Brookesia phone demo");
    lv_display_t *disp = bsp_display_start();
    lv_indev_t *tp = bsp_display_get_input_dev();
    ESP_UTILS_CHECK_ERROR_EXIT(bsp_display_backlight_on(), "Turn on display backlight failed");
    ESP_ERROR_CHECK(bsp_display_brightness_set(mahjong::display_brightness()));
    bsp_sdcard_mount();
    hardware_buttons_init();
    if(!utilities::start()) ESP_LOGE(TAG,"Utility worker unavailable; desktop and Settings will remain usable");
    // bsp_display_lock(-1);
    // lv_demo_stress();
    // bsp_display_unlock();
    /* Configure GUI lock */
    LvLock::registerCallbacks([](int timeout_ms) {
        esp_err_t ret = bsp_display_lock(timeout_ms);
        ESP_UTILS_CHECK_FALSE_RETURN(ret == ESP_OK, false, "Lock failed (timeout_ms: %d)", timeout_ms);

        return true;
    }, []() {
        bsp_display_unlock();
        return true;
    });

    /* Create a phone object */
    ESP_LOGI(TAG, "Create phone object");
    systems::phone::Phone *phone = new systems::phone::Phone(disp);
    g_phone = phone;
    phone->setTouchDevice(tp);
    
    Stylesheet *stylesheet = new systems::phone::Stylesheet(STYLESHEET_240_240_DARK);
    ESP_UTILS_CHECK_NULL_EXIT(stylesheet, "Create stylesheet failed");

    ESP_UTILS_LOGI("Using stylesheet (%s)", stylesheet->core.name);
    ESP_UTILS_CHECK_FALSE_EXIT(phone->addStylesheet(stylesheet), "Add stylesheet failed");
    ESP_UTILS_CHECK_FALSE_EXIT(phone->activateStylesheet(stylesheet), "Activate stylesheet failed");
    delete stylesheet;

    {
        // When operating on non-GUI tasks, should acquire a lock before operating on LVGL
        LvLockGuard gui_guard;

        /* Begin the phone */
        ESP_UTILS_CHECK_FALSE_EXIT(phone->begin(), "Begin failed");
        // assert(phone->getDisplay().showContainerBorder() && "Show container border failed");

        /* Init and install apps from registry */
        std::vector<systems::base::Manager::RegistryAppInfo> inited_apps;
        ESP_UTILS_CHECK_FALSE_EXIT(phone->initAppFromRegistry(inited_apps), "Init app registry failed");
        ESP_UTILS_CHECK_FALSE_EXIT(phone->installAppFromRegistry(inited_apps), "Install app registry failed");

        ESP_UTILS_CHECK_FALSE_EXIT(phone->installApp(new SettingsApp())>=0,"Install Settings failed");

        // Install all applications into the same multi-app desktop.
        auto mahjong_app = new esp_brookesia::apps::MahjongApp();
        int mahjong_id=phone->installApp(mahjong_app);
        ESP_UTILS_CHECK_FALSE_EXIT(mahjong_id >= 0, "Install Mahjong failed");
        int xiaozhi_id=phone->installApp(new esp_brookesia::apps::XiaozhiApp());
        ESP_UTILS_CHECK_FALSE_EXIT(xiaozhi_id >= 0, "Install Xiaozhi failed");
        xiaozhi::set_app_ids(mahjong_id,xiaozhi_id);
        for(auto kind:{utilities::Kind::PHOTOS,utilities::Kind::MUSIC,utilities::Kind::GRAVITY,utilities::Kind::SPECTRUM}) {
            ESP_UTILS_CHECK_FALSE_EXIT(phone->installApp(new UtilityApp(kind))>=0,"Install utility failed");
        }
        auto squareline=esp_brookesia::apps::SquarelineDemo::requestInstance();
        ESP_UTILS_CHECK_FALSE_EXIT(phone->installApp(squareline)>=0,"Install Squareline failed");
        ESP_LOGI(TAG,"Desktop apps: Settings, Mahjong, Xiaozhi, Photos, Music, Gravity, Spectrum, Squareline");

        /* Create a timer to update the clock */
        lv_timer_create([](lv_timer_t *t) {
            time_t now;
            struct tm timeinfo;
            Phone *phone = (Phone *)t->user_data;


            ESP_UTILS_CHECK_NULL_EXIT(phone, "Invalid phone");

            time(&now);
            localtime_r(&now, &timeinfo);

            ESP_UTILS_CHECK_FALSE_EXIT(
                phone->getDisplay().getStatusBar()->setClock(timeinfo.tm_hour, timeinfo.tm_min),
                "Refresh status bar failed"
            );
            
            wifi_ap_record_t ap_info;
            if(esp_wifi_sta_get_ap_info(&ap_info) == ESP_OK)
            {
                phone->getDisplay().getStatusBar()->setWifiIconState(2);
            }
            else
            {
                phone->getDisplay().getStatusBar()->setWifiIconState(0);
            }
        }, 1000, phone);
    }

    if constexpr (EXAMPLE_SHOW_MEM_INFO) {
        esp_utils::thread_config_guard thread_config({
            .name = "mem_info",
            .stack_size = 4096,
        });
        boost::thread([ = ]() {
            char buffer[128];    /* Make sure buffer is enough for `sprintf` */
            size_t internal_free = 0;
            size_t internal_total = 0;
            size_t external_free = 0;
            size_t external_total = 0;

            while (1) 
            {
                if (xSemaphoreTake(xSemaphore, 0) == pdTRUE) {
                    printf("Receiver: Semaphore obtained!\n");
                    initialize_sntp_and_sync();
                }

                internal_free = heap_caps_get_free_size(MALLOC_CAP_INTERNAL);
                internal_total = heap_caps_get_total_size(MALLOC_CAP_INTERNAL);
                external_free = heap_caps_get_free_size(MALLOC_CAP_SPIRAM);
                external_total = heap_caps_get_total_size(MALLOC_CAP_SPIRAM);
                sprintf(buffer,
                        "\t           Biggest /     Free /    Total\n"
                        "\t  SRAM : [%8d / %8d / %8d]\n"
                        "\t PSRAM : [%8d / %8d / %8d]",
                        heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL), internal_free, internal_total,
                        heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM), external_free, external_total);
                //ESP_UTILS_LOGI("\n%s", buffer);
                
                {
                    LvLockGuard gui_guard;
                    ESP_UTILS_CHECK_FALSE_EXIT(
                        phone->getDisplay().getRecentsScreen()->setMemoryLabel(
                            internal_free / 1024, internal_total / 1024, external_free / 1024, external_total / 1024
                        ), "Set memory label failed"
                    );
                }

                boost::this_thread::sleep_for(boost::chrono::seconds(2));
            }
        }).detach();
    }

}


