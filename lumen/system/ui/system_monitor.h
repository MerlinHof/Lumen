/* Cheap Linux counters. Called only by the foreground Settings monitor; no
 * worker, persistent history, commands, or polling on the firmware side. */
static struct {
    unsigned long long total,idle;
    int64_t sampled;
    int valid;
} system_monitor_cpu;

static int system_monitor_sample_cpu(FILE *file,int64_t now,int reset) {
    unsigned long long ticks[8]={0};
    int n=file ? fscanf(file,"cpu %llu %llu %llu %llu %llu %llu %llu %llu",
        &ticks[0],&ticks[1],&ticks[2],&ticks[3],&ticks[4],&ticks[5],&ticks[6],&ticks[7]) : 0;
    if(n<4) {system_monitor_cpu.valid=0;return -1;}
    unsigned long long total=0,idle=ticks[3]+ticks[4];
    for(int i=0;i<n;i++)total+=ticks[i];
    int value=-1;
    if(!reset && system_monitor_cpu.valid && now>=system_monitor_cpu.sampled &&
       now-system_monitor_cpu.sampled<=15000 && total>system_monitor_cpu.total &&
       idle>=system_monitor_cpu.idle) {
        unsigned long long dt=total-system_monitor_cpu.total,di=idle-system_monitor_cpu.idle;
        if(di<=dt)value=(int)((double)(dt-di)*100.0/(double)dt+0.5);
    }
    system_monitor_cpu.total=total;system_monitor_cpu.idle=idle;
    system_monitor_cpu.sampled=now;system_monitor_cpu.valid=1;
    return value;
}
static void system_monitor_memory(FILE *file,unsigned long long *total,unsigned long long *available) {
    unsigned long long free_kib=0,buffers=0,cached=0;int have_available=0;
    char line[160],key[40];unsigned long long value;
    *total=*available=0;
    while(file && fgets(line,sizeof(line),file)) {
        if(sscanf(line,"%39[^:]: %llu",key,&value)!=2)continue;
        if(!strcmp(key,"MemTotal"))*total=value;
        else if(!strcmp(key,"MemAvailable")){*available=value;have_available=1;}
        else if(!strcmp(key,"MemFree"))free_kib=value;
        else if(!strcmp(key,"Buffers"))buffers=value;
        else if(!strcmp(key,"Cached"))cached=value;
    }
    if(!have_available)*available=free_kib+buffers+cached;
    if(*available>*total)*available=*total;
}
static int package_overlay_front(uint64_t before);
static int system_monitor_visible(void) {
    return !sleeping && !updating && !editor_ui.keyboard && !dropdown &&
           !power_menu && !notification_visible() && !extra_ringing() && package_overlay_front(0)<0;
}
static int system_monitor_reply(const char *data,int action) {
    if((strcmp(data,"start") && strcmp(data,"sample")) || !system_monitor_visible()) {
        system_monitor_cpu.valid=0;
        return package_acknowledge(action,0);
    }
    int reset=!strcmp(data,"start");
    int64_t now=extra_millis();
    if(!reset && system_monitor_cpu.valid && now-system_monitor_cpu.sampled<2000)
        return package_acknowledge(action,0);
    FILE *f=fopen("/proc/stat","r");
    int cpu=system_monitor_sample_cpu(f,now,reset);
    if(f)fclose(f);
    unsigned long long total,available;
    f=fopen("/proc/meminfo","r");
    system_monitor_memory(f,&total,&available);
    if(f)fclose(f);
    unsigned long long uptime=0;int has_uptime=0;
    f=fopen("/proc/uptime","r");
    if(f){has_uptime=fscanf(f,"%llu",&uptime)==1;fclose(f);}
    char *message=NULL;size_t length=0;FILE *out=package_reply(&message,&length,action,1);
    if(!out)return 0;
    fprintf(out,",\"cpu_percent\":%d,\"ram_percent\":%d,\"ram_used_mib\":%llu,\"ram_total_mib\":%llu,"
            "\"uptime_seconds\":%lld,\"host_metrics\":%d",
            cpu,total ? (int)((double)(total-available)*100.0/(double)total+0.5) : -1,
            (total-available)/1024,total/1024,has_uptime ? (long long)uptime : -1LL,device_emulated());
    package_reply_end(out,&message);
    return 1;
}
