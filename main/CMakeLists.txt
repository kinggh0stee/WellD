idf_component_register(
    SRCS "main.c" "settings.c" "status_led.c"
    INCLUDE_DIRS "."
    REQUIRES sensor zigbee welld_core nvs_flash driver esp_timer app_update
)
