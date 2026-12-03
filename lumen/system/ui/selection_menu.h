#include "../../../tools/sdk/lumen_geometry.h"

enum SelectionAction { SELECTION_NONE, SELECTION_COPY, SELECTION_PASTE, SELECTION_AI,
                       SELECTION_WIKI, SELECTION_CONTEXT, SELECTION_MARK };
enum { SELECTION_HEIGHT=62, SELECTION_CELL=60 };
typedef struct {
    enum SelectionAction actions[6];
    int count,x,y;
} SelectionMenu;
static int selection_app_available(PackageProvider role) {
    int app=app_package_find(app_package_provider(role));
    return app>=0 && app!=(int)active_app() && app_package_foreground(app);
}
static SelectionMenu selection_menu(int book,int has_text,int can_paste,int center,
                                    int top,int bottom,int limit) {
    SelectionMenu menu={0};
    if(has_text)menu.actions[menu.count++]=SELECTION_COPY;
    if(can_paste)menu.actions[menu.count++]=SELECTION_PASTE;
    if(has_text && selection_app_available(PROVIDER_ASSISTANT))menu.actions[menu.count++]=SELECTION_AI;
    if(has_text && selection_app_available(PROVIDER_ENCYCLOPEDIA))menu.actions[menu.count++]=SELECTION_WIKI;
    if(has_text && book) {
        menu.actions[menu.count++]=SELECTION_CONTEXT;
        menu.actions[menu.count++]=SELECTION_MARK;
    }
    int w=menu.count*SELECTION_CELL+12;
    menu.x=center-w/2;
    if(menu.x<20)menu.x=20;
    if(menu.x+w>WIDTH-20)menu.x=WIDTH-20-w;
    menu.y=lumen_popup_y(top,bottom,60,limit,SELECTION_HEIGHT);
    return menu;
}
static void selection_menu_draw(SelectionMenu menu) {
    if(!menu.count)return;
    const int icons[]={0,IC_COPY,IC_PASTE,IC_SPARKLE,IC_GLOBE,IC_CONTENTS,IC_HIGHLIGHT};
    raised_surface(menu.x,menu.y,menu.count*SELECTION_CELL+12,SELECTION_HEIGHT);
    for(int i=0;i<menu.count;i++) {
        int left=menu.x+6+i*SELECTION_CELL;
        if(i)rect(left,menu.y+16,1,30,192);
        icon_sized(left+13,menu.y+13,icons[menu.actions[i]],36);
    }
}
static enum SelectionAction selection_menu_action(SelectionMenu menu,int x,int y) {
    int offset=x-menu.x-6;
    if(y<menu.y || y>=menu.y+SELECTION_HEIGHT || offset<0 || offset>=menu.count*SELECTION_CELL)
        return SELECTION_NONE;
    return menu.actions[offset/SELECTION_CELL];
}
static void selection_open_app(const char *key,const char *operation,const char *text);
static void selection_send_intent(const char *operation,const char *text,int lookup);
