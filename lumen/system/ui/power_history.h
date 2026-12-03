/* Daily, unplugged battery history. Awake time is measured only while
 * the LUMEN session is running and the screen is awake. */
enum { BATTERY_DAYS=7 };
typedef struct {
    int day,min,max,last;
    unsigned awake,drain,observed;
} BatteryDay;
static struct { unsigned magic; BatteryDay days[BATTERY_DAYS]; } battery_history;
static int battery_history_loaded, battery_history_dirty;
static int64_t battery_last_wall,battery_last_awake,battery_last_save;
static int battery_last_level=-1,battery_last_charging;
static void battery_history_path(char path[2048]) {
    snprintf(path,2048,"%s/battery-history.bin",data_root);
}
static void battery_history_load(void) {
    if(battery_history_loaded)return;
    battery_history_loaded=1;
    char path[2048];battery_history_path(path);
    FILE *f=fopen(path,"rb");
    if(f) {
        if(fread(&battery_history,sizeof(battery_history),1,f)!=1 ||
           battery_history.magic!=0x42415431)memset(&battery_history,0,sizeof(battery_history));
        fclose(f);
    }
    battery_history.magic=0x42415431;
}
static void battery_history_save(void) {
    if(!battery_history_dirty)return;
    char path[2048];battery_history_path(path);
    if(atomic_write(path,&battery_history,sizeof(battery_history)))battery_history_dirty=0;
}
static void battery_history_sample(void) {
    battery_history_load();
    int64_t now=time(NULL),monotonic=extra_millis()/1000;
    if(now<1577836800)return;
    int day=(int)(now/86400);
    BatteryDay *entry=&battery_history.days[day%BATTERY_DAYS];
    if(entry->day!=day) {
        *entry=(BatteryDay){.day=day,.min=-1,.max=-1,.last=-1};
        battery_history_dirty=1;
    }
    if(!sleeping && battery_last_awake && monotonic>0) {
        int64_t elapsed=monotonic-battery_last_awake;
        if(elapsed>0 && elapsed<=180) {
            entry->awake+=(unsigned)elapsed;
            battery_history_dirty=1;
        }
    }
    battery_last_awake=sleeping ? 0 : monotonic;
    int level=-1;char tail;
    if(sscanf(status_ui.battery,"%d%c",&level,&tail)!=1 || level<0 || level>100)return;
    if(entry->min<0 || level<entry->min)entry->min=level;
    if(level>entry->max)entry->max=level;
    if(entry->last!=level){entry->last=level;battery_history_dirty=1;}
    int64_t elapsed=now-battery_last_wall;
    if(elapsed>=25 || battery_last_level<0 || status_ui.battery_charging!=battery_last_charging) {
        int drop=battery_last_level-level;
        if(!status_ui.battery_charging && !battery_last_charging && battery_last_level>=0 &&
           elapsed>=25 && elapsed<=6*3600 && drop>=0 && drop<=30) {
            entry->drain+=(unsigned)drop;entry->observed+=(unsigned)elapsed;
            battery_history_dirty=1;
        }
        battery_last_level=level;battery_last_charging=status_ui.battery_charging;battery_last_wall=now;
    }
    if(monotonic-battery_last_save>=300){battery_last_save=monotonic;battery_history_save();}
}
static void battery_history_sleep(void) {battery_last_awake=0;}
static void battery_history_fields(FILE *out) {
    battery_history_sample();
    int day=(int)(time(NULL)/86400);
    unsigned total_awake=0,drain=0,seconds=0;
    for(int age=BATTERY_DAYS-1;age>=0;age--) {
        int date=day-age,index=BATTERY_DAYS-1-age;
        BatteryDay b=battery_history.days[(date+BATTERY_DAYS)%BATTERY_DAYS];
        if(b.day!=date)b=(BatteryDay){.min=-1,.max=-1,.last=-1};
        fprintf(out,",\"low%d\":%d,\"high%d\":%d,\"last%d\":%d,\"awake%d\":%u",
                index,b.min,index,b.max,index,b.last,index,b.awake/60);
        if(b.last>=0){
            drain+=b.drain;seconds+=b.observed;total_awake+=b.awake;
        }
    }
    int level=battery_last_level, minutes=-1;
    if(level>=0 && drain>=3 && seconds>=3600 && !status_ui.battery_charging)
        minutes=(int)((uint64_t)level*seconds/(60*drain));
    fprintf(out,",\"level\":%d,\"charging\":%d,\"remaining\":%d,\"awake_week\":%u",
            level,status_ui.battery_charging,minutes,total_awake/60);
}
