#ifndef LUMEN_DEVICE_H
#define LUMEN_DEVICE_H
#include "../../tools/sdk/lumen_input.h"
int device_init(void);
int device_emulated(void);
void device_close(void);
int device_wait(Input *input);
int device_input_pending(void);
int device_refresh_busy(void);
void device_present_async(const unsigned char *pixels,int full);
void device_present(const unsigned char *pixels, int full, int interval);
void device_status(char *battery, int cap, char *wifi, int nc);
void device_wifi_status_hint(int connected);
int device_charging(void);
int device_battery_reading(int *level,int *charging);
void device_activity(void);
int device_wake(void);
void device_request_sleep(void);
int device_system_power(int restart);
void device_poll_interval(int ms);
int device_wifi(int enabled);
typedef struct { int brightness,bluetooth; } DeviceCapabilities;
/* A negative value means that no usable control backend was detected. */
DeviceCapabilities device_capabilities(void);
int device_brightness(int percent);
int device_bluetooth(int enabled);
int device_bluetooth_remote(void);
int device_bluetooth_connection(void);
int device_bluetooth_connect(int connect);
void device_hold_awake(int enabled);
void device_finish_update(void);
int device_wifi_enabled(void);
void device_ip(char *out, int size);
#endif
