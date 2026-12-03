#ifndef LUMEN_POWER_BUTTON_H
#define LUMEN_POWER_BUTTON_H
#include "power_state.h"
#include <stdint.h>

enum { POWER_HOLD_MS=900, POWER_RELEASE_SETTLE_MS=1400, POWER_MAX_GUARD_MS=6000, POWER_WAKE_RETRY_MS=400 };
typedef enum { POWER_KEY_NONE, POWER_KEY_DOWN, POWER_KEY_SHORT_UP,
               POWER_KEY_LONG, POWER_KEY_LONG_UP } PowerKeyAction;
typedef struct {
    int active, held, interrupted, pending_sleep, wake_requested;
    int64_t began, sleep_guard_until, wake_at;
} PowerButton;

static inline PowerKeyAction power_button_tick(PowerButton *button,int64_t now) {
    if(!button->active || button->held || now-button->began<POWER_HOLD_MS)return POWER_KEY_NONE;
    button->held=1;
    button->sleep_guard_until=now+POWER_MAX_GUARD_MS;
    return POWER_KEY_LONG;
}
static inline PowerKeyAction power_button_key(PowerButton *button,int value,int64_t at,int64_t now) {
    if(value==1) {
        if(button->active)return POWER_KEY_NONE;
        button->active=1;
        button->held=0;
        button->began=at;
        button->sleep_guard_until=0;
        button->wake_requested=0;
        return POWER_KEY_DOWN;
    }
    if(value!=0 || !button->active)return POWER_KEY_NONE;
    button->active=0;
    /* If processing stalled, a genuinely long queued down/up pair still
       opens the menu. A release timestamp before the threshold stays short. */
    if(!button->held && at-button->began>=POWER_HOLD_MS) {
        button->held=1;
        button->sleep_guard_until=now+POWER_RELEASE_SETTLE_MS;
        return POWER_KEY_LONG;
    }
    if(!button->held)return POWER_KEY_SHORT_UP;
    button->sleep_guard_until=now+POWER_RELEASE_SETTLE_MS;
    return POWER_KEY_LONG_UP;
}
static inline void power_button_lost(PowerButton *button) {
    /* The next release after SYN_DROPPED cannot be classified as short. */
    button->active=button->held=0;
}
/* An explicit Lock action must not be mistaken for firmware fallout
   from the same press that opened the power menu. */
static inline void power_button_request_sleep(PowerButton *button) {
    *button=(PowerButton){0};
}
static inline PowerState power_button_observe(PowerButton *button,PowerState observed,int64_t now,int *wake) {
    *wake=0;
    if(observed==POWER_AWAKE) {
        button->interrupted=button->pending_sleep=0;
        return POWER_AWAKE;
    }
    if(observed==POWER_ASLEEP && button->active && !button->held) {
        button->interrupted=button->pending_sleep=1;
        return POWER_UNKNOWN;
    }
    if(now<button->sleep_guard_until && (observed==POWER_ASLEEP || button->pending_sleep)) {
        button->interrupted=button->pending_sleep=1;
        /* goingToScreenSaver may precede the point where wakeUp has an
           effect. At most one delayed retry, not one wake per duplicate. */
        if(!button->wake_requested || (button->wake_requested==1 &&
           now-button->wake_at>=POWER_WAKE_RETRY_MS && observed==POWER_ASLEEP)) {
            button->wake_requested++;
            button->wake_at=now;
            *wake=1;
        }
        return POWER_UNKNOWN;
    }
    if(!(button->active && !button->held) && now>=button->sleep_guard_until &&
       (observed==POWER_ASLEEP || button->pending_sleep)) {
        button->interrupted=button->pending_sleep=button->wake_requested=0;
        return POWER_ASLEEP;
    }
    return observed;
}
#endif
