idf_component_register(SRCS "atom_riichi.c" INCLUDE_DIRS "."
    REQUIRES riichi_radio esp_wifi esp_event esp_netif nvs_flash esp_driver_gpio esp_driver_rmt esp_timer)
