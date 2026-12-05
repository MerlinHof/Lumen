#ifndef LUMEN_APP_SDK_H
#define LUMEN_APP_SDK_H
/* LUMEN App SDK. Header-only client, independent of the system binary.
 * stdin: newline-delimited events. stdout: frames/requests. stderr: diagnostics.
 * Apps own state in LUMEN_APP_DATA, never in their replaceable package folder. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <time.h>
#include <unistd.h>
#include <fcntl.h>
#ifndef LUMEN_APP_PROTOCOL
#define LUMEN_APP_PROTOCOL 2
#endif
#include "lumen_input.h"
#include "lumen_state.h"
#include "lumen_icons.h"
typedef enum{PAINT_BODY,PAINT_HEADING,PAINT_DISPLAY,PAINT_SECONDARY,PAINT_TITLE}PaintText;
static char lumen_event[65536];static int lumen_first,lumen_language,lumen_back,lumen_frame_tick,lumen_fullscreen,lumen_relative,lumen_ready=1;
static void lumen_json_write(FILE *out,const char *s) {
 fputc('"',out);
 for(;*s;s++) {
     unsigned char c=*s;
     if(c==34 || c=='\\'){fputc('\\',out);fputc(c,out);}
     else if(c=='\n')fputs("\\n",out);
     else if(c=='\r')fputs("\\r",out);
     else if(c=='\t')fputs("\\t",out);
     else if(c<32)fprintf(out,"\\u%04x",c);
     else fputc(c,out);
 }
 fputc('"',out);
}
static void lumen_json(const char *s) { lumen_json_write(stdout,s); }
#include "lumen_wire.h"
static int lumen_next(void) {
 while(fgets(lumen_event,sizeof(lumen_event),stdin)) {
     if(!strchr(lumen_event,'\n') && !feof(stdin)) {
         int c;while((c=getchar())!=EOF && c!='\n'){}
         continue;
     }
     if(wire_read(lumen_event)) {
         char event[24];
         if(lumen_string("event",event,sizeof(event)) && !strcmp(event,"open"))
             lumen_relative=lumen_number("surface_api")>=3;
         return 1;
     }
 }
 wire_event.count=0;return 0;
}
static int lumen_is(const char *event) {
 char name[48];return lumen_string("event",name,sizeof(name)) && !strcmp(name,event);
}
/* Optional app-owned Back label. Set in draw(); old hosts ignore it. */
static const char *lumen_back_title;
static inline void lumen_set_back_title(const char *title){lumen_back_title=title;}
static void lumen_begin(void){
 lumen_first=1;lumen_frame_tick=0;lumen_back_title=NULL;
 printf("{\"back\":%s,\"geometry\":%d,\"ui\":[",lumen_back?"true":"false",lumen_relative);
}
static int lumen_position(int value,int extent) {
 return lumen_relative ? lumen_geometry_encode(value,extent) : value;
}
static void lumen_end(void){
 int idle=lumen_state_wait();
 if(idle && (!lumen_frame_tick || idle<lumen_frame_tick))lumen_frame_tick=idle;
 printf("],\"tick\":%d,\"fullscreen\":%d,\"ready\":%s",
        lumen_frame_tick,lumen_fullscreen,lumen_ready ? "true" : "false");
 if(lumen_back && lumen_back_title && *lumen_back_title) {
  fputs(",\"back_title\":",stdout);lumen_json(lumen_back_title);
 }
 puts("}");fflush(stdout);
}
static void lumen_schedule(int milliseconds){lumen_frame_tick=milliseconds;}
static void lumen_cmd(const char*type,int x,int y,int w,int h){if(!lumen_first)putchar(',');lumen_first=0;fputs("{\"type\":",stdout);lumen_json(type);printf(",\"x\":%d,\"y\":%d,\"w\":%d,\"h\":%d",lumen_position(x,WIDTH),lumen_position(y,HEIGHT),lumen_position(w,WIDTH),lumen_position(h,HEIGHT));}
static void ui_paint_heading(const char*s,int actions){lumen_cmd("heading",28,74,544,44);fputs(",\"text\":",stdout);lumen_json(s);printf(",\"actions\":%d}",actions);}
static void lumen_formula(int x,int y,int w,int h,const char *expression) {
 lumen_cmd("formula",x,y,w,h);fputs(",\"text\":",stdout);lumen_json(expression);putchar('}');
}
static void lumen_editor_line(int x,int y,int w,int h,const char *value,int cursor) {
 lumen_cmd("editor_line",x,y,w,h);fputs(",\"text\":",stdout);lumen_json(value);
 printf(",\"cursor\":%d}",cursor);
}
static inline void lumen_editor_action(const char *id,int x,int y,int w,int h,const char *value,int cursor) {
 lumen_cmd("editor_line",x,y,w,h);
 fputs(",\"id\":",stdout);lumen_json(id);
 fputs(",\"text\":",stdout);lumen_json(value);
 printf(",\"cursor\":%d}",cursor);
}
static void ui_paint_text(int x,int y,int w,int h,const char*s,PaintText role){lumen_cmd("text",x,y,w,h);fputs(",\"text\":",stdout);lumen_json(s);printf(",\"role\":%d}",role);}
static void lumen_text(int x,int y,int w,int h,const char*s,PaintText role,int gray,int left) {
 lumen_cmd("text",x,y,w,h);fputs(",\"text\":",stdout);lumen_json(s);
 printf(",\"role\":%d,\"ink\":%d,\"left\":%d}",role,gray,left);
}
static inline void lumen_text_right(int x,int y,int w,int h,const char *text,PaintText role) {
 lumen_cmd("text",x,y,w,h);fputs(",\"text\":",stdout);lumen_json(text);
 printf(",\"role\":%d,\"align\":\"right\"}",role);
}
static void lumen_mono(int x,int y,int w,int h,const char*s,int gray) {
 lumen_cmd("mono",x,y,w,h);fputs(",\"text\":",stdout);lumen_json(s);
 printf(",\"ink\":%d}",gray);
}
static void lumen_mono_columns(int x,int y,int w,int h,const char*s,int gray,int advance) {
 lumen_cmd("mono",x,y,w,h);fputs(",\"text\":",stdout);lumen_json(s);
 printf(",\"ink\":%d,\"advance\":%d}",gray,advance);
}
static void lumen_list_action(const char *id,int y,int height,const char *title,const char *detail,int icon) {
 lumen_cmd("list_action",28,y,544,height);
 fputs(",\"id\":",stdout);lumen_json(id);
 fputs(",\"text\":",stdout);lumen_json(title);
 fputs(",\"detail\":",stdout);lumen_json(detail);
 printf(",\"icon\":%d}",icon);
}
static inline void lumen_compact_list_action(const char *id,int y,int height,const char *label,int icon) {
 lumen_cmd("list_action",28,y,544,height);
 fputs(",\"id\":",stdout);lumen_json(id);
 fputs(",\"text\":",stdout);lumen_json(label);
 printf(",\"icon\":%d,\"lines\":2}",icon);
}
static void lumen_icon_action(const char *id,int x,int y,int icon) {
 lumen_cmd("icon_action",x,y,44,44);fputs(",\"id\":",stdout);lumen_json(id);
 printf(",\"icon\":%d}",icon);
}
static void ui_paint_icon_button(int x,int y,int icon){lumen_cmd("icon",x,y,44,44);printf(",\"icon\":%d}",icon);}
static void ui_paint_hitbox(int x,int y,int w,int h){lumen_cmd("hit",x,y,w,h);putchar('}');}
static void ui_paint_surface(int x,int y,int w,int h,int radius,int gray,int outline){lumen_cmd("surface",x,y,w,h);printf(",\"radius\":%d,\"gray\":%d,\"outline\":%d}",lumen_position(radius,WIDTH),gray,outline);}
static void ui_paint_ellipse(int x,int y,int rx,int ry,int gray){lumen_cmd("ellipse",x,y,0,0);printf(",\"rx\":%d,\"ry\":%d,\"gray\":%d}",lumen_position(rx,WIDTH),lumen_position(ry,HEIGHT),gray);}
/* A batch contains at most 3000 points with radii from 1 to 4. */
static void lumen_points_begin(int gray) {
 lumen_cmd("points",0,56,0,0);printf(",\"gray\":%d,\"points\":[",gray);
}
static void lumen_point(int index,int x,int y,int radius) {
 printf("%s%d,%d,%d",index?",":"",lumen_position(x,WIDTH),lumen_position(y,HEIGHT),lumen_position(radius,WIDTH));
}
static void lumen_points_end(void){fputs("]}",stdout);}
static void lumen_arc(int x,int y,int radius,int start,int end,int weight,int gray) {
 lumen_cmd("arc",x,y,0,0);printf(",\"radius\":%d,\"start\":%d,\"end\":%d,\"weight\":%d,\"gray\":%d}",lumen_position(radius,WIDTH),start,end,lumen_position(weight,WIDTH),gray);
}
static void lumen_display_text(int x,int y,int w,int h,const char *value,int family,int size,int gray) {
 lumen_cmd("display_text",x,y,w,h);fputs(",\"text\":",stdout);lumen_json(value);
 printf(",\"family\":%d,\"size\":%d,\"gray\":%d}",family,size,gray);
}
static void ui_paint_line(int x,int y,int x2,int y2,int weight,int gray){lumen_cmd("line",x,y,0,0);printf(",\"x2\":%d,\"y2\":%d,\"weight\":%d,\"gray\":%d}",lumen_position(x2,WIDTH),lumen_position(y2,HEIGHT),lumen_position(weight,WIDTH),gray);}
static void lumen_hex_cell(int x,int y,int gray){lumen_cmd("hex_cell",x,y,0,0);printf(",\"gray\":%d}",gray);}
static void ui_paint_ring(int x,int y,int radius,int weight){lumen_cmd("ring",x,y,0,0);printf(",\"radius\":%d,\"weight\":%d}",lumen_position(radius,WIDTH),lumen_position(weight,WIDTH));}
static void lumen_button(int x,int y,int w,int h,const char*s,int primary){lumen_cmd("button",x,y,w,h);fputs(",\"text\":",stdout);lumen_json(s);printf(",\"primary\":%d}",primary);}
static void lumen_toggle(int x,int y,int value){lumen_cmd("toggle",x,y,64,40);printf(",\"value\":%d}",value);}
static void lumen_checkbox(int x,int y,int value){lumen_cmd("checkbox",x,y,30,30);printf(",\"value\":%d}",value);}
static void lumen_select_row(int y,const char*label,const char*value){lumen_cmd("select",30,y,540,48);fputs(",\"text\":",stdout);lumen_json(label);fputs(",\"value\":",stdout);lumen_json(value);putchar('}');}
static inline void lumen_select_menu(const char **options,const int *icons,int count,int selected,int action,const char *anchor) {
 fputs("{\"request\":\"select\",\"options\":[",stdout);
 for(int i=0;i<count;i++){if(i)putchar(',');lumen_json(options[i]);}
 printf("],\"selected\":%d,\"action\":%d",selected,action);
 if(anchor && *anchor){fputs(",\"anchor\":",stdout);lumen_json(anchor);}
 if(icons) {
    fputs(",\"icons\":[",stdout);
    for(int i=0;i<count;i++){if(i)putchar(',');printf("%d",icons[i]);}
    putchar(']');
 }
 puts("}");fflush(stdout);
}
static inline void lumen_select_anchored(const char **options,int count,int selected,int action,const char *anchor) {
 lumen_select_menu(options,NULL,count,selected,action,anchor);
}
static inline void lumen_select_reader_fonts(const char **options,int count,int selected,int action,const char *anchor) {
 fputs("{\"request\":\"select\",\"reader_fonts\":true,\"options\":[",stdout);
 for(int i=0;i<count;i++){if(i)putchar(',');lumen_json(options[i]);}
 printf("],\"selected\":%d,\"action\":%d,\"anchor\":",selected,action);
 lumen_json(anchor);puts("}");fflush(stdout);
}
static void lumen_select(const char **options,int count,int selected,int action) {
 lumen_select_anchored(options,count,selected,action,NULL);
}
static int64_t ui_clock_millis(void){struct timespec t;clock_gettime(CLOCK_MONOTONIC,&t);return t.tv_sec*1000LL+t.tv_nsec/1000000;}
static int lumen_storage_path(const char *name,char *path,size_t capacity) {
 const char *root=getenv("LUMEN_APP_DATA");
 if(!root || !*root || !name || !*name || name[0]=='.' || strchr(name,'/') || strchr(name,'\\'))return 0;
 int written=snprintf(path,capacity,"%s/%s",root,name);
 return written>0 && (size_t)written<capacity;
}
#include "lumen_storage.h"
static int app_state_save(const char *name,const void *bytes,size_t size) {
 return lumen_storage_write(name,bytes,size);
}
static int app_state_load(const char *name,void *bytes,size_t size) {
 size_t actual;
 return lumen_storage_read(name,bytes,size,&actual) && actual==size;
}
/* One-time import from linked apps. The runtime supplies the original data root. */
static int lumen_legacy_read(const char *name,void *bytes,size_t size,size_t *actual) {
 if(actual)*actual=0;
 const char *root=getenv("LUMEN_LEGACY_DATA");
 if(!root || !*root || !name || !*name || name[0]=='.' || strchr(name,'/'))return 0;
 return lumen_storage_read_at(root,name,bytes,size,actual);
}
static int lumen_legacy_state(const char *name,void *bytes,size_t size) {
 size_t actual;
 return lumen_legacy_read(name,bytes,size,&actual) && actual==size;
}
static void lumen_service(const char *name,const char *operation,const char *data,int action) {
 fputs("{\"request\":\"service\",\"service\":",stdout);lumen_json(name);
 fputs(",\"operation\":",stdout);lumen_json(operation);
 fputs(",\"text\":",stdout);lumen_json(data);printf(",\"action\":%d}\n",action);fflush(stdout);
}
static void lumen_app_icon(int x,int y,int size,const char *key) {
 lumen_cmd("app_icon",x,y,size,size);fputs(",\"text\":",stdout);lumen_json(key);putchar('}');
}
static void lumen_app_tile(int x,int y,int width,const char *id) {
 lumen_cmd("app_tile",x,y,width,110);fputs(",\"text\":",stdout);lumen_json(id);putchar('}');
}
static inline void lumen_app_tile_action(int x,int y,int width,int height,const char *id) {
 lumen_cmd("app_tile",x,y,width,height);
 fputs(",\"text\":",stdout);lumen_json(id);
 fputs(",\"id\":",stdout);lumen_json(id);putchar('}');
}
/* Composite a scoped raw grayscale file. White pixels are transparent. */
static inline void lumen_bitmap(const char *path,int x,int y,int w,int h,int revision) {
 lumen_cmd("bitmap",x,y,w,h);fputs(",\"text\":",stdout);lumen_json(path);
 printf(",\"revision\":%d}",revision);
}
/* Send raw pointer events only to a declared spatial input area. */
static inline void lumen_transient_bitmap(const char *path,int x,int y,int w,int h,int skip,int revision) {
 lumen_cmd("bitmap",x,y,w,h);fputs(",\"text\":",stdout);lumen_json(path);
 printf(",\"transient\":1,\"skip\":%d,\"revision\":%d}",skip,revision);
}
static inline void lumen_pointer_area(int x,int y,int w,int h) {
 lumen_cmd("pointer_area",x,y,w,h);putchar('}');
}
static inline void lumen_view_title(const char *title) {
 lumen_cmd("view_title",0,56,0,0);fputs(",\"text\":",stdout);lumen_json(title);putchar('}');
}
/* Capture a paint-only frame to a scoped PGM image. */
static inline void lumen_capture_begin(const char *path,int x,int y,int w,int h,int action) {
 fputs("{\"request\":\"capture\",\"text\":",stdout);lumen_json(path);
 printf(",\"geometry\":%d,\"x\":%d,\"y\":%d,\"w\":%d,\"h\":%d,\"action\":%d,\"ui\":[",
        lumen_relative,lumen_position(x,WIDTH),lumen_position(y,HEIGHT),
        lumen_position(w,WIDTH),lumen_position(h,HEIGHT),action);
 lumen_first=1;
}
static inline void lumen_capture_end(void) {puts("]}");fflush(stdout);}
static void lumen_document_page(int chrome) {
 lumen_cmd("document_page",0,56,600,680);printf(",\"chrome\":%d}",chrome);
}
static void lumen_photo(int x,int y,int w,int h,const char *key,int fill,int rotation,int full) {
 lumen_cmd("photo",x,y,w,h);fputs(",\"text\":",stdout);lumen_json(key);
 printf(",\"fill\":%d,\"rotation\":%d,\"full\":%d}",fill,rotation,full);
}
static void lumen_book_cover(int x,int y,int w,int h,const char *key) {
 lumen_cmd("book_cover",x,y,w,h);fputs(",\"text\":",stdout);lumen_json(key);putchar('}');
}
static inline void lumen_book_cover_outline(int x,int y,int w,int h,const char *key,int gray) {
 lumen_cmd("book_cover",x,y,w,h);fputs(",\"text\":",stdout);lumen_json(key);
 printf(",\"outline\":%d}",gray);
}
static inline void lumen_book_cover_grid(int x,int y,int w,int h,const char *key,int original) {
 lumen_cmd("book_cover",x,y,w,h);fputs(",\"text\":",stdout);lumen_json(key);
 printf(",\"outline\":198,\"cover_mode\":%d}",original ? 2 : 1);
}
static inline void lumen_book_progress(int x,int y,int w,const char *title,const char *author,int progress) {
 lumen_cmd("book_label",x,y,w,135);fputs(",\"text\":",stdout);lumen_json(title);
 fputs(",\"author\":",stdout);lumen_json(author);
 if(progress>=0)printf(",\"progress\":%d",progress);
 putchar('}');
}
static inline void lumen_book_row_label(int x,int y,int w,int h,const char *title,const char *author) {
 lumen_cmd("book_label",x,y,w,h);fputs(",\"text\":",stdout);lumen_json(title);
 fputs(",\"author\":",stdout);lumen_json(author);fputs(",\"compact\":1}",stdout);
}
static void lumen_book_label(int x,int y,int w,const char *title,const char *author) {
 lumen_book_progress(x,y,w,title,author,-1);
}
static inline void lumen_progress_ring(int x,int y,int radius,int percent) {
 lumen_cmd("progress_ring",x,y,radius*2,radius*2);printf(",\"radius\":%d,\"value\":%d}",lumen_position(radius,WIDTH),percent);
}
static inline void lumen_cover_asset(int x,int y,int w,int h,const char *name,const char *title) {
 lumen_cmd("cover_asset",x,y,w,h);fputs(",\"asset\":",stdout);lumen_json(name);
 fputs(",\"text\":",stdout);lumen_json(title);putchar('}');
}
static inline void lumen_book_import(const char *file,const char *title,int action) {
 fputs("{\"request\":\"book_import\",\"text\":",stdout);lumen_json(file);
 fputs(",\"title\":",stdout);lumen_json(title);
 printf(",\"action\":%d}\n",action);fflush(stdout);
}
static void lumen_asset(int x,int y,int w,int h,const char *name) {
 lumen_cmd("asset",x,y,w,h);fputs(",\"text\":",stdout);lumen_json(name);putchar('}');
}
static void lumen_sprite(const char *asset,int x,int y,int size,int index,int transparent) {
 lumen_cmd("sprite",x,y,size,size);
 fputs(",\"text\":",stdout);lumen_json(asset);
 printf(",\"index\":%d,\"transparent\":%d}",index,!!transparent);
}
static void lumen_flow_list(int columns,int page) {
 lumen_cmd("flow_list",28,137,544,583);
 printf(",\"columns\":%d,\"page\":%d,\"rows\":[",columns,page);
}
static inline void lumen_flow_row_detail(int row,const char *id,const char *title,int column,
        int checked,int pinned,const char *detail,int warning) {
 if(row)putchar(',');
 fputs("{\"id\":",stdout);lumen_json(id);
 fputs(",\"title\":",stdout);lumen_json(title);
 printf(",\"column\":%d,\"checked\":%d,\"pinned\":%d",column,!!checked,!!pinned);
 if(detail) {
    fputs(",\"detail\":",stdout);lumen_json(detail);
    printf(",\"warning\":%d",!!warning);
 }
 putchar('}');
}
static void lumen_flow_row(int row,const char *id,const char *title,int column,int checked,int pinned) {
 lumen_flow_row_detail(row,id,title,column,checked,pinned,NULL,0);
}
static void lumen_flow_end(void){fputs("]}",stdout);}
/* Horizontal control. A committed touch reports the integer value in a
 * component "selected" event. Enabled values are spaced by step. */
static inline void lumen_slider(const char *id,int x,int y,int w,int h,const char *label,
                               int minimum,int maximum,int step,int value,int enabled,
                               const char *suffix,const char *unavailable) {
 lumen_cmd("component_slider",x,y,w,h);
 fputs(",\"id\":",stdout);lumen_json(id);
 fputs(",\"text\":",stdout);lumen_json(label);
 fputs(",\"suffix\":",stdout);lumen_json(suffix);
 fputs(",\"unavailable\":",stdout);lumen_json(unavailable);
 printf(",\"min\":%d,\"max\":%d,\"step\":%d,\"value\":%d,\"enabled\":%d}",
        minimum,maximum,step,value,!!enabled);
}
static inline void lumen_slider_full(const char *id,int x,int y,int w,int h,
                                     int minimum,int maximum,int step,int value,int enabled) {
 lumen_cmd("component_slider",x,y,w,h);
 fputs(",\"id\":",stdout);lumen_json(id);
 printf(",\"min\":%d,\"max\":%d,\"step\":%d,\"value\":%d,\"enabled\":%d,\"wide\":1}",
        minimum,maximum,step,value,!!enabled);
}
static void lumen_segments(const char *id,int x,int y,int w,int h,const char **labels,int count,int selected) {
 lumen_cmd("component_segments",x,y,w,h);
 fputs(",\"id\":",stdout);lumen_json(id);
 fputs(",\"labels\":[",stdout);
 for(int i=0;i<count;i++){if(i)putchar(',');lumen_json(labels[i]);}
 printf("],\"selected\":%d}",selected);
}
static void lumen_card(const char *id,int x,int y,int w,int h,const char *title,const char *detail) {
 lumen_cmd("component_card",x,y,w,h);
 fputs(",\"id\":",stdout);lumen_json(id);
 fputs(",\"text\":",stdout);lumen_json(title);
 fputs(",\"detail\":",stdout);lumen_json(detail);putchar('}');
}
static void lumen_page(const char *title) {
 lumen_cmd("page_layout",28,74,544,44);
 fputs(",\"text\":",stdout);lumen_json(title);putchar('}');
}
/* A form uses shared sizing, wrapping and paging. Add the existing form
   controls after the page declaration. */
static inline void lumen_form(const char *title) {
 lumen_cmd("page_layout",28,74,544,44);
 fputs(",\"text\":",stdout);lumen_json(title);fputs(",\"scroll\":1}",stdout);
}
static inline void lumen_form_text(const char *text,PaintText role) {
 lumen_cmd("form_text",0,0,0,0);fputs(",\"text\":",stdout);lumen_json(text);
 printf(",\"role\":%d}",role);
}
static inline void lumen_form_excerpt(const char *text,int offset,int length) {
 lumen_cmd("form_text",0,0,0,0);fputs(",\"text\":",stdout);lumen_json(text);
 printf(",\"role\":%d,\"match_offset\":%d,\"match_length\":%d}",PAINT_BODY,offset,length);
}
static inline void lumen_form_choice(const char *id,const char *label,const char *value) {
 lumen_cmd("form_choice",0,0,0,0);fputs(",\"id\":",stdout);lumen_json(id);
 fputs(",\"text\":",stdout);lumen_json(label);
 fputs(",\"value\":",stdout);lumen_json(value);putchar('}');
}
static inline void lumen_form_link_icon(const char *id,const char *label,const char *detail,int icon) {
 lumen_cmd("form_link",0,0,0,0);fputs(",\"id\":",stdout);lumen_json(id);
 fputs(",\"text\":",stdout);lumen_json(label);
 fputs(",\"detail\":",stdout);lumen_json(detail);
 if(icon>=0)printf(",\"leading_icon\":%d",icon);
 putchar('}');
}
static inline void lumen_form_link(const char *id,const char *label,const char *detail) {
 lumen_form_link_icon(id,label,detail,-1);
}
static void lumen_component_button(const char *id,const char *label,int primary) {
 lumen_cmd("component_button",28,0,544,50);
 fputs(",\"id\":",stdout);lumen_json(id);
 fputs(",\"text\":",stdout);lumen_json(label);
 printf(",\"primary\":%d}",primary);
}
static inline void lumen_button_action(const char *id,int x,int y,int w,int h,const char *label,int primary) {
 lumen_cmd("button_action",x,y,w,h);
 fputs(",\"id\":",stdout);lumen_json(id);
 fputs(",\"text\":",stdout);lumen_json(label);
 printf(",\"primary\":%d}",primary);
}
static inline void lumen_icon_control(const char *id,int x,int y,int w,int h,int icon) {
 lumen_cmd("icon_control",x,y,w,h);
 fputs(",\"id\":",stdout);lumen_json(id);
 printf(",\"icon\":%d}",icon);
}
static inline void lumen_custom_action(const char *id,int x,int y,int w,int h) {
 lumen_cmd("custom_action",x,y,w,h);
 fputs(",\"id\":",stdout);lumen_json(id);putchar('}');
}
/* Semantic targets for dense grids and repeated rows. IDs are stable
   within the view and independent of the current screen coordinates. */
static inline void lumen_rounded_action(const char *id,int x,int y,int w,int h,int radius) {
 lumen_cmd("custom_action",x,y,w,h);
 fputs(",\"id\":",stdout);lumen_json(id);printf(",\"radius\":%d}",lumen_position(radius,WIDTH));
}
static inline void lumen_index_action(const char *group,int index,int x,int y,int w,int h) {
 char id[64];
 int length=snprintf(id,sizeof(id),"%s:%d",group,index);
 if(length<1 || length>=(int)sizeof(id) || index<0)return;
 lumen_cmd("target_action",x,y,w,h);
 fputs(",\"id\":",stdout);lumen_json(id);putchar('}');
}
static inline int lumen_action_read(const Input *in,char *id,size_t capacity,const char *gesture) {
 char event[24];
 return in->kind==INPUT_COMPONENT && wire_bounded_string("id",id,capacity) &&
        wire_bounded_string("gesture",event,sizeof(event)) && !strcmp(event,gesture);
}
static inline int lumen_action(const Input *in,char id[64],const char *gesture) {
 return lumen_action_read(in,id,64,gesture);
}
static inline int lumen_action_index(const char *id,const char *group,int count) {
 size_t length=strlen(group);
 if(strncmp(id,group,length) || id[length]!=':' || id[length+1]<'0' || id[length+1]>'9')return -1;
 char *end;
 long index=strtol(id+length+1,&end,10);
 return *end || index<0 || index>=count ? -1 : (int)index;
}
static inline void lumen_toggle_control(const char *id,int x,int y,int checked,int nested) {
 lumen_cmd("toggle_action",x,y,64,44);
 fputs(",\"id\":",stdout);lumen_json(id);
 printf(",\"checked\":%d,\"nested\":%d}",!!checked,!!nested);
}
static inline void lumen_toggle_action(const char *id,int x,int y,int checked) {
 lumen_toggle_control(id,x,y,checked,0);
}
static inline void lumen_switch_row(const char *id,int x,int y,int w,int h,const char *label,int checked) {
 lumen_cmd("switch_row",x,y,w,h);
 fputs(",\"id\":",stdout);lumen_json(id);
 fputs(",\"text\":",stdout);lumen_json(label);
 printf(",\"checked\":%d}",!!checked);
}
static inline void lumen_nested_toggle(const char *id,int x,int y,int checked) {
 lumen_toggle_control(id,x,y,checked,1);
}
static inline void lumen_dropdown_action(const char *id,int x,int y,int w,int h,const char *value) {
 lumen_cmd("dropdown_action",x,y,w,h);
 fputs(",\"id\":",stdout);lumen_json(id);
 fputs(",\"text\":",stdout);lumen_json(value);putchar('}');
}
static inline void lumen_select_action(const char *id,int y,const char *label,const char *value) {
 lumen_cmd("select_action",28,y,544,48);
 fputs(",\"id\":",stdout);lumen_json(id);
 fputs(",\"text\":",stdout);lumen_json(label);
 fputs(",\"value\":",stdout);lumen_json(value);putchar('}');
}
static void lumen_component_choice(const char *id,const char *label,int checked,int checkbox) {
 lumen_cmd(checkbox ? "component_checkbox" : "component_toggle",28,0,544,50);
 fputs(",\"id\":",stdout);lumen_json(id);
 fputs(",\"text\":",stdout);lumen_json(label);
 printf(",\"checked\":%d}",!!checked);
}
static void lumen_component_toggle(const char *id,const char *label,int checked) {
 lumen_component_choice(id,label,checked,0);
}
static void lumen_component_checkbox(const char *id,const char *label,int checked) {
 lumen_component_choice(id,label,checked,1);
}
static void lumen_textfield(const char *id,const char *label,const char *value) {
 lumen_cmd("component_field",28,0,544,52);
 fputs(",\"id\":",stdout);lumen_json(id);
 fputs(",\"text\":",stdout);lumen_json(label);
 fputs(",\"value\":",stdout);lumen_json(value);putchar('}');
}
static void lumen_qr(int x,int y,int side,const char *value) {
 lumen_cmd("qr",x,y,side,side);fputs(",\"text\":",stdout);lumen_json(value);putchar('}');
}
enum { LUMEN_LIST_DIVIDER=232 };
static inline void lumen_list_divider(int left,int y,int right) {
 ui_paint_line(left,y,right,y,1,LUMEN_LIST_DIVIDER);
}
static inline void lumen_excerpt(int x,int y,int w,int h,const char *text,int lines,int offset,int length) {
 lumen_cmd("wrap",x,y,w,h);fputs(",\"text\":",stdout);lumen_json(text);
 printf(",\"lines\":%d,\"match_offset\":%d,\"match_length\":%d}",lines,offset,length);
}
static void lumen_pager(int y,int page,int count) {
 lumen_cmd("pager",205,y,189,44);printf(",\"page\":%d,\"count\":%d}",page,count);
}
static void lumen_wrapped(int x,int y,int w,int h,const char *text,PaintText role,int lines) {
 lumen_cmd("wrap",x,y,w,h);fputs(",\"text\":",stdout);lumen_json(text);
 printf(",\"role\":%d,\"lines\":%d}",role,lines);
}
static void lumen_request(const char*kind,const char*title,const char*text,int action){fputs("{\"request\":",stdout);lumen_json(kind);fputs(",\"title\":",stdout);lumen_json(title);fputs(",\"text\":",stdout);lumen_json(text);printf(",\"action\":%d}\n",action);fflush(stdout);}
/* Existing small app modules can reuse their Input-based controller directly. */
/* Request word-wrapped text row lengths using the display font. */
static inline void lumen_text_measure(const char *text,int wide,int narrow,int narrow_rows,int page_rows,int action) {
 fputs("{\"request\":\"text_measure\",\"text\":",stdout);lumen_json(text);
 printf(",\"wide\":%d,\"narrow\":%d,\"narrow_rows\":%d,\"page_rows\":%d,\"action\":%d}\n",
     wide,narrow,narrow_rows,page_rows,action);
 fflush(stdout);
}
/* Open the multiline editor at a UTF-8 byte offset. */
static inline void lumen_multiline_at(const char *title,const char *text,int action,int cursor,int numbered,int autosave) {
 fputs("{\"request\":\"multiline\",\"title\":",stdout);lumen_json(title);
 fputs(",\"text\":",stdout);lumen_json(text);
 printf(",\"action\":%d,\"cursor\":%d,\"numbered\":%d,\"autosave\":%d}\n",action,cursor,!!numbered,!!autosave);
 fflush(stdout);
}
static inline void lumen_multiline_ruled(const char *title,const char *text,int action,int cursor) {
 fputs("{\"request\":\"multiline\",\"title\":",stdout);lumen_json(title);
 fputs(",\"text\":",stdout);lumen_json(text);
 printf(",\"action\":%d,\"cursor\":%d,\"numbered\":1,\"autosave\":1,\"ruled\":1}\n",action,cursor);
 fflush(stdout);
}
static void lumen_multiline(const char *title,const char *text,int action) {
 lumen_request("multiline",title,text,action);
}
static void lumen_app_open_with(const char *app,const char *action,const char *object,
                                const char *title,const char *text) {
 fputs("{\"request\":\"intent\",\"app\":",stdout);lumen_json(app);
 fputs(",\"operation\":",stdout);lumen_json(action);
 fputs(",\"object\":",stdout);lumen_json(object);
 fputs(",\"title\":",stdout);lumen_json(title);
 fputs(",\"text\":",stdout);lumen_json(text);puts("}");fflush(stdout);
}
/* A positive request ID asks the destination to return a result. */
static void lumen_call(const char *app,const char *operation,const char *data,int request_id) {
 fputs("{\"request\":\"intent\",\"app\":",stdout);lumen_json(app);
 fputs(",\"operation\":",stdout);lumen_json(operation);
 fputs(",\"text\":",stdout);lumen_json(data);
 printf(",\"request_id\":%d}\n",request_id);fflush(stdout);
}
static void lumen_return(int request_id,int success,const char *data) {
 printf("{\"request\":\"intent_return\",\"request_id\":%d,\"ok\":%d,\"text\":",request_id,!!success);
 lumen_json(data);puts("}");fflush(stdout);
}
/* Pass a Markdown document by reference, scoped to this app's private data. */
static void lumen_reader_file(const char *title,const char *path) {
 fputs("{\"request\":\"intent\",\"app\":\"lumen.reader\",\"operation\":\"open_file\",\"title\":",stdout);
 lumen_json(title);
 fputs(",\"document\":{\"type\":\"markdown\",\"path\":",stdout);lumen_json(path);
 puts("}}");fflush(stdout);
}
static inline void lumen_reader_document_title(const char *path,const char *collection,const char *title) {
 fputs("{\"request\":\"intent\",\"app\":\"lumen.reader\",\"operation\":\"open_file\"",stdout);
 if(title){fputs(",\"title\":",stdout);lumen_json(title);}
 fputs(",\"document\":{\"type\":\"document\",\"path\":",stdout);
 lumen_json(path);
 if(collection){fputs(",\"collection\":",stdout);lumen_json(collection);}
 puts("}}");fflush(stdout);
}
static inline void lumen_open_provider(const char *role) {
 fputs("{\"request\":\"open_provider\",\"provider\":",stdout);lumen_json(role);puts("}");fflush(stdout);
}
static inline void lumen_reader_document(const char *path,const char *collection) {
 lumen_reader_document_title(path,collection,NULL);
}
static void lumen_open(const char*id){fputs("{\"request\":\"open\",\"app\":",stdout);lumen_json(id);puts("}");fflush(stdout);}
static void (*lumen_service_handler)(const char *operation,const char *data);
static inline void lumen_app_service_request(const char *app,const char *operation,const char *data,int action,int background) {
 fputs(background ? "{\"request\":\"app_service_background\",\"app\":" :
                    "{\"request\":\"app_service\",\"app\":",stdout);lumen_json(app);
 fputs(",\"operation\":",stdout);lumen_json(operation);
 fputs(",\"text\":",stdout);lumen_json(data);
 printf(",\"action\":%d}\n",action);fflush(stdout);
}
static inline void lumen_app_service(const char *app,const char *operation,const char *data,int action) {
 lumen_app_service_request(app,operation,data,action,0);
}
static inline void lumen_app_service_background(const char *app,const char *operation,const char *data,int action) {
 lumen_app_service_request(app,operation,data,action,1);
}
/* Asynchronous background call from an overlay without a foreground intent.
 * Only manifest-declared service operations can run; replies go to this overlay. */
static inline void lumen_overlay_service(const char *app,const char *operation,const char *data,int action) {
 fputs("{\"request\":\"overlay_service\",\"app\":",stdout);lumen_json(app);
 fputs(",\"operation\":",stdout);lumen_json(operation);
 fputs(",\"text\":",stdout);lumen_json(data);
 printf(",\"action\":%d}\n",action);fflush(stdout);
}
static inline void lumen_overlay_open(const char *app,int handle,const char *presentation,
                                     const char *anchor,int width,int height,int action) {
 fputs("{\"request\":\"overlay_open\",\"app\":",stdout);lumen_json(app);
 fputs(",\"presentation\":",stdout);lumen_json(presentation);
 fputs(",\"anchor\":",stdout);lumen_json(anchor);
 printf(",\"geometry\":%d,\"handle\":%d,\"width\":%d,\"height\":%d,\"action\":%d}\n",
        lumen_relative,handle,lumen_position(width,WIDTH),lumen_position(height,HEIGHT),action);
 fflush(stdout);
}
static inline void lumen_overlay_close(int handle,int action) {
 printf("{\"request\":\"overlay_close\",\"handle\":%d,\"action\":%d}\n",handle,action);
 fflush(stdout);
}
static inline void lumen_app_service_result(int ok,const char *data) {
 fputs(ok ? "{\"request\":\"service_result\",\"ok\":true,\"data\":" :
            "{\"request\":\"service_result\",\"ok\":false,\"data\":",stdout);
 lumen_json(data);puts("}");fflush(stdout);
}
typedef struct {
 const char *id;
 void (*clicked)(void);
} LumenAction;

static inline int lumen_dispatch_click(const Input *input,const LumenAction *actions,size_t count) {
 char id[96],gesture[16];
 if(input->kind!=INPUT_COMPONENT || !wire_bounded_string("id",id,sizeof(id)) ||
    !wire_bounded_string("gesture",gesture,sizeof(gesture)) || strcmp(gesture,"clicked"))return 0;
 for(size_t i=0;i<count;i++) {
   if(!strcmp(id,actions[i].id) && actions[i].clicked) {
     actions[i].clicked();
     return 1;
   }
 }
 return 0;
}
static void lumen_run(void(*draw)(void),int(*input)(const Input*),void(*save)(void)) {
 static char output[65536];setvbuf(stdout,output,_IOFBF,sizeof(output));
 while(lumen_next()) {
   if(lumen_is("service_call")) {
      char operation[48],data[LUMEN_SERVICE_DATA_MAX+1];
      lumen_language=lumen_number("language");
      if(lumen_service_handler && wire_bounded_string("operation",operation,sizeof(operation)) &&
         wire_bounded_string("data",data,sizeof(data)))lumen_service_handler(operation,data);
      else lumen_app_service_result(0,"");
      continue;
   }
   if(lumen_is("pause")){Input in={.kind=INPUT_PAUSE};input(&in);if(save)save();lumen_state_checkpoint();continue;}
   if(lumen_is("open")) {
      lumen_language=lumen_number("language");
      Input in={.kind=INPUT_OPEN};input(&in);
   }
   if(lumen_is("resume")){
      if(wire_get("language"))lumen_language=lumen_number("language");
      Input in={.kind=INPUT_RESUME};input(&in);
   }
   if(lumen_is("service")){Input in={.kind=INPUT_SERVICE,.x=lumen_number("action"),.y=lumen_number("ok")};input(&in);if(save)save();}
   if(lumen_is("component")){Input in={.kind=INPUT_COMPONENT,.x=lumen_number("changed")};input(&in);if(save)save();}
   char operation[48];
   int named_intent=lumen_is("intent") && lumen_string("operation",operation,sizeof(operation));
   if(named_intent||lumen_is("intent_result")) {
      Input in={.kind=lumen_is("intent")?INPUT_INTENT:INPUT_INTENT_RESULT,
                .x=lumen_number("request_id"),.y=lumen_number("ok")};
      input(&in);if(save)save();
   }
   if(lumen_is("refresh")){Input in={.kind=INPUT_REFRESH};input(&in);}
   if(lumen_is("tick")){Input in={.kind=INPUT_TICK};input(&in);}
   lumen_state_idle();
   if(lumen_is("page")){Input in={.kind=INPUT_PAGE,.x=lumen_number("page")};input(&in);if(save)save();}
   if(lumen_is("viewport")){
      int bottom=wire_get("bottom_fraction") ?
          lumen_geometry_decode(lumen_number("bottom_fraction"),HEIGHT) : lumen_number("bottom");
      Input in={.kind=INPUT_VIEWPORT,.y=bottom};input(&in);
   }
   if(lumen_is("back")){Input in={.kind=INPUT_BACK};input(&in);if(save)save();}
   if(lumen_is("text")||lumen_is("select")){Input in={.kind=lumen_is("text")?INPUT_TEXT:INPUT_SELECT,.x=lumen_number("action"),.y=lumen_number("value")};input(&in);if(save)save();}
   if(lumen_is("input")) {
     Input in={lumen_number("kind"),lumen_number("x"),lumen_number("y"),lumen_number("dx"),lumen_number("dy")};
     if(lumen_number("geometry")==1) {
        in.x=lumen_geometry_decode(lumen_number("fx"),WIDTH);
        in.y=lumen_geometry_decode(lumen_number("fy"),HEIGHT);
        in.dx=lumen_geometry_decode(lumen_number("fdx"),WIDTH);
        in.dy=lumen_geometry_decode(lumen_number("fdy"),HEIGHT);
     }
     int handled=input(&in);
     if(save)save();
     if(!handled && lumen_number("captured"))continue;
   }
   if(lumen_is("open")||lumen_is("resume")||lumen_is("input")||lumen_is("back")||lumen_is("text")||lumen_is("select")||lumen_is("viewport")||lumen_is("service")||lumen_is("page")||lumen_is("tick")||lumen_is("refresh")||lumen_is("component")||named_intent||lumen_is("intent_result")){lumen_begin();draw();lumen_end();}
 }
 if(save)save();
 lumen_state_checkpoint();
 lumen_state_release();
}
#endif
