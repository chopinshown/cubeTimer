#pragma once

#include <stdint.h>

enum { PAD_LEFT = 1, PAD_RIGHT = 2, PAD_BOTH = PAD_LEFT | PAD_RIGHT };

typedef enum {
    TIMER_IDLE,
    TIMER_HOLDING,
    TIMER_READY,
    TIMER_RUNNING,
    TIMER_STOPPED,
} timer_state_t;

typedef struct {
    timer_state_t state;
    int64_t hold_since_us;
    int64_t start_us;
    int64_t elapsed_us;
} solve_timer_t;

void solve_timer_update(solve_timer_t *timer, uint8_t pads, int64_t now_us);
