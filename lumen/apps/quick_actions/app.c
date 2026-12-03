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
static void tile(int x,int y,const char *label,const char *detail,int selected,
                 const char *command,const char *app,const char *intent) {
    ui_paint_surface(x,y,256,64,11,selected ? 0 : 255,selected ? 0 : 168);
    lumen_text(x+14,y+3,228,29,label,PAINT_BODY,selected ? 255 : 0,1);
    lumen_text(x+14,y+33,228,23,detail,PAINT_SECONDARY,selected ? 223 : 110,1);
    action(command,x,y,256,64,app,intent);
}
static void draw(void) {
    int brightness=lumen_number("brightness"),bluetooth=lumen_number("bluetooth");
    int airplane=lumen_number("airplane"),dark=lumen_number("dark");
    const char *on=word("Ein","On","Activé"),*off=word("Aus","Off","Désactivé");
    const char *unavailable=word("Nicht verfügbar","Unavailable","Indisponible");
    lumen_begin();
    ui_paint_surface(0,56,600,392,0,255,-1);
    lumen_text(32,68,470,55,word("Kontrollzentrum","Control Center","Centre de contrôle"),PAINT_HEADING,0,1);
    ui_paint_icon_button(520,74,IC_CLOSE);
    action("close",514,70,54,51,"","");
    tile(32,132,word("Flugmodus","Airplane mode","Mode avion"),airplane ? on : off,
         airplane,"airplane","","");
    tile(312,132,word("Dunkelmodus","Dark mode","Mode sombre"),dark ? on : off,
         dark,"dark","","");
    tile(32,210,word("Startseite","Home","Accueil"),word("Zur Übersicht","Open launcher","Ouvrir l’accueil"),
         0,"home","","");
    tile(312,210,word("Verbindungen","Connections","Connexions"),word("WLAN & Bluetooth","Wi-Fi & Bluetooth","Wi-Fi et Bluetooth"),
         0,"open","lumen.settings","wifi");
    lumen_text(34,286,400,43,"Bluetooth",PAINT_BODY,airplane || bluetooth<0 ? 135 : 0,1);
    if(bluetooth>=0 && !airplane) {
        lumen_toggle(492,292,bluetooth);
        action("bluetooth",32,284,536,48,"","");
    } else lumen_text_right(360,286,206,43,bluetooth<0 ? unavailable : off,PAINT_SECONDARY);
    lumen_list_divider(32,337,568);
    char value[22];
    if(brightness>=0)snprintf(value,sizeof(value),"%d%%",brightness);
    lumen_text(34,342,350,37,word("Helligkeit","Brightness","Luminosité"),PAINT_BODY,brightness>=0 ? 0 : 135,1);
    lumen_text_right(385,342,181,37,brightness>=0 ? value : unavailable,PAINT_SECONDARY);
    lumen_slider_full("brightness",32,378,536,45,0,100,5,brightness,brightness>=0);
    if(brightness>=0)action("brightness-wide",32,378,536,45,"","");
    lumen_end();
}
int main(void) {
    while(lumen_next()) {
        if(lumen_is("open"))lumen_language=lumen_number("language");
        else if(lumen_is("controls"))draw();
    }
    return 0;
}
