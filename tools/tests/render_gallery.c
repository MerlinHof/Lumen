/* Public documentation previews use generated demo books only. */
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
    assert(engine_init());
    library_scan();
    ui_init();
    options[OPT_LANGUAGE] = 1;
    options[OPT_KEYBOARD_LANGUAGE] = 1;
    if (library_count) {
        library[0].lastread = time(NULL);
        library[0].page = 14;
        library[0].total = 32;
        library_save_book(&library[0]);
    }
    activate_app(app_package_find("lumen.library"));
    picture("library");
    activate_app(app_package_find("lumen.home"));
    assert(ui_prepare_home());
    picture("home");
    assert(status_sheet_toggle("lumen.quick-actions"));
    int slot=package_overlay_front(0);
    assert(slot>=0);
    int process=package_overlays[slot].process;
    for(int i=0;i<200 && !*app_overlay_frame(process);i++){usleep(3000);package_overlay_poll(process);}
    assert(*app_overlay_frame(process));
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
    if (library_count) {
        ui_open(0);
        page = engine_count() > 1 ? 1 : 0;
        reader_ui.reader_chrome = 0;
        picture("reader");
        Input tap={.kind=INPUT_TAP,.x=300,.y=70};
        ui_input(&tap);
        for(int i=0;i<40;i++){usleep(5000);package_ui_poll();}
        assert(app_process_send("{\"event\":\"component\",\"id\":\"settings\",\"gesture\":\"clicked\"}"));
        assert(app_process_send("{\"event\":\"select\",\"action\":18,\"value\":2}"));
        assert(app_process_send("{\"event\":\"select\",\"action\":19,\"value\":7}"));
        picture("reader-general");
        assert(strstr(app_process_frame(),"reader_tap_map") && strstr(app_process_frame(),"12 minutes left in chapter"));
        assert(app_process_send("{\"event\":\"component\",\"id\":\"reading-tab\",\"gesture\":\"selected\",\"text\":\"1\"}"));
        assert(app_process_send("{\"event\":\"select\",\"action\":22,\"value\":1}"));
        picture("reader-presets");
        assert(strstr(app_process_frame(),"preset-select") && strstr(app_process_frame(),"Balanced"));
        assert(app_process_send("{\"event\":\"component\",\"id\":\"reading-tab\",\"gesture\":\"selected\",\"text\":\"2\"}"));
        picture("reader-advanced");
        assert(strstr(app_process_frame(),"save-style") && strstr(app_process_frame(),"8 px"));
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
    activate_app(app_package_find("lumen.openai"));
    picture("chat");
    activate_app(app_package_find("lumen.settings"));
    wifi_ui.enabled = 1;
    wifi_count = 3;
    snprintf(wifi_ui.ssid, sizeof(wifi_ui.ssid), "Home network");
    snprintf(wifi_networks[0].ssid, sizeof(wifi_networks[0].ssid), "Home network");
    wifi_networks[0].saved = 1;
    snprintf(wifi_networks[1].ssid, sizeof(wifi_networks[1].ssid), "A saved network");
    wifi_networks[1].saved = 1;
    snprintf(wifi_networks[2].ssid, sizeof(wifi_networks[2].ssid), "Guest network");
    snprintf(wifi_networks[2].flags, sizeof(wifi_networks[2].flags), "WPA2");
    app_process_open(app_package_find("lumen.settings"));
    app_process_send("{\"event\":\"component\",\"id\":\"wifi\",\"gesture\":\"clicked\"}");
    picture("wifi");
    ui_close();
    engine_shutdown();
    return 0;
}
