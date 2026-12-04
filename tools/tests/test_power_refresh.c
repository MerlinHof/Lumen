/* Exercise the native dispatcher and framebuffer guard without a real Kindle.
 * Suppress external LIPC/launcher commands; state transitions are real code. */
#define fork fixture_no_spawn
#include "../../lumen/system/device.c"
#undef fork
#include <assert.h>

pid_t fixture_no_spawn(void) { return -1; }
int virtual_device_wake(void) { return 1; }
int options[OPT_COUNT]={[OPT_INVERT]=1};

static unsigned char pixels[WIDTH*HEIGHT];

static int firmware_line(FirmwareEventSource source,const char *line,Input *input) {
    int fd[2];
    assert(pipe(fd)==0);
    size_t bytes=strlen(line);
    assert(write(fd[1],line,bytes)==(ssize_t)bytes);
    close(fd[1]);
    int dispatched=parse_event(fd[0],source,input);
    close(fd[0]);
    return dispatched;
}
static void restore_fixture(void) {
    viewport=(DisplayViewport){.panel_w=WIDTH,.panel_h=HEIGHT,.box={0,0,WIDTH,HEIGHT}};
    fb=pixels;stride=WIDTH;pixel_bytes=1;initialized=1;guarded_power_restore=0;
    for(int y=0;y<HEIGHT;y++)source_row[y]=y;
    memset(previous,255,sizeof(previous));
    previous[12345]=19;
    memcpy(pixels,previous,sizeof(pixels));
    power_state=POWER_AWAKE;
    probe_next=INT64_MAX;probe_until=0;
    power_button=(PowerButton){0};
}
static void held_release(void) {
    int64_t now=monotonic_ms();
    assert(power_button_key(&power_button,1,now-1100,now-1100)==POWER_KEY_DOWN);
    assert(power_button_tick(&power_button,now-100)==POWER_KEY_LONG);
    assert(power_button_key(&power_button,0,now,now)==POWER_KEY_LONG_UP);
}
static void guarded_sleep(Input *input) {
    held_release();
    assert(!firmware_line(FIRMWARE_POWER,"goingToScreenSaver 2\n",input));
    assert(!sync_power(input) && power_state==POWER_AWAKE && initialized);
}
int main(void) {
    Input input={0};
    restore_fixture();
    guarded_sleep(&input);
    assert(!firmware_line(FIRMWARE_POWER,"outOfScreenSaver 2\n",&input));
    assert(!sync_power(&input) && power_state==POWER_AWAKE && initialized);
    assert(framebuffer_matches_previous());
    int restore;
    assert(device_refresh_plan(previous,0,&restore).waveform==REFRESH_NONE && !restore);

    restore_fixture();
    guarded_sleep(&input);
    pixels[12345]=255; /* Simulate the firmware replacing a pixel. */
    assert(!firmware_line(FIRMWARE_POWER,"outOfScreenSaver 2\n",&input));
    assert(sync_power(&input) && input.kind==INPUT_WAKE && initialized);
    assert(device_refresh_plan(previous,1,&restore).waveform==REFRESH_GL16 && restore);
    assert(device_refresh_plan(previous,0,&restore).waveform==REFRESH_NONE && !restore);

    restore_fixture();
    assert(!firmware_line(FIRMWARE_POWER,"goingToScreenSaver 1\n",&input));
    assert(sync_power(&input) && input.kind==INPUT_SLEEP && power_state==POWER_ASLEEP);
    assert(!firmware_line(FIRMWARE_POWER,"outOfScreenSaver 1\n",&input));
    assert(sync_power(&input) && input.kind==INPUT_WAKE && !initialized);
    assert(device_refresh_plan(previous,1,&restore).waveform==REFRESH_CLEAR && !restore);
    assert(firmware_line(FIRMWARE_VOLUME,"driveModeStateChanged 2\n",&input) && input.kind==INPUT_USB);
    puts("PASS native firmware dispatcher: held release retains intact frame, restores overwritten frame, preserves real sleep/wake and USB handoff.");
}
