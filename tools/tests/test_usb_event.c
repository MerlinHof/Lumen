/* Exercise the real Kindle signal dispatcher without touching a device. */
#include "../../lumen/system/device.c"
#include <assert.h>

static int event_text(FirmwareEventSource source,const char *text,Input *input) {
    int pair[2];
    assert(pipe(pair)==0);
    size_t bytes=strlen(text);
    assert(write(pair[1],text,bytes)==(ssize_t)bytes);
    close(pair[1]);
    *input=(Input){0};
    int dispatched=parse_event(pair[0],source,input);
    close(pair[0]);
    return dispatched;
}
int main(void) {
    Input input;
    status_cache.battery_valid=1;status_sample=123;
    assert(event_text(FIRMWARE_HAL,"usbPlugIn\n",&input));
    assert(input.kind==INPUT_STATUS && input.x==-1 && !status_cache.battery_valid && !status_sample);
    assert(!event_text(FIRMWARE_VOLUME,"userstoreIsLikelyToUnMount\n",&input));
    assert(event_text(FIRMWARE_POWER,"charging 1\n",&input) && input.kind==INPUT_STATUS);
    assert(event_text(FIRMWARE_HAL,"usbConfigured\nusbStateChanged 1\n",&input) &&
           input.kind==INPUT_STATUS);
    assert(event_text(FIRMWARE_HAL,"UsbMode 0\nusbPlugOut\n",&input) && input.kind==INPUT_STATUS);
    assert(!event_text(FIRMWARE_VOLUME,"driveModeStateChanged 0\ndriveModeStateChanged 3\n",&input));
    assert(!event_text(FIRMWARE_VOLUME,"driveModeStateChanged 12\n",&input));
    assert(!event_text(FIRMWARE_HAL,"notenteringUsbMs\nuserstoreUnAvailable\n",&input));
    assert(!event_text(FIRMWARE_VOLUME,"driveModeState",&input));
    assert(event_text(FIRMWARE_VOLUME,"Changed 2\r\n",&input) && input.kind==INPUT_USB);
    assert(event_text(FIRMWARE_VOLUME,"driveModeStateChanged 1\n",&input) && input.kind==INPUT_USB);
    assert(event_text(FIRMWARE_VOLUME,"userstoreUnAvailable\n",&input) && input.kind==INPUT_USB);
    assert(event_text(FIRMWARE_HAL,"enteringUsbMs\n",&input) && input.kind==INPUT_USB);
    puts("PASS Kindle USB dispatcher: power and enumeration refresh; explicit volume export exits.");
}
