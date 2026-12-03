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
static void row(const char *label,int y,int enabled,int on,const char *command) {
    lumen_text(36,y,421,48,label,PAINT_BODY,enabled ? 0 : 135,1);
    if(enabled) {
        lumen_toggle(483,y+8,on);
        action(command,28,y,544,48,"","");
    } else lumen_text_right(385,y,171,48,
        word("Nicht verfügbar","Unavailable","Indisponible"),PAINT_SECONDARY);
    lumen_list_divider(32,y+51,568);
}
static void draw(void) {
    int brightness=lumen_number("brightness"),bluetooth=lumen_number("bluetooth");
    lumen_begin();
    ui_paint_surface(0,56,600,392,0,255,-1);
    ui_paint_surface(28,66,544,374,14,255,190);
    lumen_text(38,75,448,53,word("Schnellzugriff","Quick actions","Actions rapides"),PAINT_HEADING,0,1);
    ui_paint_icon_button(512,80,IC_CLOSE);
    action("close",512,80,48,44,"","");
    lumen_button(35,138,259,54,word("Startseite","Home","Accueil"),0);
    action("home",35,138,259,54,"","");
    lumen_button(306,138,259,54,word("WLAN & Bluetooth","Wi-Fi & Bluetooth","Wi-Fi et Bluetooth"),0);
    action("open",306,138,259,54,"lumen.settings","wifi");
    row(word("Dunkelmodus","Dark mode","Mode sombre"),208,1,lumen_number("dark"),"dark");
    row("Bluetooth",267,bluetooth>=0,bluetooth,"bluetooth");
    lumen_slider("brightness",32,339,536,62,word("Helligkeit","Brightness","Luminosité"),
                 0,100,5,brightness,brightness>=0,"%",word("Nicht verfügbar","Unavailable","Indisponible"));
    if(brightness>=0)action("brightness",32,339,536,62,"","");
    lumen_end();
}
int main(void) {
    while(lumen_next()) {
        if(lumen_is("open"))lumen_language=lumen_number("language");
        else if(lumen_is("controls"))draw();
    }
    return 0;
}
