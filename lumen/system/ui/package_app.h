/* All installed app packages use the same system controls and input bridge. */
static void package_bitmap(const char *name,int x,int y,int width,int height,int transient,int skip) {
    if(x<0 || y<STATUS_HEIGHT || width<=0 || width>WIDTH-x || height<=0 || height>HEIGHT-y)return;
    char leaf[256];
    int parent=lumen_storage_parent_at(transient ? app_process_render_dir() : app_process_data_dir(),name,0,leaf);
    if(parent<0)return;
    int fd=openat(parent,leaf,O_RDONLY|O_NOFOLLOW|O_NONBLOCK|O_CLOEXEC);
    close(parent);
    if(fd<0)return;
    struct stat info;
    if(skip<0 || skip>16 || fstat(fd,&info) || !S_ISREG(info.st_mode) ||
       info.st_size!=(off_t)width*(height+skip) || lseek(fd,(off_t)width*skip,SEEK_SET)<0){close(fd);return;}
    FILE *file=fdopen(fd,"rb");
    if(!file){close(fd);return;}
    unsigned char row[WIDTH];
    for(int line=0;line<height && fread(row,1,width,file)==(size_t)width;line++) {
        unsigned char *dest=ui_pixels+(line+y)*WIDTH+x;
        for(int col=0;col<width;col++)
            if(row[col]<dest[col])dest[col]=row[col];
    }
    fclose(file);
}
static struct {
    int x,y,w,h;
    int owner,active;
} package_pointer;
static void package_format_input(char *event,size_t size,const Input *in,int captured) {
    snprintf(event,size,
        "{\"event\":\"input\",\"kind\":%d,\"x\":%d,\"y\":%d,\"dx\":%d,\"dy\":%d,"
        "\"captured\":%d,\"geometry\":1,\"fx\":%d,\"fy\":%d,\"fdx\":%d,\"fdy\":%d}",
        in->kind,in->x,in->y,in->dx,in->dy,captured,
        lumen_geometry_encode(in->x,WIDTH),lumen_geometry_encode(in->y,HEIGHT),
        lumen_geometry_encode(in->dx,WIDTH),lumen_geometry_encode(in->dy,HEIGHT));
}
static int package_send_input(const Input *in,int captured) {
    char event[256];
    package_format_input(event,sizeof(event),in,captured);
    return app_process_send(event);
}
static int package_pointer_input(const Input *in);
static JsonToken package_tokens[32768];
static int package_value(Json*j,int obj,const char*key){double v=json_number(j,json_get(j,obj,key));return isfinite(v)&&v>=-100000&&v<=100000?(int)v:0;}
static int package_input_action, package_select_action;
static char checkpoint_text[8192];
static int64_t package_deadline;
static int package_timer_owner=-1;
static int package_clock_wait(void) {
    if(!package_deadline || package_timer_owner!=(int)active_app())return -1;
    int64_t delta=package_deadline-extra_millis();
    return delta>0 ? (int)delta : 0;
}
static void package_clock_tick(void) {
    if(package_clock_wait()==0) {
        package_deadline=0;
        app_process_send("{\"event\":\"tick\"}");
    }
}
static struct { int y,page,count; } package_pager;
static void package_asset_paint(const char *name,int x,int y,int w,int h) {
    char path[2048];
    if(w<1 || h<1 || w>WIDTH || h>HEIGHT ||
       !app_package_asset(active_app(),name,path,sizeof(path)))return;
    FILE *file=fopen(path,"rb");
    if(!file)return;
    int aw,ah,range;
    if(fscanf(file,"P5 %d %d %d",&aw,&ah,&range)!=3 || fgetc(file)!='\n' ||
       aw!=w || ah!=h || range!=255){fclose(file);return;}
    unsigned char row[WIDTH];
    int left=x<0 ? -x : 0,right=x+w>WIDTH ? WIDTH-x : w;
    for(int r=0;r<h && fread(row,1,w,file)==(size_t)w;r++)
        if(y+r>=STATUS_HEIGHT && y+r<HEIGHT && right>left)
            memcpy(ui_pixels+(y+r)*WIDTH+x+left,row+left,right-left);
    fclose(file);
}
/* One bounded per-foreground sprite sheet, invalidated by package replacement. */
static void package_sprite(const char *asset,int x,int y,int size,int index,int transparent) {
    static char previous[256];
    static unsigned char sheet[64*1024];
    static int width,height;
    static uint64_t loaded_serial;
    if(size<1 || size>160 || index<0 || index>=64 || strlen(asset)>=sizeof(previous))return;
    uint64_t serial=app_process_frame_serial();
    if(loaded_serial!=serial || strcmp(previous,asset)) {
        char path[2048];
        loaded_serial=serial;width=height=0;
        snprintf(previous,sizeof(previous),"%s",asset);
        if(!app_package_asset(active_app(),asset,path,sizeof(path)))return;
        FILE *file=fopen(path,"rb");
        if(!file)return;
        int w,h,max;
        if(fscanf(file,"P5 %d %d %d",&w,&h,&max)==3 && w>0 && w<=256 && h>=w &&
           h%(w)==0 && (size_t)h<=sizeof(sheet)/(size_t)w && max==255 && fgetc(file)=='\n' &&
           fread(sheet,1,(size_t)w*h,file)==(size_t)w*h){width=w;height=h;}
        fclose(file);
    }
    if(!width || index>=height/width)return;
    const unsigned char *tile=sheet+(size_t)index*width*width;
    for(int yy=0;yy<size;yy++) {
        int sy=y+yy;
        if(sy<STATUS_HEIGHT || sy>=HEIGHT)continue;
        for(int xx=0;xx<size;xx++) {
            int sx=x+xx;
            if(sx<0 || sx>=WIDTH)continue;
            unsigned char gray=tile[(yy*width/size)*width+xx*width/size];
            if(!transparent || gray!=(transparent==2 ? 254 : 255))ui_pixels[sy*WIDTH+sx]=gray;
        }
    }
}
static char package_options[48][128];
static const char *package_labels[48];
static void package_ui_choice(int choice){char event[128];snprintf(event,sizeof(event),"{\"event\":\"select\",\"action\":%d,\"value\":%d}",package_select_action,choice);app_process_send(event);}
typedef struct {
    int left,top,width,height,kind,checked,count;
    int minimum,maximum,step,slider_value,slider_wide;
    char id[64],label[120],value[1024];
} PackageComponent;
enum { PACKAGE_COMPONENT_LIMIT=144 };
static PackageComponent package_components[PACKAGE_COMPONENT_LIMIT];
static int package_component_count,package_component_layout,package_component_top;
static struct {
    int active,index,page,pages,owner;
    char title[128];
} package_form={.owner=-1};
static int package_form_row_gap(int height,int gap) {
    if(package_form.active && package_component_top+height>729) {
        package_form.index++;
        package_component_top=141;
    }
    int top=package_component_top;
    package_component_top+=height+gap;
    return (!package_form.active || package_form.index==package_form.page) && top+height<=HEIGHT-8 ? top : -1;
}
static int package_form_row(int height) { return package_form_row_gap(height,12); }
static char package_focused_component[64];
enum { COMPONENT_BUTTON, COMPONENT_FIELD, COMPONENT_TOGGLE, COMPONENT_CHECKBOX, COMPONENT_SEGMENTS, COMPONENT_FLOW, COMPONENT_EDITOR_LINE, COMPONENT_NESTED_TOGGLE, COMPONENT_SLIDER, COMPONENT_APP_TILE };
static struct {
    int active,owner,value;
    char id[64];
} package_slider;
static int overlay_slider_preview=-1;
static int slider_track_start(int x,int w,int wide) { return wide ? x+10 : x+w/2+2; }
static int slider_track_end(int x,int w,int wide) { return wide ? x+w-10 : x+w-76; }
static int slider_value_at(const PackageComponent *c,int x) {
    int left=slider_track_start(c->left,c->width,c->slider_wide),right=slider_track_end(c->left,c->width,c->slider_wide);
    if(x<=left)return c->minimum;
    if(x>=right)return c->maximum;
    int span=right-left;
    int steps=(c->maximum-c->minimum)/c->step;
    return c->minimum+c->step*(((x-left)*steps+span/2)/span);
}
static void package_component_event(const char *id,const char *gesture,const char *text) {
    char *message=NULL;size_t length=0;
    FILE *out=open_memstream(&message,&length);
    if(!out)return;
    fprintf(out,"{\"event\":\"component\",\"changed\":%d,\"id\":",text!=NULL);
    json_escape16(out,id);
    package_field(out,"gesture",gesture);
    if(text){fputs(",\"text\":",out);json_escape16(out,text);}
    fputc('}',out);fclose(out);
    app_process_send(message);free(message);
}
#include "package_flow_list.h"
#include "formula.h"
static int package_line_start(const char *text,int cursor,int width) {
    return text_visible_start(text,text_boundary(text,cursor<0 ? 0 : (size_t)cursor),
                              ui_font(UI_BODY),width,0);
}
static int package_line_offset(const PackageComponent *component,int x) {
    const Font *font=ui_font(UI_BODY);
    const char *value=component->value;
    const char *at=value+package_line_start(value,component->checked,component->width);
    int width=0;
    while(*at) {
        const char *next=at;
        int advance=glyph_advance(font,glyph(&next));
        if(x<width+advance/2)break;
        width+=advance;
        at=next;
    }
    return (int)(at-value);
}
static void package_editor_line(int x,int y,int w,int h,const char *text,int cursor) {
    int show_caret=cursor>=0;
    cursor=text_boundary(text,show_caret ? (size_t)cursor : 0);
    int start=package_line_start(text,cursor,w),height;
    int top=ink_top(text[start] ? text+start : "Ag",ui_font(UI_BODY),&height);
    int baseline=y+(h-height)/2-top;
    drawtext_raw(x,baseline,text+start,ui_font(UI_BODY),w);
    char prefix[2048];
    snprintf(prefix,sizeof(prefix),"%.*s",cursor-start,text+start);
    int caret=x+textwidth(prefix,ui_font(UI_BODY));
    if(show_caret && caret<x+w) {
        package_caret_visible=1;
        if(editor_ui.cursor_visible)text_caret(caret,baseline,ui_font(UI_BODY));
    }
}
enum { PACKAGE_PAINT_FOREGROUND, PACKAGE_PAINT_CAPTURE, PACKAGE_PAINT_OVERLAY };
static const char *overlay_live_title;
static int overlay_title_x,overlay_title_width;
static void (*overlay_image)(const char *source,int x,int y,int w,int h);
static int package_overlay_primitive(const char *type) {
    static const char *const types[]={
        "arc","button","checkbox","component_slider","device_image","display_text","dropdown","ellipse","hud_text","icon",
        "line","mono","raised","ring","surface","symbol","text","toggle","wrap","wifi_symbol"
    };
    for(size_t i=0;i<sizeof(types)/sizeof(*types);i++)
        if(!strcmp(type,types[i]))return 1;
    return 0;

}
static void package_text_span(Json *json,int item,const char *text,int *offset,int *length) {
    *offset=package_value(json,item,"match_offset");
    *length=package_value(json,item,"match_length");
    size_t bytes=strlen(text);
    if(*offset<0 || *length<0 || (size_t)*offset>bytes || (size_t)*length>bytes-(size_t)*offset ||
       ((unsigned char)text[*offset]&192)==128 ||
       ((unsigned char)text[*offset+*length]&192)==128)*offset=*length=0;
}
static void package_form_paragraph(const char *text,const Font *font,int offset,int length) {
    const char *remaining=text,*end=text+strlen(text);
    int line_height=font->h-4;
    while(*remaining) {
        int available=(729-package_component_top-8)/line_height;
        if(available<1) {
            package_form.index++;
            package_component_top=141;
            continue;
        }
        if(available>16)available=16;
        const char *next;
        int lines=wrapped_emphasis(-1,0,remaining,font,544,available,0,0,&next);
        int top=package_form_row(lines*line_height+8);
        if(top>=0) {
            int skipped=(int)(remaining-text);
            int left=offset>skipped ? offset-skipped : 0;
            int right=offset+length-skipped;
            if(right<=left || remaining+left>end)left=right=0;
            wrapped_emphasis(28,top,remaining,font,544,lines,left,right-left,NULL);
        }
        remaining=next;
    }
}
static int package_position_value(double value,int extent) {
    if(!isfinite(value) || value < -8*LUMEN_GEOMETRY_SCALE || value > 8*LUMEN_GEOMETRY_SCALE)
        return 9*extent;
    return lumen_geometry_decode((int)value,extent);
}
static int package_position(Json *j,int item,const char *key,int extent,int relative) {
    if(!relative)return package_value(j,item,key);
    int token=json_get(j,item,key);
    return token<0 ? 0 : package_position_value(json_number(j,token),extent);
}
static void package_labeled_switch(int x,int y,int w,int h,const char *label,int on) {
    int sy=y+(h-SWITCH_HEIGHT)/2,before=widget_count;
    region(x,y,w,h);
    if(widget_count>before) {
        Widget *target=&widgets[widget_count-1];
        target->radius=RADIUS_MEDIUM;
        target->paint_x=x;target->paint_y=sy+ui_y_offset;
        target->paint_w=SWITCH_WIDTH;target->paint_h=SWITCH_HEIGHT;
    }
    switch_track(x,sy,on);
    int offset=SWITCH_WIDTH+SWITCH_LABEL_GAP;
    type_label(x+offset,y,w-offset,h,label,UI_BODY);
}
static void package_paint_frame_mode(const char *text,int mode) {
    Json j;if(!json_parse(&j,text,package_tokens,32768))return;
    int relative=package_value(&j,0,"geometry")==1;
    int commands=json_get(&j,0,"ui");if(commands<0 || j.tokens[commands].type!='[' || j.tokens[commands].count>2048)return;
    if(mode==PACKAGE_PAINT_FOREGROUND)package_fullscreen=!!package_value(&j,0,"fullscreen");
    if(mode==PACKAGE_PAINT_FOREGROUND && package_fullscreen)memset(ui_pixels,255,WIDTH*STATUS_HEIGHT);
    size_t cost=0;
    Widget surfaces[192];
    int surface_count=0;
    if(mode==PACKAGE_PAINT_FOREGROUND) {
        for(int item=commands+1;item<j.tokens[commands].next && surface_count<192;item=j.tokens[item].next) {
            char type[16];
            json_string(&j,json_get(&j,item,"type"),type,sizeof(type));
            int raised=!strcmp(type,"raised");
            if(!raised && strcmp(type,"surface"))continue;
            surfaces[surface_count++]=(Widget){
                .x=package_position(&j,item,"x",WIDTH,relative),.y=package_position(&j,item,"y",HEIGHT,relative),
                .w=package_position(&j,item,"w",WIDTH,relative),.h=package_position(&j,item,"h",HEIGHT,relative),
                .radius=raised ? 15 : package_position(&j,item,"radius",WIDTH,relative)};
        }
    }
    for(int item=commands+1;item<j.tokens[commands].next;item=j.tokens[item].next) {
        char type[32],label[2048];
        json_string(&j,json_get(&j,item,"type"),type,sizeof(type));json_string(&j,json_get(&j,item,"text"),label,sizeof(label));
        int x=package_position(&j,item,"x",WIDTH,relative),y=package_position(&j,item,"y",HEIGHT,relative),w=package_position(&j,item,"w",WIDTH,relative),h=package_position(&j,item,"h",HEIGHT,relative);
        if(mode==PACKAGE_PAINT_OVERLAY && !package_overlay_primitive(type))continue;
        if(mode==PACKAGE_PAINT_CAPTURE && strcmp(type,"line") && strcmp(type,"text") && strcmp(type,"bitmap"))continue;
        if(!strcmp(type,"view_title")) {
            snprintf(package_view_title,sizeof(package_view_title),"%.127s",label);
            continue;
        }
        if(!strcmp(type,"page_layout")) {
            package_component_layout=1;package_component_top=141;
            package_form.active=!!package_value(&j,item,"scroll");
            package_form.index=0;
            if(package_form.active && (package_form.owner!=active_app() ||
               strncmp(package_form.title,label,sizeof(package_form.title)-1))) {
                package_form.owner=active_app();
                snprintf(package_form.title,sizeof(package_form.title),"%.127s",label);
                package_form.page=0;
            }
            if(!*package_view_title)snprintf(package_view_title,sizeof(package_view_title),"%.127s",label);
            heading_actions(label,0);continue;
        }
        if(!strcmp(type,"flow_list")){package_flow_list(&j,item);continue;}
        if(!strcmp(type,"list_action")) {
            int icon_id=package_value(&j,item,"icon");
            if(y<STATUS_HEIGHT || h<44 || h>100 || y+h>HEIGHT ||
               icon_id< -1 || icon_id>IC_LAST || package_component_count>=PACKAGE_COMPONENT_LIMIT)continue;
            PackageComponent *component=&package_components[package_component_count];
            json_string(&j,json_get(&j,item,"id"),component->id,sizeof(component->id));
            if(!*component->id)continue;
            component->left=28;component->top=y;component->width=544;component->height=h;
            component->kind=COMPONENT_BUTTON;
            char detail[256];
            json_string(&j,json_get(&j,item,"detail"),detail,sizeof(detail));
            int lines=package_value(&j,item,"lines")==2 && h>=52 ? 2 : 1;
            ListLayout row=list_row(28,y,544,h,-1,icon_id>=0 ? 62 : 54,label,detail,ui_font(UI_PRIMARY),lines);
            if(icon_id>=0)icon(526,row.action_y,icon_id);
            package_component_count++;
            continue;
        }
        if(!strcmp(type,"select_action") || !strcmp(type,"dropdown_action") || !strcmp(type,"custom_action") || !strcmp(type,"target_action")) {
            int selector=!strcmp(type,"select_action");
            int minimum=!strcmp(type,"target_action") ? 12 : 44;
            if(x<0 || y<STATUS_HEIGHT || w<minimum || h<minimum || w>WIDTH-x || h>HEIGHT-y ||
               package_component_count>=PACKAGE_COMPONENT_LIMIT)continue;
            PackageComponent *component=&package_components[package_component_count];
            json_string(&j,json_get(&j,item,"id"),component->id,sizeof(component->id));
            if(!*component->id)continue;
            component->left=x;component->top=y;component->width=w;component->height=h;
            component->kind=COMPONENT_BUTTON;package_component_count++;
            if(selector) {
                char value[256];
                json_string(&j,json_get(&j,item,"value"),value,sizeof(value));
                select_row17(y,label,value);
            } else if(!strcmp(type,"dropdown_action"))dropdown_button(x,y,w,h,label);
            else {
                region(x,y,w,h);
                int radius=package_position(&j,item,"radius",WIDTH,relative);
                if(json_get(&j,item,"radius")>=0)widget_shape(x,y,w,h,radius,3,0);
                else if(widget_count && widgets[widget_count-1].x==x &&
                        widgets[widget_count-1].y==y+ui_y_offset &&
                        widgets[widget_count-1].w==w && widgets[widget_count-1].h==h) {
                    Widget *target=&widgets[widget_count-1];
                    int best=17;
                    for(int k=surface_count-1;k>=0;k--) {
                        Widget shape=surfaces[k];
                        int left=shape.x-x,top=shape.y-y;
                        int right=w-left-shape.w,bottom=h-top-shape.h;
                        if(left<0 || top<0 || right<0 || bottom<0 || shape.w<8 || shape.h<8)continue;
                        int distance=left+top+right+bottom;
                        if(distance>=best)continue;
                        best=distance;
                        target->paint_x=shape.x;target->paint_y=shape.y+ui_y_offset;
                        target->paint_w=shape.w;target->paint_h=shape.h;
                        target->radius=shape.radius;
                        if(!best)break;
                    }
                }
            }
            continue;
        }
        if(!strcmp(type,"switch_row")) {
            if(x<0 || y<STATUS_HEIGHT || w<126 || h<44 || w>WIDTH-x || h>HEIGHT-y ||
               package_component_count>=PACKAGE_COMPONENT_LIMIT)continue;
            PackageComponent *component=&package_components[package_component_count];
            json_string(&j,json_get(&j,item,"id"),component->id,sizeof(component->id));
            if(!*component->id)continue;
            component->left=x;component->top=y;component->width=w;component->height=h;
            component->kind=COMPONENT_TOGGLE;
            component->checked=!!package_value(&j,item,"checked");
            package_labeled_switch(x,y,w,h,label,component->checked);
            package_component_count++;
            continue;
        }
        if(!strcmp(type,"icon_action") || !strcmp(type,"button_action") || !strcmp(type,"toggle_action") || !strcmp(type,"icon_control")) {
            int is_icon=!strcmp(type,"icon_action"),is_toggle=!strcmp(type,"toggle_action");
            int is_control=!strcmp(type,"icon_control"),id=package_value(&j,item,"icon");
            if(x<0 || y<STATUS_HEIGHT || w<44 || h<36 || w>WIDTH-x || h>HEIGHT-y ||
               ((is_icon || is_control) && (id<0 || id>IC_LAST)) ||
               (is_icon && (w!=44 || h!=44)) || (is_control && h<44) ||
               (is_toggle && (w!=64 || h!=44 || x<10 || x>WIDTH-80 || y<STATUS_HEIGHT+8)) ||
               package_component_count>=PACKAGE_COMPONENT_LIMIT)continue;
            PackageComponent *component=&package_components[package_component_count];
            json_string(&j,json_get(&j,item,"id"),component->id,sizeof(component->id));
            if(!*component->id)continue;
            component->left=x;component->top=y;component->width=w;component->height=h;
            component->kind=COMPONENT_BUTTON;
            if(is_icon)icon_button(x,y,id);
            else if(is_control) {
                button_h(x,y,w,h,"",0);
                icon(x+(w-44)/2,y+(h-44)/2,id);
            } else if(is_toggle) {
                component->kind=package_value(&j,item,"nested") ? COMPONENT_NESTED_TOGGLE : COMPONENT_TOGGLE;
                component->checked=!!package_value(&j,item,"checked");
                toggle(x,y,component->checked);
                component->left=x-10;
                component->top=y-8;
                component->width=90;
                component->height=48;
                widget_shape(x-10,y-8,90,48,15,3,0);
                /* Keep the forgiving target; invert only the rendered track. */
                if(widget_count && widgets[widget_count-1].x==x-10 &&
                   widgets[widget_count-1].y==y-8+ui_y_offset) {
                    Widget *feedback=&widgets[widget_count-1];
                    feedback->paint_x=x+18;feedback->paint_y=y+1+ui_y_offset;
                    feedback->paint_w=48;feedback->paint_h=30;
                }
            } else button_h(x,y,w,h,label,package_value(&j,item,"primary"));
            package_component_count++;
            continue;
        }
        if(!strcmp(type,"component_slider")) {
            int min=package_value(&j,item,"min"),max=package_value(&j,item,"max");
            int step=package_value(&j,item,"step"),value=package_value(&j,item,"value");
            int enabled=!!package_value(&j,item,"enabled");
            if(x<0 || y<STATUS_HEIGHT || w<360 || w>WIDTH-x || h<44 || h>HEIGHT-y ||
               min < -100000 || max>100000 || min>=max || step<1 || (max-min)%step ||
               (mode==PACKAGE_PAINT_FOREGROUND && package_component_count>=PACKAGE_COMPONENT_LIMIT))continue;
            char id[64],suffix[18],display[64];
            json_string(&j,json_get(&j,item,"id"),id,sizeof(id));
            json_string(&j,json_get(&j,item,"suffix"),suffix,sizeof(suffix));
            if(!*id || (enabled && (value<min || value>max)))continue;
            if(enabled && package_slider.active && package_slider.owner==(int)active_app() && !strcmp(package_slider.id,id))
                value=package_slider.value;
            if(enabled && mode==PACKAGE_PAINT_OVERLAY && overlay_slider_preview>=min &&
               overlay_slider_preview<=max && !strcmp(id,"brightness"))
                value=overlay_slider_preview;
            int wide=!!package_value(&j,item,"wide");
            int start=slider_track_start(x,w,wide),end=slider_track_end(x,w,wide);
            int middle=y+h/2;
            if(enabled) {
                int knob=start+(end-start)*(value-min)/(max-min);
                ui_paint_surface(start,middle-2,end-start,4,2,176,-1);
                if(knob>start)ui_paint_surface(start,middle-2,knob-start,4,2,0,-1);
                aa_disc(knob,middle,8,0);
                snprintf(display,sizeof(display),"%d%s",value,suffix);
                if(mode==PACKAGE_PAINT_FOREGROUND) {
                    PackageComponent *c=&package_components[package_component_count++];
                    *c=(PackageComponent){.left=x,.top=y,.width=w,.height=h,.kind=COMPONENT_SLIDER,
                        .minimum=min,.maximum=max,.step=step,.slider_value=value,.slider_wide=wide};
                    snprintf(c->id,sizeof(c->id),"%s",id);
                }
            } else {
                ui_paint_surface(start,middle-2,end-start,4,2,215,-1);
                json_string(&j,json_get(&j,item,"unavailable"),display,sizeof(display));
            }
            if(wide)continue;
            label_ellipsis(x+2,y,enabled ? w/2-15 : w/2-24,h,label,
                           ui_font(UI_BODY),enabled ? 0 : 145);
            if(enabled)type_label(end+13,y,x+w-end-14,h,display,UI_SECONDARY);
            else type_label(end-72,y,x+w-end+72,h,display,UI_SECONDARY);
            continue;
        }
        if(!strcmp(type,"component_segments")) {
            int labels=json_get(&j,item,"labels");
            int count=labels>=0 && j.tokens[labels].type=='[' ? j.tokens[labels].count : 0;
            int selected=package_value(&j,item,"selected");
            if(x<0 || y<STATUS_HEIGHT || w>WIDTH-x || h>HEIGHT-y || h<32 ||
               count<2 || count>8 || w<count*42 || selected<0 || selected>=count ||
               package_component_count>=PACKAGE_COMPONENT_LIMIT)continue;
            PackageComponent *component=&package_components[package_component_count];
            json_string(&j,json_get(&j,item,"id"),component->id,sizeof(component->id));
            if(!*component->id)continue;
            char storage[8][64];const char *names[8];
            for(int k=0;k<count;k++) {
                json_string(&j,json_at(&j,labels,k),storage[k],sizeof(storage[k]));
                names[k]=storage[k];
            }
            component->left=x;component->top=y;component->width=w;component->height=h;
            component->kind=COMPONENT_SEGMENTS;component->count=count;
            segments(x,y,w,h,names,count,selected);
            package_component_count++;
            continue;
        }
        if(!strcmp(type,"component_card")) {
            if(x<0 || y<STATUS_HEIGHT || w<100 || h<68 || w>WIDTH-x ||
               h>HEIGHT-y || package_component_count>=PACKAGE_COMPONENT_LIMIT)continue;
            PackageComponent *component=&package_components[package_component_count];
            json_string(&j,json_get(&j,item,"id"),component->id,sizeof(component->id));
            if(!*component->id)continue;
            component->left=x;component->top=y;component->width=w;component->height=h;
            component->kind=COMPONENT_BUTTON;
            char detail[256];
            json_string(&j,json_get(&j,item,"detail"),detail,sizeof(detail));
            key_outline(x,y,w,h);
            region(x,y,w,h);
            label_ellipsis(x+14,y+8,w-28,h/2,label,ui_font(UI_PRIMARY),0);
            label_ellipsis(x+14,y+h/2,w-28,h/2-6,detail,ui_font(UI_SECONDARY),0);
            package_component_count++;
            continue;
        }
        if(!strcmp(type,"form_text") && package_form.active) {
            int role=package_value(&j,item,"role");
            const Font *font=ui_font(role==PAINT_HEADING ? UI_HEADING : role==4 ? UI_TITLE :
                                      role==PAINT_SECONDARY ? UI_SECONDARY : UI_BODY);
            int offset,length;
            package_text_span(&j,item,label,&offset,&length);
            package_form_paragraph(label,font,offset,length);
            continue;
        }
        int component_kind=!strcmp(type,"component_field") ? COMPONENT_FIELD :
            !strcmp(type,"component_toggle") ? COMPONENT_TOGGLE :
            !strcmp(type,"component_checkbox") ? COMPONENT_CHECKBOX : COMPONENT_BUTTON;
        int choice=!strcmp(type,"form_choice"),link=!strcmp(type,"form_link");
        if(component_kind || choice || link || !strcmp(type,"component_button")) {
            int field=component_kind==COMPONENT_FIELD;
            int height=field ? 70 : link ? 76 : 50;
            if(!package_component_layout || ((choice || link) && !package_form.active))continue;
            int top=package_form_row_gap(height,link ? 0 : 12);
            if(top<0 || package_component_count>=PACKAGE_COMPONENT_LIMIT)continue;
            PackageComponent *component=&package_components[package_component_count];
            json_string(&j,json_get(&j,item,"id"),component->id,sizeof(component->id));
            if(!*component->id)continue;
            component->left=28;component->width=544;
            component->top=top;component->height=height;component->kind=component_kind;
            component->checked=!!package_value(&j,item,"checked");
            snprintf(component->label,sizeof(component->label),"%.*s",(int)sizeof(component->label)-1,label);
            if(choice) {
                char value[256];
                json_string(&j,json_get(&j,item,"value"),value,sizeof(value));
                select_row17(top,label,value);
            } else if(link) {
                char detail[256];
                json_string(&j,json_get(&j,item,"detail"),detail,sizeof(detail));
                int leading=json_get(&j,item,"leading_icon")>=0 ? package_value(&j,item,"leading_icon") : -1;
                if(leading<0 || leading>IC_LAST)leading=-1;
                ListLayout row=list_row(28,top,544,height,leading,62,label,detail,ui_font(UI_PRIMARY),1);
                icon(526,row.action_y,IC_NEXT);
            } else if(field) {
                json_string(&j,json_get(&j,item,"value"),component->value,sizeof(component->value));
                type_label(28,component->top,544,22,label,UI_SECONDARY);
                control_surface(28,component->top+22,544,44,RADIUS_SMALL,236);
                label_ellipsis(40,component->top+22,520,44,component->value,ui_font(UI_BODY),0);
                region(28,component->top,544,height);
            } else if(component_kind!=COMPONENT_BUTTON) {
                int y=component->top;
                if(component_kind==COMPONENT_TOGGLE)
                    package_labeled_switch(28,y,544,height,label,component->checked);
                else {
                    type_label(28,y,450,height,label,UI_BODY);
                    checkbox(536,y+10,component->checked);region(28,y,544,height);
                }
            } else button_h(28,component->top,544,height,label,package_value(&j,item,"primary"));
            package_component_count++;continue;
        }
        /* Content coordinates may never paint or intercept the status bar. */
        if((mode!=PACKAGE_PAINT_OVERLAY && !package_fullscreen && y<STATUS_HEIGHT && strcmp(type,"asset")) || y<0 || y>800 || x < -600 || x>600 || w<0 || w>1200 || h<0 || h>800)continue;
        size_t estimate=(size_t)w*h;
        if(!strcmp(type,"points")) {
            int points=json_get(&j,item,"points");
            int count=points>=0 && j.tokens[points].type=='[' ? j.tokens[points].count : 0;
            if(count<3 || count>9000 || count%3)continue;
            estimate=(size_t)(count/3)*121;
        }
        if(!strcmp(type,"ellipse"))estimate=4u*(unsigned)abs(package_position(&j,item,"rx",WIDTH,relative))*(unsigned)abs(package_position(&j,item,"ry",HEIGHT,relative));
        if(!strcmp(type,"hex_cell"))estimate=65*37;
        if(!strcmp(type,"ring") || !strcmp(type,"arc")){int r=package_position(&j,item,"radius",WIDTH,relative);estimate=4u*(unsigned)abs(r)*(unsigned)abs(r);}
        if(!strcmp(type,"line"))estimate=(size_t)(abs(x-package_position(&j,item,"x2",WIDTH,relative))+32)*(abs(y-package_position(&j,item,"y2",HEIGHT,relative))+32);
        if(estimate>4000000 || cost+estimate>4000000)break;cost+=estimate;
        if(mode==PACKAGE_PAINT_OVERLAY && !strcmp(type,"device_image")) {
            if(overlay_image)overlay_image(label,x,y,w,h);
        } else if(mode==PACKAGE_PAINT_OVERLAY && !strcmp(type,"symbol")) {
            int id=package_value(&j,item,"icon");
            if(overlay_live_title && id==IC_BACK && y<STATUS_HEIGHT)continue;
            if(id>=0 && id<=IC_LAST && w==h && w>=12 && w<=76)icon_sized(x,y,id,w);
        } else if(mode==PACKAGE_PAINT_OVERLAY && !strcmp(type,"wifi_symbol")) {
            wifi_symbol(x,y);
            if(package_value(&j,item,"offline"))aa_stroke(x+2,y+9,x+27,y+32,2);
        } else if(mode==PACKAGE_PAINT_OVERLAY && !strcmp(type,"hud_text")) {
            const Font *font=package_value(&j,item,"small") ? &caption : &small;
            if(overlay_live_title && package_value(&j,item,"live")) {
                overlay_title_x=x;
                overlay_title_width=w;
                continue;
            }
            const char *value=label;
            int shift=0;
            if(package_value(&j,item,"center")) {
                int length=textwidth_raw(value,font);
                if(length<w)shift=(w-length)/2;
            }
            int previous_ink=ink_color;
            if(package_value(&j,item,"black"))ink_color=-1; /* Explicit primary black, including compact text. */
            label_ellipsis(x+shift,y,w-shift,h,value,font,0);
            ink_color=previous_ink;
        }
        else if(!strcmp(type,"asset"))package_asset_paint(label,x,y,w,h);
        else if(!strcmp(type,"sprite") && h==w)
            package_sprite(label,x,y,w,package_value(&j,item,"index"),package_value(&j,item,"transparent"));
        else if(!strcmp(type,"qr")) {
            if(w<80 || w>320 || h!=w)continue;
            uint8_t qr[qrcodegen_BUFFER_LEN_FOR_VERSION(10)],tmp[qrcodegen_BUFFER_LEN_FOR_VERSION(10)];
            if(qrcodegen_encodeText(label,tmp,qr,qrcodegen_Ecc_MEDIUM,1,10,qrcodegen_Mask_AUTO,true)) {
                int n=qrcodegen_getSize(qr),step=w/(n+8),offset=(w-step*(n+8))/2+4*step;
                for(int row=0;row<n;row++)for(int col=0;col<n;col++)
                    if(qrcodegen_getModule(qr,col,row))
                        rect(x+offset+col*step,y+offset+row*step,step,step,0);
            }
        }
        else if(!strcmp(type,"bitmap"))package_bitmap(label,x,y,w,h,
            package_value(&j,item,"transient"),package_value(&j,item,"skip"));
        else if(!strcmp(type,"pointer_area") && x>=0 && w>0 && w<=WIDTH-x && h>0 && h<=HEIGHT-y) {
            package_pointer.x=x;package_pointer.y=y;package_pointer.w=w;package_pointer.h=h;
            package_pointer.owner=app_process_owner();
        }
        else if(!strcmp(type,"reader_sample") && mode==PACKAGE_PAINT_FOREGROUND &&
                active_app()==document_provider() && w==READER_SAMPLE_W && h==READER_SAMPLE_H) {
            char metrics[120]="",times[180]="";
            json_string(&j,json_get(&j,item,"metrics"),metrics,sizeof(metrics));
            json_string(&j,json_get(&j,item,"times"),times,sizeof(times));
            document_style_sample(x,y,package_value(&j,item,"book_default")==1,label,
                                  package_value(&j,item,"footer"),metrics,times);
        }
        else if(!strcmp(type,"reader_tap_map") && mode==PACKAGE_PAINT_FOREGROUND &&
                active_app()==document_provider() && w==READER_MAP_W && h==READER_MAP_H) {
            int layout=package_value(&j,item,"layout");
            if(layout>=0 && layout<READER_TAP_COUNT)document_concept_render(x,y,w,h,NULL,layout);
        }
        else if(!strcmp(type,"document_page") && active_app()==document_provider()) {
            package_document_visible=1;
            reader_ui.reader_chrome=!!package_value(&j,item,"chrome");
            if(document_surface())break;
        }
        else if(!strcmp(type,"photo")) {
            int photo=package_photo_index(label);
            if(photo>=0 && w==136 && h==136 && x>=0 && x+w<=WIDTH && y+h<=HEIGHT)
                photo_thumbnail(photo,x,y);
            else if(photo>=0 && w==WIDTH) {
                int full=package_fullscreen && package_value(&j,item,"full");
                photo_surface(photo,!!package_value(&j,item,"fill"),
                    package_value(&j,item,"rotation")==1,full);
            }
        }
        else if(!strcmp(type,"book_cover")) {
            int book=package_book_index(label);
            if(book>=0 && x>=0 && x+w<=WIDTH && y+h<=HEIGHT && w>=25 && h>=30) {
                int cover_mode=package_value(&j,item,"cover_mode");
                if(cover_mode!=COVER_CROP && cover_mode!=COVER_FIT)cover_mode=COVER_LEGACY;
                cover_draw_mode(&library[book],x,y,w,h,0,cover_mode);
                int outline=json_get(&j,item,"outline");
                if(outline>=0 && cover_mode!=COVER_FIT) {
                    double gray=json_number(&j,outline);
                    if(gray>=0 && gray<=255)outline_surface(x,y,w,h,RADIUS_LARGE,(int)gray);
                }
            }
        } else if(!strcmp(type,"book_label") && x>=0 && x+w<=WIDTH && y+h<=HEIGHT) {
            char author[256];
            json_string(&j,json_get(&j,item,"author"),author,sizeof(author));
            int compact=package_value(&j,item,"compact");
            const Font *font=ui_font(compact ? UI_BODY : UI_TITLE);
            const Font *body_font=ui_font(compact ? UI_SECONDARY : UI_BODY);
            int step=font->h-5,author_height=body_font->h-5;
            FlowLine lines[2];
            int count=text_flow(label,font,w,lines,2);
            int height=count*step+(*author ? author_height+2 : 0);
            int title_y=y+(compact && h>height ? (h-height)/2 : 0);
            if(count==2) {
                char first[sizeof(label)];
                snprintf(first,sizeof(first),"%.*s",lines[0].end-lines[0].start,label+lines[0].start);
                label_at(x,title_y,w,step,first,font);
            }
            label_ellipsis(x,title_y+(count-1)*step,w,step,label+lines[count-1].start,font,0);
            int author_y=title_y+count*step+2;
            if(*author)label_ellipsis(x,author_y,w,author_height,author,body_font,0);
            if(json_get(&j,item,"progress")>=0 && w>=100) {
                int value=package_value(&j,item,"progress");
                if(value<0)value=0;
                if(value>100)value=100;
                int progress_y=author_y+(*author ? author_height : 0)+9;
                int length=w-62;
                int track=progress_y+8;
                capsule_surface(x,track,length,7,222);
                if(value>0)capsule_surface(x,track,(length-7)*value/100+7,7,0);
                char percent[8];
                snprintf(percent,sizeof(percent),"%d%%",value);
                drawtext_raw(x+length+10,progress_y-1,percent,body_font,52);
            }
        }
        else if(!strcmp(type,"cover_asset") && w>=16 && h>=30) {
            Book placeholder={0};
            placeholder.id=stable_text_id(label);
            snprintf(placeholder.title,sizeof(placeholder.title),"%s",label);
            char asset[256],path[2048];
            json_string(&j,json_get(&j,item,"asset"),asset,sizeof(asset));
            FILE *cover=app_package_asset(active_app(),asset,path,sizeof(path)) ? fopen(path,"rb") : NULL;
            cover_draw_file(&placeholder,x,y,w,h,0,COVER_LEGACY,cover);
        }
        else if(!strcmp(type,"app_icon") && w==h && w>=24 && w<=76 && x>=0 && x+w<=WIDTH && y+h<=HEIGHT) {
            int id=app_package_find(label);
            if(id>=0 && !engraved_app_icon(x,y,w,id))icon_sized(x,y,IC_BOOK,w);
        }
        else if(!strcmp(type,"app_tile")) {
            int id=app_package_find(label);
            if(app_package_foreground(id) && x>=0 && w>=90 && x+w<=WIDTH && y+h<=HEIGHT) {
                app_tile(x,y,w,id);
                if(package_component_count<PACKAGE_COMPONENT_LIMIT) {
                    PackageComponent *component=&package_components[package_component_count];
                    json_string(&j,json_get(&j,item,"id"),component->id,sizeof(component->id));
                    if(*component->id && h>=44) {
                        component->left=x;component->top=y;component->width=w;component->height=h;
                        component->kind=COMPONENT_APP_TILE;package_component_count++;
                    }
                }
            }
        }
        else if(!strcmp(type,"pager")) {
            int page=package_value(&j,item,"page"), count=package_value(&j,item,"count");
            if(page>=0 && count>1 && count<=4096 && page<count && y+44<=HEIGHT) {
                if(!package_value(&j,item,"preview")) {
                    package_pager.y=y;package_pager.page=page;package_pager.count=count;
                }
                pager_draw(PAGER_X,y,PAGER_W,page,count);
            }
        }
        else if(!strcmp(type,"raised"))raised_surface(x,y,w,h);
        else if(!strcmp(type,"wrap")) {
            int lines=package_value(&j,item,"lines");
            int role=package_value(&j,item,"role");
            const Font *font=ui_font(role==4 ? UI_TITLE : role==1 ? UI_HEADING : UI_BODY);
            int offset,length;
            package_text_span(&j,item,label,&offset,&length);
            if(json_get(&j,item,"match_offset")>=0 && h>0) {
                int fit=h>=font->h ? 1+(h-font->h)/(font->h-4) : 1;
                if(lines>fit)lines=fit;
                if(lines>0 && lines<=16 && w>0) {
                    const char *remaining;
                    wrapped_emphasis(-1,0,label,font,w,lines,offset,length,&remaining);
                    const Font *compact=ui_font(UI_SECONDARY);
                    if(*remaining && compact->h<font->h) {
                        font=compact;
                        lines=h>=font->h ? 1+(h-font->h)/(font->h-4) : 1;
                        if(lines>16)lines=16;
                    }
                }
            }
            if(lines>0 && lines<=16)wrapped_emphasis(x,y,label,font,w,lines,offset,length,NULL);
        }
        else if(!strcmp(type,"heading")) {
            if(!*package_view_title)snprintf(package_view_title,sizeof(package_view_title),"%.127s",label);
            heading_actions(label,package_value(&j,item,"actions"));
        }
        else if(!strcmp(type,"formula") && strlen(label)<1024)math_formula(label,x,y,w,h);
        else if(!strcmp(type,"editor_line") && strlen(label)<1024) {
            int cursor=package_value(&j,item,"cursor");
            package_editor_line(x,y,w,h,label,cursor);
            if(x>=0 && x+w<=WIDTH && y+h<=HEIGHT && w>=44 && h>=24 &&
               package_component_count<PACKAGE_COMPONENT_LIMIT) {
                PackageComponent *component=&package_components[package_component_count];
                json_string(&j,json_get(&j,item,"id"),component->id,sizeof(component->id));
                if(*component->id) {
                    component->left=x;component->top=y;component->width=w;component->height=h;
                    component->kind=COMPONENT_EDITOR_LINE;component->checked=cursor;
                    strcpy(component->value,label);package_component_count++;
                }
            }
        }
        else if(!strcmp(type,"text")) {
            int role=package_value(&j,item,"role");
            static const TextRole roles[]={UI_BODY,UI_HEADING,UI_DISPLAY,UI_SECONDARY,UI_TITLE};
            TextStyle style=ui_text_style((unsigned)role<sizeof(roles)/sizeof(roles[0]) ? roles[role] : UI_BODY);
            int ink=json_get(&j,item,"ink");
            double override=ink>=0 ? json_number(&j,ink) : -1;
            char align[12];json_string(&j,json_get(&j,item,"align"),align,sizeof(align));
            int right=!strcmp(align,"right");
            int text_width=right ? textwidth_raw(label,style.font) : 0;
            int previous=ink_color, left=package_value(&j,item,"left");
            ink_color=override>=0 && override<=255 ? (int)override : style.color;
            for(int dx=0;dx<=!!style.weight;dx++) {
                if(right) {
                    int remaining=w-!!style.weight;
                    int offset=text_width<remaining ? remaining-text_width : 0;
                    label_ellipsis(x+dx+offset,y,remaining-offset,h,label,style.font,0);
                } else if(left)label_ellipsis(x+dx,y,w-dx,h,label,style.font,0);
                else centered(x+dx,y,w-dx,h,label,style.font);
            }
            ink_color=previous;
        }
        else if(!strcmp(type,"mono")) {
            int ink=package_value(&j,item,"ink");
            if(ink<0 || ink>255)ink=0;
            int advance=package_value(&j,item,"advance");
            if(advance<7 || advance>12)advance=12;
            const Font *mono_font=h>=26 ? &small : &caption;
            int glyph_height=advance<=9 ? 22 : mono_font->h;
            int baseline=y+(h-glyph_height)/2;
            const char *start=label;
            for(int column=0;*start && column*advance+advance<=w;column++) {
                if(*start=='\t'){column+=3-column%4;start++;continue;}
                unsigned code=glyph(&start);
                const GlyphBounds *bounds=text_bounds(mono_font,code);
                const unsigned char *pixels=glyph_pixels(mono_font,code);
                int left=bounds ? bounds->left : 0, top=bounds ? bounds->top : 0;
                int width=bounds ? bounds->right-left : mono_font->w;
                int bottom=bounds ? bounds->bottom : mono_font->h;
                int span=width<advance-1 ? width : advance-1;
                int at=x+column*advance+(advance-span)/2;
                for(int row=top;row<bottom;row++) {
                    int yy=baseline+row*glyph_height/mono_font->h;
                    if(yy<STATUS_HEIGHT || yy>=HEIGHT)continue;
                    for(int px=0;px<span;px++) {
                        int xx=at+px;
                        if(xx<0 || xx>=WIDTH)continue;
                        int alpha=255-pixels[row*mono_font->w+left+px*width/span];
                        unsigned char *dst=ui_pixels+yy*WIDTH+xx;
                        *dst=(unsigned char)(*dst+(ink-*dst)*alpha/255);
                    }
                }
            }
        }
        else if(!strcmp(type,"button"))button_h(x,y,w,h,label,package_value(&j,item,"primary"));
        else if(!strcmp(type,"checkbox"))checkbox(x,y,package_value(&j,item,"value"));
        else if(!strcmp(type,"toggle"))toggle(x,y,package_value(&j,item,"value"));
        else if(!strcmp(type,"dropdown"))dropdown_button(x,y,w,h,label);
        else if(!strcmp(type,"select")){char value[256];json_string(&j,json_get(&j,item,"value"),value,sizeof(value));select_row17(y,label,value);}
        else if(!strcmp(type,"icon")) {
            int id=package_value(&j,item,"icon"),ink=package_value(&j,item,"ink");
            if(mode==PACKAGE_PAINT_OVERLAY && ink>0 && ink<=255)
                icon_sized_tone(x+4,y+4,id,36,ink);
            else icon_button(x,y,id);
        }
        else if(!strcmp(type,"hit"))region(x,y,w,h);
        else if(!strcmp(type,"surface")) {
            int radius=package_position(&j,item,"radius",WIDTH,relative);
            ui_paint_surface(x,y,w,h,radius,package_value(&j,item,"gray"),package_value(&j,item,"outline"));

        }
        else if(!strcmp(type,"points")) {
            int points=json_get(&j,item,"points");
            int tone=package_value(&j,item,"gray");
            if(tone<0 || tone>255)continue;
            for(int point=points+1;point<j.tokens[points].next;) {
                double px=json_number(&j,point);point=j.tokens[point].next;
                double py=json_number(&j,point);point=j.tokens[point].next;
                double radius=json_number(&j,point);point=j.tokens[point].next;
                if(relative) {
                    px=package_position_value(px,WIDTH);
                    py=package_position_value(py,HEIGHT);
                    radius=package_position_value(radius,WIDTH);
                }
                if(px>=4 && px<WIDTH-4 && py>=STATUS_HEIGHT+4 && py<HEIGHT-4 &&
                   radius>=1 && radius<=4)
                    aa_disc((int)px,(int)py,(int)radius,tone);
            }
        }
        else if(!strcmp(type,"ellipse")){int rx=package_position(&j,item,"rx",WIDTH,relative),ry=package_position(&j,item,"ry",HEIGHT,relative);if(rx>=0&&rx<=300&&ry>=0&&ry<=400)ui_paint_ellipse(x,y,rx,ry,package_value(&j,item,"gray"));}
        else if(!strcmp(type,"hex_cell")) {
            int fill=package_value(&j,item,"gray");
            if(fill<0 || fill>255)continue;
            for(int dy=-18;dy<=18;dy++) {
                int w=32-abs(dy)*16/18;
                rect(x-w,y+dy,2*w+1,1,fill);
            }
            const int dx[]={-32,-16,16,32,16,-16},dy[]={0,-18,-18,0,18,18};
            for(int k=0;k<6;k++) {
                int n=(k+1)%6;
                stroke_color(x+dx[k],y+dy[k],x+dx[n],y+dy[n],2,0);
            }
        }
        else if(!strcmp(type,"line")){int x2=package_position(&j,item,"x2",WIDTH,relative),y2=package_position(&j,item,"y2",HEIGHT,relative),weight=package_position(&j,item,"weight",WIDTH,relative);if((mode==PACKAGE_PAINT_OVERLAY || y2>=56)&&y2>=0&&y2<=800&&x2>=-600&&x2<=1200&&weight>0&&weight<=32)ui_paint_line(x,y,x2,y2,weight,package_value(&j,item,"gray"));}
        else if(!strcmp(type,"arc")) {
            int r=package_position(&j,item,"radius",WIDTH,relative),a=package_value(&j,item,"start"),
                b=package_value(&j,item,"end"),weight=package_position(&j,item,"weight",WIDTH,relative),
                gray=package_value(&j,item,"gray");
            if(r>=1 && r<=300 && a>=0 && b<=360 && a<b && weight>=1 && weight<=24 && gray>=0 && gray<=255)
                aa_arc_color(x,y,r,a,b,weight,gray);
        } else if(!strcmp(type,"display_text")) {
            int family=package_value(&j,item,"family"),size=package_value(&j,item,"size"),gray=package_value(&j,item,"gray");
            if(family>=0 && family<=1 && size>=16 && size<=160 && gray>=0 && gray<=255 && strlen(label)<80)
                type_display(x,y,w,h,label,family,size,gray);
        }
        else if(!strcmp(type,"progress_ring")) {
            int radius=package_position(&j,item,"radius",WIDTH,relative),value=package_value(&j,item,"value");
            if(radius>=18 && radius<=50 && x-radius>=0 && x+radius<WIDTH &&
               y-radius>=STATUS_HEIGHT && y+radius<HEIGHT) {
                if(value<0)value=0;
                if(value>100)value=100;
                aa_progress_ring(x,y,radius,value);
                char percent[8];snprintf(percent,sizeof(percent),"%d%%",value);
                type_centered(x-radius,y-radius,2*radius,2*radius,percent,UI_SECONDARY);
            }
        }
        else if(!strcmp(type,"ring")){int r=package_position(&j,item,"radius",WIDTH,relative),weight=package_position(&j,item,"weight",WIDTH,relative);if(r>0&&r<=300&&weight>0&&weight<=24)ui_paint_ring(x,y,r,weight);}
    }

    if(mode==PACKAGE_PAINT_FOREGROUND && package_form.active) {
        package_form.pages=package_form.index+1;
        if(package_form.page>=package_form.pages) {
            package_form.page=package_form.pages-1;
            package_component_count=0;
            package_component_layout=0;
            widget_count=0;
            rect(0,STATUS_HEIGHT,WIDTH,HEIGHT-STATUS_HEIGHT,255);
            package_paint_frame_mode(text,mode);
            return;
        }
        if(package_form.pages>1)pager_draw(PAGER_X,746,PAGER_W,package_form.page,package_form.pages);
    }

}
static void package_paint_frame(const char *text) { package_paint_frame_mode(text,PACKAGE_PAINT_FOREGROUND); }
#include "overlay_compositor.h"
static void package_ui_draw(void) {
    package_fullscreen=package_document_visible=0;
    package_view_title[0]=0;
    package_fullscreen_owner=active_app();
    package_pager.count=0;
    package_pointer.w=0;
    package_component_count=package_component_layout=0;
    package_form.active=0;
    if(app_process_owner()!=(int)package_fullscreen_owner || !*app_process_error())app_process_open(package_fullscreen_owner);
    const char*text=app_process_frame();
    if(app_process_frame_loading()) {heading(app_definition(active_app())->name);centered(28,340,544,60,*app_process_error()?tr(app_process_error()):tr("App wird geöffnet …"),ui_font(UI_BODY));return;}
    package_paint_frame(text);
    app_process_remember_view(package_fullscreen_owner,package_view_title);
    if(!package_document_visible && active_app()==document_provider())reader_ui.reader_chrome=0;
}
static int package_slider_input(const Input *in) {
    int active=package_slider.active && package_slider.owner==(int)active_app();
    if(in->kind==INPUT_CANCEL){package_slider.active=0;return active;}
    if(in->kind!=INPUT_DOWN && in->kind!=INPUT_MOVE && in->kind!=INPUT_TAP &&
       in->kind!=INPUT_SWIPE && in->kind!=INPUT_HOLD)return 0;
    if(in->kind==INPUT_DOWN)active=package_slider.active=0;
    for(int i=0;i<package_component_count;i++) {
        const PackageComponent *c=&package_components[i];
        if(c->kind!=COMPONENT_SLIDER)continue;
        if(active ? strcmp(c->id,package_slider.id)!=0 :
           (in->kind!=INPUT_DOWN && in->kind!=INPUT_TAP) ||
           in->x<slider_track_start(c->left,c->width,c->slider_wide)-10 || in->x>=c->left+c->width ||
           in->y<c->top || in->y>=c->top+c->height)continue;
        if(in->kind==INPUT_HOLD)return 2;
        int value=slider_value_at(c,in->x);
        if(in->kind==INPUT_DOWN || in->kind==INPUT_MOVE) {
            int changed=!active || value!=package_slider.value;
            package_slider.active=1;package_slider.owner=active_app();package_slider.value=value;
            snprintf(package_slider.id,sizeof(package_slider.id),"%s",c->id);
            return changed ? 1 : 2;
        }
        package_slider.active=0;
        char text[24];snprintf(text,sizeof(text),"%d",value);
        package_component_event(c->id,"selected",text);
        return 1;
    }
    if(active)package_slider.active=0;
    return active;
}
static void package_pointer_reset(void) {
    package_slider.active=0;
    package_pointer.active=0;
    package_pointer.w=0;
}
static int package_pointer_input(const Input *in) {
    if(package_pointer.owner!=(int)active_app())return 0;
    int active=package_pointer.active;
    if(in->kind==INPUT_DOWN) {
        active=in->x>=package_pointer.x && in->x<package_pointer.x+package_pointer.w &&
               in->y>=package_pointer.y && in->y<package_pointer.y+package_pointer.h;
        package_pointer.active=active;
    }
    if(!active)return 0;
    if(in->kind==INPUT_TAP || in->kind==INPUT_SWIPE || in->kind==INPUT_CANCEL)
        package_pointer.active=0;
    if(in->kind==INPUT_HOLD)return 1;
    if(in->kind!=INPUT_DOWN && in->kind!=INPUT_MOVE && in->kind!=INPUT_TAP &&
       in->kind!=INPUT_SWIPE && in->kind!=INPUT_CANCEL)return 0;
    package_send_input(in,1);
    return 1;
}
static int package_ui_input(const Input*in) {
    if(app_process_frame_loading())return 2;
    if(in->kind!=INPUT_TAP && in->kind!=INPUT_SWIPE && in->kind!=INPUT_HOLD)return 2;
    if(in->kind==INPUT_TAP || in->kind==INPUT_HOLD) {
        PackageComponent *component=NULL;
        for(int i=0;i<package_component_count;i++) {
            PackageComponent *candidate=&package_components[i];
            if(in->x<candidate->left || in->x>=candidate->left+candidate->width ||
               in->y<candidate->top || in->y>=candidate->top+candidate->height)continue;
            if(!component)component=candidate;
            if(candidate->kind==COMPONENT_NESTED_TOGGLE){component=candidate;break;}
        }
        if(component) {
            if(component->kind==COMPONENT_FLOW) {
                const char *actions[]={"clicked","toggled","pinned","deleted","deadline"};
                if(in->kind==INPUT_TAP)package_component_event(component->id,actions[component->checked],NULL);
                else package_component_event(component->id,"long_pressed",NULL);
                return 2;
            }
            if(in->kind==INPUT_HOLD && component->kind!=COMPONENT_EDITOR_LINE) {
                if(component->kind==COMPONENT_APP_TILE) {
                    // Child processes open their menus asynchronously. Consume
                    // this gesture's UP even if the request hasn't arrived yet.
                    app_tile_hold_release=1;
                    pressed=-1;
                }
                package_component_event(component->id,"long_pressed",NULL);
                return 2;
            }
            if(component->kind==COMPONENT_EDITOR_LINE) {
                char offset[16];
                snprintf(offset,sizeof(offset),"%d",package_line_offset(component,in->x-component->left));
                package_component_event(component->id,in->kind==INPUT_HOLD ? "long_pressed" : "caret",offset);
                return 2;
            }
            if(component->kind==COMPONENT_FIELD) {
                snprintf(package_focused_component,sizeof(package_focused_component),"%s",component->id);
                open_keyboard(2000,component->label,component->value);
                return 1;
            }
            if(component->kind==COMPONENT_SEGMENTS) {
                int selected=(in->x-component->left)*component->count/component->width;
                char number[2]={(char)('0'+selected),0};
                package_component_event(component->id,"selected",number);
            } else if(component->kind==COMPONENT_TOGGLE || component->kind==COMPONENT_NESTED_TOGGLE || component->kind==COMPONENT_CHECKBOX)
                package_component_event(component->id,"changed",component->checked ? "0" : "1");
            else package_component_event(component->id,"clicked",NULL);
            return 2;
        }
    }
    if(package_form.active && package_form.pages>1) {
        int next=-1;
        if(in->kind==INPUT_SWIPE && abs(in->dx)+abs(in->dy)>0)
            next=package_form.page+((abs(in->dx)>=abs(in->dy) ? in->dx : in->dy)<0 ? 1 : -1);
        if(in->kind==INPUT_TAP && in->y>=746 && in->y<790)
            next=pager_target(in->x,PAGER_X,PAGER_W,package_form.page,package_form.pages);
        if(next>=0 && next<package_form.pages) {
            package_form.page=next;
            return 1;
        }
    }
    if(package_pager.count>1) {
        int next=-1;
        /* Reader decides whether a swipe turns a page, even with footer arrows. */
        if(active_app()!=document_provider() && in->kind==INPUT_SWIPE && abs(in->dx)>abs(in->dy))
            next=package_pager.page+(in->dx<0 ? 1 : -1);
        if(in->kind==INPUT_TAP && in->y>=package_pager.y && in->y<package_pager.y+44)
            next=pager_target(in->x,PAGER_X,PAGER_W,package_pager.page,package_pager.count);
        if(next>=0 && next<package_pager.count) {
            char event[64];snprintf(event,sizeof(event),"{\"event\":\"page\",\"page\":%d}",next);
            app_process_send(event);return 2;
        }
    }
    app_process_open(active_app());package_send_input(in,0);return 2;
}
static int package_ui_commit(int target,const char*text) {
    if(target!=2000 && target!=2002 && target!=2003)return 0;
    if(*package_focused_component) {
        package_component_event(package_focused_component,"submitted",text);
        package_focused_component[0]=0;
        return 1;
    }
    char*event=NULL;size_t n=0;FILE*f=open_memstream(&event,&n);fprintf(f,"{\"event\":\"text\",\"action\":%d,\"text\":",package_input_action);
    json_escape16(f,text);fputc('}',f);fclose(f);app_process_send(event);free(event);return 1;
}
static void package_input_checkpoint(void) {
    if(!editor_ui.keyboard || !editor_ui.autosave ||
       app_process_owner()!=(int)active_app() ||
       !strcmp(checkpoint_text,editor_ui.edit))return;
    uint64_t serial=app_process_frame_serial();
    if(!package_ui_commit(editor_ui.keyboard_target,editor_ui.edit))return;
    int64_t deadline=extra_millis()+250;
    while(app_process_frame_serial()==serial && extra_millis()<deadline && app_process_fd()>=0) {
        app_process_poll();
        if(app_process_frame_serial()!=serial)break;
        struct pollfd fd={app_process_fd(),POLLIN,0};
        poll(&fd,1,10);
    }
    if(app_process_frame_serial()!=serial)memcpy(checkpoint_text,editor_ui.edit,sizeof(checkpoint_text));
}
typedef struct {int caller,callee,request_id,depth;} PackageCall;
static PackageCall package_calls[8];
static int package_call_count;
static void package_intent_reply(int request_id,int ok,const char *status,const char *data) {
    char *message=NULL;size_t length=0;
    FILE *out=open_memstream(&message,&length);
    if(!out)return;
    fprintf(out,"{\"event\":\"intent_result\",\"request_id\":%d,\"ok\":%d",request_id,ok);
    package_field(out,"status",status);
    package_field(out,"text",data);
    package_reply_end(out,&message);
}
static void package_return_result(PackageCall call,int ok,const char *status,const char *data) {
    if(active_app()!=call.caller || !app_process_open(active_app()))return;
    package_intent_reply(call.request_id,ok,status,data);
}
static void package_back_results(void) {
    while(package_call_count && package_calls[package_call_count-1].depth>history_count) {
        PackageCall call=package_calls[--package_call_count];
        package_return_result(call,0,"cancelled","");
    }
}
static void package_call_app(int id,const char *operation,const char *data,int request_id) {
    int route=active_app(),depth=history_count;
    if(id<0 || id==(int)route || !app_package_installed(id) ||
       !*operation || strspn(operation,"abcdefghijklmnopqrstuvwxyz0123456789_-")!=strlen(operation) ||
       history_count>=64 || package_call_count>=8) {
        if(request_id>0)package_intent_reply(request_id,0,"unavailable","");
        return;
    }
    AppIntent intent={.app=id,.kind=INTENT_OPEN};
    if(!app_send(&intent)) {
        history_count=depth;activate_app(route);
        if(request_id>0 && app_process_open(route))
            package_intent_reply(request_id,0,"unavailable","");
        return;
    }
    char *message=NULL;size_t length=0;
    FILE *out=open_memstream(&message,&length);
    if(!out) {
        history_count=depth;activate_app(route);
        if(request_id>0 && app_process_open(route))
            package_intent_reply(request_id,0,"unavailable","");
        return;
    }
    fprintf(out,"{\"event\":\"intent\",\"request_id\":%d",request_id);
    package_field(out,"operation",operation);package_field(out,"text",data);
    package_reply_end(out,&message);
    if(request_id>0)package_calls[package_call_count++]=(PackageCall){route,id,request_id,history_count};
}
static void selection_open_app(const char *key,const char *operation,const char *text) {
    package_call_app(app_package_find(key),operation,text,0);
}
static void selection_send_intent(const char *operation,const char *text,int lookup) {
    char *message=NULL;size_t length=0;
    FILE *out=open_memstream(&message,&length);
    if(!out)return;
    fprintf(out,"{\"event\":\"intent\",\"lookup\":%d",lookup);
    package_field(out,"operation",operation);
    package_field(out,"text",text);
    package_reply_end(out,&message);
}
#include "../../../tools/sdk/lumen_storage.h"
#include "../../../tools/sdk/lumen_wire.h"
#include "book_import.h"
static void package_reader_file(Json *json,const char *title) {
    int owner=app_process_owner();
    if(owner<0 || owner!=(int)active_app())return;
    int reference=json_get(json,0,"document");
    if(reference<0 || json->tokens[reference].type!='{')return;
    int format=json_get(json,reference,"type"),file=json_get(json,reference,"path");
    if(format<0 || file<0 || json->tokens[format].type!='"' || json->tokens[file].type!='"')return;
    JsonToken *entry=&json->tokens[file];
    char path[1025],type[20];
    int clipped=0;
    if(wire_decode_string(json->text+entry->start,path,sizeof(path),&clipped)!=json->text+entry->end ||
       clipped || !*path)return;
    json_string(json,format,type,sizeof(type));
    const char *root=app_process_data_dir();
    if(!strcmp(type,"document")) {
        char shared[2048],leaf[256],verified[4096];
        if(json_get(json,reference,"collection")>=0) {
            char collection[24];
            json_string(json,json_get(json,reference,"collection"),collection,sizeof(collection));
            if(strcmp(collection,"study") || strchr(path,'/'))return;
            int n=snprintf(shared,sizeof(shared),"%s/study",data_root);
            if(n<0 || (size_t)n>=sizeof(shared))return;
            root=shared;
        }
        int parent=lumen_storage_parent_at(root,path,0,leaf);
        if(parent<0){ui_message("Dokument nicht verfügbar.");return;}
        struct stat info;
        int exists=!fstatat(parent,leaf,&info,AT_SYMLINK_NOFOLLOW) && S_ISREG(info.st_mode);
        close(parent);
        int n=snprintf(verified,sizeof(verified),"%s/%s",root,path);
        if(exists && n>0 && (size_t)n<sizeof(verified))file_open_named(verified,active_app(),title);
        else ui_message("Dokument nicht verfügbar.");
        return;
    }
    if(strcmp(type,"markdown"))return;
    if(!*root)return;
    char *bytes=malloc(131073);size_t size;
    if(bytes && lumen_storage_read_at(root,path,bytes,131072,&size) && size && !memchr(bytes,0,size)) {
        bytes[size]=0;
        reader_markdown17(*title ? title : app_definition(owner)->name,bytes,active_app());
    } else ui_message("Dokument nicht verfügbar.");
    free(bytes);
}
static void package_text_measure(const char *message,int action,int wide,int narrow,int narrow_rows,int page_rows) {
    if(narrow<48 || wide<narrow || wide>WIDTH || page_rows<1 || page_rows>100 || narrow_rows<0 ||
       narrow_rows>page_rows){package_acknowledge(action,0);return;}
    char value[8192];
    if(!wire_read(message) || !wire_bounded_string("text",value,sizeof(value))){
        package_acknowledge(action,0);return;
    }
    char *event=NULL;size_t size=0;
    FILE *out=package_reply(&event,&size,action,1);
    if(!out)return;
    fputs(",\"breaks\":\"",out);
    int row=0;
    for(const char *p=value;*p;row++) {
        int width=row%page_rows<narrow_rows ? narrow : wide;
        const char *q=p,*space=NULL;
        int used=0;
        while(*q && *q!='\n') {
            const char *old=q;
            unsigned code=glyph(&q);
            int advance=glyph_advance(ui_font(UI_BODY),code);
            if(used+advance>width && old>p){q=space ? space : old;break;}
            used+=advance;
            if(code==' ')space=q;
        }
        if(*q=='\n')q++;
        fprintf(out,"%ld ",(long)(q-p));
        p=q;
    }
    fputc('"',out);
    package_reply_end(out,&event);
}
static void package_capture(const char *message) {
    int x=lumen_number("x"),y=lumen_number("y"),w=lumen_number("w"),h=lumen_number("h");
    if(lumen_number("geometry")==1) {
        x=lumen_geometry_decode(x,WIDTH);y=lumen_geometry_decode(y,HEIGHT);
        w=lumen_geometry_decode(w,WIDTH);h=lumen_geometry_decode(h,HEIGHT);
    }
    int action=lumen_number("action"),ok=0;
    char path[1025];
    if(x>=0 && x<WIDTH && y>=STATUS_HEIGHT && y<HEIGHT && w>0 && w<=WIDTH-x &&
       h>0 && h<=HEIGHT-y && wire_bounded_string("text",path,sizeof(path))) {
        unsigned char *previous=malloc(sizeof(ui_pixels));
        unsigned char *image=malloc((size_t)w*h+64);
        if(previous && image) {
            memcpy(previous,ui_pixels,sizeof(ui_pixels));
            memset(ui_pixels,255,sizeof(ui_pixels));
            package_paint_frame_mode(message,1);
            int prefix=snprintf((char *)image,64,"P5\n%d %d\n255\n",w,h);
            for(int i=0;i<h;i++)memcpy(image+prefix+i*w,ui_pixels+(i+y)*WIDTH+x,w);
            memcpy(ui_pixels,previous,sizeof(ui_pixels));
            ok=lumen_storage_write_at(app_process_data_dir(),path,image,prefix+(size_t)w*h);
        }
        free(previous);free(image);
    }
    package_acknowledge(action,ok);
}
static void package_dispatch_request(const char *message) {
    char request[32];
    if(wire_read(message) && wire_bounded_string("request",request,sizeof(request)) &&
       !strcmp(request,"capture")){package_capture(message);return;}
    Json j;JsonToken t[512];if(!json_parse(&j,message,t,512))return;
    char kind[32],text[8192],title[128];json_string(&j,json_get(&j,0,"request"),kind,sizeof(kind));json_string(&j,json_get(&j,0,"text"),text,sizeof(text));json_string(&j,json_get(&j,0,"title"),title,sizeof(title));
    if(!strcmp(kind,"input") || !strcmp(kind,"multiline") || !strcmp(kind,"secret")) {
        package_focused_component[0]=0;
        package_input_action=package_value(&j,0,"action");
        if(!wire_read(message) || !wire_bounded_string("text",text,sizeof(text)))return;
        open_keyboard(!strcmp(kind,"multiline") ? 2002 : !strcmp(kind,"secret") ? 2003 : 2000,title,text);
        if(json_get(&j,0,"cursor")>=0) {
            int cursor=package_value(&j,0,"cursor");
            editor_ui.note_cursor=text_boundary(editor_ui.edit,cursor<0 ? 0 : (size_t)cursor);
        }
        editor_ui.line_numbers=!!package_value(&j,0,"numbered");
        editor_ui.ruled=!!package_value(&j,0,"ruled");
        editor_ui.autosave=editor_ui.keyboard_target==2002 && package_value(&j,0,"autosave");
        if(editor_ui.autosave)memcpy(checkpoint_text,editor_ui.edit,sizeof(checkpoint_text));
    }
    else if(!strcmp(kind,"select")) {
        int array=json_get(&j,0,"options");if(array>=0 && j.tokens[array].type=='[' && j.tokens[array].count>0 && j.tokens[array].count<=48) {
            int count=j.tokens[array].count;for(int i=0;i<count;i++){json_string(&j,json_at(&j,array,i),package_options[i],128);package_labels[i]=package_options[i];}
            int x=220,y=180,width=350;
            char anchor[64];
            json_string(&j,json_get(&j,0,"anchor"),anchor,sizeof(anchor));
            if(*anchor)for(int i=0;i<package_component_count;i++) {
                const PackageComponent *component=&package_components[i];
                if(strcmp(component->id,anchor))continue;
                width=280;
                x=component->kind==COMPONENT_APP_TILE ?
                    component->left+(component->width-width)/2 :
                    component->left+component->width-width;
                if(x<12)x=12;
                int rows=count>14 ? 14 : count;
                int height=rows*48+10+(count>rows ? 44 : 0);
                y=lumen_popup_y(component->top,component->top+component->height,STATUS_HEIGHT+4,790,height);
                break;
            }
            package_select_action=package_value(&j,0,"action");
            open_dropdown(2001,package_labels,count,package_value(&j,0,"selected"),x,y,width);
            int samples=json_get(&j,0,"reader_fonts");
            char preview[8];
            json_string(&j,samples,preview,sizeof(preview));
            if(count==5 && !strcmp(preview,"true"))drop_reader_fonts=1;
            int icons=json_get(&j,0,"icons");
            if(icons>=0 && j.tokens[icons].type=='[' && j.tokens[icons].count==count)
                for(int i=0;i<count;i++) {
                    double icon=json_number(&j,json_at(&j,icons,i));
                    if(icon>=0 && icon<=IC_LAST && icon==(int)icon)drop_icons[i]=(int)icon;
                }
        }
    }
    else if(!strcmp(kind,"text_measure")) {
        package_text_measure(message,package_value(&j,0,"action"),package_value(&j,0,"wide"),
            package_value(&j,0,"narrow"),package_value(&j,0,"narrow_rows"),package_value(&j,0,"page_rows"));
    }
    else if(!strcmp(kind,"app_service") || !strcmp(kind,"app_service_background")) {
        char target[64],operation[48],data[LUMEN_SERVICE_DATA_MAX+1];
        int action=package_value(&j,0,"action");
        if(!wire_read(message) ||
           !wire_bounded_string("app",target,sizeof(target)) ||
           !wire_bounded_string("operation",operation,sizeof(operation)) ||
           !wire_bounded_string("text",data,sizeof(data)) ||
           !(!strcmp(kind,"app_service_background") ? app_service_start_background(target,operation,data,action) :
             app_service_start(target,operation,data,action)))
            package_acknowledge(action,0);
    }
    else if(!strcmp(kind,"book_import"))
        package_acknowledge(package_value(&j,0,"action"),package_book_import(text,title));
    else if(!strcmp(kind,"service")) {
        char service[64],operation[64];
        json_string(&j,json_get(&j,0,"service"),service,sizeof(service));
        json_string(&j,json_get(&j,0,"operation"),operation,sizeof(operation));
        package_service_request(service,operation,text,package_value(&j,0,"action"));
    }
    else if(!strcmp(kind,"overlay_open") || !strcmp(kind,"overlay_close"))
        package_overlay_request(&j,kind,package_value(&j,0,"action"));
    else if(!strcmp(kind,"notify"))ui_message(text);
    else if(!strcmp(kind,"reader"))reader_markdown17(title,text,active_app());
    else if(!strcmp(kind,"intent_return") && package_call_count) {
        PackageCall call=package_calls[package_call_count-1];
        if(call.callee==(int)active_app() &&
           call.request_id==package_value(&j,0,"request_id")) {
            package_call_count--;
            history_count=call.depth-1;
            activate_app(call.caller);
            int ok=!!package_value(&j,0,"ok");
            package_return_result(call,ok,ok ? "success" : "error",text);
        }
    }
    else if(!strcmp(kind,"intent")) {
        char app[64],operation[48],object[32];
        json_string(&j,json_get(&j,0,"app"),app,sizeof(app));
        json_string(&j,json_get(&j,0,"operation"),operation,sizeof(operation));
        json_string(&j,json_get(&j,0,"object"),object,sizeof(object));
        int id=app_package_find(app);
        int request_id=package_value(&j,0,"request_id");
        int document_intent=!strcmp(app,app_factory_provider(PROVIDER_DOCUMENT)) || (id>=0 && id==document_provider());
        if(document_intent && !strcmp(operation,"open_file"))package_reader_file(&j,title);
        else if(request_id>0 || (!document_intent && (*text || strcmp(operation,"open"))))
            package_call_app(id,operation,text,request_id);
        else if(id>=0 && !strcmp(operation,"open")) {
            AppIntent intent={.app=id,.kind=INTENT_OPEN};
            app_send(&intent);
        } else if(document_intent && !strcmp(operation,"open_book") &&
                  strlen(object)==16 && strspn(object,"0123456789abcdef")==16) {
            AppIntent intent={.app=document_provider(),.kind=INTENT_BOOK,.object_id=strtoull(object,NULL,16)};
            app_send(&intent);
        } else if(document_intent && !strcmp(operation,"open_document") && *text)
            reader_markdown17(title,text,active_app());
    }
    else if(!strcmp(kind,"open_provider")) {
        char role[32];
        json_string(&j,json_get(&j,0,"provider"),role,sizeof(role));
        for(int i=0;i<PROVIDER_COUNT;i++) {
            if(strcmp(role,package_provider_names[i]))continue;
            int provider=app_package_find(app_package_provider((PackageProvider)i));
            if(app_package_foreground(provider)) {
                AppIntent intent={.app=provider,.kind=INTENT_OPEN};
                if(i==PROVIDER_FILE_TRANSFER)snprintf(intent.text,sizeof(intent.text),"web-interface");
                app_send(&intent);
            }
            break;
        }
    }
    else if(!strcmp(kind,"open")){char key[96];json_string(&j,json_get(&j,0,"app"),key,sizeof(key));int id=-1;for(int i=0;i<APP_LIMIT;i++)if(!strcmp(key,app_package_key(i))){id=i;break;}if(id>=0){AppIntent intent={.app=id,.kind=*text?INTENT_SEARCH:INTENT_OPEN};snprintf(intent.text,sizeof(intent.text),"%s",text);app_send(&intent);}}
}
static int package_ui_poll(void) {
    int changed=app_process_poll();
    static uint64_t timer_frame;
    uint64_t serial=app_process_frame_serial();
    if(serial!=timer_frame && app_package_installed(active_app())) {
        if(changed && !editor_ui.keyboard)caret_restart();
        timer_frame=serial;
        int tick=app_process_frame_tick();
        package_deadline=tick>=20 && tick<=60000 ? extra_millis()+tick : 0;
        package_timer_owner=active_app();
    }
    if(changed && editor_ui.keyboard && (editor_ui.keyboard_target==2000 || editor_ui.keyboard_target==2002))editor_ui.keyboard_background_valid18=0;
    if(changed && *app_process_error())ui_message(app_process_error());
    const char *request;
    while(*(request=app_process_request())) {
        package_dispatch_request(request);
        changed=1;
    }
    return changed;
}
