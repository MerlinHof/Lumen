#include "../defaults.h"
#include "../../../tools/sdk/lumen_device_preferences.h"

#define DEVICE_PREFERENCE(name, option) {name, OPT_##option},
static const struct { const char *name; int option; } device_preferences[]={
    LUMEN_DEVICE_PREFERENCES(DEVICE_PREFERENCE)
};
#undef DEVICE_PREFERENCE

static int settings_autostart(int enabled) {
    char path[2048];local_path(path,sizeof(path),"../DISABLE_AUTOSTART");
#ifndef LUMEN_HOST
    if(enabled && access("/etc/upstart/lumen.conf",F_OK) &&
        system("/bin/sh /mnt/us/lumen/install-autostart.sh")!=0)return 0;
#endif
    if(enabled){if(unlink(path) && errno!=ENOENT)return 0;}
    else if(!atomic_write(path,"",0))return 0;
    options[OPT_AUTOSTART]=enabled;library_settings_save();return 1;
}
static int emulator_bluetooth_discovery;
static int emulator_wifi_connected=1;
static int airplane_mode,airplane_loaded,airplane_wifi,airplane_bluetooth;
static void settings_airplane_file(char path[2048]) {
    snprintf(path,2048,"%s/airplane-mode.txt",data_root);
}
static void settings_airplane_init(void) {
    if(airplane_loaded)return;
    airplane_loaded=1;
    char path[2048],tail;settings_airplane_file(path);
    FILE *f=fopen(path,"r");
    if(!f)return;
    int wifi,bluetooth;
    if(fscanf(f,"%d %d %c",&wifi,&bluetooth,&tail)==2 && wifi>=0 && wifi<=1 &&
       bluetooth>=-1 && bluetooth<=1){
        airplane_wifi=wifi;airplane_bluetooth=bluetooth;airplane_mode=1;
        if(device_wifi_enabled())device_wifi(0);
        if(device_capabilities().bluetooth==1)device_bluetooth(0);
    }
    fclose(f);
}
static int settings_airplane_enabled(void) {
    settings_airplane_init();return airplane_mode;
}
static int settings_airplane_set(int enabled) {
    settings_airplane_init();
    if(enabled==airplane_mode)return 1;
    wifi_join_poll();
    if(wifi_join.child>0)return 0;
    char path[2048],value[16];settings_airplane_file(path);
    int wifi=device_wifi_enabled(),bluetooth=device_capabilities().bluetooth;
    int new_wifi=enabled ? 0 : airplane_wifi;
    int new_bluetooth=enabled ? 0 : airplane_bluetooth;
    if(wifi!=new_wifi && !device_wifi(new_wifi))return 0;
    if(bluetooth>=0 && new_bluetooth>=0 && bluetooth!=new_bluetooth && !device_bluetooth(new_bluetooth)) {
        if(wifi!=new_wifi)device_wifi(wifi);
        return 0;
    }
    int stored;
    if(enabled) {
        int n=snprintf(value,sizeof(value),"%d %d\n",wifi,bluetooth);
        stored=atomic_write(path,value,(size_t)n);
    } else stored=!unlink(path) || errno==ENOENT;
    if(!stored) {
        if(wifi!=new_wifi)device_wifi(wifi);
        if(bluetooth>=0 && new_bluetooth>=0 && bluetooth!=new_bluetooth)device_bluetooth(bluetooth);
        return 0;
    }
    if(enabled){airplane_wifi=wifi;airplane_bluetooth=bluetooth;}
    airplane_mode=enabled;wifi_ui.enabled=new_wifi;
    if(!new_wifi){
        connect_stop();
        if(!device_emulated())network_disconnect();
        wifi_ui.ssid[0]=0;wifi_count=0;wifi_ui.scanning=0;
    }
    if(enabled)emulator_bluetooth_discovery=0;
    status_ui.status_time=0;
    return 1;
}
/* Old Settings packages send just the page and still expect six rows. */
static int settings_wifi_page(const char *data,int *page) {
    int requested=0;*page=0;
    return sscanf(data,"%d %d",page,&requested)==2 && requested==LUMEN_WIFI_PAGE_SIZE ?
        LUMEN_WIFI_PAGE_SIZE : 6;
}
static int settings_emulated_wifi(const char *operation,const char *data,int action) {
    int on=device_wifi_enabled();
    if(!strcmp(operation,"wifi_power")) {
        if(strcmp(data,"0") && strcmp(data,"1"))return package_acknowledge(action,0);
        return package_acknowledge(action,device_wifi(*data=='1'));
    }
    if(!strcmp(operation,"wifi_connect")) {
        if(!on || (strncmp(data,"LUMEN Demo",10) || (data[10] && data[10]!='\n')))
            return package_acknowledge(action,0);
        emulator_wifi_connected=1;
        return package_acknowledge(action,1);
    }
    if(!strcmp(operation,"wifi_forget"))emulator_wifi_connected=0;
    if(strcmp(operation,"wifi_list"))return package_acknowledge(action,1);
    char *message=NULL;size_t length=0;FILE *out=package_reply(&message,&length,action,1);
    if(!out)return 0;
    int page,rows=settings_wifi_page(data,&page);
    fprintf(out,",\"enabled\":%d,\"busy\":0,\"count\":%d,\"page\":0,\"page_size\":%d,\"connection\":%d",
            on,on,rows,on && emulator_wifi_connected ? 2 : 3);
    fprintf(out,",\"airplane\":%d",settings_airplane_enabled());
    if(on)fputs(",\"name0\":\"LUMEN Demo\",\"locked0\":0",out);
    if(on && emulator_wifi_connected)fputs(",\"saved0\":1,\"connected0\":1",out);
    package_reply_end(out,&message);return 1;
}
static int settings_wifi_operation(const char *operation,const char *data,int action) {
    if(!strcmp(operation,"wifi_start")) {
        if(settings_airplane_enabled()) {
            wifi_ui.enabled=0;wifi_count=0;return package_acknowledge(action,1);
        }
        wifi_join_poll();
        if(wifi_join.state!=1)wifi_open();
        return package_acknowledge(action,1);
    }
    if(!strcmp(operation,"wifi_scan")) {
        wifi_ui.scanning=network_scan();return package_acknowledge(action,wifi_ui.scanning);
    }
    if(!strcmp(operation,"wifi_power")) {
        if(strcmp(data,"0") && strcmp(data,"1"))return package_acknowledge(action,0);
        wifi_join_poll();
        if(wifi_join.child>0)return package_acknowledge(action,0);
        wifi_join.state=0;wifi_join.reason[0]=0;
        int enabled=*data=='1';
        if(!device_wifi(enabled))return package_acknowledge(action,0);
        wifi_ui.enabled=enabled;
        if(enabled)wifi_open();
        else {
            connect_stop();network_disconnect();
            wifi_ui.ssid[0]=0;wifi_count=0;wifi_ui.scanning=0;
        }
        return package_acknowledge(action,1);
    }
    if(!strcmp(operation,"wifi_connect") || !strcmp(operation,"wifi_forget")) {
        const char *end=strchr(data,'\n');size_t len=end ? (size_t)(end-data) : strlen(data);
        if(!len || len>128)return package_acknowledge(action,0);
        for(int i=0;i<wifi_count;i++)if(strlen(wifi_networks[i].ssid)==len && !memcmp(data,wifi_networks[i].ssid,len)) {
            int ok;
            if(!strcmp(operation,"wifi_forget")) {
                int connected=!strcmp(wifi_networks[i].ssid,wifi_ui.ssid);
                ok=network_forget(i);
                if(ok && connected){connect_stop();network_disconnect();wifi_ui.ssid[0]=0;}
            } else return package_acknowledge(action,wifi_join_start(i,end ? end+1 : ""));
            if(!ok)ui_message(network_error());
            return package_acknowledge(action,ok);
        }
        return package_acknowledge(action,0);
    }
    if(strcmp(operation,"wifi_list"))return 0;
    wifi_join_poll();
    if(wifi_ui.enabled && wifi_join.state!=1) {
        char previous[sizeof(wifi_ui.ssid)];
        snprintf(previous,sizeof(previous),"%s",wifi_ui.ssid);
        network_status(wifi_ui.ssid,sizeof(wifi_ui.ssid));
        if(wifi_ui.scanning || strcmp(previous,wifi_ui.ssid))network_results();
        wifi_ui.scanning=0;
    }
    int page,rows=settings_wifi_page(data,&page);
    if(page<0 || page>128 || page*rows>=wifi_count)page=0;
    char *message=NULL;size_t length=0;FILE *out=package_reply(&message,&length,action,1);
    if(!out)return 0;
    fprintf(out,",\"enabled\":%d,\"busy\":%d,\"count\":%d,\"page\":%d,\"page_size\":%d",
        wifi_ui.enabled,wifi_ui.scanning,wifi_count,page,rows);
    fprintf(out,",\"connection\":%d,\"airplane\":%d",wifi_join.state,settings_airplane_enabled());
    if(*wifi_join.reason)package_field(out,"connection_error",wifi_join.reason);
    for(int i=0;i<rows && page*rows+i<wifi_count;i++) {
        WifiNetwork *n=&wifi_networks[page*rows+i];
        char field[24];snprintf(field,sizeof(field),"name%d",i);package_field(out,field,n->ssid);
        fprintf(out,",\"saved%d\":%d,\"locked%d\":%d,\"connected%d\":%d",
            i,!!n->saved,i,!!strstr(n->flags,"WPA"),i,!strcmp(n->ssid,wifi_ui.ssid));
    }
    package_reply_end(out,&message);return 1;
}
#include "system_monitor.h"
static int package_device(const char *operation,const char *data,int action,int legacy) {
    int provider=app_package_provider_id(PROVIDER_DEVICE_CONTROL);
    if(provider<0 || app_process_owner()!=provider || active_app()!=provider)
        return package_acknowledge(action,0);
    if(!strcmp(operation,"system_monitor"))return system_monitor_reply(data,action);
    if(!strcmp(operation,"airplane")) {
        if(strcmp(data,"0") && strcmp(data,"1"))return package_acknowledge(action,0);
        if(!settings_airplane_set(*data=='1')) {
            ui_message("Flugmodus konnte nicht geändert werden.");
            return package_acknowledge(action,0);
        }
        return package_acknowledge(action,1);
    }
    if(settings_airplane_enabled() &&
       (!strcmp(operation,"wifi_connect") || !strcmp(operation,"wifi_scan") ||
        (!strcmp(operation,"wifi_power") && *data=='1') ||
        (!strcmp(operation,"bluetooth") && *data=='1')))return package_acknowledge(action,0);
    if(!strncmp(operation,"wifi_",5))return device_emulated() ?
        settings_emulated_wifi(operation,data,action) : settings_wifi_operation(operation,data,action);
    if(!strcmp(operation,"battery")) {
        int hours=168;
        char tail;
        if(*data && (sscanf(data,"%d %c",&hours,&tail)!=1 ||
           (hours!=24 && hours!=168 && hours!=720 && hours!=8760)))return package_acknowledge(action,0);
        char *message=NULL;size_t length=0;FILE *out=package_reply(&message,&length,action,1);
        if(!out)return 0;
        battery_history_fields(out,hours);
        fprintf(out,",\"low_battery_warnings\":%d",options[OPT_LOW_BATTERY_WARNINGS]);
        package_reply_end(out,&message);
        return 1;
    }
    if(!strcmp(operation,"beta")) {
        if(strcmp(data,"0") && strcmp(data,"1"))return package_acknowledge(action,0);
        return package_acknowledge(action,release_set_beta(*data=='1'));
    }
    if(!strcmp(operation,"bluetooth_scan") || !strcmp(operation,"bluetooth_speaker")) {
        if(!device_emulated() || device_capabilities().bluetooth!=1)return package_acknowledge(action,0);
        if(!strcmp(operation,"bluetooth_scan"))emulator_bluetooth_discovery=1;
        else if(emulator_bluetooth_discovery)
            return package_acknowledge(action,device_bluetooth_connect(device_bluetooth_connection()!=1));
        return package_acknowledge(action,1);
    }
    if(!strcmp(operation,"brightness") || !strcmp(operation,"bluetooth")) {
        char *end;
        long value=strtol(data,&end,10);
        if(end==data || *end || value<0 || value>100)return package_acknowledge(action,0);
        int ok=!strcmp(operation,"brightness") ? device_brightness((int)value) : device_bluetooth((int)value);
        if(ok && device_emulated() && !strcmp(operation,"bluetooth") && !value)
            emulator_bluetooth_discovery=0;
        return package_acknowledge(action,ok);
    }
    if(!strcmp(operation,"preference")) {
        char name[32],tail;
        int value;
        if(sscanf(data,"%31s %d %c",name,&value,&tail)!=2)return package_acknowledge(action,0);
        size_t count=sizeof(device_preferences)/sizeof(*device_preferences);
        size_t index=0;
        if(legacy) {
            char *end;
            unsigned long position=strtoul(name,&end,10);
            index=*end || position>=count ? count : position;
        } else {
            while(index<count && strcmp(name,device_preferences[index].name))index++;
        }
        if(index>=count)return package_acknowledge(action,0);
        int option=device_preferences[index].option;
        if(value<0 || value>option_maximum[option])return package_acknowledge(action,0);
        int old=options[option];
        options[option]=value;
        if(!library_options_save()) {
            options[option]=old;
            return package_acknowledge(action,0);
        }
        if(option==OPT_ZONE)extra_zone();
        if(option==OPT_AUTO_TIME && value && !service_busy())service_start(SERVICE_TIME, "");
        return package_acknowledge(action,1);
    }
    if(!strcmp(operation,"sleep")) {
        char *end;
        long value=strtol(data,&end,10);
        if(end==data || *end)return package_acknowledge(action,0);
        int valid=0;
        for(size_t i=0;i<sizeof(sleep_durations)/sizeof(*sleep_durations);i++)
            valid|=value==sleep_durations[i];
        if(!valid)return package_acknowledge(action,0);
        char canonical[12],path[2048];
        snprintf(canonical,sizeof(canonical),"%d",(int)value);
        local_path(path,sizeof(path),"auto-sleep16.txt");
        if(!atomic_write(path,canonical,strlen(canonical)))return package_acknowledge(action,0);
        auto_sleep_minutes=(int)value;
        return package_acknowledge(action,1);
    }
    if(!strcmp(operation,"time")) {
        int y,m,d,h,min;char tail;
        int ok=sscanf(data,"%d-%d-%d %d:%d%c",&y,&m,&d,&h,&min,&tail)==5 && system_set_time(y,m,d,h,min);
        if(ok)status_ui.status_time=0;
        return package_acknowledge(action,ok);
    }
    if(!strcmp(operation,"check"))return package_acknowledge(action,release_start(0));
    if(!strcmp(operation,"install")) {
        int state=release_state();
        if(state!=4 && (state!=3 || !release_start(1)))return package_acknowledge(action,0);
        connect_stop();device_hold_awake(1);updating=1;update_error=NULL;full=1;pressed=-1;
        return 1;
    }
    if(!strcmp(operation,"autostart")) {
        if(strcmp(data,"0") && strcmp(data,"1"))return package_acknowledge(action,0);
        return package_acknowledge(action,settings_autostart(*data=='1'));
    }
    if(!strcmp(operation,"export") || !strcmp(operation,"import")) {
        char path[2048];local_path(path,sizeof(path),"../LUMEN-Einstellungen.txt");
        int ok=!strcmp(operation,"export") ? library_config_export(path) : library_config_import(path);
        return package_acknowledge(action,ok);
    }
    if(!strcmp(operation,"amazon")){package_exit_requested=1;return 1;}
    if(!strcmp(operation,"reset")) {
        library_defaults();library_settings_save();settings_autostart(1);
        auto_sleep_minutes=10;extra_write_text("auto-sleep16.txt","10");
        return package_acknowledge(action,1);
    }
    if(!strcmp(operation,"app_change")) {
        char key[64],verb[12],tail;
        if(sscanf(data,"%11s %63s %c",verb,key,&tail)!=2)return package_acknowledge(action,0);
        int app=app_package_find(key),indices[APP_LIMIT],n=launcher_manage_indices(indices),pos=-1;
        for(int i=0;i<n;i++)if(launcher_order[indices[i]]==app){pos=i;break;}
        if(pos<0 || app_package_system_only(app))return package_acknowledge(action,0);
        if(!strcmp(verb,"remove"))return package_acknowledge(action,app_package_can_remove(app) && app_package_remove(key));
        if(!strcmp(verb,"visible"))launcher_visible[app]^=1;
        else {
            int delta=!strcmp(verb,"up") ? -1 : !strcmp(verb,"down") ? 1 : 0;
            if(!delta || pos+delta<0 || pos+delta>=n ||
               app_package_system_only(launcher_order[indices[pos+delta]]))return package_acknowledge(action,0);
            launcher_order[indices[pos]]=launcher_order[indices[pos+delta]];
            launcher_order[indices[pos+delta]]=app;
        }
        v1_dirty=1;v1_save();return package_acknowledge(action,1);
    }
    int apps=!strcmp(operation,"apps"),storage=!strcmp(operation,"storage");
    if(!apps && !storage && strcmp(operation,"state"))return 0;
    char *message=NULL;size_t length=0;FILE *out=package_reply(&message,&length,action,1);
    if(!out)return 0;
    if(apps) {
        int indices[APP_LIMIT],count=launcher_manage_indices(indices),page=atoi(data);
        if(page<0 || page>APP_LIMIT || page*8>=count)page=count ? (count-1)/8 : 0;
        int movable=0;
        while(movable<count && !app_package_system_only(launcher_order[indices[movable]]))movable++;
        fprintf(out,",\"count\":%d,\"page\":%d,\"movable\":%d",count,page,movable);
        for(int r=0;r<8 && page*8+r<count;r++) {
            int app=launcher_order[indices[page*8+r]];char field[32];
            snprintf(field,sizeof(field),"id%d",r);package_field(out,field,app_package_key(app));
            snprintf(field,sizeof(field),"name%d",r);package_field(out,field,tr(app_definition(app)->name));
            snprintf(field,sizeof(field),"version%d",r);package_field(out,field,app_package_version(app));
            fprintf(out,",\"visible%d\":%d,\"remove%d\":%d,\"system%d\":%d",r,launcher_visible[app],r,
                    app_package_can_remove(app),r,app_package_system_only(app));
        }
    } else if(storage) {
        storage_scan();
        uint64_t free=storage_free<storage_total ? storage_free : storage_total;
        uint64_t books=storage_books<storage_total-free ? storage_books : storage_total-free;
        uint64_t system=storage_system<storage_total-free-books ? storage_system : storage_total-free-books;
        uint64_t sizes[]={books,system,storage_firmware,storage_total-free-books-system,free};
        uint64_t total=storage_total+storage_firmware;char label[40];
        storage_size(label,sizeof(label),total);package_field(out,"total",label);
        for(int i=0;i<5;i++){
            char field[20];snprintf(field,sizeof(field),"size%d",i);
            storage_size(label,sizeof(label),sizes[i]);package_field(out,field,label);
            fprintf(out,",\"ratio%d\":%d",i,total ? (int)(1000.0*sizes[i]/total) : 0);
        }
    } else {
        release_poll();
        DeviceCapabilities caps=device_capabilities();
        fprintf(out,",\"hardware_controls\":1,\"brightness\":%d,\"bluetooth\":%d,\"airplane\":%d",caps.brightness,caps.bluetooth,settings_airplane_enabled());
        fprintf(out,",\"beta_updates\":%d,\"emulated\":%d,\"bluetooth_discovery\":%d,\"bluetooth_connected\":%d,\"bluetooth_remote\":%d",
                release_beta_enabled(),device_emulated(),emulator_bluetooth_discovery,device_bluetooth_connection(),device_bluetooth_remote());
        for(size_t i=0;i<sizeof(device_preferences)/sizeof(*device_preferences);i++) {
            int value=options[device_preferences[i].option];
            if(legacy)fprintf(out,",\"p%zu\":%d",i,value);
            else fprintf(out,",\"%s\":%d",device_preferences[i].name,value);
        }
        fprintf(out,",\"sleep\":%d,\"autostart\":%d,\"release\":%d",auto_sleep_minutes,options[OPT_AUTOSTART],release_state());
        package_field(out,"version",LUMEN_VERSION);
        package_field(out,"release_version",release_version());
        package_field(out,"error",release_error());
        time_t checked=release_checked();struct tm t;char value[40]="";
        if(checked && localtime_r(&checked,&t))strftime(value,sizeof(value),"%d.%m.%Y · %H:%M",&t);
        package_field(out,"checked",value);
    }
    package_reply_end(out,&message);return 1;
}
