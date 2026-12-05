/* Exercise Settings → overlay → Weather service → native status tap. */
#define _GNU_SOURCE
#include "../../lumen/system/ui/ui.c"
#include <assert.h>

static void pump(void) {
    for(int i=0;i<30;i++) {
        usleep(3000);package_ui_poll();status_overlay_poll();
        app_system_query_poll();
    }
    ui_draw();
}
static void tap_status_test(int x,int y) {
    Input down={.kind=INPUT_DOWN,.x=x,.y=y},tap={.kind=INPUT_TAP,.x=x,.y=y};
    ui_input(&down);ui_input(&tap);pump();
}
static void component(const char *id) {
    for(int i=0;i<package_component_count;i++)
        if(!strcmp(id,package_components[i].id)) {
            PackageComponent c=package_components[i];
            tap_status_test(c.left+c.width/2,c.top+c.height/2);
            return;
        }
    fprintf(stderr,"Missing Appearance control: %s\n",id);
    assert(0);
}
static OverlayBounds weather_bounds(void) {
    for(int i=0;i<status_action_count;i++)
        if(!strcmp(status_actions[i].app,"lumen.weather"))return status_actions[i].bounds;
    return (OverlayBounds){0};
}
static int requests_observed(const char *trace,int prague) {
    FILE *in=fopen(trace,"r");
    if(!in)return 0;
    int count=0;char line[2048];
    while(fgets(line,sizeof(line),in))if(!prague || strstr(line,"name=Prague"))count++;
    fclose(in);return count;
}
int main(int argc,char **argv) {
    assert(argc==2);
    char path[2048],books[2048],city[2048],trace[2048],fdtext[24],weather_data[2048];
    snprintf(path,sizeof(path),"%s/data",argv[1]);snprintf(books,sizeof(books),"%s/books",argv[1]);
    snprintf(weather_data,sizeof(weather_data),"%s/appdata/lumen.weather",argv[1]);
    snprintf(city,sizeof(city),"%s/city.txt",weather_data);
    snprintf(trace,sizeof(trace),"%s/requests",argv[1]);
    assert(!mkdir(path,0700) && !mkdir(books,0700) && package_mkdirs(weather_data));
    assert(atomic_write(city,"Prague",6));
    data_root=path;library_root=books;
    int fd=open("/dev/null",O_WRONLY);assert(fd>2);
    snprintf(fdtext,sizeof(fdtext),"%d",fd);assert(!setenv("LUMEN_EMULATOR_DISPLAY_FD",fdtext,1));
    assert(device_init() && engine_init());
    library_scan();ui_init();options[OPT_LANGUAGE]=1;
    assert(activate_app(startup_app()) && app_process_open(active_app()));pump();
    assert(!options[OPT_STATUS_WEATHER] && !weather_bounds().w && !requests_observed(trace,0));

    AppId settings_id=app_package_find("lumen.settings"),weather_id=app_package_find("lumen.weather");
    assert(app_send(&(AppIntent){.app=settings_id,.kind=INTENT_OPEN}));pump();
    component("appearance");tap_status_test(300,152);
    assert(strstr(app_process_frame(),"Show weather"));
    options[OPT_BATTERY]=options[OPT_BATTERY_PERCENT]=options[OPT_WIFI]=options[OPT_CLOCK]=options[OPT_DATE]=1;
    component("status_weather");
    for(int i=0;i<30 && !weather_bounds().w;i++)pump();
    OverlayBounds weather=weather_bounds();
    assert(options[OPT_STATUS_WEATHER] && weather.w>=54 && weather.x>=330);
    assert(app_system_query_fd()<0 && active_app()==settings_id && app_process_owner()==(int)settings_id);
    assert(requests_observed(trace,0)==2 && requests_observed(trace,1)==1);
    const char *bar=app_overlay_frame(app_provider_overlay_slot(PROVIDER_STATUS));
    assert(strstr(bar,"-4 °C"));
    char icon[40];snprintf(icon,sizeof(icon),"\"icon\":%d",IC_WEATHER_SNOW);
    assert(strstr(bar,icon));
    Json json;JsonToken tokens[3000];
    assert(json_parse(&json,bar,tokens,3000));
    int entries=json_get(&json,0,"ui"),text_x=-1,icon_x=-1;
    for(int i=0;;i++) {
        int entry=json_at(&json,entries,i);
        if(entry<0)break;
        char value[24];
        json_string(&json,json_get(&json,entry,"text"),value,sizeof(value));
        if(!strcmp(value,"-4 °C")) {
            assert(package_value(&json,entry,"black")==1);
            text_x=package_position(&json,entry,"x",WIDTH,1);
        }
        if(package_value(&json,entry,"icon")==IC_WEATHER_SNOW)
            icon_x=package_position(&json,entry,"x",WIDTH,1);
    }
    assert(text_x>=weather.x && icon_x>text_x);
    int darkest=255;
    for(int y=15;y<42;y++)for(int x=text_x;x<icon_x-1;x++)
        if(ui_pixels[y*WIDTH+x]<darkest)darkest=ui_pixels[y*WIDTH+x];
    assert(darkest<UI_SECONDARY_INK);
    const char *preview=getenv("LUMEN_TEST_STATUS_PREVIEW");
    if(preview) {
        FILE *image=fopen(preview,"wb");assert(image);
        fputs("P5\n600 56\n255\n",image);
        assert(fwrite(ui_pixels,1,WIDTH*STATUS_HEIGHT,image)==WIDTH*STATUS_HEIGHT);
        assert(!fclose(image));
    }
    for(int i=0;i<status_action_count;i++) {
        OverlayAction *a=&status_actions[i];
        if(!strcmp(a->app,"lumen.weather"))continue;
        assert(weather.x+weather.w<=a->bounds.x || a->bounds.x+a->bounds.w<=weather.x);
    }
    for(int i=0;i<3;i++)pump();
    assert(requests_observed(trace,0)==2);
    tap_status_test(weather.x+6,25);
    assert(active_app()==weather_id && app_process_owner()==(int)weather_id);
    assert(strstr(app_process_frame(),"Prague"));
    tap_status_test(20,25);
    assert(active_app()==settings_id);
    for(int i=0;i<20 && !weather_bounds().w;i++)pump();
    assert(weather_bounds().w && requests_observed(trace,0)==2);
    component("status_weather");pump();
    assert(!options[OPT_STATUS_WEATHER] && !weather_bounds().w && requests_observed(trace,0)==2);
    ui_close();device_close();engine_shutdown();
    puts("PASS status Weather native integration: off by default, selected city, generic background IPC, non-overlapping icon tap, cache and disable.");
}
