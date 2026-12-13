file(GLOB_RECURSE MAIN_SRCS ./*.cpp ./*.c)
idf_component_register(SRCS ${MAIN_SRCS} INCLUDE_DIRS "."
    REQUIRES brookesia_core brookesia_app_squareline_demo brookesia_app_mahjong esp32_s3_touch_lcd_1_54
    esp_wifi esp_netif nvs_flash app_update button)
target_compile_options(${COMPONENT_LIB} PRIVATE -Wno-missing-field-initializers)
