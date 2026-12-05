/* The native component, popup overlay and on-page hit regions must all map
 * through the same persistent tap mode, including old numeric settings. */
#define _GNU_SOURCE
#include "../../lumen/system/ui/ui.c"
#include <assert.h>

static void settle_reader(void) {
    assert(app_process_open(active_app()));
    for(int i=0;i<20;i++){usleep(3000);package_ui_poll();}
    ui_draw();
}
static void tap_reader(int x,int y) {
    Input down={.kind=INPUT_DOWN,.x=x,.y=y},tap={.kind=INPUT_TAP,.x=x,.y=y};
    ui_input(&down);ui_input(&tap);settle_reader();
}
static void reader_control(const char *id) {
    for(int i=0;i<package_component_count;i++)
        if(!strcmp(id,package_components[i].id)) {
            PackageComponent c=package_components[i];
            tap_reader(c.left+c.width/2,c.top+c.height/2);
            return;
        }
    fprintf(stderr,"Missing Reader control: %s\n",id);
    assert(0);
}
static void open_reader_settings(void) {
    assert(!reader_ui.reader_chrome);
    tap_reader(300,70);
    reader_control("settings");
}
static void verify_setting(const char *expected,int mode) {
    static JsonToken tokens[32768];
    Json json;
    assert(json_parse(&json,app_process_frame(),tokens,32768));
    int ui=json_get(&json,0,"ui");char label[128]="";int layout=-1;
    assert(ui>=0);
    for(int i=ui+1;i<json.tokens[ui].next;i=json.tokens[i].next) {
        char id[40],kind[40];
        json_string(&json,json_get(&json,i,"id"),id,sizeof(id));
        json_string(&json,json_get(&json,i,"type"),kind,sizeof(kind));
        if(!strcmp(id,"setting-8") && !strcmp(kind,"dropdown_action"))
            json_string(&json,json_get(&json,i,"text"),label,sizeof(label));
        if(!strcmp(kind,"reader_tap_map"))layout=package_value(&json,i,"layout");
    }
    assert(!strcmp(label,expected) && layout==mode);
    /* Popup and collapsed control both have room for the exact label. */
    int popup_width=textwidth_raw(tr(expected),&small);
    if(popup_width>280-85)fprintf(stderr,"Reader tap label too wide: %s (%d px)\n",expected,popup_width);
    assert(popup_width<=280-85);
    assert(textwidth_raw(tr(label),&caption)<=337-34-16);
}
static void pick_page_three(void) {
    assert(app_process_send("{\"event\":\"page\",\"page\":3}"));
    settle_reader();
    assert(page==3 && !reader_ui.reader_chrome);
}
static void verify_tap(int x,int expected) {
    pick_page_three();
    tap_reader(x,400);
    assert(page==3+expected && reader_ui.reader_chrome==(expected==0));
    if(!expected)tap_reader(300,70);
}
int main(int argc,char **argv) {
    assert(argc==2);
    char dir[2048],books[2048],fdtext[24],private_dir[2048],controls[2048];
    assert(snprintf(dir,sizeof(dir),"%s/data",argv[1])<(int)sizeof(dir));
    assert(snprintf(books,sizeof(books),"%s/books",argv[1])<(int)sizeof(books));
    assert(snprintf(private_dir,sizeof(private_dir),"%s/appdata/lumen.reader",argv[1])<(int)sizeof(private_dir));
    assert(snprintf(controls,sizeof(controls),"%s/reader-controls",private_dir)<(int)sizeof(controls));
    assert(!mkdir(dir,0700) && !mkdir(books,0700));
    data_root=dir;library_root=books;
    int fd=open("/dev/null",O_WRONLY);assert(fd>2);
    snprintf(fdtext,sizeof(fdtext),"%d",fd);assert(!setenv("LUMEN_EMULATOR_DISPLAY_FD",fdtext,1));
    assert(device_init() && engine_init());
    library_scan();ui_init();
    const int old_controls[]={1,0,3};
    assert(package_mkdirs(private_dir));
    assert(atomic_write(controls,(const char*)old_controls,sizeof(old_controls)));
    char text[12000]="";
    for(int i=0;i<84;i++)
        strcat(text,"A quiet autumn morning, a broad river, and a long walk through the woods.\n\n");
    reader_markdown17("Tap zones regression",text,active_app());
    settle_reader();assert(engine_count()>5 && package_document_visible);

    static const char *const labels[3][5]={
        {"Standard","Mehr Platz vorwärts","Breitere Zurück-Zone","Blättern am Rand","Linkshändig"},
        {"Default","More room forward","Wider back zone","Edge turns","Left-handed"},
        {"Par défaut","Zone suivante élargie","Zone de retour élargie","Tourner par les bords","Pour gauchers"},
    };
    static const int modes[]={2,1,0,3,4};
    static const int test_x[][4]={{199,200,399,400},{79,80,-1,-1},{199,200,-1,-1},
                                  {119,120,479,480},{519,520,-1,-1}};
    static const int turns[][4]={{-1,0,0,1},{-1,1,0,0},{-1,1,0,0},
                                 {-1,0,0,1},{1,-1,0,0}};
    for(int language=0;language<3;language++) {
        options[OPT_LANGUAGE]=language;
        app_process_close();settle_reader();
        open_reader_settings();
        verify_setting(labels[language][language==0 ? 2 : 4],language==0 ? 0 : 4);
        for(int row=0;row<5;row++) {
            reader_control("setting-8");
            assert(dropdown && drop_count==5 && drop_visible==5 && drop_first==0);
            for(int i=0;i<5;i++)assert(!strcmp(drop_labels[i],labels[language][i]));
            tap_reader(drop_x+drop_w/2,drop_y+5+row*48+24);
            assert(!dropdown);
            verify_setting(labels[language][row],modes[row]);
            int stored[3];
            FILE *config=fopen(controls,"rb");
            assert(config && fread(stored,sizeof(stored),1,config)==1);
            fclose(config);
            assert(stored[1]==modes[row]);
            reader_control("setting-8");
            assert(dropdown && drop_selected==row && !strcmp(drop_labels[row],labels[language][row]));
            tap_reader(16,123);assert(!dropdown);
            tap_reader(20,20);
            for(int i=0;i<4 && test_x[row][i]>=0;i++)verify_tap(test_x[row][i],turns[row][i]);
            open_reader_settings();
        }
        tap_reader(20,20);
    }
    /* Full process restart after changes: the selected mode and label survive. */
    app_process_close();settle_reader();open_reader_settings();
    verify_setting(labels[2][4],4);
    ui_close();device_close();engine_shutdown();
    puts("PASS native Reader tap-zone dropdown, labels, live hit boundaries, and persisted legacy/changed modes in DE/EN/FR.");
    return 0;
}
