#ifndef LUMEN_BATTERY_WARNING_H
#define LUMEN_BATTERY_WARNING_H
#include <ctype.h>

typedef struct { unsigned warned; } BatteryWarning;

/* Unknown/empty telemetry is distinct from a measured 0%. */
static inline int battery_warning_level(const char *text) {
    if(!text)return -1;
    while(isspace((unsigned char)*text))text++;
    if(*text<'0' || *text>'9')return -1;
    int level=0;
    while(*text>='0' && *text<='9') {
        level=level*10+(*text++-'0');
        if(level>100)return -1;
    }
    while(isspace((unsigned char)*text))text++;
    if(*text=='%')text++;
    while(isspace((unsigned char)*text))text++;
    return *text ? -1 : level;
}
static inline int battery_warning_sample(BatteryWarning *warning,int level,int charging,int can_notify) {
    static const int thresholds[]={20,10,5,4,3,2,1,0};
    if(level<0 || level>100 || (charging!=0 && charging!=1))return -1;
    unsigned crossed=0;
    for(unsigned i=0;i<sizeof(thresholds)/sizeof(*thresholds);i++) {
        unsigned bit=1u<<i;
        /* Ignore one-percent discharge jitter. Confirmed charging rearms
           any threshold the battery actually recovered above. */
        if(level>=thresholds[i]+(charging ? 1 : 2))warning->warned&=~bit;
        if(level<=thresholds[i])crossed|=bit;
    }
    if(charging || !can_notify || !(crossed&~warning->warned))return -1;
    /* A delayed sample can cross several thresholds. Notify once at the
       actual level, and treat all crossed thresholds as seen. */
    warning->warned|=crossed;
    return level;
}
#endif
