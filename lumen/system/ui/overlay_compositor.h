/* Overlay bounds in the logical viewport govern compositing and touch capture. */
typedef struct {
    int x,y,w,h;
} OverlayBounds;

typedef enum { OVERLAY_PERSISTENT, OVERLAY_FLOATING, OVERLAY_MODAL, OVERLAY_FULLSCREEN } OverlayPolicy;

typedef struct {
    OverlayBounds bounds;
    OverlayPolicy policy;
    unsigned sequence;
    int owner,handle,process;
} PackageOverlay;

enum { MAX_PACKAGE_OVERLAYS=3, STATUS_SHEET_HEIGHT=336 };
static PackageOverlay package_overlays[MAX_PACKAGE_OVERLAYS];
static unsigned overlay_sequence;
static int overlay_capture=-1;
static int brightness_capture=-1,brightness_value=-1;
static OverlayBounds brightness_track;

static void overlay_paint(const char *frame,OverlayBounds bounds,const char *title) {
    static unsigned char previous[WIDTH*HEIGHT];
    int widgets=widget_count;
    if(!*frame || bounds.x<0 || bounds.y<0 || bounds.w<=0 || bounds.h<=0 ||
       bounds.w>WIDTH-bounds.x || bounds.h>HEIGHT-bounds.y)return;
    /* Preserve only the pixels outside the overlay. Status and Control
       Center span the width, so protect those outer bands in bulk. */
    size_t top=(size_t)bounds.y*WIDTH,bottom=(size_t)(bounds.y+bounds.h)*WIDTH;
    size_t tail=sizeof(ui_pixels)-bottom;
    memcpy(previous,ui_pixels,top);
    memcpy(previous+bottom,ui_pixels+bottom,tail);
    int left=bounds.x,right=left+bounds.w;
    if(left || right<WIDTH)
        for(size_t row=top;row<bottom;row+=WIDTH) {
            memcpy(previous+row,ui_pixels+row,left);
            memcpy(previous+row+right,ui_pixels+row+right,WIDTH-right);
        }
    overlay_live_title=title;
    package_paint_frame_mode(frame,PACKAGE_PAINT_OVERLAY);
    overlay_live_title=NULL;
    memcpy(ui_pixels,previous,top);
    memcpy(ui_pixels+bottom,previous+bottom,tail);
    if(left || right<WIDTH)
        for(size_t row=top;row<bottom;row+=WIDTH) {
            memcpy(ui_pixels+row,previous+row,left);
            memcpy(ui_pixels+row+right,previous+row+right,WIDTH-right);
        }
    widget_count=widgets;
}
typedef struct {
    OverlayBounds bounds;
    char command[24],app[64],intent[48];
    int compact_feedback;
} OverlayAction;
static int overlay_actions(const char *frame,OverlayAction *actions,int capacity) {
    Json json;
    JsonToken tokens[2048];
    if(!json_parse(&json,frame,tokens,2048))return 0;
    int list=json_get(&json,0,"ui"),count=0;
    for(int i=0;count<capacity;i++) {
        int item=json_at(&json,list,i);
        if(item<0)break;
        char type[24];
        json_string(&json,json_get(&json,item,"type"),type,sizeof(type));
        if(strcmp(type,"overlay_action"))continue;
        int relative=package_value(&json,0,"geometry")==1;
        OverlayBounds bounds={package_position(&json,item,"x",WIDTH,relative),
                              package_position(&json,item,"y",HEIGHT,relative),
                              package_position(&json,item,"w",WIDTH,relative),
                              package_position(&json,item,"h",HEIGHT,relative)};
        if(bounds.x<0 || bounds.y<0 || bounds.w<1 || bounds.h<1 ||
           bounds.w>WIDTH-bounds.x || bounds.h>HEIGHT-bounds.y)continue;
        OverlayAction *action=&actions[count++];
        action->bounds=bounds;
        action->compact_feedback=package_value(&json,item,"compact_feedback")==1;
        json_string(&json,json_get(&json,item,"command"),action->command,sizeof(action->command));
        json_string(&json,json_get(&json,item,"app"),action->app,sizeof(action->app));
        json_string(&json,json_get(&json,item,"intent"),action->intent,sizeof(action->intent));
    }
    return count;
}
static const OverlayAction *overlay_slot_actions(int slot,int *count) {
    static struct {uint64_t serial;int count;OverlayAction actions[16];} cache[APP_OVERLAY_COUNT];
    *count=0;
    if(slot<0 || slot>=APP_OVERLAY_COUNT || app_overlay_fd(slot)<0)return NULL;
    uint64_t serial=app_overlay_frame_serial(slot);
    if(cache[slot].serial!=serial) {
        cache[slot].serial=serial;
        cache[slot].count=overlay_actions(app_overlay_frame(slot),cache[slot].actions,16);
    }
    *count=cache[slot].count;
    return cache[slot].actions;
}
static int overlay_contains(OverlayBounds box,int x,int y) {
    return x>=box.x && x<box.x+box.w && y>=box.y && y<box.y+box.h;
}
static const OverlayAction *overlay_hit_action(int slot,OverlayBounds layer,int x,int y,const char *command) {
    int count;
    const OverlayAction *actions=overlay_slot_actions(slot,&count);
    if(!overlay_contains(layer,x,y))return NULL;
    while(count>0) {
        const OverlayAction *action=&actions[--count];
        if((!command || !strcmp(action->command,command)) && overlay_contains(action->bounds,x,y))
            return action;
    }
    return NULL;
}
static void package_overlay_close(int index) {
    app_overlay_close(package_overlays[index].process);
    package_overlays[index]=(PackageOverlay){0};
    if(overlay_capture==index)overlay_capture=-1;
    if(brightness_capture==index)brightness_capture=-1;
}
static void package_overlays_leave(int owner) {
    for(int i=0;i<MAX_PACKAGE_OVERLAYS;i++)
        if(package_overlays[i].sequence && package_overlays[i].owner==owner &&
           package_overlays[i].policy!=OVERLAY_PERSISTENT)
            package_overlay_close(i);
}
static void package_overlay_request(Json *json,const char *kind,int action) {
    int owner=app_process_owner();
    int handle=package_value(json,0,"handle");
    int free_slot=-1,existing=-1;
    for(int i=0;i<MAX_PACKAGE_OVERLAYS;i++) {
        if(!package_overlays[i].sequence && free_slot<0)free_slot=i;
        if(package_overlays[i].sequence && package_overlays[i].owner==owner &&
           package_overlays[i].handle==handle)existing=i;
    }
    if(!strcmp(kind,"overlay_close")) {
        if(existing>=0)package_overlay_close(existing);
        package_acknowledge(action,existing>=0);
        return;
    }
    char key[64], presentation[16],anchor[16];
    json_string(json,json_get(json,0,"app"),key,sizeof(key));
    json_string(json,json_get(json,0,"presentation"),presentation,sizeof(presentation));
    json_string(json,json_get(json,0,"anchor"),anchor,sizeof(anchor));
    int policy=!strcmp(presentation,"persistent") ? OVERLAY_PERSISTENT :
               !strcmp(presentation,"floating") ? OVERLAY_FLOATING :
               !strcmp(presentation,"modal") ? OVERLAY_MODAL :
               !strcmp(presentation,"fullscreen") ? OVERLAY_FULLSCREEN : -1;
    int index=existing>=0 ? existing : free_slot;
    int relative=package_value(json,0,"geometry")==1;
    int w=package_position(json,0,"width",WIDTH,relative);
    int h=package_position(json,0,"height",HEIGHT,relative);
    if(policy==OVERLAY_FULLSCREEN){w=WIDTH;h=HEIGHT-STATUS_HEIGHT;}
    if(owner<0 || index<0 || handle<=0 || policy<0 || w<32 || w>WIDTH ||
       h<32 || h>HEIGHT-STATUS_HEIGHT ||
       (strcmp(anchor,"top") && strcmp(anchor,"center") && strcmp(anchor,"bottom"))) {
        package_acknowledge(action,0);
        return;
    }
    int y=policy==OVERLAY_FULLSCREEN || !strcmp(anchor,"top") ? STATUS_HEIGHT :
          !strcmp(anchor,"bottom") ? HEIGHT-h : STATUS_HEIGHT+(HEIGHT-STATUS_HEIGHT-h)/2;
    OverlayBounds bounds={(WIDTH-w)/2,y,w,h};
    char event[224];
    snprintf(event,sizeof(event),"{\"event\":\"overlay_open\",\"presentation\":\"%s\",\"x\":%d,\"y\":%d,\"width\":%d,\"height\":%d}",
             presentation,bounds.x,bounds.y,w,h);
    if(existing>=0)package_overlay_close(existing);
    int process=app_overlay_open(key,event);
    if(process>=0) {
        if(++overlay_sequence==0)++overlay_sequence;
        package_overlays[index]=(PackageOverlay){bounds,policy,overlay_sequence,owner,handle,process};
    }
    package_acknowledge(action,process>=0);
}
static uint64_t overlay_priority(const PackageOverlay *overlay) {
    return ((uint64_t)overlay->policy<<32)|overlay->sequence;
}
/* A status-owned sheet may use a small allowlist of host controls. Other
 * overlays still receive input only through their normal process surface. */
static void status_sheet_state(int process) {
    int airplane=settings_airplane_enabled();
    DeviceCapabilities caps=device_capabilities();
    char event[192];
    snprintf(event,sizeof(event),"{\"event\":\"controls\",\"dark\":%d,\"brightness\":%d,\"bluetooth\":%d,\"airplane\":%d,\"wifi\":%d}",
             options[OPT_INVERT],caps.brightness,caps.bluetooth,airplane,device_wifi_enabled());
    app_overlay_event(process,event);
}
static int status_sheet_open(void) {
    for(int i=0;i<MAX_PACKAGE_OVERLAYS;i++)
        if(package_overlays[i].sequence && package_overlays[i].owner==-1)return 1;
    return 0;
}
static int status_sheet_toggle(const char *key) {
    int free_slot=-1;
    for(int i=0;i<MAX_PACKAGE_OVERLAYS;i++) {
        if(package_overlays[i].sequence && package_overlays[i].owner==-1) {
            package_overlay_close(i);return 1;
        }
        if(!package_overlays[i].sequence && free_slot<0)free_slot=i;
    }
    if(free_slot<0 || !*key)return 0;
    int process=app_overlay_open(key,"{\"event\":\"overlay_open\"}");
    if(process<0)return 0;
    if(++overlay_sequence==0)++overlay_sequence;
    package_overlays[free_slot]=(PackageOverlay){{0,STATUS_HEIGHT,WIDTH,STATUS_SHEET_HEIGHT},OVERLAY_MODAL,
                                                overlay_sequence,-1,0,process};
    status_sheet_state(process);
    return 1;
}
static int status_sheet_input(int index,const Input *in) {
    PackageOverlay *layer=&package_overlays[index];
    int pointer_end=in->kind==INPUT_TAP || in->kind==INPUT_SWIPE;
    if(in->kind==INPUT_DOWN) {
        brightness_capture=-1;
        const OverlayAction *target=overlay_hit_action(layer->process,layer->bounds,in->x,in->y,"brightness-wide");
        if(target) {
            brightness_capture=index;
            brightness_track=target->bounds;
            brightness_value=-1;
        }
    }
    if(brightness_capture==index) {
        if(in->kind==INPUT_DOWN || in->kind==INPUT_MOVE || pointer_end) {
            PackageComponent slider={.left=brightness_track.x,.width=brightness_track.w,
                .minimum=0,.maximum=100,.step=5,.slider_wide=1};
            int value=slider_value_at(&slider,in->x);
            if(value!=brightness_value) {
                brightness_value=value;
                device_brightness(value);
                status_sheet_state(layer->process);
                if(pointer_end)brightness_capture=-1;
                return 1;
            }
        }
        if(pointer_end)brightness_capture=-1;
        return pointer_end ? 1 : 2;
    }
    if(!pointer_end)return 2;
    const OverlayAction *action=overlay_hit_action(layer->process,layer->bounds,in->x,in->y,NULL);
    if(!action) {
        if(!overlay_contains(layer->bounds,in->x,in->y))package_overlay_close(index);
        return 1;
    }
    const char *command=action->command;
    if(!strcmp(command,"close"))package_overlay_close(index);
    else if(!strcmp(command,"home")) {
        package_overlay_close(index);
        AppId home=startup_app();
        if(activate_app(home)) {
            history_count=0;
            if(app_process_open(home))app_process_send("{\"event\":\"page\",\"page\":0}");
        }
    } else if(!strcmp(command,"clean-screen")) {
        package_overlay_close(index);
        full=1;
    } else if(!strcmp(command,"open")) {
        int id=app_package_find(action->app);
        if(app_package_foreground(id)) {
            AppIntent request={.app=id,.kind=INTENT_OPEN};
            snprintf(request.text,sizeof(request.text),"%s",action->intent);
            package_overlay_close(index);
            app_send(&request);
        }
    } else {
        DeviceCapabilities caps=device_capabilities();
        if(!strcmp(command,"dark")) {
            int before=options[OPT_INVERT];options[OPT_INVERT]=!before;
            if(!library_options_save())options[OPT_INVERT]=before;
            full=1;
        } else if(!strcmp(command,"airplane")) {
            if(!settings_airplane_set(!settings_airplane_enabled()))
                ui_message("Flugmodus konnte nicht geändert werden.");
        } else if(!strcmp(command,"wifi") && !settings_airplane_enabled()) {
            int enable=!device_wifi_enabled();
            if(device_wifi(enable)) {
                if(!enable){connect_stop();if(!device_emulated())network_disconnect();}
                status_ui.status_time=0;
            }
        } else if(!strcmp(command,"bluetooth") && caps.bluetooth>=0 && !settings_airplane_enabled())
            device_bluetooth(!caps.bluetooth);
        else if(!strcmp(command,"brightness-wide") && caps.brightness>=0) {
            OverlayBounds b=action->bounds;
            PackageComponent slider={.left=b.x,.width=b.w,.minimum=0,.maximum=100,.step=5,.slider_wide=1};
            if(in->x>=slider_track_start(b.x,b.w,1)-10)device_brightness(slider_value_at(&slider,in->x));
        }
        status_sheet_state(layer->process);
    }
    return 1;
}
static int package_overlay_front(uint64_t before) {
    int front=-1;
    uint64_t highest=0;
    for(int i=0;i<MAX_PACKAGE_OVERLAYS;i++) {
        if(!package_overlays[i].sequence)continue;
        uint64_t priority=overlay_priority(&package_overlays[i]);
        if((!before || priority<before) && priority>highest){front=i;highest=priority;}
    }
    return front;
}
static int package_overlays_allowed(void) {
    return !sleeping && !updating && !editor_ui.keyboard && !dropdown && !power_menu && !extra_ringing();
}
static void package_overlays_draw(void) {
    int stack[MAX_PACKAGE_OVERLAYS],count=0;
    uint64_t before=0;
    for(int i;(i=package_overlay_front(before))>=0;) {
        stack[count++]=i;
        before=overlay_priority(&package_overlays[i]);
    }
    while(count) {
        int i=stack[--count];
        const char *frame=app_overlay_frame(package_overlays[i].process);
        if(*frame) {
            PackageOverlay *layer=&package_overlays[i];
            if(layer->owner==-1)ui_modal_hatch(layer->bounds.y+layer->bounds.h,HEIGHT);
            if(brightness_capture==i)overlay_slider_preview=brightness_value;
            overlay_paint(frame,layer->bounds,NULL);
            overlay_slider_preview=-1;
        }
    }
}
static int package_overlays_input(const Input *input) {
    if(input->kind==INPUT_CANCEL){overlay_capture=brightness_capture=-1;return 0;}
    int pointer=input->kind==INPUT_DOWN || input->kind==INPUT_MOVE ||
                input->kind==INPUT_HOLD || input->kind==INPUT_TAP || input->kind==INPUT_SWIPE;
    if(!pointer)return 0;
    for(uint64_t before=0;;) {
        int index=overlay_capture>=0 ? overlay_capture : package_overlay_front(before);
        if(index<0)return 0;
        PackageOverlay *layer=&package_overlays[index];
        if(layer->owner==-1)return status_sheet_input(index,input);
        OverlayBounds box=layer->bounds;
        int inside=overlay_contains(box,input->x,input->y);
        if(overlay_capture>=0 || inside || layer->policy>=OVERLAY_MODAL) {
            if(input->kind==INPUT_DOWN)overlay_capture=index;
            if(input->kind==INPUT_TAP || input->kind==INPUT_SWIPE)overlay_capture=-1;
            if(inside || layer->policy!=OVERLAY_MODAL) {
                char event[256];
                package_format_input(event,sizeof(event),input,0);
                app_overlay_event(layer->process,event);
            }
            return 1;
        }
        before=overlay_priority(layer);
    }
}
static int package_overlay_poll(int slot) {
    int changed=app_overlay_poll(slot);
    if(app_overlay_fd(slot)<0)
        for(int i=0;i<MAX_PACKAGE_OVERLAYS;i++)
            if(package_overlays[i].sequence && package_overlays[i].process==slot)
                package_overlay_close(i);
    return changed;
}
