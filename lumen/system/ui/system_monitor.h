/* Linux counters and bounded volatile history. Collect only on the visible
 * Settings Monitor or an explicit temporary recording with an awake-only sampling deadline. */
static struct {
    unsigned long long total,idle;
    int64_t sampled;
    int valid;
} system_monitor_cpu;

static int system_monitor_sample_cpu(FILE *file,int64_t now,int max_gap) {
    unsigned long long ticks[8]={0};
    int n=file ? fscanf(file,"cpu %llu %llu %llu %llu %llu %llu %llu %llu",
        &ticks[0],&ticks[1],&ticks[2],&ticks[3],&ticks[4],&ticks[5],&ticks[6],&ticks[7]) : 0;
    if(n<4) {system_monitor_cpu.valid=0;return -1;}
    unsigned long long total=0,idle=ticks[3]+ticks[4];
    for(int i=0;i<n;i++)total+=ticks[i];
    int value=-1;
    if(system_monitor_cpu.valid && now>=system_monitor_cpu.sampled &&
       now-system_monitor_cpu.sampled<=max_gap && total>system_monitor_cpu.total &&
       idle>=system_monitor_cpu.idle) {
        unsigned long long dt=total-system_monitor_cpu.total,di=idle-system_monitor_cpu.idle;
        if(di<=dt)value=(int)((double)(dt-di)*100.0/(double)dt+0.5);
    }
    system_monitor_cpu.total=total;system_monitor_cpu.idle=idle;
    system_monitor_cpu.sampled=now;system_monitor_cpu.valid=1;
    return value;
}
static void system_monitor_memory(FILE *file,unsigned long long *total,unsigned long long *available) {
    unsigned long long free_kib=0,buffers=0,cached=0,shmem=0;int have_available=0;
    char line[160],key[40];unsigned long long value;
    *total=*available=0;
    while(file && fgets(line,sizeof(line),file)) {
        if(sscanf(line,"%39[^:]: %llu",key,&value)!=2)continue;
        if(!strcmp(key,"MemTotal"))*total=value;
        else if(!strcmp(key,"MemAvailable")){*available=value;have_available=1;}
        else if(!strcmp(key,"MemFree"))free_kib=value;
        else if(!strcmp(key,"Buffers"))buffers=value;
        else if(!strcmp(key,"Cached"))cached=value;
        else if(!strcmp(key,"Shmem"))shmem=value;
    }
    /* Older Kindle kernels count tmpfs in Cached but cannot discard it
       like flash-backed cache. Do not mask that RAM in the estimate. */
    if(!have_available)*available=free_kib+buffers+(cached>shmem ? cached-shmem : 0);
    if(*available>*total)*available=*total;
}
static int package_overlay_front(uint64_t before);
static int system_monitor_visible(void) {
    return !sleeping && !updating && !editor_ui.keyboard && !dropdown &&
           !power_menu && !notification_visible() && !extra_ringing() && package_overlay_front(0)<0;
}
enum { MONITOR_HISTORY=3601, MONITOR_PLOT=60, MONITOR_FOREGROUND_MS=5000,
       MONITOR_BACKGROUND_MS=1000, MONITOR_RECORDING_MS=1800000 };
typedef struct {int64_t when;signed char cpu,ram;unsigned generation;} MonitorSample;
static unsigned monitor_generation;
static void system_monitor_sleep_transition(void) {
    system_monitor_cpu.valid=0;
    monitor_generation++;
}
static MonitorSample monitor_history[MONITOR_HISTORY];
static unsigned monitor_index,monitor_used;
static int64_t monitor_recording_until,monitor_sampled;
static unsigned long long monitor_ram_total,monitor_ram_available;
static long long monitor_uptime=-1;
static int64_t system_monitor_now(void) {
    struct timespec ts;
#ifdef CLOCK_BOOTTIME
    if(!clock_gettime(CLOCK_BOOTTIME,&ts))
        return (int64_t)ts.tv_sec*1000+ts.tv_nsec/1000000;
#endif
    return extra_millis();
}
static int system_monitor_recording(int64_t now) {
    if(monitor_recording_until<=now){monitor_recording_until=0;return 0;}
    return 1;
}
static void system_monitor_collect(int64_t now,int interval,int recording) {
    if(monitor_used && now>=monitor_sampled && now-monitor_sampled<interval)return;
    FILE *f=fopen("/proc/stat","r");
    int cpu=system_monitor_sample_cpu(f,now,recording ? 5000 : 15000);
    if(f)fclose(f);
    f=fopen("/proc/meminfo","r");
    system_monitor_memory(f,&monitor_ram_total,&monitor_ram_available);
    if(f)fclose(f);
    long long uptime=-1;
    f=fopen("/proc/uptime","r");
    if(f){if(fscanf(f,"%lld",&uptime)!=1)uptime=-1;fclose(f);}
    monitor_uptime=uptime;
    int ram=monitor_ram_total ?
        (int)((double)(monitor_ram_total-monitor_ram_available)*100.0/(double)monitor_ram_total+0.5) : -1;
    monitor_history[monitor_index]=(MonitorSample){now,(signed char)cpu,(signed char)ram,monitor_generation};
    monitor_index=(monitor_index+1)%MONITOR_HISTORY;
    if(monitor_used<MONITOR_HISTORY)monitor_used++;
    monitor_sampled=now;
}
static int system_monitor_wait_at(int64_t now) {
    if(sleeping || updating || !system_monitor_recording(now))return -1;
    int64_t due=monitor_used ? monitor_sampled+MONITOR_BACKGROUND_MS : now;
    if(monitor_recording_until<due)due=monitor_recording_until;
    return due>now ? (int)(due-now) : 1;
}
static int system_monitor_wait(void) {
    return monitor_recording_until ? system_monitor_wait_at(system_monitor_now()) : -1;
}
static void system_monitor_status_tick(void) {
    if(sleeping || updating || !monitor_recording_until)return;
    int64_t now=system_monitor_now();
    if(system_monitor_recording(now))system_monitor_collect(now,MONITOR_BACKGROUND_MS,1);
}
static void system_monitor_fields(FILE *out,int64_t now,int range,int cpu) {
    int bins[MONITOR_PLOT]={0},counts[MONITOR_PLOT]={0};
    int lows[MONITOR_PLOT],highs[MONITOR_PLOT];
    for(int i=0;i<MONITOR_PLOT;i++){lows[i]=101;highs[i]=-1;}
    char links[MONITOR_PLOT+1];
    memset(links,'0',MONITOR_PLOT);links[MONITOR_PLOT]=0;
    MonitorSample previous={0};int previous_bin=-1;
    int min=101,max=-1,last=-1,sum=0,n=0;
    if(monitor_used) {
        MonitorSample latest=monitor_history[(monitor_index+MONITOR_HISTORY-1)%MONITOR_HISTORY];
        if(latest.generation==monitor_generation)last=cpu ? latest.cpu : latest.ram;
    }
    int64_t start=now-(int64_t)range*1000;
    for(unsigned i=0;i<monitor_used;i++) {
        MonitorSample s=monitor_history[(monitor_index+MONITOR_HISTORY-monitor_used+i)%MONITOR_HISTORY];
        int value=cpu ? s.cpu : s.ram;
        if(s.when<start || s.when>now || value<0)continue;
        int bin=(int)((s.when-start)*(MONITOR_PLOT-1)/(range*1000));
        bins[bin]+=value;counts[bin]++;
        if(value<lows[bin])lows[bin]=value;
        if(value>highs[bin])highs[bin]=value;
        int contiguous=previous_bin>=0 && previous.generation==s.generation &&
                       s.when-previous.when<=8000;
        if(!contiguous || previous_bin!=bin)
            links[bin]=previous_bin!=bin && contiguous ? '1' : '0';
        previous=s;previous_bin=bin;
        sum+=value;n++;
        if(value<min)min=value;
        if(value>max)max=value;
    }
    const char *key=cpu ? "cpu" : "ram";
    fprintf(out,",\"%s_percent\":%d,\"%s_min\":%d,\"%s_max\":%d,\"%s_avg\":%d,\"%s_graph\":\"",
            key,last,key,n ? min : -1,key,max,key,n ? (sum+n/2)/n : -1,key);
    for(int i=0;i<MONITOR_PLOT;i++)fprintf(out,"%s%d",i ? "," : "",counts[i] ? bins[i]/counts[i] : -1);
    fprintf(out,"\",\"%s_links\":\"%s\",\"%s_low\":\"",key,links,key);
    for(int i=0;i<MONITOR_PLOT;i++)fprintf(out,"%s%d",i ? "," : "",counts[i] ? lows[i] : -1);
    fprintf(out,"\",\"%s_high\":\"",key);
    for(int i=0;i<MONITOR_PLOT;i++)fprintf(out,"%s%d",i ? "," : "",highs[i]);
    fputc('"',out);
}
static int system_monitor_reply(const char *data,int action) {
    int range=0,record=-1;char tail;
    int wants_record=sscanf(data,"record %d %d %c",&record,&range,&tail)==2;
    int wants_range=sscanf(data,"range %d %c",&range,&tail)==1;
    if(!wants_record && !wants_range && sscanf(data,"sample %d %c",&range,&tail)!=1)
        return package_acknowledge(action,0);
    if((range!=60 && range!=300 && range!=1800 && range!=3600) ||
       (wants_record && record!=0 && record!=1) || !system_monitor_visible())
        return package_acknowledge(action,0);
    int64_t now=system_monitor_now();
    int recording=system_monitor_recording(now);
    if(wants_record) {
        if(!record)monitor_recording_until=0;
        else if(!recording)monitor_recording_until=now+MONITOR_RECORDING_MS;
        recording=system_monitor_recording(now);
    }
    if(!wants_range || !monitor_used)system_monitor_collect(now,recording ? MONITOR_BACKGROUND_MS : MONITOR_FOREGROUND_MS,recording);
    char *message=NULL;size_t length=0;FILE *out=package_reply(&message,&length,action,1);
    if(!out)return 0;
    fprintf(out,",\"ram_used_mib\":%llu,\"ram_total_mib\":%llu,\"uptime_seconds\":%lld,"
            "\"host_metrics\":%d,\"range\":%d,\"recording\":%d,\"recording_left\":%lld",
            (monitor_ram_total-monitor_ram_available)/1024,monitor_ram_total/1024,monitor_uptime,
            device_emulated(),range,recording,recording ? (long long)((monitor_recording_until-now+999)/1000) : 0);
    system_monitor_fields(out,now,range,1);system_monitor_fields(out,now,range,0);
    package_reply_end(out,&message);
    return 1;
}
