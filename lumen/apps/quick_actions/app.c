#include "lumen_app.h"

/* Stay below half the short edge: the shared renderer switches fully
 * rounded ends to a capsule. These corners use its superellipse profile. */
enum { MODE_CORNER_RADIUS=23, SHORTCUT_CORNER_RADIUS=18 };

static const char *word(const char *de,const char *en,const char *fr) {
    return lumen_language==1 ? en : lumen_language==2 ? fr : de;
}
static void action(const char *command,int x,int y,int width,int height,const char *app,const char *intent) {
    lumen_cmd("overlay_action",x,y,width,height);
    fputs(",\"command\":",stdout);lumen_json(command);
    fputs(",\"app\":",stdout);lumen_json(app);
    fputs(",\"intent\":",stdout);lumen_json(intent);
    putchar('}');
}
static void mode(int x,int icon,const char *label,int enabled,int available,const char *command) {
    ui_paint_surface(x+35,77,66,60,MODE_CORNER_RADIUS,enabled ? 0 : 255,enabled ? -1 : 2);
    lumen_cmd("icon",x+46,85,44,44);
    printf(",\"icon\":%d,\"ink\":%d}",icon,enabled ? 255 : 0);
    lumen_text(x,144,136,29,label,PAINT_BODY,0,0);
    if(!available)
        lumen_text(x,171,136,25,word("Nicht verfügbar","Unavailable","Indisponible"),PAINT_SECONDARY,0,0);
    if(available)action(command,x,69,136,130,"","");
}
static void shortcut(int x,int icon,const char *title,const char *command,const char *app,const char *intent) {
    ui_paint_surface(x,306,260,52,SHORTCUT_CORNER_RADIUS,255,2);
    ui_paint_icon_button(x+10,310,icon);
    lumen_text(x+56,310,185,44,title,PAINT_BODY,0,1);
    action(command,x,306,260,52,app,intent);
}
static void draw(void) {
    int brightness=lumen_number("brightness"),bluetooth=lumen_number("bluetooth");
    int airplane=lumen_number("airplane"),dark=lumen_number("dark"),wifi=lumen_number("wifi");
    lumen_begin();
    ui_paint_surface(0,56,600,336,0,255,-1);
    mode(28,IC_WIFI,word("WLAN","Wi-Fi","Wi-Fi"),wifi && !airplane,!airplane,"wifi");
    mode(164,IC_BLUETOOTH,"Bluetooth",bluetooth>0 && !airplane,bluetooth>=0 && !airplane,"bluetooth");
    mode(300,IC_AIRPLANE,word("Flugmodus","Airplane","Mode avion"),airplane,1,"airplane");
    mode(436,IC_MOON,word("Dunkelmodus","Dark mode","Mode sombre"),dark,1,"dark");
    ui_paint_icon_button(27,218,IC_BRIGHTNESS);
    lumen_text(76,221,320,36,word("Helligkeit","Brightness","Luminosité"),PAINT_BODY,0,1);
    char value[22];
    if(brightness>=0)snprintf(value,sizeof(value),"%d%%",brightness);
    lumen_text_right(385,221,184,36,brightness>=0 ? value :
                     word("Nicht verfügbar","Unavailable","Indisponible"),PAINT_BODY);
    lumen_slider_full("brightness",28,250,544,46,0,100,5,brightness,brightness>=0);
    if(brightness>=0)action("brightness-wide",28,250,544,46,"","");
    shortcut(28,IC_HOME,word("Startseite","Home","Accueil"),"home","","");
    shortcut(312,IC_SETTINGS,word("Einstellungen","Settings","Paramètres"),"open","lumen.settings","settings-home");
    ui_paint_line(0,387,599,387,2,0);
    lumen_end();
}
int main(void) {
    while(lumen_next()) {
        if(lumen_is("open"))lumen_language=lumen_number("language");
        else if(lumen_is("controls"))draw();
    }
    return 0;
}
