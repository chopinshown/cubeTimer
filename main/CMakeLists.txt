idf_build_get_property(python PYTHON)
execute_process(COMMAND "${python}" "${CMAKE_CURRENT_LIST_DIR}/../tools/ota.py" init-key
                COMMAND_ERROR_IS_FATAL ANY)
idf_component_register(SRCS "main.c" "solve_timer.c" "display.c" "ble.c" "history.c" "network.c" "ota.c"
                       EMBED_TXTFILES "index.html"
                       EMBED_FILES "ota.key"
                       PRIV_REQUIRES esp_driver_touch_sens esp_driver_i2c esp_timer bt nvs_flash
                                     esp_wifi esp_event esp_netif esp_http_server esp_app_format
                                     app_update bootloader_support mbedtls lwip)
