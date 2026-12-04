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
static struct {char battery[16];int battery_charging;} status_ui;
static int atomic_write(const char *path,const void *data,size_t size){
    FILE *f=fopen(path,"wb");
    if(!f)return 0;
    int ok=fwrite(data,1,size,f)==size;
    return fclose(f)==0 && ok;
}
#define time(ignored) (clock_fixture)
#include "../../lumen/system/ui/power_history.h"
#undef time

int main(void) {
    char dir[]="/tmp/lumen-battery-history-XXXXXX",path[2048],current_path[2048];
    data_root=mkdtemp(dir);assert(data_root);
    int day=21000;
    clock_fixture=(time_t)day*86400+123;
    struct {unsigned magic; BatteryDay days[7];} legacy={.magic=0x42415431};
    legacy.days[2]=(BatteryDay){.day=day-2,.min=64,.max=86,.last=70,.awake=600};
    snprintf(path,sizeof(path),"%s/battery-history.bin",dir);
    assert(atomic_write(path,&legacy,sizeof(legacy)));
    strcpy(status_ui.battery,"34");battery_history_sample();
    int values[53];
    assert(battery_chart_values(24,clock_fixture,values)==48 && values[46]==-1 && values[47]==34);
    assert(battery_chart_values(168,clock_fixture,values)==7 && values[4]==70 && values[5]==-1 && values[6]==34);
    assert(battery_chart_values(720,clock_fixture,values)==30 && values[27]==70 && values[29]==34);
    assert(battery_chart_values(8760,clock_fixture,values)==53 && values[0]==-1 && values[52]==34);

    clock_fixture+=1800;monotonic_fixture+=1800000;
    strcpy(status_ui.battery,"31");battery_history_sample();
    assert(battery_chart_values(24,clock_fixture,values)==48 && values[46]==34 && values[47]==31);
    battery_history_save();
    battery_history_loaded=0;memset(&battery_history,0,sizeof(battery_history));battery_history_load();
    assert(battery_chart_values(24,clock_fixture,values)==48 && values[46]==34 && values[47]==31);
    assert(battery_chart_values(168,clock_fixture,values)==7 && values[4]==70 && values[6]==31);
    clock_fixture+=(time_t)365*86400;
    assert(battery_chart_values(8760,clock_fixture,values)==53 && values[0]==-1);
    battery_history_path(current_path);unlink(current_path);unlink(path);rmdir(dir);
    puts("PASS legacy Battery history migration, 24-hour persistence, four windows and expired samples.");
}
