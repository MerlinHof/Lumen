/* Public documentation previews use the virtual Kindle and public demo books. */
#define _GNU_SOURCE
#include "../../lumen/system/ui/ui.c"
#include <assert.h>
static void picture(const char *name) {
    notification_dismiss();
    if(app_package_installed(active_app())) {
        app_process_open(active_app());
        for(int i=0;i<20;i++){usleep(5000);package_ui_poll();}
    }
    ui_draw();
    /* The status bar is a separate app. Give its response time to arrive
       before taking the first frame of a freshly opened page. */
    usleep(30000);
    ui_draw();
    char path[256];
    snprintf(path, sizeof(path), "build/gallery/%s.pgm", name);
    FILE *f = fopen(path, "wb");
    assert(f);
    fprintf(f, "P5\n600 800\n255\n");
    fwrite(ui_pixels, 1, sizeof(ui_pixels), f);
    fclose(f);
}
int main(void) {
    library_root = "build/gallery/books";
    data_root = "build/gallery/data";
    int display=open("/dev/null",O_WRONLY);
    assert(display>STDERR_FILENO);
    char display_fd[24];
    snprintf(display_fd,sizeof(display_fd),"%d",display);
    assert(setenv("LUMEN_EMULATOR_DISPLAY_FD",display_fd,1)==0 && device_init());
    DeviceCapabilities caps=device_capabilities();
    char ssid[128];
    assert(caps.brightness==20 && caps.bluetooth==1);
    assert(network_status(ssid,sizeof(ssid))==1 && !strcmp(ssid,"LUMEN Test Wi-Fi"));
    assert(engine_init());
    library_scan();
    assert(library_count==12);
    int demo_book=-1;
    for(int i=0;i<library_count;i++)
        if(!strcmp(library[i].title,"Pride and Prejudice"))demo_book=i;
    assert(demo_book>=0);
    ui_init();
    options[OPT_LANGUAGE] = 1;
    options[OPT_KEYBOARD_LANGUAGE] = 1;
    library[demo_book].lastread=time(NULL);
    library[demo_book].page=14;
    library[demo_book].total=32;
    library_save_book(&library[demo_book]);
    activate_app(app_package_find("lumen.library"));
    picture("library");
    assert(app_process_send("{\"event\":\"page\",\"page\":1}"));
    picture("library-more");
    assert(package_pager.page==1);
    activate_app(app_package_find("lumen.home"));
    assert(ui_prepare_home());
    assert(app_process_send("{\"event\":\"page\",\"page\":0}"));
    picture("home");
    assert(package_pager.page==0);
    assert(status_sheet_toggle("lumen.quick-actions"));
    int slot=package_overlay_front(0);
    assert(slot>=0);
    int process=package_overlays[slot].process;
    for(int i=0;i<200 && !*app_overlay_frame(process);i++){usleep(3000);package_overlay_poll(process);}
    assert(strstr(app_overlay_frame(process),"brightness-wide"));
    assert(device_capabilities().brightness==20 && device_capabilities().bluetooth==1);
    assert(!strcmp(status_ui.wifi,"WLAN"));
    picture("control-center");
    assert(status_sheet_toggle("lumen.quick-actions"));
    app_process_send("{\"event\":\"page\",\"page\":1}");
    picture("apps");
    activate_app(app_package_find("lumen.calculator"));
    app_process_open(app_package_find("lumen.calculator"));
    app_process_send("{\"event\":\"component\",\"id\":\"settings\",\"gesture\":\"clicked\"}");
    app_process_send("{\"event\":\"select\",\"action\":1,\"value\":1}");
    app_process_send("{\"event\":\"back\"}");
    app_process_send("{\"event\":\"text\",\"action\":80,\"text\":\"sin(pi/3)^2+sqrt(5^2+3^2)\"}");
    app_process_send("{\"event\":\"component\",\"id\":\"equals\",\"gesture\":\"clicked\"}");
    for(int i=0;i<30;i++){usleep(5000);package_ui_poll();}
    picture("calculator");
    activate_app(app_package_find("lumen.settings"));
    picture("settings");
    activate_app(app_package_find("lumen.clock"));
    app_process_open(app_package_find("lumen.clock"));
    app_process_send("{\"event\":\"component\",\"id\":\"mode\",\"text\":\"0\"}");
    for(int i=0;i<30;i++){usleep(5000);package_ui_poll();}
    app_process_open(app_package_find("lumen.clock"));
    app_process_send("{\"event\":\"select\",\"action\":2,\"value\":0}");
    for(int i=0;i<30;i++){usleep(5000);package_ui_poll();}
    picture("clock");
    app_process_open(app_package_find("lumen.clock"));
    app_process_send("{\"event\":\"component\",\"id\":\"mode\",\"text\":\"2\"}");
    for(int i=0;i<30;i++){usleep(5000);package_ui_poll();}
    picture("alarm");
    app_process_open(app_package_find("lumen.clock"));
    app_process_send("{\"event\":\"component\",\"id\":\"mode\",\"text\":\"0\"}");
    for(int i=0;i<30;i++){usleep(5000);package_ui_poll();}
    for(int face=0;face<14;face++) {
        char name[40];snprintf(name,sizeof(name),"face-%02d",face);
        char selection[80];snprintf(selection,sizeof(selection),"{\"event\":\"select\",\"action\":2,\"value\":%d}",face);
        app_process_send(selection);
        for(int i=0;i<20;i++){usleep(5000);package_ui_poll();}
        notification_dismiss();ui_draw();
        char path[256];snprintf(path,sizeof(path),"build/gallery/%s.pgm",name);
        FILE*f=fopen(path,"wb");assert(f);fprintf(f,"P5\n600 800\n255\n");fwrite(ui_pixels,1,sizeof(ui_pixels),f);fclose(f);
    }
    app_process_open(app_package_find("lumen.clock"));
    app_process_send("{\"event\":\"select\",\"action\":2,\"value\":0}");
    for(int i=0;i<30;i++){usleep(5000);package_ui_poll();}
    activate_app(app_package_find("lumen.settings"));
    app_process_open(app_package_find("lumen.settings"));
    app_process_send("{\"event\":\"component\",\"id\":\"system\",\"gesture\":\"clicked\"}");
    picture("system-update");
    activate_app(app_package_find("lumen.sliding-puzzle"));
    picture("sliding-puzzle");
    activate_app(app_package_find("lumen.frog-solitaire"));
    picture("frog-solitaire");
    activate_app(app_package_find("lumen.sokoban"));
    picture("sokoban");
    {
        assert(ui_open(demo_book));
        page = engine_count() > 1 ? 1 : 0;
        reader_ui.reader_chrome = 0;
        picture("reader");
        Input tap={.kind=INPUT_TAP,.x=300,.y=70};
        ui_input(&tap);
        for(int i=0;i<40;i++){usleep(5000);package_ui_poll();}
        assert(app_process_send("{\"event\":\"component\",\"id\":\"settings\",\"gesture\":\"clicked\"}"));
        assert(app_process_send("{\"event\":\"select\",\"action\":18,\"value\":2}"));
        picture("reader-general");
        assert(strstr(app_process_frame(),"reader_tap_map") && strstr(app_process_frame(),"12 minutes left in chapter"));
        assert(app_process_send("{\"event\":\"component\",\"id\":\"reading-tab\",\"gesture\":\"selected\",\"text\":\"1\"}"));
        assert(app_process_send("{\"event\":\"select\",\"action\":22,\"value\":1}"));
        picture("reader-presets");
        assert(strstr(app_process_frame(),"preset-select") && strstr(app_process_frame(),"Balanced"));
        assert(app_process_send("{\"event\":\"component\",\"id\":\"reading-tab\",\"gesture\":\"selected\",\"text\":\"2\"}"));
        picture("reader-advanced");
        assert(strstr(app_process_frame(),"save-style") && strstr(app_process_frame(),"24 px"));
    }
    const char *demo_note="A little room to think\n\nWhat made today feel different?\n\n"
        "A walk without headphones.\nA chapter before breakfast.\nAn idea worth keeping.";
    lumen_storage_write_at(data_root,"notes/123.txt",demo_note,strlen(demo_note));
    activate_app(app_package_find("lumen.notes"));
    app_process_open(app_package_find("lumen.notes"));
    app_process_send("{\"event\":\"intent\",\"operation\":\"note-open\",\"note_id\":123}");
    picture("notes");
    app_process_send("{\"event\":\"component\",\"id\":\"line-0\",\"gesture\":\"caret\",\"text\":\"21\"}");
    picture("keyboard");
    editor_ui.keyboard=0;
    app_process_send("{\"event\":\"back\"}");
    picture("notes-list");
    activate_app(app_package_find("lumen.todo"));
    app_process_open(active_app());
    const char *tasks[]={"Pack a book for the train","Water the herbs","Make time for a walk"};
    for(size_t i=0;i<sizeof(tasks)/sizeof(*tasks);i++) {
        char event[160];
        snprintf(event,sizeof(event),"{\"event\":\"text\",\"action\":1,\"text\":\"%s\"}",tasks[i]);
        assert(app_process_send(event));
    }
    picture("todo");
    assert(strstr(app_process_frame(),"Water the herbs"));
    activate_app(app_package_find("lumen.city"));
    app_process_open(active_app());
    const char *city_actions[]={"tool:1","cell:25","tool:2","cell:26","tool:3","cell:35",
        "tool:4","cell:42","tool:5","cell:40","budget"};
    for(size_t i=0;i<sizeof(city_actions)/sizeof(*city_actions);i++) {
        char event[160];
        snprintf(event,sizeof(event),"{\"event\":\"component\",\"id\":\"%s\",\"gesture\":\"clicked\"}",city_actions[i]);
        assert(app_process_send(event));
    }
    assert(app_process_send("{\"event\":\"component\",\"id\":\"tax\",\"gesture\":\"selected\",\"text\":\"0\"}"));
    assert(app_process_send("{\"event\":\"back\"}"));
    for(int i=0;i<2;i++)assert(app_process_send("{\"event\":\"component\",\"id\":\"advance\",\"gesture\":\"clicked\"}"));
    assert(app_process_send("{\"event\":\"component\",\"id\":\"tool:6\",\"gesture\":\"clicked\"}"));
    assert(app_process_send("{\"event\":\"component\",\"id\":\"cell:24\",\"gesture\":\"clicked\"}"));
    picture("city");
    assert(strstr(app_process_frame(),"Month 3") && strstr(app_process_frame(),"16 people"));
    activate_app(app_package_find("lumen.openai"));
    picture("chat");
    activate_app(app_package_find("lumen.settings"));
    app_process_open(app_package_find("lumen.settings"));
    app_process_send("{\"event\":\"component\",\"id\":\"wifi\",\"gesture\":\"clicked\"}");
    picture("wifi");
    assert(strstr(app_process_frame(),"LUMEN Test Wi-Fi"));
    ui_close();
    device_close();
    engine_shutdown();
    return 0;
}
