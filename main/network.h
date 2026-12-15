#pragma once

#include "esp_err.h"
#include "solve_timer.h"

esp_err_t network_start(void);
void network_timer_update(const solve_timer_t *timer, uint8_t pads);
