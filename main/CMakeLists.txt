idf_component_register(SRCS "main.c" "solve_timer.c" "display.c" "ble.c" "history.c" "network.c"
                       EMBED_TXTFILES "index.html"
                       PRIV_REQUIRES esp_driver_touch_sens esp_driver_i2c esp_timer bt nvs_flash
                                     esp_wifi esp_event esp_netif esp_http_server esp_app_format)
