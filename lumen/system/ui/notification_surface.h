/* Compose the installed Notifications app without blocking the foreground app. */
static int notification_pending,notification_capture,notification_generation;
static int notification_x,notification_y,notification_w,notification_h;
static int notification_close_started,notification_close_pressed;
static Widget notification_close_rect;

static int receive_notification(const void *payload,size_t size,int64_t now) {
    (void)now;
    if(size!=sizeof(NotificationRequest))return 0;
    const NotificationRequest *request=payload;
    char *event=NULL;size_t n=0;
    FILE *out=open_memstream(&event,&n);
    if(!out)return 0;
    notification_generation=(notification_generation+1)%1000000;
    fprintf(out,"{\"event\":\"notify\",\"generation\":%d,\"duration\":%d,\"text\":",
            notification_generation,request->duration_ms);
    json_escape16(out,request->text);
    fputc('}',out);fclose(out);
    int sent=app_provider_overlay_send(PROVIDER_NOTIFICATION,event);
    free(event);
    notification_pending=sent;
    if(sent)notification_close_started=notification_close_pressed=0;
    return sent;
}
static void notification_dismiss(void) {
    if(notification_w || notification_pending)app_provider_overlay_send(PROVIDER_NOTIFICATION,"{\"event\":\"dismiss\"}");
    notification_w=0;
    notification_pending=0;
    notification_close_started=notification_close_pressed=0;
    notification_generation=(notification_generation+1)%1000000;
}
static int notification_poll(void) {
    if(!app_overlay_poll(app_provider_overlay_slot(PROVIDER_NOTIFICATION)))return 0;
    int before=notification_w;
    notification_w=0;
    notification_pending=0;
    Json j;JsonToken tokens[512];
    if(json_parse(&j,app_overlay_frame(app_provider_overlay_slot(PROVIDER_NOTIFICATION)),tokens,512) &&
       json_number(&j,json_get(&j,0,"generation"))==notification_generation) {
        int rect=json_get(&j,0,"capture");
        int values[4]={0};
        int relative=json_number(&j,json_get(&j,0,"geometry"))==1;
        for(int i=0;i<4;i++) {
            double n=json_number(&j,json_at(&j,rect,i));
            int extent=i%2 ? HEIGHT : WIDTH;
            if(relative && n>=0 && n<=LUMEN_GEOMETRY_SCALE)
                values[i]=lumen_geometry_decode((int)n,extent);
            else if(!relative && n>=0 && n<=extent)values[i]=(int)n;
        }
        int x=values[0],y=values[1],w=values[2],h=values[3];
        if(x>=0 && y>=STATUS_HEIGHT && y<180 && w>0 && h>0 && w<=WIDTH &&
           h<=124 && x<=WIDTH-w && y<=180-h) {
            notification_x=x;notification_y=y;notification_w=w;notification_h=h;
        }
    }
    if(!notification_w)notification_close_started=notification_close_pressed=0;
    return before || notification_w;
}
static int notification_visible(void) {
    return notification_w && !editor_ui.keyboard && !sleeping && !extra_ringing() && !power_menu;
}
static void notification_draw(void) {
    if(!notification_visible())return;
    /* The shared raised surface draws beyond the touch bounds. Only the
       paint clip follows the shadow, not the area that consumes input. */
    OverlayBounds paint={notification_x,notification_y,
        notification_w+RAISED_SHADOW_X,notification_h+RAISED_SHADOW_Y};
    if(paint.w>WIDTH-paint.x)paint.w=WIDTH-paint.x;
    if(paint.h>HEIGHT-paint.y)paint.h=HEIGHT-paint.y;
    overlay_paint(app_overlay_frame(app_provider_overlay_slot(PROVIDER_NOTIFICATION)),paint,NULL);
}
static int notification_input(const Input *in,int visible) {
    if(in->kind==INPUT_CANCEL) {
        notification_capture=notification_close_started=notification_close_pressed=0;
        return 0;
    }
    if(in->kind!=INPUT_DOWN && in->kind!=INPUT_MOVE && in->kind!=INPUT_HOLD &&
       in->kind!=INPUT_TAP && in->kind!=INPUT_SWIPE)return 0;
    OverlayBounds bounds={notification_x,notification_y,notification_w,notification_h};
    int inside=visible && overlay_contains(bounds,in->x,in->y);
    const OverlayAction *close=inside ? overlay_hit_action(
        app_provider_overlay_slot(PROVIDER_NOTIFICATION),bounds,in->x,in->y,"dismiss") : NULL;
    if(in->kind==INPUT_DOWN) {
        notification_capture=inside;
        notification_close_started=notification_close_pressed=close!=NULL;
        if(close) {
            OverlayBounds b=close->bounds;
            int w=b.w<44 ? b.w : 44,h=b.h<44 ? b.h : 44;
            notification_close_rect=(Widget){.x=b.x+(b.w-w)/2,.y=b.y+(b.h-h)/2,
                .w=w,.h=h,.radius=RADIUS_MEDIUM,.sides=3};
            return 3;
        }
        return inside ? 2 : 0;
    }
    if(in->kind==INPUT_MOVE || in->kind==INPUT_HOLD) {
        int now=notification_close_started && close;
        if(now!=notification_close_pressed) {
            notification_close_pressed=now;
            return now ? 3 : 1;
        }
        return notification_capture || inside ? 2 : 0;
    }
    int captured=notification_capture || inside;
    int dismiss=close && (!notification_capture || notification_close_started) && in->kind==INPUT_TAP;
    notification_capture=notification_close_started=notification_close_pressed=0;
    if(dismiss)notification_dismiss();
    return captured ? (dismiss ? 1 : 2) : 0;
}
