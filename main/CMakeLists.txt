idf_component_register(SRCS "main.c" "solve_timer.c" "display.c" "ble.c"
                       PRIV_REQUIRES esp_driver_touch_sens esp_driver_i2c esp_timer bt nvs_flash)
