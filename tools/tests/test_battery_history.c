#define _GNU_SOURCE
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
static const char *data_root;
static int sleeping;
static time_t clock_fixture;
static int64_t monotonic_fixture=1000000;
static int64_t extra_millis(void){return monotonic_fixture;}
static int level_fixture=34,charging_fixture,reading_fixture=1;
static int device_battery_reading(int *level,int *charging){
    if(!reading_fixture)return 0;
    *level=level_fixture;*charging=charging_fixture;return 1;
}
static void advance(int seconds) {clock_fixture+=seconds;monotonic_fixture+=(int64_t)seconds*1000;}
static int atomic_write(const char *path,const void *data,size_t size){
    FILE *f=fopen(path,"wb");
    if(!f)return 0;
    int ok=fwrite(data,1,size,f)==size;
    return fclose(f)==0 && ok;
}
#define time(ignored) (clock_fixture)
#include "../../lumen/system/ui/power_history.h"
#undef time

static int remaining(void) {
    char *result=NULL;size_t bytes=0;
    FILE *out=open_memstream(&result,&bytes);assert(out);
    battery_history_fields(out,24);
    assert(!fclose(out));
    char *field=strstr(result,"\"remaining\":");assert(field);
    int minutes=atoi(field+strlen("\"remaining\":"));
    free(result);
    return minutes;
}
int main(void) {
    char dir[]="/tmp/lumen-battery-history-XXXXXX",path[2048],current_path[2048];
    data_root=mkdtemp(dir);assert(data_root);
    int day=21000;
    clock_fixture=(time_t)day*86400+123;
    struct {unsigned magic; BatteryDay days[7];} legacy={.magic=0x42415431};
    legacy.days[2]=(BatteryDay){.day=day-2,.min=64,.max=86,.last=70,.awake=600};
    snprintf(path,sizeof(path),"%s/battery-history.bin",dir);
    assert(atomic_write(path,&legacy,sizeof(legacy)));
    level_fixture=34;battery_history_sample();
    int values[53];
    assert(battery_chart_values(24,clock_fixture,values)==48 && values[46]==-1 && values[47]==34);
    assert(battery_chart_values(168,clock_fixture,values)==7 && values[4]==70 && values[5]==-1 && values[6]==34);
    assert(battery_chart_values(720,clock_fixture,values)==30 && values[27]==70 && values[29]==34);
    assert(battery_chart_values(8760,clock_fixture,values)==53 && values[0]==-1 && values[52]==34);

    clock_fixture+=1800;monotonic_fixture+=1800000;
    level_fixture=31;battery_history_sample();
    assert(battery_chart_values(24,clock_fixture,values)==48 && values[46]==34 && values[47]==31);
    assert(remaining()==-1); /* old wall time did not count */
    int index=day%BATTERY_DAYS;
    for(int i=1;i<=180;i++){
        advance(30);
        level_fixture=31-i/36;
        battery_history_sample();
    }
    assert(battery_history.days[index].drain==5);
    assert(battery_history.days[index].observed==5400);
    assert(remaining()==468);
    battery_history_sleep();advance(30);level_fixture=25;assert(remaining()==450);
    assert(battery_history.days[index].drain==5); /* even brief sleep intervals break continuity */
    advance(300);level_fixture=24;assert(remaining()==432);
    assert(battery_history.days[index].observed==5400);
    charging_fixture=1;assert(remaining()==-1);
    advance(30);charging_fixture=0;level_fixture=100;assert(remaining()>=0);
    advance(30);assert(remaining()>=0);
    assert(battery_history.days[index].observed==5400);
    reading_fixture=0;assert(remaining()==-1);
    reading_fixture=1;level_fixture=31;assert(remaining()>=0);
    battery_history_save();
    battery_history_loaded=0;memset(&battery_history,0,sizeof(battery_history));battery_history_load();
    assert(battery_chart_values(24,clock_fixture,values)==48 && values[47]==31);
    assert(battery_chart_values(168,clock_fixture,values)==7 && values[4]==70 && values[6]==31);
    assert(battery_history.days[index].observed==5400 && battery_history.days[index].drain==5);
    char v2_path[2048];
    snprintf(v2_path,sizeof(v2_path),"%s/battery-history-v2.bin",dir);
    battery_history.magic=BATTERY_MAGIC_V2;
    assert(atomic_write(v2_path,&battery_history,sizeof(battery_history)));
    battery_history_path(current_path);assert(!unlink(current_path));
    battery_history_loaded=0;memset(&battery_history,0,sizeof(battery_history));battery_history_load();
    assert(battery_history.magic==BATTERY_MAGIC_V3);
    assert(battery_history.days[index].observed==0 && battery_history.days[index].drain==0);
    assert(battery_chart_values(24,clock_fixture,values)==48 && values[47]==31);
    assert(!unlink(v2_path));
    clock_fixture+=(time_t)365*86400;
    assert(battery_chart_values(8760,clock_fixture,values)==53 && values[0]==-1);
    battery_history_path(current_path);unlink(current_path);unlink(path);rmdir(dir);
    puts("PASS Battery history and active-use service: migration, chart ranges, disconnected timing, charging/sleep/gap exclusion and fresh readings.");
}
