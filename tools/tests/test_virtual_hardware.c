#define _POSIX_C_SOURCE 200809L
#include "../../lumen/system/device.h"
#include "../../lumen/system/network.h"
#include <assert.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
int main(void) {
    char fd[24],ssid[128],battery[8],wifi[16];
    int display=open("/dev/null",O_WRONLY);
    assert(display>2);
    snprintf(fd,sizeof(fd),"%d",display);
    assert(setenv("LUMEN_EMULATOR_DISPLAY_FD",fd,1)==0 && device_init() && device_emulated());
    assert(device_capabilities().brightness==20 && device_capabilities().bluetooth==1);
    assert(network_scan() && network_results() && wifi_count>=3);
    assert(wifi_networks[0].saved && !strcmp("LUMEN Test Wi-Fi",wifi_networks[0].ssid));
    assert(network_status(ssid,sizeof(ssid))==1 && !strcmp(ssid,wifi_networks[0].ssid));
    device_status(battery,sizeof(battery),wifi,sizeof(wifi));
    assert(!strcmp(wifi,"WLAN") && device_wifi(0));
    assert(network_status(ssid,sizeof(ssid))==0 && !*ssid && !network_results());
    device_status(battery,sizeof(battery),wifi,sizeof(wifi));
    assert(!strcmp(wifi,"Offline") && device_wifi(1));
    assert(network_status(ssid,sizeof(ssid))==1 && !strcmp(ssid,"LUMEN Test Wi-Fi"));
    assert(network_results() && !network_connect(2,"short"));
    assert(network_connect(1,"") && network_results());
    assert(!strcmp(wifi_networks[0].ssid,"Reading Room") && wifi_networks[0].saved);
    assert(network_forget(0) && network_status(ssid,sizeof(ssid))==0);
    assert(device_brightness(33) && device_capabilities().brightness==33);
    assert(device_bluetooth(0) && device_capabilities().bluetooth==0);
    device_close();
    puts("PASS virtual Kindle: 20% front light, Bluetooth, joined test Wi-Fi, radio toggle and simulated join/forget.");
}
