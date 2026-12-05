/* The status package selects fields and geometry. LUMEN supplies device state,
 * draws shared symbols, and executes navigation from the declared hit regions. */
static const char *status_title(void) {
    if(*package_view_title && app_process_owner()==(int)active_app())
        return tr(package_view_title);
    const AppDefinition *app=app_definition(active_app());
    return app ? tr(app->name) : "";
}
static const char *status_navigation_title(void) {
    /* Dropdowns are anchored to the current page; they do not rename it. */
    if(editor_ui.keyboard || battery_popup)return status_title();
    if(app_has_back()) {
        const char *title=app_process_frame_back_title();
        return *title ? title : tr("Zurück");
    }
    AppId id=shell_back_target(0);
    if(id==active_app())return status_title();
    const char *view=app_process_kept_view(id);
    if(*view)return tr(view);
    const AppDefinition *destination=app_definition(id);
    return destination ? tr(destination->name) : tr("Zurück");
}
static void status_send(void) {
    typedef struct {
        int state[11];
        char name[192],date[32],clock[16],timer[64],front[64];
    } StatusSnapshot;
    static StatusSnapshot sent;
    static int valid;
    static int64_t attempted;
    int alive=app_overlay_fd(app_provider_overlay_slot(PROVIDER_STATUS))>=0;
    int64_t now_ms=extra_millis();
    if(!alive && attempted && now_ms-attempted<1000)return;
    time_t now=time(NULL);
    struct tm local={0};localtime_r(&now,&local);
    char date[32]="",clock[16]="",timer[32],alarm[16],timer_label[64];
    strftime(date,sizeof(date),"%d.%m.",&local);
    strftime(clock,sizeof(clock),"%H:%M",&local);
    extra_timer_label(timer,sizeof(timer));extra_alarm_label(alarm,sizeof(alarm));
    if(*timer) {
        int minutes=0,seconds=0;
        sscanf(timer,"%d:%d",&minutes,&seconds);
        snprintf(timer,sizeof(timer),"%d min",minutes+(seconds>0));
    }
    snprintf(timer_label,sizeof(timer_label),"%s%s%s",timer,*timer && *alarm ? " · " : "",alarm);
    StatusSnapshot snapshot={.state={atoi(status_ui.battery),status_ui.battery_charging,
        !strcmp(status_ui.wifi,"Offline"),can_back(),status_sheet_open(),options[OPT_BATTERY],
        options[OPT_BATTERY_PERCENT],options[OPT_WIFI],options[OPT_CLOCK],options[OPT_DATE],options[OPT_STATUS_WEATHER]}};
    const char *name=status_navigation_title();
    const char *front=app_package_key(active_app());
    if(alive && valid && !memcmp(sent.state,snapshot.state,sizeof(sent.state)) &&
       !strcmp(sent.name,name) && !strcmp(sent.date,date) && !strcmp(sent.clock,clock) &&
       !strcmp(sent.timer,timer_label) && !strcmp(sent.front,front))return;
    snprintf(snapshot.name,sizeof(snapshot.name),"%s",name);
    snprintf(snapshot.front,sizeof(snapshot.front),"%s",front);
    memcpy(snapshot.date,date,strlen(date)+1);
    memcpy(snapshot.clock,clock,strlen(clock)+1);
    memcpy(snapshot.timer,timer_label,strlen(timer_label)+1);
    char *message=NULL;size_t length=0;
    FILE *out=open_memstream(&message,&length);
    if(!out)return;
    const int *v=snapshot.state;
    fprintf(out,"{\"event\":\"system_state\",\"battery\":%d,\"charging\":%d,\"offline\":%d,\"back\":%d,"
        "\"control_center_open\":%d,\"show_battery\":%d,\"show_percent\":%d,\"show_wifi\":%d,\"show_clock\":%d,\"show_date\":%d,\"show_weather\":%d",
        v[0],v[1],v[2],v[3],v[4],v[5],v[6],v[7],v[8],v[9],v[10]);
    package_field(out,"name",name);
    package_field(out,"front_app",front);
    package_field(out,"date",date);package_field(out,"clock",clock);package_field(out,"timer",timer_label);
    fputc('}',out);
    if(!fclose(out) && message) {
        attempted=now_ms;
        if(app_provider_overlay_send(PROVIDER_STATUS,message)) {
            sent=snapshot;
            valid=1;
        }
    }
    free(message);
}
static int status_overlay_poll(void) {return app_overlay_poll(app_provider_overlay_slot(PROVIDER_STATUS));}
static OverlayAction status_actions[12];
static int status_action_count;

static void header(void) {
    refresh_status(0);
    status_send();
    status_overlay_poll();
    rect(0,0,WIDTH,STATUS_HEIGHT,255);
    const char *frame=app_overlay_frame(app_provider_overlay_slot(PROVIDER_STATUS));
    const OverlayAction *actions=overlay_slot_actions(app_provider_overlay_slot(PROVIDER_STATUS),&status_action_count);
    if(status_action_count>12)status_action_count=12;
    if(status_action_count)memcpy(status_actions,actions,(size_t)status_action_count*sizeof(*actions));
    const char *title=status_navigation_title();
    overlay_title_x=overlay_title_width=0;
    if(*frame)overlay_paint(frame,(OverlayBounds){0,0,WIDTH,STATUS_HEIGHT},title);
    int back=can_back();
    int left=back ? 68 : 24,back_limit=62;
    if(back && overlay_title_x>=42 && overlay_title_x<68)
        for(int i=0;i<status_action_count;i++) {
            const OverlayAction *action=&status_actions[i];
            if(strcmp(action->command,"back") || action->bounds.x || action->bounds.y ||
               action->bounds.h!=STATUS_HEIGHT || action->bounds.w<=62 || action->bounds.w>270)continue;
            left=overlay_title_x;
            back_limit=action->bounds.w;
            break;
        }
    int width=overlay_title_width>0 ? overlay_title_x+overlay_title_width-left : 195;
    if(width>195)width=195;
    if(width>0)label_ellipsis(left,0,width,STATUS_HEIGHT,title,&small,0);
    for(int i=0;i<status_action_count;i++) {
        OverlayAction *action=&status_actions[i];
        OverlayBounds box=action->bounds;
        if(box.y+box.h>STATUS_HEIGHT || !strcmp(action->command,"back"))continue;
        int before=widget_count;
        system_region(box.x,box.y,box.w,box.h);
        if(action->compact_feedback && widget_count>before && box.h>=36) {
            Widget *button=&widgets[before];
            button->paint_x=button->x;button->paint_w=button->w;
            button->paint_h=36;button->paint_y=button->y+(button->h-button->paint_h)/2;
            button->radius=RADIUS_MEDIUM;
            button->system=2; /* Include the antialiased glyph in the inversion. */
        }
    }
    status_back_width=62;
    if(back) {
        if(back_limit>62 && width>0) {
            int ink=textwidth_raw(title,&small);
            if(ink>width)ink=width;
            int edge=left+ink+10;
            status_back_width=edge<62 ? 62 : edge>back_limit ? back_limit : edge;
        }
        int before=widget_count;
        system_region(0,0,status_back_width,STATUS_HEIGHT);
        if(widget_count>before) {
            Widget *button=&widgets[before];
            button->paint_x=8;button->paint_w=status_back_width-8;
            button->paint_y=(STATUS_HEIGHT-36)/2;button->paint_h=36;
            button->radius=RADIUS_MEDIUM;
            button->system=WIDGET_SYSTEM_BACK;
        }
        icon_sized(9,6,IC_BACK,44);
    }
}
static int status_open_sheet(void) {
    for(int i=0;i<status_action_count;i++)
        if(!strcmp(status_actions[i].command,"sheet"))return status_sheet_toggle(status_actions[i].app);
    return 0;
}
static int status_action(const Input *input) {
    for(int i=status_action_count-1;i>=0;i--) {
        const OverlayAction *action=&status_actions[i];
        OverlayBounds box=action->bounds;
        if(box.y+box.h>STATUS_HEIGHT || input->x<box.x || input->x>=box.x+box.w ||
           input->y<box.y || input->y>=box.y+box.h)continue;
        if(!strcmp(action->command,"sheet"))return status_sheet_toggle(action->app);
        if(!strcmp(action->command,"battery")) {
            battery_popup=1;
            return 1;
        }
        if(!strcmp(action->command,"open")) {
            int id=app_package_find(action->app);
            if(!app_package_foreground(id))return 0;
            AppIntent request={.app=id,.kind=INTENT_OPEN};
            snprintf(request.text,sizeof(request.text),"%s",action->intent);
            return app_send(&request);
        }
    }
    return 0;
}
