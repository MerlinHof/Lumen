#ifndef LUMEN_DEVICE_PREFERENCES_H
#define LUMEN_DEVICE_PREFERENCES_H

/* Maximum rows requested by the Settings app from wifi_list. */
enum { LUMEN_WIFI_PAGE_SIZE = 7 };

/* Public preference names. Keep the original order for Protocol 1 replies. */
#define LUMEN_DEVICE_PREFERENCES(X) \
    X("language", LANGUAGE) \
    X("keyboard_language", KEYBOARD_LANGUAGE) \
    X("invert", INVERT) \
    X("rounding", ROUNDING) \
    X("show_date", DATE) \
    X("show_clock", CLOCK) \
    X("show_wifi", WIFI) \
    X("show_battery", BATTERY) \
    X("battery_percent", BATTERY_PERCENT) \
    X("lock_mode", LOCK) \
    X("lock_time", LOCK_TIME) \
    X("lock_date", LOCK_DATE) \
    X("lock_hint", LOCK_HINT) \
    X("auto_time", AUTO_TIME) \
    X("time_zone", ZONE) \
    X("low_battery_warnings", LOW_BATTERY_WARNINGS) \
    X("status_weather", STATUS_WEATHER)

#endif
