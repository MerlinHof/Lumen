/* Only the visible System Monitor requests samples. History lives in this
 * foreground app session, not on disk and not in an always-running service. */
enum { SYSTEM_MONITOR_REPLY=10, SYSTEM_MONITOR_TAB=3,
       MONITOR_SAMPLES=30, MONITOR_INTERVAL=5000 };
static int monitor_cpu[MONITOR_SAMPLES],monitor_ram[MONITOR_SAMPLES],monitor_count;
static int monitor_last_cpu=-1,monitor_last_ram=-1,monitor_used,monitor_total,monitor_uptime=-1,monitor_host;
static void monitor_request(int reset) {
    if(reset) {
        monitor_count=0;monitor_last_cpu=monitor_last_ram=monitor_uptime=-1;
        monitor_used=monitor_total=monitor_host=0;
    }
    request("system_monitor",reset ? "start" : "sample",SYSTEM_MONITOR_REPLY);
}
static void monitor_record(void) {
    monitor_last_cpu=lumen_number("cpu_percent");monitor_last_ram=lumen_number("ram_percent");
    monitor_used=lumen_number("ram_used_mib");monitor_total=lumen_number("ram_total_mib");
    monitor_uptime=lumen_number("uptime_seconds");monitor_host=lumen_number("host_metrics");
    if(monitor_count==MONITOR_SAMPLES) {
        memmove(monitor_cpu,monitor_cpu+1,sizeof(monitor_cpu)-sizeof(*monitor_cpu));
        memmove(monitor_ram,monitor_ram+1,sizeof(monitor_ram)-sizeof(*monitor_ram));
        monitor_count--;
    }
    monitor_cpu[monitor_count]=monitor_last_cpu;
    monitor_ram[monitor_count++]=monitor_last_ram;
}
static void monitor_graph(int y,const int *samples) {
    enum { LEFT=48, RIGHT=552, HEIGHT=107 };
    ui_paint_surface(28,y-7,544,122,8,255,170);
    ui_paint_line(LEFT,y+HEIGHT/2,RIGHT,y+HEIGHT/2,1,206);
    ui_paint_line(LEFT,y+HEIGHT,RIGHT,y+HEIGHT,1,168);
    int prior_x=0,prior_y=0;
    for(int i=0;i<monitor_count;i++) {
        if(samples[i]<0 || samples[i]>100){prior_x=0;continue;}
        int x=RIGHT-(monitor_count-1-i)*(RIGHT-LEFT)/(MONITOR_SAMPLES-1);
        int hit=y+HEIGHT-(HEIGHT-6)*samples[i]/100;
        if(prior_x)ui_paint_line(prior_x,prior_y,x,hit,2,0);
        else ui_paint_surface(x-2,hit-2,5,5,0,0,-1);
        prior_x=x;prior_y=hit;
    }
}
static void draw_monitor(void) {
    char value[96];
    const char *unavailable=word("Nicht verfügbar","Unavailable","Indisponible");
    if(monitor_last_cpu>=0)snprintf(value,sizeof(value),"%d%%",monitor_last_cpu);
    else snprintf(value,sizeof(value),"%s",monitor_count ? word("Messung läuft …","Measuring…","Mesure en cours…") : unavailable);
    lumen_text(28,219,220,38,"CPU",PAINT_HEADING,0,1);
    lumen_text_right(253,219,319,38,value,PAINT_BODY);
    monitor_graph(266,monitor_cpu);
    if(monitor_total>0)snprintf(value,sizeof(value),"%d / %d MiB · %d%%",monitor_used,monitor_total,monitor_last_ram);
    else snprintf(value,sizeof(value),"%s",unavailable);
    lumen_text(28,407,220,38,"RAM",PAINT_HEADING,0,1);
    lumen_text_right(253,407,319,38,value,PAINT_BODY);
    monitor_graph(454,monitor_ram);
    if(monitor_uptime>=0) {
        int minutes=monitor_uptime/60,d=minutes/1440,h=minutes/60%24,m=minutes%60;
        if(d>0)snprintf(value,sizeof(value),word("%d T %02d Std %02d Min","%d d %02d h %02d min","%d j %02d h %02d min"),d,h,m);
        else snprintf(value,sizeof(value),"%d h %02d min",h,m);
        lumen_text(28,592,250,34,word("Seit dem Start","Device uptime","Depuis le démarrage"),PAINT_BODY,0,1);
        lumen_text_right(280,592,292,34,value,PAINT_BODY);
    }
    lumen_wrapped(28,645,544,100,monitor_host ? word(
        "Werte des Emulator-Hosts. Messung nur, solange der Monitor sichtbar ist.",
        "Emulator host metrics. Sampling only while the monitor is visible.",
        "Mesures de l’hôte de l’émulateur, uniquement quand le moniteur est visible.") : word(
        "Verlauf der letzten Messungen. Neue Werte etwa alle 5 Sekunden, nur bei sichtbarem Monitor.",
        "Recent samples. Refreshes about every 5 seconds, only while visible.",
        "Mesures récentes, actualisées toutes les 5 secondes environ, uniquement quand le moniteur est visible."),PAINT_SECONDARY,3);
}
