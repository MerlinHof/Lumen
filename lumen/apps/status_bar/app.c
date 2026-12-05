#include "lumen_app.h"

/* Status owns presentation and request cadence, Weather owns data and icons. */
enum { WEATHER_ACTION=310, WEATHER_REFRESH_SECONDS=900, WEATHER_MAX_AGE=7200 };
static char status_state[4096],temperature[24];
static int weather_icon,weather_pending,weather_supported,weather_enabled,weather_foreground;
static int64_t weather_due,weather_expires;
static int64_t status_seconds(void) {
    struct timespec now={0};
    clock_gettime(CLOCK_MONOTONIC,&now);
    return now.tv_sec;
}
static void weather_update(void) {
    char app[64];
    lumen_string("front_app",app,sizeof(app));
    int front=!strcmp(app,"lumen.weather");
    int enabled=weather_supported && lumen_number("show_weather");
    if((enabled && !weather_enabled) || (weather_foreground && !front)) {
        weather_due=0;
        temperature[0]=0;
    }
    weather_enabled=enabled;weather_foreground=front;
    if(!enabled) {
        temperature[0]=0;weather_due=0;
        return;
    }
    int64_t now=status_seconds();
    if(now>=weather_expires)temperature[0]=0;
    if(!front && !weather_pending && now>=weather_due) {
        weather_pending=1;
        weather_due=now+WEATHER_REFRESH_SECONDS;
        lumen_overlay_service("lumen.weather","current","",WEATHER_ACTION);
    }
}
static void weather_result(void) {
    char data[2048],reason[24];
    if(lumen_number("action")!=WEATHER_ACTION)return;
    const WireField *ok=wire_get("ok");
    int success=ok && ok->end-ok->value==4 && !memcmp(ok->value,"true",4);
    lumen_string("reason",reason,sizeof(reason));
    weather_pending=0;
    if(!weather_enabled || weather_foreground)return;
    int64_t now=status_seconds();
    if(!success || !wire_bounded_string("data",data,sizeof(data)) || !wire_read(data)) {
        weather_due=now+(!strcmp(reason,"busy") ? 30 : WEATHER_REFRESH_SECONDS);
        return;
    }
    char value[24];
    int icon=lumen_number("icon"),age=lumen_number("age_seconds"),seconds=lumen_number("refresh_after_seconds");
    if(!wire_bounded_string("temperature",value,sizeof(value)) || !*value || strpbrk(value,"\t\r\n") ||
       icon<=0 || icon>IC_LAST || age<0 || age>=WEATHER_MAX_AGE)return;
    snprintf(temperature,sizeof(temperature),"%s",value);
    weather_icon=icon;
    weather_expires=now+WEATHER_MAX_AGE-age;
    weather_due=now+(seconds>=30 && seconds<=WEATHER_REFRESH_SECONDS ? seconds : WEATHER_REFRESH_SECONDS);
}
static void item(const char *id,int x,int width,const char *label,int value,int flag) {
    lumen_cmd("status_item",x,0,width,56);
    fputs(",\"id\":",stdout);lumen_json(id);
    fputs(",\"text\":",stdout);lumen_json(label);
    printf(",\"value\":%d,\"flag\":%d}",value,flag);
}
static void legacy_status(void) {
    char date[24],clock[16],timer[72],percent[16];
    lumen_string("date",date,sizeof(date));
    lumen_string("clock",clock,sizeof(clock));
    lumen_string("timer",timer,sizeof(timer));
    int battery=lumen_number("battery"),back=lumen_number("back");
    int right=581,left=back ? 68 : 24;
    lumen_begin();
    if(back)item("back",0,62,"",0,0);
    if(lumen_number("show_battery")) {
        right-=32;
        item("battery",right,32,"",battery,lumen_number("charging"));
    }
    if(lumen_number("show_percent")) {
        if(right<581)right-=8;
        snprintf(percent,sizeof(percent),"%d%%",battery);
        right-=(int)strlen(percent)*13;
        item("percent",right,(int)strlen(percent)*13,percent,0,0);
    }
    if(lumen_number("show_wifi")) {
        if(right<581)right-=16;
        right-=30;
        item("wifi",right,30,"",0,lumen_number("offline"));
    }
    if(lumen_number("show_clock")) {
        if(right<581)right-=13;
        right-=65;
        item("clock",right,65,clock,0,0);
    }
    if(lumen_number("show_date")) {
        if(right<581)right-=12;
        right-=72;
        item("date",right,72,date,0,0);
    }
    int name_width=right-left-12;
    if(name_width>195)name_width=195;
    if(name_width>0)item("name",left,name_width,"",1,0);
    left+=name_width>0 ? name_width+12 : 0;
    if(*timer && right-left>98)item("timer",left,right-left,timer,0,0);
    lumen_end();
}

static void hud_label(int x,int width,const char *text,int centered,int live,int small,int black) {
    lumen_cmd("hud_text",x,0,width,56);
    fputs(",\"text\":",stdout);lumen_json(text);
    printf(",\"center\":%d,\"live\":%d,\"small\":%d,\"black\":%d}",centered,live,small,black);
}
static void label(int x,int w,const char *text,int centered,int live,int small) {
    hud_label(x,w,text,centered,live,small,0);
}
static void symbol(int x,int y,int width,int icon) {
    lumen_cmd("symbol",x,y,width,width);
    printf(",\"icon\":%d}",icon);
}
static void action(int x,int width,const char *command,const char *package,const char *intent,int compact) {
    if(x<0){width+=x;x=0;}
    if(width>600-x)width=600-x;
    lumen_cmd("overlay_action",x,0,width,56);
    fputs(",\"command\":",stdout);lumen_json(command);
    fputs(",\"app\":",stdout);lumen_json(package);
    fputs(",\"intent\":",stdout);lumen_json(intent);
    if(compact)fputs(",\"compact_feedback\":1",stdout);
    putchar('}');
}
static void meter(int x,int battery,int charging) {
    ui_paint_surface(x,19,30,18,9,0,0);
    ui_paint_surface(x+2,21,26,14,7,255,0);
    ui_paint_surface(x+30,26,2,4,1,0,0);
    int fill=battery<=0 ? 0 : battery>=100 ? 22 : (22*battery+99)/100;
    if(fill>0) {
        /* Fill the fixed inner silhouette, then clip to the charge level.
         * Shrinking a rounded rectangle instead squares off very low fills. */
        ui_paint_surface(x+4,23,22,10,5,0,-1);
        if(fill<22)ui_paint_surface(x+4+fill,23,22-fill,10,0,255,-1);
    }
    if(charging) {
        ui_paint_line(x+18,20,x+11,29,5,255);
        ui_paint_line(x+11,29,x+18,28,5,255);
        ui_paint_line(x+18,28,x+13,35,5,255);
        ui_paint_line(x+18,20,x+11,29,2,0);
        ui_paint_line(x+11,29,x+18,28,2,0);
        ui_paint_line(x+18,28,x+13,35,2,0);
    }
}
static void status(void) {
    char date[24],clock[16],timer[72],percent[16];
    lumen_string("date",date,sizeof(date));
    lumen_string("clock",clock,sizeof(clock));
    lumen_string("timer",timer,sizeof(timer));
    int battery=lumen_number("battery"),back=lumen_number("back");
    int with_weather=*temperature!=0;
    int right=581,left=back ? 55 : 24,battery_left=-1;
    lumen_begin();
    if(back)symbol(9,6,44,IC_BACK);
    if(lumen_number("show_battery")) {
        right-=32;battery_left=right;
        meter(right,battery,lumen_number("charging"));
    }
    if(lumen_number("show_percent")) {
        if(right<581)right-=with_weather ? 4 : 6;
        snprintf(percent,sizeof(percent),"%d%%",battery);
        int width=(int)strlen(percent)*13;
        right-=width;battery_left=right;
        label(right,width,percent,1,0,with_weather);
    }
    if(battery_left>=0)action(battery_left-6,587-battery_left,"battery","","",1);
    if(lumen_number("show_wifi")) {
        if(right<581)right-=with_weather ? 9 : 15;
        right-=30;
        lumen_cmd("wifi_symbol",right,6,30,44);
        printf(",\"offline\":%d}",lumen_number("offline"));
        action(right-5,with_weather ? 39 : 44,"open","lumen.settings","wifi",1);
    }
    if(lumen_number("show_clock")) {
        int width=with_weather ? 54 : 65;
        if(right<581)right-=with_weather ? 5 : 9;
        right-=width;
        label(right,width,clock,1,0,0);
        action(right,width,"open","lumen.clock","clock-face",0);
    }
    if(with_weather) {
        if(right<581)right-=4;
        const int width=right-330<70 ? right-330 : 70;
        if(width>=54) {
            right-=width;
            hud_label(right,width-27,temperature,1,0,1,1);
            symbol(right+width-26,15,26,weather_icon);
            action(right,width,"open","lumen.weather","",1);
        }
    }
    int left_limit=270;
    if(lumen_number("show_date") && right>=373) {
        int date_width=right-332;
        if(date_width>72)date_width=72;
        right-=date_width;
        label(right,date_width,date,1,0,0);
        action(right,date_width,"open","lumen.calendar","",0);
    } else if(with_weather && lumen_number("show_date")) {
        /* All right-hand indicators can be enabled together. Keep the date
         * beside the center chevron instead of silently hiding it. */
        label(208,58,date,1,0,1);
        action(208,58,"open","lumen.calendar","",0);
        left_limit=204;
    }
    if(right>left_limit)right=left_limit;
    int timer_width=*timer ? 29+10*(int)strlen(timer) : 0;
    if(timer_width>right-left-76)timer_width=0;
    int name_width=right-left-12-timer_width;
    if(name_width>195)name_width=195;
    if(name_width>0)label(left,name_width,"",0,1,0);
    if(back)action(0,name_width>7 ? left+name_width+8 : 62,"back","","",1);
    left+=name_width>0 ? name_width+12 : 0;
    if(timer_width) {
        symbol(left,15,25,IC_CLOCK);
        label(left+29,timer_width-29,timer,0,0,1);
        action(left,timer_width,"open","lumen.clock","clock-timer",0);
    }
    int open=lumen_number("control_center_open");
    int edge=open ? 31 : 24,middle=open ? 24 : 31;
    ui_paint_line(292,edge,300,middle,2,0);
    ui_paint_line(300,middle,308,edge,2,0);
    action(271,58,"sheet","lumen.quick-actions","",0);
    lumen_end();
}
int main(void) {
    int overlay=0,surface_api=0;
    while(lumen_next()) {
        if(lumen_is("open")) {
            char role[24];lumen_string("role",role,sizeof(role));
            surface_api=lumen_number("surface_api");
            weather_supported=lumen_number("overlay_services")==1;
            overlay=!strcmp(role,"overlay");lumen_language=lumen_number("language");
            if(!overlay) {
                lumen_begin();
                lumen_page(lumen_language==0 ? "Statusleiste" : lumen_language==2 ? "Barre d’état" : "Status Bar");
                lumen_component_button("settings",lumen_language==0 ? "Einstellungen" :
                    lumen_language==2 ? "Réglages" : "Settings",0);
                lumen_end();
            }
         } else if(overlay && lumen_is("system_state")) {
            if(surface_api>=2) {
                if(strlen(lumen_event)<sizeof(status_state))strcpy(status_state,lumen_event);
                weather_update();
                status();
            } else legacy_status();
        } else if(overlay && lumen_is("overlay_service_result")) {
            weather_result();
            if(*status_state && wire_read(status_state))status();
        }
        else if(!overlay && lumen_is("component"))lumen_open("lumen.settings");
    }
    return 0;
}
