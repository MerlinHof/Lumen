/* Reuse the status sampler; history never schedules extra device wakeups. */
enum { BATTERY_DAYS=366, BATTERY_HALF_HOURS=48, BATTERY_OLD_DAYS=7 };
typedef struct {
    int day,min,max,last;
    unsigned awake,drain,observed;
} BatteryDay;
typedef struct { int bin,level; } BatteryHalfHour;
static struct {
    unsigned magic;
    BatteryDay days[BATTERY_DAYS];
    BatteryHalfHour recent[BATTERY_HALF_HOURS];
} battery_history;
static int battery_history_loaded, battery_history_dirty;
static int64_t battery_rate_at,battery_last_awake,battery_last_save;
static int battery_rate_day,battery_rate_level=-1;
static int battery_last_level=-1,battery_last_charging;
enum { BATTERY_MAGIC_V2=0x42415432, BATTERY_MAGIC_V3=0x42415433 };
static void battery_history_path(char path[2048]) {
    snprintf(path,2048,"%s/battery-history-v3.bin",data_root);
}
static int battery_day_valid(BatteryDay b) {
    return b.day>=18262 && b.last>=0 && b.last<=100 &&
           b.min>=0 && b.min<=b.last && b.max>=b.last && b.max<=100 &&
           b.awake<=86400 && b.drain<=86400 && b.observed<=108000;
}
static void battery_history_load(void) {
    if(battery_history_loaded)return;
    battery_history_loaded=1;
    char path[2048];battery_history_path(path);
    FILE *f=fopen(path,"rb");
    if(!f) {
        snprintf(path,sizeof(path),"%s/battery-history-v2.bin",data_root);
        f=fopen(path,"rb");
    }
    if(f) {
        int ok=fread(&battery_history,sizeof(battery_history),1,f)==1;
        fclose(f);
        if(ok && battery_history.magic==BATTERY_MAGIC_V3)return;
        if(ok && battery_history.magic==BATTERY_MAGIC_V2) {
            /* Retain all charts and awake counters, but not the old mixed-use rate. */
            for(int i=0;i<BATTERY_DAYS;i++) {
                battery_history.days[i].drain=0;
                battery_history.days[i].observed=0;
            }
            battery_history.magic=BATTERY_MAGIC_V3;
            battery_history_dirty=1;
            return;
        }
        memset(&battery_history,0,sizeof(battery_history));
    }
    battery_history.magic=BATTERY_MAGIC_V3;
    snprintf(path,sizeof(path),"%s/battery-history.bin",data_root);
    f=fopen(path,"rb");
    if(f) {
        struct { unsigned magic; BatteryDay days[BATTERY_OLD_DAYS]; } old;
        if(fread(&old,sizeof(old),1,f)==1 && old.magic==0x42415431)
            for(int i=0;i<BATTERY_OLD_DAYS;i++) {
                BatteryDay b=old.days[i];
                if(battery_day_valid(b)) {
                    b.drain=b.observed=0;
                    battery_history.days[b.day%BATTERY_DAYS]=b;
                    battery_history_dirty=1;
                }
            }
        fclose(f);
    }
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
    if(entry->day!=day || (entry->last>=0 && !battery_day_valid(*entry))) {
        *entry=(BatteryDay){.day=day,.min=-1,.max=-1,.last=-1};
        battery_history_dirty=1;
    }
    if(!sleeping && battery_last_awake && monotonic>0) {
        int64_t elapsed=monotonic-battery_last_awake;
        if(elapsed>0 && elapsed<=180 && entry->awake+(unsigned)elapsed<=86400) {
            entry->awake+=(unsigned)elapsed;
            battery_history_dirty=1;
        }
    }
    battery_last_awake=sleeping ? 0 : monotonic;
    int level,charging;
    if(!device_battery_reading(&level,&charging)) {
        battery_rate_level=-1;
        return;
    }
    battery_last_level=level;
    battery_last_charging=charging;
    if(entry->min<0 || level<entry->min)entry->min=level;
    if(level>entry->max)entry->max=level;
    if(entry->last!=level){entry->last=level;battery_history_dirty=1;}
    int bin=(int)(now/1800);
    BatteryHalfHour *recent=&battery_history.recent[bin%BATTERY_HALF_HOURS];
    if(recent->bin!=bin || recent->level!=level) {
        *recent=(BatteryHalfHour){bin,level};
        battery_history_dirty=1;
    }
    if(sleeping || charging || level==100)battery_rate_level=-1;
    else {
        int64_t elapsed=monotonic-battery_rate_at;
        if(battery_rate_level<0 || battery_rate_day!=day || elapsed<0 ||
           elapsed>=25 || level>battery_rate_level) {
            int drop=battery_rate_level-level;
            /* No sleep, boot, clock-correction, or slow sampler gaps. Ignore
               upward gauge corrections and isolated, implausible steps. */
            if(battery_rate_level>=0 && battery_rate_day==day &&
               elapsed>=25 && elapsed<=120 && drop>=0 && drop<=3) {
                entry->drain+=(unsigned)drop;entry->observed+=(unsigned)elapsed;
                battery_history_dirty=1;
            }
            battery_rate_day=day;battery_rate_at=monotonic;battery_rate_level=level;
        }
    }
    if(monotonic<battery_last_save || monotonic-battery_last_save>=900 || !battery_last_save) {
        battery_last_save=monotonic;battery_history_save();
    }
}
static void battery_history_sleep(void) {battery_last_awake=0;battery_rate_level=-1;}
static int battery_chart_values(int hours,int64_t now,int values[53]) {
    if(hours==24) {
        int bin=(int)(now/1800);
        for(int i=0;i<BATTERY_HALF_HOURS;i++) {
            int target=bin-(BATTERY_HALF_HOURS-1-i);
            BatteryHalfHour r=battery_history.recent[(target+BATTERY_HALF_HOURS)%BATTERY_HALF_HOURS];
            values[i]=r.bin==target && r.level>=0 && r.level<=100 ? r.level : -1;
        }
        return BATTERY_HALF_HOURS;
    }
    int days=hours/24,bins=days==365 ? 53 : days;
    int today=(int)(now/86400);
    for(int i=0;i<bins;i++) {
        int start=today-days+1+i*days/bins,end=today-days+1+(i+1)*days/bins;
        values[i]=-1;
        for(int day=end-1;day>=start;day--) {
            BatteryDay b=battery_history.days[(day+BATTERY_DAYS)%BATTERY_DAYS];
            if(b.day==day && battery_day_valid(b)){values[i]=b.last;break;}
        }
    }
    return bins;
}
static void battery_history_fields(FILE *out,int hours) {
    battery_history_sample();
    int64_t now=time(NULL);
    int day=(int)(now/86400);
    unsigned total_awake=0,drain=0,seconds=0,today_awake=0;
    if(now>=1577836800)for(int age=0;age<BATTERY_OLD_DAYS;age++) {
        int date=day-age;
        BatteryDay b=battery_history.days[date%BATTERY_DAYS];
        if(b.day==date && battery_day_valid(b)){
            drain+=b.drain;seconds+=b.observed;total_awake+=b.awake;
            if(!age)today_awake=b.awake;
        }
    }
    int level=battery_last_level, charging=battery_last_charging, minutes=-1;
    int fresh=device_battery_reading(&level,&charging);
    if(!fresh){level=battery_last_level;charging=battery_last_charging;}
    if(fresh && !charging && drain>=5 && seconds>=90*60)
        minutes=(int)(((uint64_t)level*seconds+30*drain)/(60*drain));
    int values[53],count=now>=1577836800 ? battery_chart_values(hours,now,values) : 0;
    fprintf(out,",\"level\":%d,\"charging\":%d,\"remaining\":%d,\"awake_week\":%u,\"awake_today\":%u,\"hours\":%d,\"battery_graph\":\"",
            level,charging,minutes,total_awake/60,today_awake/60,hours);
    for(int i=0;i<count;i++)fprintf(out,"%s%d",i ? "," : "",values[i]);
    fputc('"',out);
}
