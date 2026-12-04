#ifndef LUMEN_USB_EVENT_H
#define LUMEN_USB_EVENT_H
#include <string.h>

typedef enum { FIRMWARE_POWER, FIRMWARE_HAL, FIRMWARE_VOLUME, FIRMWARE_EVENT_COUNT } FirmwareEventSource;
typedef enum { USB_EVENT_NONE, USB_EVENT_TELEMETRY, USB_EVENT_STORAGE } UsbEvent;
static inline int firmware_event_named(const char *line,size_t length,const char *name) {
    return strlen(name)==length && !memcmp(line,name,length);
}
/* Cable/charger and enumeration signals can precede a decision about data
 * export. Only an explicit USBMS entry or volumd handoff permits an exit. */
static inline UsbEvent firmware_usb_event(FirmwareEventSource source,const char *line) {
    line+=strspn(line," \t");
    size_t length=strcspn(line," \t\r\n");
    if(source==FIRMWARE_VOLUME) {
        if(firmware_event_named(line,length,"userstoreUnAvailable"))return USB_EVENT_STORAGE;
        if(firmware_event_named(line,length,"driveModeStateChanged")) {
            const char *state=line+length;
            state+=strspn(state," \t");
            /* 2 = STARTING (flush early), 1 = ON (explicit fallback). */
            if((*state=='1' || *state=='2') && !state[1+strspn(state+1," \t\r\n")])
                return USB_EVENT_STORAGE;
        }
        return USB_EVENT_NONE;
    }
    if(source==FIRMWARE_HAL && firmware_event_named(line,length,"enteringUsbMs"))
        return USB_EVENT_STORAGE;
    static const char *const telemetry[]={
        "usbPlugIn","usbPlugOut","usbUnplug","usbConfigured","usbUnconfigured",
        "usbStateChanged","UsbMode","charging","notCharging","fullyCharged",
        "batteryCharging","batteryNotCharging"
    };
    for(unsigned i=0;i<sizeof(telemetry)/sizeof(*telemetry);i++)
        if(firmware_event_named(line,length,telemetry[i]))return USB_EVENT_TELEMETRY;
    return USB_EVENT_NONE;
}
#endif
