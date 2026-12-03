#include "lumen_app.h"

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
    ui_paint_surface(x+35,133,66,60,14,enabled ? 216 : 249,enabled ? 20 : 188);
    ui_paint_icon_button(x+46,141,icon);
    lumen_text(x,200,136,29,label,PAINT_BODY,available ? 0 : 125,0);
    const char *state=!available ? word("Nicht verfügbar","Unavailable","Indisponible") :
        enabled ? word("Ein","On","Activé") : word("Aus","Off","Désactivé");
    lumen_text(x,227,136,25,state,PAINT_SECONDARY,enabled ? 15 : 110,0);
    if(available)action(command,x,125,136,130,"","");
}
static void shortcut(int x,int icon,const char *title,const char *command,const char *app,const char *intent) {
    ui_paint_surface(x,362,260,52,10,250,145);
    ui_paint_icon_button(x+10,366,icon);
    lumen_text(x+56,366,185,44,title,PAINT_BODY,0,1);
    action(command,x,362,260,52,app,intent);
}
static void draw(void) {
    int brightness=lumen_number("brightness"),bluetooth=lumen_number("bluetooth");
    int airplane=lumen_number("airplane"),dark=lumen_number("dark"),wifi=lumen_number("wifi");
    lumen_begin();
    ui_paint_surface(0,55,600,392,0,255,-1);
    lumen_text(28,66,465,52,word("Kontrollzentrum","Control Center","Centre de contrôle"),PAINT_HEADING,0,1);
    ui_paint_icon_button(520,70,IC_CLOSE);
    action("close",514,67,54,51,"","");
    mode(28,IC_WIFI,word("WLAN","Wi-Fi","Wi-Fi"),wifi && !airplane,!airplane,"wifi");
    mode(164,IC_BLUETOOTH,"Bluetooth",bluetooth>0 && !airplane,bluetooth>=0 && !airplane,"bluetooth");
    mode(300,IC_AIRPLANE,word("Flugmodus","Airplane","Mode avion"),airplane,1,"airplane");
    mode(436,IC_MOON,word("Dunkelmodus","Dark mode","Mode sombre"),dark,1,"dark");
    lumen_list_divider(28,266,572);
    ui_paint_icon_button(27,274,IC_BRIGHTNESS);
    lumen_text(76,277,320,36,word("Helligkeit","Brightness","Luminosité"),PAINT_BODY,brightness>=0 ? 0 : 125,1);
    char value[22];
    if(brightness>=0)snprintf(value,sizeof(value),"%d%%",brightness);
    lumen_text_right(385,277,184,36,brightness>=0 ? value :
                     word("Nicht verfügbar","Unavailable","Indisponible"),PAINT_SECONDARY);
    lumen_slider_full("brightness",28,306,544,46,0,100,5,brightness,brightness>=0);
    if(brightness>=0)action("brightness-wide",28,306,544,46,"","");
    shortcut(28,IC_HOME,word("Startseite","Home","Accueil"),"home","","");
    shortcut(312,IC_SETTINGS,word("Verbindungen","Connections","Connexions"),"open","lumen.settings","wifi");
    ui_paint_line(0,443,599,443,2,75);
    lumen_end();
}
int main(void) {
    while(lumen_next()) {
        if(lumen_is("open"))lumen_language=lumen_number("language");
        else if(lumen_is("controls"))draw();
    }
    return 0;
}
