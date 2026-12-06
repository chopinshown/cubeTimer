#pragma once

#include <stdint.h>
#include "esp_err.h"

esp_err_t solve_ble_start(void);
void solve_ble_publish(uint32_t milliseconds);
