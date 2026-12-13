idf_component_register(SRCS "mahjong_app.cpp" "mahjong_services.cpp" "wireless_riichi.cpp" "network_portal.cpp" "xiaozhi_app.cpp" "xiaozhi_service.cpp" "voice_followup.c" "mahjong_font.c" "mahjong_icon.c" "desktop_apps.cpp" "utility_service.cpp" "utility_dsp.c" "riichi_music.c" "desktop_icons.c"
    INCLUDE_DIRS "include"
    EMBED_FILES "assets/riichi_zh.pcm"
    PRIV_REQUIRES esp_app_format
    REQUIRES brookesia_core mahjong_core riichi_radio esp32_s3_touch_lcd_1_54 esp_wifi esp_event esp_netif esp_http_server nvs_flash json mbedtls esp_driver_i2s esp_codec_dev esp_xiaozhi esp_audio_codec mcp-c-sdk esp_adc esp_new_jpeg)
target_compile_options(${COMPONENT_LIB} PRIVATE -Wno-missing-field-initializers)
