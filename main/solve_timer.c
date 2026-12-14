#include "solve_timer.h"

#define ARM_HOLD_US 550000

void solve_timer_update(solve_timer_t *timer, uint8_t pads, int64_t now_us)
{
    switch (timer->state) {
    case TIMER_IDLE:
        if (pads == PAD_BOTH) {
            timer->hold_since_us = now_us;
            timer->state = TIMER_HOLDING;
        }
        break;
    case TIMER_STOPPED:
        // Require a full release before accepting the next arming gesture.
        if (pads == 0) {
            timer->state = TIMER_IDLE;
        }
        break;
    case TIMER_HOLDING:
        if (pads != PAD_BOTH) {
            timer->state = TIMER_IDLE;
        } else if (now_us - timer->hold_since_us >= ARM_HOLD_US) {
            timer->state = TIMER_READY;
        }
        break;
    case TIMER_READY:
        if (pads == 0) {
            timer->start_us = now_us;
            timer->elapsed_us = 0;
            timer->state = TIMER_RUNNING;
        }
        break;
    case TIMER_RUNNING:
        timer->elapsed_us = now_us - timer->start_us;
        if ((pads & PAD_BOTH) != 0) {
            timer->state = TIMER_STOPPED;
        }
        break;
    }
}
