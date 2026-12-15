#pragma once

#include <stdbool.h>
#include "esp_http_server.h"

esp_err_t ota_http_upload(httpd_req_t *request);
esp_err_t ota_socket_start(void);
void ota_boot_check(bool healthy);
bool ota_allow_timing(bool idle);
