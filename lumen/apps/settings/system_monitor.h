/* Host owns the volatile 1 h ring. This app requests samples only on its
 * visible tab; an explicit opt-in lets an awake-only one-second sampler. */
enum { SYSTEM_MONITOR_REPLY=10, SYSTEM_MONITOR_TAB=3,
       MONITOR_PLOT=60, MONITOR_INTERVAL=5000 };
static const int monitor_ranges[]={60,300,1800,3600};
static int monitor_range,monitor_recording,monitor_left,monitor_uptime=-1,monitor_host;
static int monitor_used,monitor_total,monitor_received;
static struct {int current,min,max,avg,graph[MONITOR_PLOT],low[MONITOR_PLOT],high[MONITOR_PLOT];char links[MONITOR_PLOT+1];} monitor_series[2];
static void monitor_request(int reset) {
    (void)reset;
    char data[32];snprintf(data,sizeof(data),"sample %d",monitor_ranges[monitor_range]);
    request("system_monitor",data,SYSTEM_MONITOR_REPLY);
}
static void monitor_choose_range(int range) {
    if(range<0 || range>3 || range==monitor_range)return;
    monitor_range=range;monitor_received=0;
    char data[32];snprintf(data,sizeof(data),"range %d",monitor_ranges[range]);
    request("system_monitor",data,SYSTEM_MONITOR_REPLY);
}
static void monitor_set_recording(int record) {
    char data[32];snprintf(data,sizeof(data),"record %d %d",record,monitor_ranges[monitor_range]);
    request("system_monitor",data,SYSTEM_MONITOR_REPLY);
}
static void monitor_values(const char *key,int *out) {
    char values[MONITOR_PLOT*4+1];
    for(int i=0;i<MONITOR_PLOT;i++)out[i]=-1;
    if(!lumen_string(key,values,sizeof(values)))return;
    const char *p=values;
    for(int i=0;i<MONITOR_PLOT && *p;i++) {
        char *end;long v=strtol(p,&end,10);
        if(end==p || (*end && *end!=','))break;
        out[i]=v>=0 && v<=100 ? (int)v : -1;
        p=*end ? end+1 : end;
    }
}
static void monitor_record(void) {
    if(lumen_number("range")!=monitor_ranges[monitor_range])return;
    monitor_received=1;
    monitor_recording=lumen_number("recording");monitor_left=lumen_number("recording_left");
    monitor_used=lumen_number("ram_used_mib");monitor_total=lumen_number("ram_total_mib");
    monitor_uptime=lumen_number("uptime_seconds");monitor_host=lumen_number("host_metrics");
    for(int k=0;k<2;k++) {
        const char *prefix=k ? "ram" : "cpu";
        char key[24];
        snprintf(key,sizeof(key),"%s_percent",prefix);monitor_series[k].current=lumen_number(key);
        snprintf(key,sizeof(key),"%s_min",prefix);monitor_series[k].min=lumen_number(key);
        snprintf(key,sizeof(key),"%s_max",prefix);monitor_series[k].max=lumen_number(key);
        snprintf(key,sizeof(key),"%s_avg",prefix);monitor_series[k].avg=lumen_number(key);
        snprintf(key,sizeof(key),"%s_links",prefix);
        memset(monitor_series[k].links,0,sizeof(monitor_series[k].links));
        lumen_string(key,monitor_series[k].links,sizeof(monitor_series[k].links));
        snprintf(key,sizeof(key),"%s_graph",prefix);monitor_values(key,monitor_series[k].graph);
        snprintf(key,sizeof(key),"%s_low",prefix);monitor_values(key,monitor_series[k].low);
        snprintf(key,sizeof(key),"%s_high",prefix);monitor_values(key,monitor_series[k].high);
    }
}
static void monitor_graph(int y,const int *samples,const int *low,const int *high,const char *links) {
    enum { LEFT=48, RIGHT=552, HEIGHT=82 };
    ui_paint_surface(28,y-7,544,97,8,255,170);
    ui_paint_line(LEFT,y+HEIGHT/2,RIGHT,y+HEIGHT/2,1,206);
    ui_paint_line(LEFT,y+HEIGHT,RIGHT,y+HEIGHT,1,168);
    if(!monitor_received)return;
    int previous=-1,prior_x=0,prior_y=0;
    /* Do not draw a line over a sleeping or unrecorded gap. */
    for(int i=0;i<MONITOR_PLOT;i++) {
        if(samples[i]<0)continue;
        int x=LEFT+i*(RIGHT-LEFT)/(MONITOR_PLOT-1);
        int hit=y+HEIGHT-(HEIGHT-6)*samples[i]/100;
        if(low[i]>=0 && high[i]>low[i]) {
            int top=y+HEIGHT-(HEIGHT-6)*high[i]/100,bottom=y+HEIGHT-(HEIGHT-6)*low[i]/100;
            if(top<bottom)ui_paint_line(x,top,x,bottom,1,118);
        }
        if(previous>=0 && links[i]=='1')ui_paint_line(prior_x,prior_y,x,hit,2,0);
        else ui_paint_surface(x-2,hit-2,5,5,0,0,-1);
        previous=i;prior_x=x;prior_y=hit;
    }
}
static void monitor_plot(int y,int k) {
    char value[90],stat[16];
    if(monitor_received && k && monitor_total>0)
        snprintf(value,sizeof(value),"%d / %d MiB",monitor_used,monitor_total);
    else value[0]=0;
    lumen_text(28,y,140,31,k ? "RAM" : "CPU",PAINT_HEADING,0,1);
    lumen_text_right(170,y,402,31,value,PAINT_SECONDARY);
    const char *labels[]={word("Aktuell","Current","Actuel"),"Min","Max",word("Mittel","Avg","Moy.")};
    int values[]={monitor_series[k].current,monitor_series[k].min,monitor_series[k].max,monitor_series[k].avg};
    for(int i=0;i<4;i++) {
        if(monitor_received && values[i]>=0)snprintf(stat,sizeof(stat),"%d%%",values[i]);
        else snprintf(stat,sizeof(stat),"—");
        int x=28+i*136;char field[48];
        snprintf(field,sizeof(field),"%s %s",labels[i],stat);
        lumen_text(x,y+31,130,27,field,PAINT_SECONDARY,0,1);
    }
    monitor_graph(y+69,monitor_series[k].graph,monitor_series[k].low,monitor_series[k].high,monitor_series[k].links);
}
static void draw_monitor(void) {
    char value[96];
    const char *ranges[]={word("60 Sek.","60 s","60 s"),"5 min","30 min","1 h"};
    lumen_segments("monitor-range",28,187,544,42,ranges,4,monitor_range);
    lumen_switch_row("monitor-record",28,239,544,48,word("30 Min. im Hintergrund messen",
        "Record in background for 30 min","Enregistrer 30 min en arrière-plan"),monitor_recording);
    if(monitor_recording)
        snprintf(value,sizeof(value),word("Aktiv · %d:%02d verbleiben · jede Sekunde, wenn wach",
            "On · %d:%02d left · every second while awake","Actif · reste %d:%02d · chaque seconde hors veille"),
            monitor_left/60,monitor_left%60);
    else snprintf(value,sizeof(value),"%s",word("Nur im Wachzustand · nicht dauerhaft gespeichert",
        "Awake only · history is not saved","Hors veille · historique non enregistré"));
    lumen_text(28,289,544,30,value,PAINT_SECONDARY,0,1);
    monitor_plot(332,0);
    monitor_plot(504,1);
    if(monitor_received && monitor_uptime>=0) {
        int minutes=monitor_uptime/60,d=minutes/1440,h=minutes/60%24,m=minutes%60;
        if(d>0)snprintf(value,sizeof(value),word("%d T %02d Std %02d Min","%d d %02d h %02d min","%d j %02d h %02d min"),d,h,m);
        else snprintf(value,sizeof(value),"%d h %02d min",h,m);
        lumen_text(28,682,250,34,word("Seit dem Start","Device uptime","Depuis le démarrage"),PAINT_BODY,0,1);
        lumen_text_right(280,682,292,34,value,PAINT_BODY);
    }
    if(monitor_received && monitor_host)lumen_text(28,727,544,31,
        word("Werte des Emulator-Hosts","Emulator host metrics","Mesures de l’hôte de l’émulateur"),PAINT_SECONDARY,0,1);
}
