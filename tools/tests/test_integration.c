#define _GNU_SOURCE
#include "../../lumen/system/ui/ui.c"
#include <assert.h>
static int action_x(const char *app,const char *intent) {
    for(int i=0;i<status_action_count;i++) {
        OverlayAction *action=&status_actions[i];
        if(!strcmp(action->app,app) && !strcmp(action->intent,intent) &&
           (*app || !strcmp(action->command,"battery")))
            return action->bounds.x+action->bounds.w/2;
    }
    return -1;
}
static void settle_app(void) {
    if(!app_package_installed(active_app()))return;
    app_process_open(active_app());
    for(int i=0;i<200 && (i<30 || !*app_process_frame());i++) {
        if(!app_package_installed(active_app()))break;
        usleep(5000);
        package_ui_poll();
    }
}
static void tap17(int x, int y) {
    Input in = {.kind = INPUT_TAP, .x = x, .y = y};
    ui_input(&in);
    settle_app();
    ui_draw();
}
static void tap_component17(const char *id) {
    for(int i=0;i<package_component_count;i++)
        if(!strcmp(package_components[i].id,id)) {
            PackageComponent c=package_components[i];
            tap17(c.left+c.width/2,c.top+c.height/2);
            return;
        }
    fprintf(stderr,"Missing component: %s\n",id);
    assert(0);
}
static void shot17(const char *n) {
    notification_dismiss();
    ui_draw();
    char p[256];
    snprintf(p, 256, "build/tests/%s.pgm", n);
    FILE *f = fopen(p, "wb");
    fprintf(f, "P5\n600 800\n255\n");
    fwrite(ui_pixels, 1, 480000, f);
    fclose(f);
}
#include "test_input_ui.h"
#include "test_improvements.h"
#include "test_restore_launcher.h"
#include "test_quality.h"
#include "../../lumen/system/power_state.h"
static void test_ui_bounded_work(void) {
    assert(timer_hud_wait(0)==1 && timer_hud_wait(-100)==1);
    assert(timer_hud_wait(120000)==60000 && timer_hud_wait(60001)==1);
    assert(timer_hud_wait(750)==750);
    assert(hud_minute_wait(18,500000000)==41500);
    assert(hud_minute_wait(59,999000000)==1 && hud_minute_wait(60,0)==1);

    static const char full_fill[]="{\"ui\":[{\"type\":\"surface\",\"x\":0,\"y\":0,"
        "\"w\":600,\"h\":800,\"radius\":0,\"gray\":0,\"border\":-1}]}";
    const OverlayBounds boxes[]={{0,0,600,56},{24,178,180,112},{0,0,600,800}};
    for(size_t i=0;i<sizeof(boxes)/sizeof(*boxes);i++) {
        memset(ui_pixels,173,sizeof(ui_pixels));
        overlay_paint(full_fill,boxes[i],NULL);
        for(int y=0;y<HEIGHT;y++)for(int x=0;x<WIDTH;x++)
            assert(ui_pixels[y*WIDTH+x]==(overlay_contains(boxes[i],x,y) ? 0 : 173));
    }
}
static void test_notification_card(void) {
    notification_dismiss();
    ui_message("Notification test");
    for(int i=0;i<200 && !notification_visible();i++){usleep(3000);notification_poll();}
    assert(notification_visible());
    memset(ui_pixels,255,sizeof(ui_pixels));
    notification_draw();
    assert(ui_pixels[149*WIDTH+280]==UI_SHADOW && ui_pixels[105*WIDTH+578]==UI_SHADOW);
    assert(ui_pixels[151*WIDTH+579]==255 && ui_pixels[105*WIDTH+584]==255);
    /* Shadow is paint only and must not catch the underlying pointer. */
    Input shadow={.kind=INPUT_DOWN,.x=578,.y=105};
    assert(notification_input(&shadow,1)==0);
    Input press={.kind=INPUT_DOWN,.x=547,.y=98};
    assert(ui_input(&press)==3 && ui_feedback_active());
    const int paper=95*WIDTH+534;
    assert(ui_pixels[paper]==255);
    ui_feedback_draw();
    assert(ui_pixels[paper]==0);
    Input move={.kind=INPUT_MOVE,.x=480,.y=98};
    assert(ui_input(&move)==1 && !ui_feedback_active());
    move.x=547;
    assert(ui_input(&move)==3 && ui_feedback_active());
    Input release={.kind=INPUT_TAP,.x=547,.y=98};
    assert(ui_input(&release)==1 && !notification_visible() && !ui_feedback_active());
    puts("PASS notification: rounded shadow outside the hitbox, immediate X feedback, drag and dismiss.");
}
static void test_power_state(void) {
    assert(power_state_event("outOfScreenSaver 1")==POWER_AWAKE);
    assert(power_state_event("exitingScreenSaver")==POWER_AWAKE);
    assert(power_state_event("goingToScreenSaver 2")==POWER_ASLEEP);
    assert(power_state_event("other goingToScreenSaver")==POWER_UNKNOWN);
    assert(power_state_status("Powerd state: Active")==POWER_AWAKE);
    assert(power_state_status("Powerd state: Screen Saver")==POWER_ASLEEP);
    assert(power_state_status("")==POWER_UNKNOWN);
}
static void test_selection_contrast(void) {
    memset(ui_pixels,255,sizeof(ui_pixels));
    ui_pixels[14*WIDTH+31]=61;
    ui_pixels[14*WIDTH+32]=189;
    TextSelection old={.count=1,.rects={{1,1,6,5}}};
    TextSelection active={.count=1,.rects={{2,2,7,5}}};
    TextSelection match={.count=1,.rects={{3,2,8,5}}};
    paint_highlight_union(&old,&active,&match);
    assert(ui_pixels[14*WIDTH+30]==0 && ui_pixels[14*WIDTH+31]==255);
    assert(ui_pixels[14*WIDTH+32]==0 && ui_pixels[14*WIDTH+36]==255);
    selection_contrast(65,65,2,1);
    assert(ui_pixels[65*WIDTH+65]==0 && ui_pixels[65*WIDTH+67]==255);
}
static void test_editor_feedback(void) {
    memset(ui_pixels,255,WIDTH*HEIGHT);
    package_paint_frame("{\"ui\":[{\"type\":\"text\",\"x\":40,\"y\":280,\"w\":510,\"h\":54,"
                        "\"role\":2,\"align\":\"right\",\"text\":\"123.45\"}]}");
    int left=WIDTH,right=0;
    for(int y=280;y<334;y++)for(int x=40;x<550;x++)
        if(ui_pixels[y*WIDTH+x]<200){if(x<left)left=x;if(x>right)right=x;}
    assert(left>350 && right>530 && right<550);
    package_caret_visible=1;
    caret_restart();
    assert(caret_wait()>0);
    editor_ui.cursor_epoch-=CARET_BLINK_MS;
    assert(caret_tick() && !editor_ui.cursor_visible);
    editor_ui.cursor_epoch-=CARET_BLINK_MS;
    assert(caret_tick() && editor_ui.cursor_visible);
    editor_ui.cursor_epoch-=CARET_BLINK_MS*CARET_PHASES;
    assert(caret_wait()==-1);
    package_caret_visible=0;
}
static void test_package_surfaces(void) {
    memset(ui_pixels,255,WIDTH*HEIGHT);
    package_paint_frame("{\"ui\":["
        "{\"type\":\"surface\",\"x\":30,\"y\":100,\"w\":80,\"h\":50,\"radius\":10,\"gray\":255,\"outline\":105},"
        "{\"type\":\"surface\",\"x\":120,\"y\":100,\"w\":80,\"h\":50,\"radius\":8,\"gray\":215,\"outline\":215},"
        "{\"type\":\"surface\",\"x\":210,\"y\":100,\"w\":80,\"h\":50,\"radius\":8,\"gray\":255,\"outline\":2}]}");
    assert(ui_pixels[125*WIDTH+30]==105 && ui_pixels[125*WIDTH+32]==255);
    assert(ui_pixels[125*WIDTH+120]==theme_gray(215) && ui_pixels[125*WIDTH+150]==theme_gray(215));
    assert(ui_pixels[125*WIDTH+210]==0 && ui_pixels[125*WIDTH+212]==255);
    widget_count=0;
    package_component_count=0;
    package_paint_frame("{\"ui\":[{\"type\":\"surface\",\"x\":30,\"y\":100,\"w\":84,\"h\":64,"
        "\"radius\":26,\"gray\":255},{\"type\":\"custom_action\",\"id\":\"card\",\"x\":30,\"y\":100,\"w\":84,\"h\":64}]}");
    assert(widget_count==1 && widgets[0].radius==26);
    char form[4096]="{\"ui\":[{\"type\":\"page_layout\",\"text\":\"Example\",\"scroll\":1}";
    for(int i=0;i<20;i++) {
        size_t used=strlen(form);
        snprintf(form+used,sizeof(form)-used,
            ",{\"type\":\"component_button\",\"id\":\"row-%d\",\"text\":\"Row\"}",i);
    }
    strcat(form,"]}");
    package_paint_frame(form);
    assert(package_form.pages>=3 && package_form.page==0);
    package_form.page=2;
    package_component_count=widget_count=0;
    package_paint_frame(form);
    assert(package_component_count>0 && !strcmp(package_components[0].id,"row-18"));
    package_component_count=1;
    package_components[0]=(PackageComponent){.left=528,.top=647,.width=44,.height=44};
    strcpy(package_components[0].id,"more-2");
    package_dispatch_request("{\"request\":\"select\",\"anchor\":\"more-2\",\"options\":[\"Pin\",\"Details\",\"Delete\"]}");
    assert(dropdown && drop_x+drop_w==572 && drop_y+154<647 && drop_y>460);
    dropdown=0;package_component_count=0;
    package_form.active=0;

}
static int monitor_cpu_fixture(int64_t when,int max_gap,char *line) {
    FILE *f=fmemopen(line,strlen(line),"r");assert(f);
    int cpu=system_monitor_sample_cpu(f,when,max_gap);fclose(f);return cpu;
}
static void monitor_host_tests(void) {
    assert(monitor_cpu_fixture(5000,75000,"cpu 10 0 2 88 0 0 0 0")==-1);
    assert(monitor_cpu_fixture(36000,75000,"cpu 20 0 2 103 0 0 0 0")==40);
    assert(monitor_cpu_fixture(102000,75000,"cpu 26 0 2 129 0 0 0 0")==19);
    assert(monitor_cpu_fixture(132001,15000,"cpu 36 0 2 149 0 0 0 0")==-1);
    system_monitor_sleep_transition();
    assert(monitor_cpu_fixture(133001,75000,"cpu 46 0 2 159 0 0 0 0")==-1);
    assert(monitor_cpu_fixture(164001,75000,"cpu 56 0 2 174 0 0 0 0")==40);
    monitor_recording_until=5000+MONITOR_RECORDING_MS;
    assert(system_monitor_recording(5000+MONITOR_RECORDING_MS-1));
    assert(!system_monitor_recording(5000+MONITOR_RECORDING_MS) && !monitor_recording_until);
    system_monitor_sleep_transition();
    char legacy_mem[]="MemTotal: 248000 kB\nMemFree: 60000 kB\nBuffers: 1000 kB\n"
                      "Cached: 50000 kB\nShmem: 26000 kB\n";
    FILE *mem=fmemopen(legacy_mem,strlen(legacy_mem),"r");assert(mem);
    unsigned long long total,available;
    system_monitor_memory(mem,&total,&available);fclose(mem);
    assert(total==248000 && available==85000);
    assert(MONITOR_BACKGROUND_MS==1000);
    monitor_recording_until=20000;
    monitor_used=monitor_index=3;monitor_sampled=11000;
    monitor_history[0]=(MonitorSample){9000,5,50,monitor_generation};
    monitor_history[1]=(MonitorSample){10000,95,85,monitor_generation};
    monitor_history[2]=(MonitorSample){11000,5,50,monitor_generation};
    assert(system_monitor_wait_at(11000)==1000 && system_monitor_wait_at(11999)==1);
    sleeping=1;assert(system_monitor_wait_at(12000)<0);sleeping=0;
    char *frame=NULL;size_t bytes=0;FILE *json=open_memstream(&frame,&bytes);assert(json);
    fputs("{",json);system_monitor_fields(json,12000,3600,1);fputs("}",json);fclose(json);
    assert(strstr(frame,"\"cpu_avg\":35") && strstr(frame,"\"cpu_max\":95"));
    const char *peaks=strstr(frame,"\"cpu_high\":\""),*lows=strstr(frame,"\"cpu_low\":\"");
    assert(peaks && strstr(peaks,"95,-1") && lows && strstr(lows,"5,-1"));
    free(frame);monitor_used=monitor_index=0;monitor_recording_until=0;
    puts("PASS System Monitor one-second scheduling, sleep/expiry guards and spike retention in a long graph window.");
}
int main(int argc, char **argv) {
    monitor_host_tests();
    (void)argv;
    library_root = "build/tests/fixtures";
    data_root = "build/tests/test-data";
    mkdir(data_root, 0700);
    assert(engine_init());
    test_power_state();
    test_ui_bounded_work();
    test_package_surfaces();
    test_editor_feedback();
    test_selection_contrast();
    assert(atomic_write("build/tests/test-data/photo-default-seeded","1",1));
    /* Only the explicitly purged app loses private saves, and only after Keep. */
    assert(package_mkdirs("build/tests/apps/lumen.transfer"));
    assert(package_mkdirs("build/tests/appdata/lumen.transfer"));
    assert(atomic_write("build/tests/apps/lumen.transfer/app","obsolete",8));
    assert(atomic_write("build/tests/appdata/lumen.transfer/state","user",4));
    assert(package_mkdirs("build/tests/apps/lumen.city"));
    assert(package_mkdirs("build/tests/appdata/lumen.city"));
    assert(package_mkdirs("build/tests/app-packages"));
    assert(atomic_write("build/tests/apps/lumen.city/app","obsolete",8));
    assert(atomic_write("build/tests/app-packages/lumen.city.lumen-app","obsolete",8));
    assert(atomic_write("build/tests/appdata/lumen.city/city-v3.bin","town",4));
    assert(package_mkdirs("build/tests/test-data/app-state/lumen.city"));
    assert(atomic_write("build/tests/test-data/app-state/lumen.city/city-v1.bin","town",4));
    assert(package_mkdirs("build/tests/apps/.previous-lumen.city"));
    assert(atomic_write("build/tests/apps/.deleted-lumen.city","1",1));
    assert(!symlink("../lumen.transfer", "build/tests/appdata/lumen.city/symlink"));
    assert(package_mkdirs("build/tests/.update"));
    assert(atomic_write("build/tests/.update/system-trial","1",1));
    app_packages_seed();
    assert(!access("build/tests/appdata/lumen.city/city-v3.bin",F_OK));
    assert(!access("build/tests/test-data/app-state/lumen.city/city-v1.bin",F_OK));
    assert(!access("build/tests/apps/lumen.city/app",F_OK));
    assert(!unlink("build/tests/.update/system-trial"));
    app_packages_seed();

    assert(app_package_find("lumen.city")<0);
    assert(access("build/tests/apps/lumen.city",F_OK)!=0);
    assert(access("build/tests/app-packages/lumen.city.lumen-app",F_OK)!=0);
    assert(access("build/tests/appdata/lumen.city",F_OK)!=0);
    assert(access("build/tests/test-data/app-state/lumen.city",F_OK)!=0);
    assert(access("build/tests/apps/.previous-lumen.city",F_OK)!=0);
    assert(access("build/tests/apps/.deleted-lumen.city",F_OK)!=0);
    assert(!access("build/tests/appdata/lumen.transfer/state",F_OK));
    assert(rmdir("build/tests/app-packages")==0);
    ui_init();
    assert(access("build/tests/apps/lumen.transfer",F_OK)!=0);
    assert(access("build/tests/appdata/lumen.transfer/state",F_OK)==0);
    for(int i=0;i<200 && !keyboard_layout_serial;i++){usleep(3000);keyboard_package_poll();}
    assert(keyboard_layout_serial);
    assert(!app_package_foreground(app_package_find("retired.rpg")));
    (void)argc;
    assert(activate_app(startup_app()));
    AppIntent calculator_intent={.app=app_package_find("lumen.calculator"),.kind=INTENT_OPEN};
    assert(app_send(&calculator_intent));settle_app();ui_draw();
    assert(!strcmp(status_navigation_title(),tr("Startseite")));
    tap_component17("history");
    assert(app_has_back());
    assert(!strcmp(status_navigation_title(),tr("Rechner")));
    /* Both ink elements should register the same target and invert together. */
    for(int i=0;i<80 && (overlay_title_x!=55 || status_back_width<=72);i++) {
        usleep(3000);status_overlay_poll();ui_draw();
    }
    int arrow_x=29,label_x=70;
    assert(overlay_title_x==55 && status_back_width>label_x);
    int back_target_widget=hit(arrow_x,28);
    assert(back_target_widget>=0 && hit(label_x,28)==back_target_widget && widgets[back_target_widget].system==WIDGET_SYSTEM_BACK);
    assert(hit(status_back_width,28)!=back_target_widget);
    unsigned char back_unpressed[STATUS_HEIGHT*WIDTH];
    memcpy(back_unpressed,ui_pixels,sizeof(back_unpressed));
    Input arrow_down={.kind=INPUT_DOWN,.x=arrow_x,.y=28};
    Input label_down={.kind=INPUT_DOWN,.x=label_x,.y=28};
    Input cancel_back={.kind=INPUT_CANCEL};
    for(int end=0;end<2;end++) {
        assert(ui_input(end ? &label_down : &arrow_down)==3);
        assert(ui_feedback_active());
        ui_draw();
        int arrow_flipped=0,label_flipped=0;
        for(int y=16;y<40;y++)for(int x=17;x<status_back_width-10;x++) {
            size_t i=(size_t)y*WIDTH+x;
            if(back_unpressed[i]<96 && back_unpressed[i]+ui_pixels[i]==255) {
                if(x<44)arrow_flipped++;
                if(x>=55)label_flipped++;
            }
        }
        assert(arrow_flipped>20 && label_flipped>20);
        ui_input(&cancel_back);ui_draw();
        assert(!ui_feedback_active() && app_has_back());
    }
    static const char *status_choices[]={"One","Two"};
    open_dropdown(0,status_choices,2,0,320,250,242);
    assert(dropdown && !strcmp(status_navigation_title(),tr("Rechner")));
    tap17(20,20);
    assert(!dropdown && app_has_back() && !strcmp(status_navigation_title(),tr("Rechner")));
    char return_page[128];snprintf(return_page,sizeof(return_page),"%s",status_title());
    assert(*return_page && strcmp(return_page,tr("Rechner")));
    AppIntent across_apps={.app=app_package_find("lumen.periodic-table"),.kind=INTENT_OPEN};
    assert(app_send(&across_apps));settle_app();ui_draw();
    assert(!strcmp(status_navigation_title(),return_page));
    tap17(20,20);
    assert(active_app()==calculator_intent.app && app_has_back());
    ui_input(&label_down);tap17(label_x,28);
    assert(active_app()==calculator_intent.app && !app_has_back());
    assert(!strcmp(status_navigation_title(),tr("Startseite")));
    ui_input(&arrow_down);tap17(arrow_x,28);
    assert(active_app()==startup_app());
    char home_title[128];snprintf(home_title,sizeof(home_title),"%s",status_navigation_title());
    open_dropdown(0,status_choices,2,0,320,250,242);
    assert(!strcmp(status_navigation_title(),home_title));
    tap17(20,20);
    assert(!dropdown && active_app()==startup_app());
    puts("PASS status Back labels follow navigation and stay the same with a dropdown open.");
    activate_app(app_package_find("lumen.periodic-table"));settle_app();ui_draw();
    assert(package_component_count==118);
    int element=-1;
    for(int i=0;i<package_component_count;i++)
        if(!strcmp(package_components[i].id,"element:117"))element=i;
    assert(element>=0);
    PackageComponent target=package_components[element];
    tap17(target.left+target.width/2,target.top+target.height/2);
    assert(strstr(app_process_frame(),"118  Og"));
    activate_app(app_package_find("lumen.notes"));settle_app();ui_draw();
    tap17(550,95);assert(active_app()==app_package_find("lumen.notes") && editor_ui.keyboard);
    strcpy(editor_ui.edit,"Title\nSome text to edit.");commit_keyboard();settle_app();ui_draw();
    assert(strstr(app_process_frame(),"Some text to edit."));
    tap17(490,78);
    assert(strstr(app_process_frame(),"pointer_area"));
    Input stroke_begin={.kind=INPUT_DOWN,.x=120,.y=210};
    Input stroke_end={.kind=INPUT_TAP,.x=220,.y=210};
    ui_input(&stroke_begin);ui_input(&stroke_end);
    settle_app();ui_draw();
    assert(ui_pixels[210*WIDTH+170]<50);
    tap17(300,80);
    assert(ui_pixels[210*WIDTH+170]==255);
    ui_input(&stroke_begin);ui_input(&stroke_end);
    settle_app();ui_draw();
    tap17(549,80);
    DIR *photos=opendir("build/tests/test-data/photos");
    assert(photos);
    int exported=0;
    struct dirent *photo_entry;
    while((photo_entry=readdir(photos))) {
        if(strncmp(photo_entry->d_name,"note-",5))continue;
        char path[1024];
        snprintf(path,sizeof(path),"%s/photos/%s",data_root,photo_entry->d_name);
        FILE *file=fopen(path,"rb");
        unsigned char photo[WIDTH*HEIGHT];
        assert(file && photo_image_read(path,photo));
        fclose(file);
        assert(photo[210*WIDTH+170]<50);
        assert(!unlink(path));
        exported=1;
    }
    closedir(photos);
    assert(exported);
    tap17(20,20);
    tap17(90,95);
    assert(editor_ui.keyboard);
    strcpy(editor_ui.edit,"Title\nEdited during an autosave.");
    ui_save();settle_app();
    assert(strstr(app_process_frame(),"Edited during an autosave."));
    commit_keyboard();settle_app();ui_draw();
    tap17(553,77);assert(active_app()==app_package_find("lumen.reader"));
    settle_app();ui_draw();
    if(!reader_ui.reader_chrome)tap17(300,70);
    tap17(20,20); /* With no detour, the title-bar Back returns to Notes. */
    assert(active_app()==app_package_find("lumen.notes") && strstr(app_process_frame(),"Edited during an autosave."));
    tap17(20,20);
    assert(active_app()==app_package_find("lumen.notes") && strstr(app_process_frame(),"Title"));
    shot17("notes");
    activate_app(app_package_find("lumen.settings"));settle_app();ui_draw();
    tap17(300,240); /* Appearance */
    tap17(543,361); /* Inverted display */
    assert(options[OPT_INVERT]==1);
    tap17(543,361);
    assert(options[OPT_INVERT]==0);
    activate_app(app_package_find("lumen.todo"));
    settle_app();
    ui_draw();
    tap17(550,92);
    assert(editor_ui.keyboard && editor_ui.keyboard_target==2000);
    strcpy(editor_ui.edit,"Task\nA second line");
    commit_keyboard();
    /* The isolated app acknowledges a write with a new frame asynchronously.
       Wait for the updated content, not merely the already-present empty frame. */
    for(int i=0;i<400 && !strstr(app_process_frame(),"A second line");i++) {
        usleep(5000);
        package_ui_poll();
    }
    ui_draw();
    assert(strstr(app_process_frame(),"A second line"));
    tap17(160,165);
    assert(editor_ui.keyboard && strstr(editor_ui.edit,"A second line"));
    strcpy(editor_ui.edit,"Edited task");
    commit_keyboard();
    settle_app();
    ui_draw();
    tap17(42,171);
    assert(strstr(app_process_frame(),"checked\":1"));
    shot17("todo");
    activate_app(app_package_find("lumen.calculator"));
    settle_app();
    ui_draw();
    assert(ui_pixels[245*WIDTH+28]==105 && ui_pixels[245*WIDTH+33]==255);
    tap17(550,95);
    shot17("calc-settings");
    tap17(400, 225);
    assert(dropdown && drop_target == 2001);
    tap17(drop_x + 80, drop_y + 5 + 48 + 15);
    assert(strstr(app_process_frame(),"RAD"));
    activate_app(app_package_find("lumen.settings"));settle_app();ui_draw();
    if(app_process_frame_back())tap17(20,20);
    tap17(530,235);tap17(490,150);tap17(450,525);
    assert(dropdown && drop_target==2001);
    dropdown=0;
    activate_app(app_package_find("lumen.notes"));settle_app();ui_draw();
    Input hold = {.kind = INPUT_HOLD, .x = 300, .y = 600};
    activate_app(app_package_find("lumen.calculator"));
    ui_draw();
    ui_input(&hold);
    assert(!editor_ui.clip_active);
    open_keyboard(180, "Task", "some text");
    ui_draw();
    hold.x = 100;
    hold.y = 540;
    ui_input(&hold);
    assert(!editor_ui.clip_active);
    editor_ui.keyboard = 0;
    activate_app(app_package_find("lumen.sokoban"));
    settle_app();
    assert(strstr(app_process_frame(),"Sokoban"));
    ui_draw();
    shot17("sokoban");
    activate_app(app_package_find("lumen.maze"));
    settle_app();
    assert(strstr(app_process_frame(),"Maze") || strstr(app_process_frame(),"Labyrinth"));
    ui_draw();
    shot17("maze");
    activate_app(app_package_find("lumen.crossword"));
    settle_app();
    ui_draw();
    shot17("crossword");
    activate_app(app_package_find("lumen.journal"));
    settle_app();
    ui_draw();
    shot17("journal-list");
    tap17(150,165);
    tap17(150,250);
    assert(editor_ui.keyboard && editor_ui.keyboard_target==2002 && keyboard_multiline());
    snprintf(editor_ui.edit,sizeof(editor_ui.edit),"My day\nSecond line");
    commit_keyboard();
    settle_app();
    ui_draw();
    shot17("journal");
    char study_folder[1024],study_document[1024];
    snprintf(study_folder,sizeof(study_folder),"%s/study",data_root);
    snprintf(study_document,sizeof(study_document),"%s/study/scope-test.html",data_root);
    assert(!mkdir(study_folder,0700) || errno==EEXIST);
    const char *study_html="<html><body><p>Study fixture</p></body></html>";
    assert(atomic_write(study_document,study_html,strlen(study_html)));
    activate_app(app_package_find("lumen.study"));
    settle_app();
    assert(strstr(app_process_frame(),"scope-test.html"));
    assert(app_process_send("{\"event\":\"component\",\"id\":\"material-0\",\"gesture\":\"clicked\"}"));
    settle_app();
    assert(active_app()==app_package_find("lumen.reader") && reader_ui.reader_document_active && engine_count()>0);
    unlink(study_document);
    extra_write_text("llm-models17.json", "{\"data\":[{\"id\":\"model-b\"},{\"id\":\"model-a\"}]}");
    extra_write_text("llm-key.txt", "dummy-visible-key");
    activate_app(app_package_find("lumen.openai"));settle_app();ui_draw();
    tap17(550,95);assert(strstr(app_process_frame(),"form_choice"));shot17("llm-settings");
    tap17(20,20);
    shot17("llm");
    reader_markdown17("Markdown test", "# Heading\n\nPeople moved through town all day before dusk. Strange shadows gathered slowly as winter lengthened and lights appeared. Darcyville thrived. Mr. Darcy arrived silently. A **bold** paragraph. When Darcy returned, there were still good reasons to wait for the last train home. Afterward a visitor opened one window toward the quiet lane. Later footsteps echoed past the river.\n\n- One\n- Two\n", active_app());
    DocumentMention mentions[4];
    assert(engine_mentions("Darcy",0,mentions,4)==2);
    assert(strstr(mentions[0].quote,"Darcyville thrived. Mr. Darcy arrived silently."));
    assert(mentions[0].length==5 && !strncmp(mentions[0].quote+mentions[0].offset,"Darcy",5));
    assert(mentions[1].length==5 && strstr(mentions[1].quote,"Darcy returned"));
    assert(strstr(mentions[1].quote,"toward the quiet lane. Later footsteps ..."));
    assert(!strncmp(mentions[1].quote,"... town all day",16));
    assert(!strstr(mentions[1].quote,"echoed past"));
    assert(strstr(mentions[0].quote,"paragraph. When Darcy returned,"));
    assert(!strncmp(mentions[0].quote,"... ",4) &&
        !strcmp(mentions[0].quote+strlen(mentions[0].quote)-4," ..."));
    assert(engine_mentions("Head",0,mentions,4)==0);
    assert(active_app()==app_package_find("lumen.reader") && reader_ui.reader_document_active);
    settle_app();ui_draw();
    snprintf(reader_ui.selection.text,sizeof(reader_ui.selection.text),"Darcy");
    reader_ui.selecting=2;
    reader_ui.selection.rects[0]=(TextRect){255,288,300,318};
    reader_ui.selection.count=1;
    SelectionMenu menu=reader_selection_menu();
    assert(menu.count==6 && menu.actions[0]==SELECTION_COPY && menu.actions[1]==SELECTION_DICTIONARY);
    tap17(menu.x+36,menu.y+30);
    assert(!strcmp(clipboard_text,"Darcy") && reader_ui.selecting==0);
    notification_dismiss();

    snprintf(reader_ui.selection.text,sizeof(reader_ui.selection.text),"Buch");
    reader_ui.selecting=2;menu=reader_selection_menu();
    int page_before_dictionary=page;
    tap17(menu.x+6+SELECTION_CELL+36,menu.y+30);
    assert(dictionary_card.active && !dictionary_card.editor && reader_ui.selecting==2);
    assert(!strcmp(dictionary_card.word,"Buch") && strstr(dictionary_card.definition,"Sammlung von Seiten"));
    assert(dictionary_card.y>=menu.anchor_bottom && dictionary_card.y+dictionary_card.height<790);
    ui_draw();shot17("reader-dictionary");
    Input dictionary_idle={.kind=INPUT_STATUS};
    ui_input(&dictionary_idle);
    assert(dictionary_card.active);
    tap17(WIDTH-1,HEIGHT-1);
    assert(!dictionary_card.active && !reader_ui.selecting && page==page_before_dictionary);
    assert(!selection_dictionary_word("two words",9) && selection_dictionary_word("île",4));
    selection_send_intent("selection-context","Darcy",0);
    settle_app();
    for(int i=0;i<25 && document_excerpt_wait()>=0;i++){usleep(10000);document_excerpt_poll();}
    settle_app();
    assert(strstr(app_process_frame(),"context-close") && strstr(app_process_frame(),"\"count\":2"));
    shot17("reader-context");
    tap17(367,680);
    assert(strstr(app_process_frame(), "Darcy returned"));
    selection_send_intent("selection-context","Darcy",2);
    settle_app();
    assert(app_process_send("{\"event\":\"service\",\"action\":105,\"ok\":1,"
                            "\"data\":\"Mr. Darcy\\nA character in Pride and Prejudice.\"}"));
    settle_app();
    assert(strstr(app_process_frame(),"A character in Pride and Prejudice."));
    tap17(541,181);
    tap17(300,70);
    assert(reader_ui.reader_chrome);shot17("reader");
    int original_margin=settings.margin,original_indent=options[OPT_PARAGRAPH_INDENT];
    assert(engine_reflowable());
    assert(ui_pixels[(163-1)*WIDTH+WIDTH/2]==0);
    assert(ui_pixels[(163+PREVIEW_H+3)*WIDTH+WIDTH/2]==255); /* no bottom shadow */
    assert(ui_pixels[(163+PREVIEW_H/2)*WIDTH+(WIDTH+PREVIEW_W)/2+2]==255); /* no right shadow */
    static unsigned char original_preview[PREVIEW_W*PREVIEW_H];
    memcpy(original_preview,preview_tiles[page%3].pixels,sizeof(original_preview));
    assert(reader_set_value(3,24));
    document_previews();
    assert(memcmp(original_preview,preview_tiles[page%3].pixels,sizeof(original_preview)));
    memcpy(original_preview,preview_tiles[page%3].pixels,sizeof(original_preview));
    assert(reader_set_value(10,original_indent==1 ? 2 : 1));
    document_previews();
    assert(memcmp(original_preview,preview_tiles[page%3].pixels,sizeof(original_preview)));
    assert(reader_set_value(10,original_indent) && reader_set_value(3,original_margin));
    puts("PASS Reader preview black frame, margin repagination and first-line indent.");
    int page_before=page,progress_before=library[current].page;
    char preview_target[24];snprintf(preview_target,sizeof(preview_target),"%d",
        page>0 ? page-1 : engine_count()>1 ? page+1 : page);
    assert(package_document("preview_page",preview_target,0));
    assert(document_preview_number()==atoi(preview_target) && page==page_before &&
           library[current].page==progress_before);
    tap17(300,300);
    assert(!reader_ui.reader_chrome && page==page_before && library[current].page==progress_before);
    assert(document_preview_number()==page_before);
    tap17(300,70);assert(reader_ui.reader_chrome);
    tap17(550,95);
    assert(active_app()==app_package_find("lumen.reader") && strstr(app_process_frame(),"Tippzonen"));
    shot17("reader-general");
    tap17(300,150);
    assert(strstr(app_process_frame(),"reader_sample"));
    shot17("reader-presets");
    int sample_left=(WIDTH-READER_SAMPLE_W)/2;
    int side=document_concept_dimension(READER_SAMPLE_W,READER_CASE_SIDE);
    int chin=document_concept_dimension(READER_SAMPLE_W,READER_CASE_CHIN);
    int screen_top=READER_SAMPLE_Y,screen_end=screen_top+READER_SAMPLE_H;
    assert(side==18 && chin==66);
    assert(ui_pixels[(screen_top-side)*WIDTH+WIDTH/2]==DOCUMENT_CONCEPT_INK);
    assert(ui_pixels[(screen_top-side)*WIDTH+sample_left-side]==255);
    assert(ui_pixels[screen_top*WIDTH+sample_left]==DOCUMENT_CONCEPT_INK);
    assert(ui_pixels[screen_top*WIDTH+WIDTH/2]==255);
    assert(ui_pixels[(screen_end+chin-1)*WIDTH+WIDTH/2]==DOCUMENT_CONCEPT_INK);
    assert(ui_pixels[(screen_end+(chin-14)/2)*WIDTH+WIDTH/2-37]==145);
    assert(ui_pixels[(screen_end+chin)*WIDTH+WIDTH/2]==255);
    int previous_size=settings.size, previous_page=page;
    static unsigned char ordinary_sample[READER_SAMPLE_W*READER_SAMPLE_H];
    for(int y=0;y<READER_SAMPLE_H;y++)
        memcpy(ordinary_sample+y*READER_SAMPLE_W,ui_pixels+(READER_SAMPLE_Y+y)*WIDTH+(WIDTH-READER_SAMPLE_W)/2,READER_SAMPLE_W);
    char reader_back[128];snprintf(reader_back,sizeof(reader_back),"%s",status_navigation_title());
    tap_component17("preset-select");
    assert(dropdown && drop_first==0 && drop_count==6 && !strcmp(status_navigation_title(),reader_back));
    assert(settings.size==previous_size && page==previous_page);
    tap17(drop_x+70,drop_y+25);
    assert(options[OPT_READER_BOOK_DEFAULT] && settings.size==previous_size &&
           page>=0 && page<engine_count());
    int different=0;
    for(int y=0;y<READER_SAMPLE_H;y++)
        different|=memcmp(ordinary_sample+y*READER_SAMPLE_W,ui_pixels+(READER_SAMPLE_Y+y)*WIDTH+(WIDTH-READER_SAMPLE_W)/2,READER_SAMPLE_W)!=0;
    assert(different);
    tap_component17("preset-select");
    tap17(drop_x+70,drop_y+25+50); /* Balanced */
    assert(!options[OPT_READER_BOOK_DEFAULT] && settings.size==26 &&
           options[OPT_PARAGRAPH]==READER_BALANCED_SPACING && options[OPT_PARAGRAPH_INDENT]==1);
    tap17(494,150);
    assert(strstr(app_process_frame(),"Schriftfamilie") && strstr(app_process_frame(),"Erstzeileneinzug"));
    assert(strstr(app_process_frame(),"Ausgangsstil: Ausgewogen") && strstr(app_process_frame(),"24 px"));
    shot17("reader-advanced");
    tap17(130,150);
    assert(strstr(app_process_frame(),"Lesefußzeile"));
    assert(strstr(app_process_frame(),"footer-pages") && strstr(app_process_frame(),"footer-chapter"));
    tap_component17("setting-8");
    assert(dropdown && drop_count==READER_TAP_COUNT);
    int choice=drop_y+5+24;
    tap17(drop_x+70,choice);
    assert(strstr(app_process_frame(),"\"layout\":2"));
    int map_x=59;
    assert(ui_pixels[(READER_MAP_Y+4)*WIDTH+map_x+26]==DOCUMENT_ZONE_INK);
    assert(ui_pixels[(READER_MAP_Y+READER_MAP_H-7)*WIDTH+map_x+26]==DOCUMENT_ZONE_INK);
    assert(ui_pixels[(READER_MAP_Y+54)*WIDTH+map_x+26]==225);
    assert(ui_pixels[(READER_MAP_Y+54)*WIDTH+map_x+78]==DOCUMENT_ZONE_INK);
    assert(ui_pixels[(READER_MAP_Y+54)*WIDTH+map_x+130]==255);
    tap_component17("footer-arrows");
    tap_component17("footer-clock");
    tap_component17("footer-book");
    tap_component17("setting-7");   /* Disable swipe-to-turn. */
    tap17(18,23);
    int before_swipe=page;
    Input disabled_swipe={.kind=INPUT_SWIPE,.x=420,.y=340,.dx=-90,.dy=0};
    ui_input(&disabled_swipe);settle_app();ui_draw();
    assert(page==before_swipe && !reader_ui.reader_chrome);
    tap17(300,400);
    assert(reader_ui.reader_chrome && page==before_swipe);
    char multipage[4096]="";
    for(int i=0;i<42;i++)
        strcat(multipage,"A quiet autumn morning, a broad river, and a long walk through the woods.\n\n");
    reader_markdown17("Footer navigation",multipage,active_app());
    settle_app();ui_draw();
    assert(engine_count()>1 && page==0 && !reader_ui.reader_chrome);
    /* A polluted old speed record must not become the denominator. */
    char pace_file[2048];reading_pace_path(pace_file);
    assert(atomic_write(pace_file,"650\n",4));
    reading_pace.wpm=0;
    assert(reading_pace_rate()==READING_BASE_WPM);
    int minutes_before=reading_minutes(engine_count());
    int estimate_words=reading_pace_words();
    assert(estimate_words>=60);
    reading_pace.shown=extra_millis()-60000LL*estimate_words/280;
    /* The real Reader package's pager requests goto; even adjacent jumps
       never learn a pace. Returning to the same page restores its estimate. */
    assert(app_process_send("{\"event\":\"page\",\"page\":1}"));
    settle_app();ui_draw();
    assert(page==1 && reading_pace_rate()==READING_BASE_WPM);
    assert(app_process_send("{\"event\":\"page\",\"page\":0}"));
    settle_app();ui_draw();
    assert(page==0 && reading_minutes(engine_count())==minutes_before);
    reading_pace.shown=extra_millis()-60000LL*estimate_words/280;
    tap_component17("footer-next");
    assert(page==1 && !reader_ui.reader_chrome);
    assert(reading_pace_rate()>READING_BASE_WPM && reading_pace_rate()<=READING_BASE_WPM+3);
    tap_component17("footer-prev");
    assert(page==0 && !reader_ui.reader_chrome);
    assert(engine_viewport_height()==reader_body_size(READER_FOOTER_FULL));
    int compact_words=engine_page_words(0);
    tap17(300,50);
    tap_component17("settings");
    tap_component17("footer-arrows");
    tap_component17("footer-clock");
    tap_component17("footer-book");
    tap_component17("footer-chapter");
    /* Toggling the preview does not repaginate until returning to the book. */
    assert(engine_viewport_height()==reader_body_size(READER_FOOTER_FULL));
    tap17(300,150);
    assert(strstr(app_process_frame(),"\"footer\":2"));
    tap17(18,23);
    assert(engine_viewport_height()==reader_body_size(READER_FOOTER_BAR_ONLY));
    assert(page==0 && engine_page_words(0)>=compact_words);
    puts("PASS footer presets mirror configuration; returning to the book grows the viewport.");

    assert(package_fullscreen && package_document_visible && !status_sheet_open());
    unsigned char reader_header[WIDTH*STATUS_HEIGHT],open_header[WIDTH*STATUS_HEIGHT];
    memcpy(reader_header,ui_pixels,sizeof(reader_header));
    int visible_text=0;
    for(size_t i=0;i<sizeof(reader_header);i++)visible_text+=reader_header[i]<128;
    assert(visible_text>20);
    Input swipe_down={.kind=INPUT_SWIPE,.x=300,.y=165,.dx=0,.dy=145};
    assert(ui_input(&swipe_down)==1 && status_sheet_open());
    int sheet=package_overlay_front(0);
    assert(sheet>=0);
    int sheet_process=package_overlays[sheet].process;
    for(int i=0;i<100 && !*app_overlay_frame(sheet_process);i++){usleep(3000);package_overlay_poll(sheet_process);}
    assert(*app_overlay_frame(sheet_process));
    for(int i=0;i<8;i++){ui_draw();usleep(5000);status_overlay_poll();}
    ui_draw();
    assert(package_fullscreen && !reader_ui.reader_chrome && page==0);
    memcpy(open_header,ui_pixels,sizeof(open_header));
    assert(memcmp(open_header,reader_header,sizeof(reader_header)));
    /* The top strip must be the same as the normal opaque status bar,
       not the first line of the fullscreen book behind the sheet. */
    header();
    assert(!memcmp(open_header,ui_pixels,sizeof(open_header)));
    int sheet_x=action_x("lumen.quick-actions","");
    assert(sheet_x>=0);
    tap17(sheet_x,25);
    assert(!status_sheet_open() && package_fullscreen && page==0);
    assert(!memcmp(reader_header,ui_pixels,sizeof(reader_header)));
    puts("PASS Reader swipe-down paints an opaque Control Center header and restores the original page.");


    activate_app(app_package_find("lumen.calendar"));
    settle_app();
    ui_draw();
    tap17(181,92);
    assert(strstr(app_process_frame(),"selected\":1"));
    shot17("calendar-week");
    tap17(200,350);
    assert(strstr(app_process_frame(),"selected\":0"));
    shot17("calendar-day");
    activate_app(app_package_find("lumen.planetarium"));
    settle_app();
    ui_draw();
    assert(strstr(app_process_frame(),"Sonnensystem"));
    tap17(450, 90);
    assert(strstr(app_process_frame(),"selected\":1"));
    assert(strstr(app_process_frame(),"Neptun"));
    shot17("solar");
    for (int lang = 0; lang < 3; lang++) {
        options[OPT_LANGUAGE] = lang;
        activate_app(app_package_find("lumen.openai"));
        ui_draw();
        shot17(lang == 0 ? "de" : lang == 1 ? "en" : "fr");
        assert(strcmp(tr_language("Dieser Ordner ist leer.", lang),
                      lang ? "Dieser Ordner ist leer." : "English") != 0);
    }
    options[OPT_LANGUAGE] = 0;
    input_tests18();
    improvements_tests();
    quality_tests();
    activate_app(app_package_find("lumen.frog-solitaire"));
    ui_draw();
    for(int i=0;i<100&&!*app_process_frame();i++){usleep(10000);package_ui_poll();}
    ui_draw();
    static unsigned char frog_preview[540 * WIDTH];
    memcpy(frog_preview, ui_pixels + 135 * WIDTH, sizeof(frog_preview));
    tap17(145, 405);
    tap17(299, 405);
    assert(memcmp(frog_preview, ui_pixels + 135 * WIDTH, sizeof(frog_preview)));
    tap17(490, 96);
    assert(!memcmp(frog_preview, ui_pixels + 135 * WIDTH, sizeof(frog_preview)));
    activate_app(app_package_find("lumen.clock"));
    settle_app();
    ui_draw();
    tap17(550, 159);
    assert(package_fullscreen);
    tap17(300, 400);
    assert(!package_fullscreen);
    char translation[420];
    assert(dictionary_translate("bonjour", 2, translation, sizeof(translation)));
    assert(!strncmp(translation, "fra-eng", 7));

    test_notification_card();
    /* Real gallery entry, folder editor, long press assignment and timed playback. */
    char photo_path[2048];
    local_path(photo_path, sizeof(photo_path), "photos");
    mkdir(photo_path, 0700);
    for (int i = 0; i < 2; i++) {
        char file[2100];
        snprintf(file, sizeof(file), "%s/demo-%d.pgm", photo_path, i);
        FILE *photo = fopen(file, "wb");
        assert(photo);
        fprintf(photo, "P5\n600 800\n255\n");
        static unsigned char raster[WIDTH*HEIGHT];
        memset(raster, 80 + i * 20, sizeof(raster));
        assert(fwrite(raster, 1, sizeof(raster), photo) == sizeof(raster));
        fclose(photo);
    }
    assert(app_send(&(AppIntent){.app=app_package_find("lumen.photos"),.kind=INTENT_OPEN}));
    notification_dismiss();settle_app();ui_draw();
    assert(photo_count==2);
    tap17(549,96);assert(strstr(app_process_frame(),"Dauer pro Foto"));
    tap17(20,20);assert(active_app()==app_package_find("lumen.photos") && !strstr(app_process_frame(),"Dauer pro Foto"));
    tap17(430,96);
    assert(editor_ui.keyboard && editor_ui.keyboard_target==2000);
    strcpy(editor_ui.edit,"Test folder");commit_keyboard();settle_app();ui_draw();
    assert(strstr(app_process_frame(),"Test folder") && !strstr(app_process_frame(),"\"type\":\"photo\""));
    tap17(100,156);tap17(drop_x+85,drop_y+25);
    assert(photo_count==2 && strstr(app_process_frame(),"Alle Fotos"));
    Input photo_hold={.kind=INPUT_HOLD,.x=80,.y=240};
    ui_input(&photo_hold);settle_app();ui_draw();
    assert(dropdown && drop_target==2001);
    tap17(drop_x+85,drop_y+25);assert(dropdown && drop_target==2001);
    tap17(drop_x+85,drop_y+25);assert(!dropdown && photo_count==2);
    tap17(100,156);tap17(drop_x+85,drop_y+73);
    assert(strstr(app_process_frame(),"Test folder") && strstr(app_process_frame(),"\"type\":\"photo\""));
    tap17(450,156);assert(active_app()==app_package_find("lumen.photos") && package_fullscreen);
    app_process_send("{\"event\":\"tick\"}");settle_app();
    tap17(300,300);assert(active_app()==app_package_find("lumen.photos") && !package_fullscreen && strstr(app_process_frame(),"Test folder"));
    activate_app(app_package_find("lumen.insights"));settle_app();ui_draw();
    assert(ui_pixels[250*WIDTH+28]==115 && ui_pixels[250*WIDTH+34]==255);
    activate_app(app_package_find("lumen.photos"));settle_app();
    options[OPT_DATE] = options[OPT_CLOCK] = 1;
    ui_draw();
    for(int i=0;i<100 && action_x("lumen.calendar","")<0;i++){usleep(3000);status_overlay_poll();ui_draw();}
    assert(action_x("lumen.calendar","")>=0 && action_x("lumen.clock","clock-face")>=0);
    tap17(action_x("lumen.clock","clock-face"), 20);
    assert(active_app()==app_package_find("lumen.clock") && strstr(app_process_frame(),"selected\":0"));
    tap17(480,95);
    assert(strstr(app_process_frame(),"\"selected\":2") &&
           ui_pixels[400*WIDTH+28]==105 && ui_pixels[400*WIDTH+34]==255);
    tap17(20, 20);
    assert(active_app()==app_package_find("lumen.photos"));
    tap17(action_x("lumen.calendar",""), 20);
    assert(active_app()==app_package_find("lumen.calendar"));
    tap17(20, 20);
    assert(active_app()==app_package_find("lumen.photos"));

    assert(app_send(&(AppIntent){.app=app_package_find("lumen.home-assistant"),.kind=INTENT_OPEN}));
    settle_app();
    tap17(550,95);
    int ha_depth = history_count;
    ui_draw();
    tap17(20, 20);
    assert(active_app()==app_package_find("lumen.home-assistant") && !strstr(app_process_frame(),"back\":true") && history_count == ha_depth);
    tap17(20, 20);
    assert(active_app()==app_package_find("lumen.photos"));

    options[OPT_BATTERY]=options[OPT_BATTERY_PERCENT]=options[OPT_WIFI]=1;
    ui_draw();
    for(int i=0;i<100 && (action_x("","")<0 || action_x("lumen.settings","wifi")<0);i++){
        usleep(3000);status_overlay_poll();ui_draw();
    }
    int battery_hit=hit(action_x("",""),28),wifi_hit=hit(action_x("lumen.settings","wifi"),28);
    assert(battery_hit>=0 && wifi_hit>=0);
    assert(widgets[wifi_hit].x+widgets[wifi_hit].w<=widgets[battery_hit].x);
    for(int i=0;i<2;i++){
        Widget target=widgets[i ? wifi_hit : battery_hit];
        assert(target.system==2 && target.h==STATUS_HEIGHT && target.paint_y==10 &&
               target.paint_h==36 && target.paint_w==target.w);
        int x=target.x+target.w/2;
        ui_pixels[14*WIDTH+x]=184;ui_pixels[5*WIDTH+x]=184;
        assert(ui_input(&(Input){.kind=INPUT_DOWN,.x=x,.y=28})==3);
        ui_feedback_draw();
        assert(ui_pixels[14*WIDTH+x]==71 && ui_pixels[5*WIDTH+x]==184);
        pressed=-1;ui_draw();
    }
    puts("PASS compact Wi-Fi and battery highlights, full-size non-overlapping touch targets and gray glyph feedback.");
    tap17(action_x("",""),20);
    assert(battery_popup);
    tap17(549, 96);
    assert(!battery_popup && active_app()==app_package_find("lumen.photos") && !strstr(app_process_frame(),"Dauer pro Foto"));

    memset(ui_pixels, 255, sizeof(ui_pixels));
    options[OPT_ROUNDING] = 1;
    widget_count = 0;
    button_h(20, 20, 100, 48, "", 0);
    unsigned char rim = ui_pixels[21*WIDTH+21];
    pressed = 0;
    press_bounds=widgets[pressed];
    ui_feedback_draw();
    assert(ui_pixels[21*WIDTH+21]==rim && ui_pixels[24*WIDTH+70]==0);
    assert(ui_pixels[42*WIDTH+24]==0 && ui_pixels[42*WIDTH+115]==0);
    assert(ui_pixels[42*WIDTH+70]==0);
    pressed = -1;
    memset(ui_pixels, 255, sizeof(ui_pixels));
    control_surface(20, 20, 48, 48, 16, 0);
    assert(ui_pixels[20*WIDTH+20] > 0);
    options[OPT_ROUNDING] = 0;
    memset(ui_pixels, 255, sizeof(ui_pixels));
    widget_count = 0;
    region(20, 60, 100, 48);
    pressed = 0;
    press_bounds = widgets[pressed];
    ui_feedback_draw();
    assert(ui_pixels[62*WIDTH+22] == 255 && ui_pixels[62*WIDTH+70] == 0);
    pressed = -1;
    control_surface(20, 20, 48, 48, 16, 0);
    assert(ui_pixels[20*WIDTH+20] == 0);
    options[OPT_ROUNDING] = 1;
    /* Paint a real power menu over a known surface. Every uncovered pixel
       inside all four corner boxes must retain the shared pattern and phase. */
    const int panel_x=21,panel_y=203,panel_w=558,panel_h=425;
    power_menu=1;
    memset(ui_pixels,255,sizeof(ui_pixels));
    widget_count=0;polish_draw();
    const unsigned char *power_mask=corner_mask(RADIUS_LARGE,control_corner_profile);
    for(int y=0;y<RADIUS_LARGE;y++)for(int x=0;x<RADIUS_LARGE;x++) {
        if(power_mask[y*RADIUS_LARGE+x])continue;
        int cx[2]={panel_x+x,panel_x+panel_w-1-x};
        int cy[2]={panel_y+y,panel_y+panel_h-1-y};
        for(int i=0;i<2;i++)for(int j=0;j<2;j++)
            assert(ui_pixels[cy[i]*WIDTH+cx[j]]==((cx[j]+cy[i])%3 ? 255 : 0));
    }
    assert(ui_pixels[(panel_y+5)*WIDTH+300]==255);
    power_menu=0;
    puts("PASS power dialog: shared one-in-three hatch remains visible in all four superellipse corners.");
    activate_app(app_package_find("lumen.home"));
    options[OPT_DATE] = options[OPT_CLOCK] = options[OPT_WIFI] = 1;
    assert(ui_prepare_home());
    ui_draw();
    for(int i=0;i<100 && action_x("lumen.calendar","")<0;i++){usleep(3000);status_overlay_poll();ui_draw();}
    assert(action_x("lumen.calendar","") < action_x("lumen.clock","clock-face") &&
           action_x("lumen.clock","clock-face") < action_x("lumen.settings","wifi"));
    int quick_x=action_x("lumen.quick-actions","");
    assert(quick_x>=0);
    tap17(quick_x,25);
    int quick_slot=package_overlay_front(0);
    assert(quick_slot>=0 && package_overlays[quick_slot].owner==-1);
    int quick_process=package_overlays[quick_slot].process;
    for(int i=0;i<200 && !*app_overlay_frame(quick_process);i++){usleep(3000);package_overlay_poll(quick_process);}
    assert(status_sheet_open());
    assert(strstr(app_overlay_frame(quick_process),"Dunkelmodus"));
    assert(!strstr(app_overlay_frame(quick_process),"Kontrollzentrum"));
    assert(!strstr(app_overlay_frame(quick_process),"\"text\":\"Ein\"") &&
           !strstr(app_overlay_frame(quick_process),"\"text\":\"Aus\""));
    /* Mode tiles retain shared rounding; shortcuts have no borders in
       either rounding mode, while keeping their generous touch targets. */
    const char *quick_frame=app_overlay_frame(quick_process);
    assert(!strstr(quick_frame,"clean-screen"));
    int action_count=0,shortcut_count=0;
    const OverlayAction *quick_actions=overlay_slot_actions(quick_process,&action_count);
    for(int i=0;i<action_count;i++)if(quick_actions[i].bounds.y==310) {
        assert(quick_actions[i].bounds.w==64 && quick_actions[i].bounds.h==64);
        shortcut_count++;
    }
    assert(shortcut_count==2);
    ui_draw();
    assert(ui_pixels[77*WIDTH+72]==255 && ui_pixels[77*WIDTH+96]==0);
    assert(ui_pixels[316*WIDTH+262]==255 && ui_pixels[316*WIDTH+338]==255);
    assert(ui_pixels[391*WIDTH+20]==0 && ui_pixels[392*WIDTH+1]==0);
    options[OPT_ROUNDING]=0;
    ui_draw();
    assert(ui_pixels[77*WIDTH+72]==0 && ui_pixels[316*WIDTH+262]==255 && ui_pixels[316*WIDTH+338]==255);
    options[OPT_ROUNDING]=1;
    int hatch_top=package_overlays[quick_slot].bounds.y+package_overlays[quick_slot].bounds.h;
    memset(ui_pixels,191,sizeof(ui_pixels));
    ui_modal_hatch(hatch_top,HEIGHT);
    assert(ui_pixels[(hatch_top-1)*WIDTH+2]==191);
    for(int y=hatch_top;y<hatch_top+6;y++) {
        int black=0;
        for(int x=0;x<WIDTH;x++) {
            assert(ui_pixels[y*WIDTH+x]==((x+y)%3==0 ? 0 : 191));
            black+=ui_pixels[y*WIDTH+x]==0;
        }
        assert(black==WIDTH/3);
    }
    shot17("control-center");
    for(int i=0;i<100 && ui_pixels[24*WIDTH+300]>180;i++){usleep(3000);ui_draw();}
    assert(ui_pixels[24*WIDTH+300]<180 && ui_pixels[31*WIDTH+300]>180);
    tap17(quick_x,25);
    assert(!status_sheet_open() && package_overlay_front(0)<0);
    for(int i=0;i<100 && ui_pixels[31*WIDTH+300]>180;i++){usleep(3000);ui_draw();}
    assert(ui_pixels[31*WIDTH+300]<180 && ui_pixels[24*WIDTH+300]>180);
    assert(package_pager.count>1 && package_pager.page==0);
    int home_dots = pager_dot_start(PAGER_X,PAGER_W,package_pager.count);
    tap17(home_dots+45, 764);
    assert(package_pager.page==1);
    tap17(quick_x,25);
    quick_slot=package_overlay_front(0);
    assert(quick_slot>=0);
    quick_process=package_overlays[quick_slot].process;
    for(int i=0;i<200 && !*app_overlay_frame(quick_process);i++){usleep(3000);package_overlay_poll(quick_process);}
    tap17(262,342);
    assert(!status_sheet_open() && active_app()==startup_app() && package_pager.page==0);
    tap17(300,300);
    assert(active_app()==app_package_find("lumen.home") && package_pager.page==0);
    int home_ids[APP_LIMIT];
    int visible=v1_visible(home_ids);
    assert(visible>8);
    static const char *const first[]={"lumen.library","lumen.calculator","lumen.notes","lumen.calendar",
        "lumen.clock","lumen.todo","lumen.settings","lumen.weather","lumen.store","lumen.insights",
        "lumen.home-assistant","lumen.wikipedia"};
    for(size_t i=0;i<sizeof(first)/sizeof(*first);i++)
        assert(!strcmp(app_package_key(home_ids[i]),first[i]));
    const char *system_keys[]={"lumen.home","lumen.keyboard","lumen.lock-screen","lumen.notifications",
                              "lumen.quick-actions","lumen.reader","lumen.status-bar"};
    for(size_t i=0;i<sizeof(system_keys)/sizeof(*system_keys);i++) {
        int system_app=app_package_find(system_keys[i]);
        assert(system_app>=0 && app_package_system_only(system_app) && !launcher_visible[system_app]);
        assert(!app_package_can_remove(system_app));
        for(int j=0;j<visible;j++)assert(home_ids[j]!=system_app);
    }
    assert(app_package_installed(app_package_find("lumen.home")) && app_package_find("lumen.transfer")<0);
    assert(options[OPT_APP_ICON_STYLE] == 1);
    shot17("home-engraved");
    // Kindle reports a TAP on finger-up even after a HOLD. The new
    // app menu must neither dismiss nor choose an item on that release.
    Input tile_touch={.kind=INPUT_DOWN,.x=85,.y=489};
    ui_input(&tile_touch);
    tile_touch.kind=INPUT_HOLD;
    ui_input(&tile_touch);
    settle_app();ui_draw();
    assert(dropdown && drop_x==12 && drop_y>540 && drop_y<625);
    tile_touch.kind=INPUT_TAP;
    ui_input(&tile_touch);
    assert(dropdown && active_app()==startup_app());
    tap17(585,350);
    assert(!dropdown);
    tile_touch=(Input){.kind=INPUT_DOWN,.x=505,.y=619};
    ui_input(&tile_touch);
    tile_touch.kind=INPUT_HOLD;
    ui_input(&tile_touch);
    // Also cover a release before the child process responds.
    tile_touch.kind=INPUT_TAP;
    ui_input(&tile_touch);
    settle_app();ui_draw();
    assert(dropdown && drop_x+drop_w==588 && active_app()==startup_app());
    tap17(drop_x+95,drop_y+70);
    assert(dropdown && package_select_action==3);
    tap17(drop_x+95,drop_y+22);
    assert(!dropdown && active_app()==startup_app());
    tap17(357, 606);
    const int settings_app=app_package_find("lumen.settings");
    assert(active_app()==settings_app);
    assert(app_package_provider_id(PROVIDER_FILE_TRANSFER)==settings_app);
    tap_component17("system");
    tap17(501,154);
    assert(strstr(app_process_frame(),"monitor-record") && strstr(app_process_frame(),"monitor-range"));
    tap_component17("monitor-record");
    assert(monitor_recording_until>system_monitor_now());
    tap17(510,209);
    assert(strstr(app_process_frame(),"1 h"));
    shot17("system-monitor");
    tap17(20,20);tap17(20,20);
    assert(active_app()==startup_app() && monitor_recording_until>system_monitor_now());
    unsigned before_monitor=monitor_used;
    monitor_sampled=system_monitor_now()-MONITOR_BACKGROUND_MS;
    (void)ui_input(&(Input){.kind=INPUT_STATUS});
    assert(monitor_used==before_monitor+1 && ui_poll_interval()<=MONITOR_BACKGROUND_MS);
    activate_app(settings_app);settle_app();ui_draw();
    tap_component17("system");tap17(501,154);
    tap_component17("monitor-record");
    assert(monitor_recording_until==0);
    tap17(20,20);
    assert(!connect_running());
    tap_component17("web-interface");
    assert(strstr(app_process_frame(),"Weboberfläche") && !connect_running());
    assert(!strstr(app_process_frame(),"Server-Port") && !strstr(app_process_frame(),"\"id\":\"settings\""));
    assert(strstr(app_process_frame(),"Aktivieren"));
    /* Old installations can have stale choices: the service ignores them. */
    options[OPT_PORT]=8181;
    options[OPT_TIMEOUT]=7;
    tap_component17("server");
    if(connect_running()) {
        assert(strlen(connect_code())==4 && strstr(connect_address(),":8080"));
        assert(strstr(app_process_frame(),connect_address()) && strstr(app_process_frame(),connect_code()));
        tap_component17("server");
        assert(!connect_running());
    } else {
        /* Sandboxed host runners can deny network-interface enumeration.
           In that case the same Settings toggle must surface the error and stay off. */
        assert(strstr(connect_error(),"Connect gestartet"));
        assert(!strstr(app_process_frame(),"Verbindungscode"));
    }
    tap17(20,20);
    assert(active_app()==settings_app && strstr(app_process_frame(),"WLAN & Bluetooth"));
    tap17(20,20);
    assert(active_app()==startup_app());
    activate_app(app_package_find("lumen.photos"));settle_app();ui_draw();
    tap_component17("transfer");
    assert(active_app()==settings_app && strstr(app_process_frame(),"Aktivieren"));
    tap17(20,20);
    tap17(20,20);
    assert(active_app()==app_package_find("lumen.photos"));
    activate_app(startup_app());settle_app();ui_draw();
    puts("PASS Web Interface on Settings, same QR and controls, Photos shortcut, retired package migration.");
    tap17(80,482);
    assert(active_app() == home_ids[0]);
    tap17(20,52);
    assert(active_app()==app_package_find("lumen.home"));
    activate_app(app_package_find("lumen.settings"));settle_app();ui_draw();
    tap17(530,134+3*72+30);
    assert(active_app()==app_package_find("lumen.settings") && strstr(app_process_frame(),"Apps verwalten"));
    test_restore_launcher_defaults();
    tap17(quick_x,25);
    quick_slot=package_overlay_front(0);
    assert(quick_slot>=0 && package_overlays[quick_slot].owner==-1);
    quick_process=package_overlays[quick_slot].process;
    for(int i=0;i<200 && !*app_overlay_frame(quick_process);i++){usleep(3000);package_overlay_poll(quick_process);}
    assert(strstr(app_overlay_frame(quick_process),"settings-home"));
    tap17(338,342);
    assert(package_overlay_front(0)<0 && active_app()==app_package_find("lumen.settings") &&
           strstr(app_process_frame(),"\"back\":false") && strstr(app_process_frame(),"Einstellungen"));
    tap17(530,235);tap17(490,150);
    assert(strstr(app_process_frame(),"Automatisch sperren"));
    tap17(480,225);
    assert(dropdown && drop_count==5 && drop_visible==5);
    tap17(drop_x+70,drop_y+5+48+23);
    assert(options[OPT_LOCK]==5 && !dropdown);
    memset(ui_pixels,255,WIDTH*HEIGHT);
    dropdown_button(360,203,210,48,"Example");
    assert(ui_pixels[230*WIDTH+549]<100); /* shared selector chevron */
    activate_app(app_package_find("lumen.library"));
    settle_app();ui_draw();
    tap17(550,83);
    assert(active_app()==app_package_find("lumen.library") && strstr(app_process_frame(),"Sortierung"));

    Input sleep_fixture={.kind=INPUT_SLEEP},wake_fixture={.kind=INPUT_WAKE};
    Input release_fixture={.kind=INPUT_POWER};
    assert(ui_input(&sleep_fixture)==1 && sleeping);
    assert(ui_input(&sleep_fixture)==2 && sleeping);
    assert(ui_input(&release_fixture)==2 && sleeping);
    assert(ui_input(&wake_fixture)==1 && !sleeping);
    assert(ui_input(&sleep_fixture)==1 && ui_input(&wake_fixture)==1 && !sleeping);
    Input hold_power_fixture={.kind=INPUT_POWER,.x=2};
    assert(ui_input(&hold_power_fixture)==1 && power_menu);
    ui_draw();
    assert(ui_pixels[700*WIDTH+2]==0);
    assert(ui_pixels[205*WIDTH+300]==255);
    ui_full_refresh();
    assert(ui_input(&release_fixture)==2 && power_menu && !sleeping);
    assert(ui_input(&release_fixture)==2 && power_menu && !ui_full_refresh());
    tap17(290,566);
    assert(!power_menu);

    activate_app(app_package_find("lumen.library"));
    char photo_file[2048];
    snprintf(photo_file,sizeof(photo_file),"%s/rotation-test.pgm",data_root);
    unsigned char *source=malloc(480000), *result=malloc(480000);
    assert(source && result);
    for (int i=0;i<480000;i++) source[i]=(unsigned char)(i*17+i/600);
    FILE *photo=fopen(photo_file,"wb");
    assert(photo);
    fputs("P5\n600 800\n255\n",photo);
    assert(fwrite(source,1,480000,photo)==480000);
    fclose(photo);
    for (int i=0;i<4;i++) assert(photo_image_rotate(photo_file));
    assert(photo_image_read(photo_file,result) && !memcmp(source,result,480000));
    free(source);free(result);unlink(photo_file);
    char *html=NULL;
    size_t html_size=0;
    FILE *md=open_memstream(&html,&html_size);
    markdown_render17(md,"**Bold** and *italic*.\n\n---\n\n- Outer\n  - Inner\n\n| A | B |\n|---|---|\n| 1 | 2 |\n");
    fclose(md);
    assert(strstr(html,"<strong>Bold</strong>") && strstr(html,"<em>italic</em>"));
    assert(strstr(html,"<hr") && strstr(html,"<table>") && strstr(html,"<ul>"));
    free(html);
    const char *previous_data_root=data_root;
    data_root="build/tests/default-photo";
    mkdir(data_root,0700);
    mkdir("build/tests/default-photo/photos",0700);
    unlink("build/tests/default-photo/photo-default-seeded");
    unlink("build/tests/default-photo/photos/LUMEN - Alpine Dawn.pgm");
    photo_seed_default();
    assert(!access("build/tests/default-photo/photos/LUMEN - Alpine Dawn.pgm",R_OK));
    unlink("build/tests/default-photo/photos/LUMEN - Alpine Dawn.pgm");
    photo_seed_default();
    assert(access("build/tests/default-photo/photos/LUMEN - Alpine Dawn.pgm",F_OK));
    data_root=previous_data_root;
    static unsigned char display_type[460*120];
    assert(ui_display_text("07:00",1,96,460,120,display_type));
    int type_ink=0;for(size_t i=0;i<sizeof(display_type);i++)type_ink+=display_type[i]<128;
    assert(type_ink>1000 && type_ink<20000);
    /* Fractions and all text operators now use the same measured math axis. */
    mp="5/4*sin(3/4)*sqrt(4)";mn=math_bad=0;
    int math_root=math_expression(0,0);math_measure(math_root,0);
    assert(!math_bad && mb[math_root].up>0 && mb[math_root].down>0);
    rect(0,0,600,800,255);math_paint(math_root,28,300,0);
    assert(ui_pixels[300*600+32]==0); /* first fraction bar */
    activate_app(app_package_find("lumen.home"));
    settle_app();
    int call_depth=history_count;
    package_call_app(app_package_find("lumen.maze"),"show_help","",27);
    assert(active_app()==app_package_find("lumen.maze") && package_call_count==1 && history_count==call_depth+1);
    settle_app();
    tap17(20,20);
    assert(active_app()==app_package_find("lumen.home") && !package_call_count && history_count==call_depth);
    activate_app(app_package_find("lumen.braintrain"));
    settle_app();
    ui_draw();
    assert(strstr(app_process_frame(),"exercise1"));
    tap17(400,275);
    assert(!strstr(app_process_frame(),"exercise1") && strstr(app_process_frame(),"back\":true"));
    activate_app(app_package_find("lumen.languages"));
    settle_app();
    ui_draw();
    tap17(310,150);
    assert(strstr(app_process_frame(),"selected\":1"));
    int old_lock=options[OPT_LOCK],old_date=options[OPT_LOCK_DATE];
    options[OPT_LOCK]=2;options[OPT_LOCK_DATE]=1;
    sleeping=1;ui_draw();
    for(int i=0;i<200 && !*app_overlay_frame(app_provider_overlay_slot(PROVIDER_SLEEP));i++) {
        usleep(5000);
        app_overlay_poll(app_provider_overlay_slot(PROVIDER_SLEEP));
    }
    assert(app_package_installed(app_package_find("lumen.lock-screen")));
    const char *lock_frame=app_overlay_frame(app_provider_overlay_slot(PROVIDER_SLEEP));
    assert(strstr(lock_frame,"\"geometry\":1"));
    for(int i=0;i<2;i++) {
        char expected[80];
        snprintf(expected,sizeof(expected),"display_text\",\"x\":%d,\"y\":%d",
                 lumen_geometry_encode(20,WIDTH),lumen_geometry_encode(i ? 418 : 285,HEIGHT));
        assert(strstr(lock_frame,expected));
    }
    sleeping=0;options[OPT_LOCK]=old_lock;options[OPT_LOCK_DATE]=old_date;
    char restart_dir[2048], restart_path[2048];
    snprintf(restart_dir,sizeof(restart_dir),"%s/../.update",data_root);
    mkdir(restart_dir,0700);
    snprintf(restart_path,sizeof(restart_path),"%s/relaunch",restart_dir);
    assert(atomic_write(restart_path,"1",1));
    Input network_event={.kind=INPUT_NETWORK};
    assert(ui_input(&network_event)==0);
    unlink(restart_path);
    /* Maps fills the content area, not the status bar; use real Back navigation. */
    assert(activate_app(startup_app()));
    AppIntent maps_intent={.app=app_package_find("lumen.maps"),.kind=INTENT_OPEN};
    assert(app_send(&maps_intent));settle_app();ui_draw();
    assert(active_app()==maps_intent.app && !package_fullscreen);
    assert(!strcmp(status_navigation_title(),tr("Startseite")));
    tap_component17("route");
    assert(app_has_back());
    tap17(20,25);
    assert(active_app()==maps_intent.app);
    assert(!strcmp(status_navigation_title(),tr("Startseite")));
    tap17(20,25);
    assert(active_app()==startup_app());
    puts("PASS Maps uses the regular status bar, route Back, and Home Back.");
    /* Model upgrading an existing Kindle, then reordering and restarting. */
    const char *home_order_root=data_root;
    char order_profile[]="/tmp/lumen-home-order-XXXXXX";
    assert(mkdtemp(order_profile));
    char order_data[2048],trial_dir[2048],trial_file[2048];
    snprintf(order_data,sizeof(order_data),"%s/data",order_profile);
    snprintf(trial_dir,sizeof(trial_dir),"%s/.update",order_profile);
    snprintf(trial_file,sizeof(trial_file),"%s/.update/system-trial",order_profile);
    assert(!mkdir(order_data,0700) && !mkdir(trial_dir,0700));
    const int tetris_id=app_package_find("lumen.tetris");
    assert(tetris_id>=0 && app_package_launcher_order(tetris_id)==137);
    const char *tetris_manifest="build/tests/apps/lumen.tetris/manifest.json";
    char stale[65536];
    FILE *installed_manifest=fopen(tetris_manifest,"rb");
    assert(installed_manifest);
    size_t stale_size=fread(stale,1,sizeof(stale)-1,installed_manifest);
    assert(!ferror(installed_manifest) && feof(installed_manifest));fclose(installed_manifest);
    stale[stale_size]=0;
    char *stale_order=strstr(stale,"\"order\": 137"),*stale_version=strstr(stale,"\"version\": \"1.0.5\"");
    assert(stale_order && stale_version);
    memcpy(stale_order+9," 37",3);
    memcpy(stale_version+12,"1.0.4",5);
    assert(atomic_write(tetris_manifest,stale,stale_size));
    app_packages_scan();
    assert(app_package_launcher_order(tetris_id)==37);
    assert(!strcmp(app_package_version(tetris_id),"1.0.4"));
    data_root=order_data;
    int library_id=app_package_find("lumen.library"),calc_id=app_package_find("lumen.calculator"),
        notes_id=app_package_find("lumen.notes"),keyboard_id=app_package_find("lumen.keyboard");
    char order_path[2048],revision_path[2048];
    local_path(order_path,sizeof(order_path),"launcher-order.txt");
    local_path(revision_path,sizeof(revision_path),"launcher-order-revision");
    assert(!launcher_order_revision_current());
    const char previous[]="1 lumen.calculator\n1 lumen.library\n0 lumen.notes\n1 lumen.keyboard\n";
    assert(atomic_write(order_path,previous,sizeof(previous)-1));
    /* Revision 2 was already written by the previous beta. Neither trial nor
       a failed package seed should consume the next one-time migration. */
    assert(atomic_write(revision_path,"2\n",2));
    assert(atomic_write(trial_file,"1",1));
    launcher_preferences_load(1);
    assert(!launcher_order_revision_current() && launcher_order[0]==calc_id && !launcher_visible[notes_id]);
    assert(system_update_keep() && !system_update_trial());
    ui_refresh_launcher_after_seed(0);
    assert(!launcher_order_revision_current() && launcher_order[0]==calc_id);
    data_root=home_order_root;
    const int seed_ready=app_packages_seed();
    assert(seed_ready && app_package_launcher_order(tetris_id)==137);
    data_root=order_data;
    ui_refresh_launcher_after_seed(seed_ready);
    assert(launcher_order_revision_current());
    const char *front_order[]={"lumen.library","lumen.calculator","lumen.notes","lumen.calendar",
        "lumen.clock","lumen.todo","lumen.settings","lumen.weather","lumen.store","lumen.insights",
        "lumen.home-assistant","lumen.wikipedia"};
    int manage_order[APP_LIMIT],visible_order[APP_LIMIT];
    assert(launcher_manage_indices(manage_order)>12);
    for(int i=0;i<12;i++)
        assert(!strcmp(app_package_key(launcher_order[manage_order[i]]),front_order[i]));
    int visible_count=v1_visible(visible_order);
    const char *games[]={"lumen.adventures","lumen.braintrain","lumen.minesweeper","lumen.hangman",
        "lumen.tetris","lumen.snake","lumen.chess","lumen.tic-tac-toe","lumen.2048","lumen.solitaire",
        "lumen.sudoku","lumen.wordle","lumen.nonograms","lumen.hex","lumen.bingo","lumen.connect-four",
        "lumen.knights-tour","lumen.sokoban","lumen.maze","lumen.crossword","lumen.sliding-puzzle","lumen.frog-solitaire"};
    const int game_count=sizeof(games)/sizeof(*games);
    assert(visible_count>game_count);
    for(int i=0;i<game_count;i++)
        assert(!strcmp(app_package_key(visible_order[visible_count-game_count+i]),games[i]));
    assert(launcher_order[0]==library_id && launcher_order[1]==calc_id && launcher_order[2]==notes_id);
    assert(!launcher_visible[notes_id] && !launcher_visible[keyboard_id]);
    int manual[]={calc_id,library_id};
    launcher_apply(manual,2);
    assert(launcher_save());
    launcher_preferences_load(1);
    assert(launcher_order[0]==calc_id && launcher_order[1]==library_id && !launcher_visible[notes_id]);
    /* Stamp a fresh installation too, before it creates any manually saved order. */
    assert(!unlink(revision_path) && !unlink(order_path));
    launcher_preferences_load(1);
    assert(launcher_order_revision_current() && access(order_path,F_OK));
    assert(launcher_order[0]==library_id && launcher_visible[notes_id]);
    assert(!unlink(revision_path));
    int legacy[OLD_BUILTIN_COUNT*2];
    for(int i=0;i<OLD_BUILTIN_COUNT;i++) {
        legacy[i]=OLD_BUILTIN_COUNT-1-i;
        int id=app_package_find(app_legacy_key(i));
        legacy[OLD_BUILTIN_COUNT+i]=id>=0 && id!=notes_id && app_package_launcher_visible(id);
    }
    assert(app_state_save("launcher-36.bin",legacy,sizeof(legacy)));
    launcher_preferences_load(1);
    assert(launcher_order_revision_current() && launcher_order[0]==library_id);
    assert(!launcher_visible[notes_id]);
    char legacy_path[2048];
    local_path(legacy_path,sizeof(legacy_path),"launcher-36.bin");
    assert(!unlink(legacy_path) && !unlink(revision_path) && !unlink(order_path));
    assert(!rmdir(trial_dir) && !rmdir(order_data) && !rmdir(order_profile));
    data_root=home_order_root;
    launcher_preferences_load(1);
    puts("PASS Home resets an existing order to manifest defaults once and preserves visibility and later changes.");
    puts("PASS delayed game ticks, lossless four-turn photo rotation and shared Markdown emphasis.");
    ui_close();
    engine_shutdown();
    puts("PASS Home Assistant UTF-8 device search, chat/archive paging and inline Reader action.");
    puts("PASS compact popups/nested folder menu, notes back, task editing/checkboxes, calculator "
         "dropdown, inline sleep, clipboard hit limits, warehouse/maze, crossword, journal "
         "editing, model list, Markdown Reader/chrome, local calendar and planet selector.");
}
