#include "lumen_app.h"
#include "lumen_device_preferences.h"

enum {HOME,WIFI,APPEARANCE,TIME,APPS,SYSTEM,WEB,BATTERY=8};
#define PREFERENCE_NAME(name, option) name,
static const char *const preference_names[]={LUMEN_DEVICE_PREFERENCES(PREFERENCE_NAME)};
#undef PREFERENCE_NAME
#define PREFERENCE_INDEX(name, option) PREF_##option,
enum { LUMEN_DEVICE_PREFERENCES(PREFERENCE_INDEX) };
#undef PREFERENCE_INDEX
static int screen,tab,page,count,prefs[sizeof(preference_names)/sizeof(*preference_names)],
    sleep_minutes=10,autostart,release_state,enabled,busy;
static int movable_count,wifi_page_size=LUMEN_WIFI_PAGE_SIZE;
static int airplane,battery_level=-1,battery_remaining=-1,battery_charging,battery_awake;
static int battery_ready,battery_received,battery_today,battery_range=1,battery_points;
static int battery_values[53];
static const int battery_hours[]={24,168,720,8760};
static int low_battery_warnings=1;
static int brightness=-1,bluetooth=-1,beta_updates;
static int bluetooth_discovery=-1,bluetooth_connected,bluetooth_remote;
enum { RESET_SETTINGS=1, RESET_APPS, APP_DEFAULTS_REPLY=11 };
static int remove_row=-1,reset,joining;
static char joining_name[129],wifi_error[192];
static int update_check_requested;
static char version[24],new_version[24],network_name[129],total[40],sizes[5][40];
static int ratios[5];
static struct {char id[64],name[129],version[24];int saved,locked,connected,visible,remove,system;} rows[8];
static const char *word(const char *de,const char *en,const char *fr) {
    return lumen_language==1 ? en : lumen_language==2 ? fr : de;
}
static const char *name(int target) {
    const char *names[][3]={{"Einstellungen","Settings","Réglages"},{"WLAN & Bluetooth","Wi-Fi & Bluetooth","Wi-Fi et Bluetooth"},
        {"Darstellung","Appearance","Apparence"},{"Datum & Uhrzeit","Date & time","Date et heure"},
        {"Apps verwalten","Manage apps","Gérer les apps"},{"System","System","Système"},
        {"Weboberfläche","Web Interface","Interface web"},[BATTERY]={"Akku","Battery","Batterie"}};
    return word(names[target][0],names[target][1],names[target][2]);
}
static const char *enable_label(void) {return word("Aktivieren","Enable","Activer");}
#include "web_interface.h"
static const char *const section_ids[]={"wifi","appearance","date-time","manage","battery","web-interface","system"};
static const int section_screens[]={WIFI,APPEARANCE,TIME,APPS,BATTERY,WEB,SYSTEM};
static void request(const char *operation,const char *data,int action) {
    lumen_service("device",operation,data,action);
}
#include "system_monitor.h"
static void wifi_join(const char *name,const char *password) {
    if(joining)return;
    char data[645];
    snprintf(data,sizeof(data),"%s\n%s",name,password);
    snprintf(joining_name,sizeof(joining_name),"%s",name);
    joining=1;
    wifi_error[0]=0;
    request("wifi_connect",data,6);
}
static void load(void) {
    char number[16];snprintf(number,sizeof(number),"%d",page);
    if(screen==WIFI && !tab) {
        snprintf(number,sizeof(number),"%d %d",page,LUMEN_WIFI_PAGE_SIZE);
        request("wifi_list",number,2);
    }
    else if(screen==APPS)request("apps",number,3);
    else if(screen==WEB)web_request("status","");
    else if(screen==SYSTEM && tab==1)request("storage","",4);
    else if(screen==SYSTEM && tab==SYSTEM_MONITOR_TAB)monitor_request(0);
    else if(screen==BATTERY) {
        snprintf(number,sizeof(number),"%d",battery_hours[battery_range]);
        request("battery",number,7);
    }
    else request("state","",1);
}
static void show(int next) {
    screen=next;tab=page=count=0;remove_row=-1;reset=0;lumen_back=screen!=HOME;
    if(screen==WIFI)request("wifi_start","",5);
    else load();
}
static void preference(int key,int value) {
    char data[64];
    snprintf(data,sizeof(data),"%s %d",preference_names[key],value);
    request("preference",data,5);
}
static const char *label(int i) {
    const char *labels[][3]={
        {"Sprache","Language","Langue"},{"Tastatursprache","Keyboard language","Langue du clavier"},
        {"Dunkelmodus","Dark mode","Mode sombre"},{"Abgerundete Ecken","Rounded corners","Coins arrondis"},
        {"Datum anzeigen","Show date","Afficher la date"},{"Uhrzeit anzeigen","Show time","Afficher l’heure"},
        {"WLAN-Status anzeigen","Show Wi-Fi status","Afficher le Wi-Fi"},{"Akkusymbol","Battery icon","Icône de batterie"},
        {"Akku-Prozentzahl","Battery percentage","Pourcentage de batterie"},{"Sperrbild","Lock screen","Écran de veille"},
        {"Uhrzeit auf Sperrbild","Time on lock screen","Heure en veille"},{"Datum auf Sperrbild","Date on lock screen","Date en veille"},
        {"Sperrbild-Hinweis","Lock screen hint","Indication en veille"},{"Automatisch über WLAN","Automatic over Wi-Fi","Automatique par Wi-Fi"},
        {"Zeitzone","Time zone","Fuseau horaire"}};
    return word(labels[i][0],labels[i][1],labels[i][2]);
}
static const char **values(int id,int *count,int *selected) {
    static const char *languages[]={"Deutsch","English","Français"};
    static const char *options[6];
    *selected=prefs[id];
    if(id<2){*count=3;return languages;}
    if(id==14) {
        static const char *zones[]={"Europe/Berlin","UTC","Europe/London","America/New_York","Asia/Tokyo"};
        *count=5;return zones;
    }
    static const int ids[]={0,5,2,1,4,3};
    options[0]=word("Buchcover","Book cover","Couverture");
    options[1]=word("Buchcover · Vollbild","Full-screen cover","Couverture plein écran");
    options[2]=word("Uhrzeit","Clock","Horloge");
    options[3]=word("Ruhiger Text","Quiet text","Texte calme");
    options[4]=word("Fotos · stündlich","Hourly photos","Photos chaque heure");
    options[5]=word("Foto aus Fotos","Selected photo","Photo sélectionnée");
    *count=prefs[id]==3 ? 6 : 5;
    *selected=0;for(int i=0;i<6;i++)if(ids[i]==prefs[id])*selected=i;
    return options;
}
static void toggle_row_plain(const char *id,int y,const char *title,int selected) {
    lumen_switch_row(id,28,y,544,48,title,selected);
}
static void toggle_row(const char *id,int y,const char *title,int selected) {
    toggle_row_plain(id,y,title,selected);
    lumen_list_divider(28,y+55,572);
}
static void draw_wifi(void) {
    toggle_row_plain("wifi-power",244,enable_label(),enabled);
    if(!enabled) {
        lumen_wrapped(28,321,544,100,word("WLAN ist ausgeschaltet.","Wi-Fi is off.","Le Wi-Fi est désactivé."),PAINT_TITLE,3);
        return;
    }
    for(int i=0;i<wifi_page_size && page*wifi_page_size+i<count;i++) {
        int y=298+i*52;
        int pending=joining && !strcmp(rows[i].name,joining_name);
        int icon=pending ? IC_CLOCK : rows[i].connected ? IC_DONE :
                 rows[i].saved ? IC_BOOKMARK : rows[i].locked ? IC_LOCK : IC_WIFI;
        ui_paint_icon_button(29,y+4,icon);
        lumen_text(79,y+1,431,27,rows[i].name,PAINT_BODY,0,1);
        lumen_text(79,y+27,430,23,pending ? word("Verbindung wird hergestellt …","Connecting…","Connexion…") : rows[i].connected ? word("Verbunden","Connected","Connecté") :
            rows[i].saved ? word("Gespeichert","Saved","Enregistré") :
            rows[i].locked ? word("Passwort geschützt","Password protected","Protégé") :
            word("Offenes Netz","Open network","Réseau ouvert"),PAINT_SECONDARY,-1,1);
        char id[24];
        snprintf(id,sizeof(id),"network-%d",i);
        if(!joining)lumen_custom_action(id,28,y,482,51);
        if(rows[i].saved && !joining) {
            snprintf(id,sizeof(id),"forget-%d",i);
            lumen_icon_action(id,522,y+4,IC_TRASH);
        }
        lumen_list_divider(28,y+51,572);
    }
    if(!count)lumen_wrapped(28,321,544,100,busy ? word("Suche läuft …","Scanning…","Recherche…") :
        word("Keine Netzwerke gefunden.","No networks found.","Aucun réseau trouvé."),PAINT_TITLE,3);
    if(joining || *wifi_error) {
        char feedback[355];
        if(joining)snprintf(feedback,sizeof(feedback),"%s %s",
            word("Verbinde mit","Connecting to","Connexion à"),joining_name);
        else snprintf(feedback,sizeof(feedback),"%s",wifi_error);
        lumen_text(28,674,544,47,feedback,PAINT_SECONDARY,-1,1);
    }
    lumen_pager(745,page,(count+wifi_page_size-1)/wifi_page_size);
    if(!joining)lumen_icon_action("wifi-scan",528,745,IC_RESTART);
    if(busy || joining)lumen_schedule(joining ? 400 : 1000);
}
static void draw_appearance(void) {
    const char *tabs[]={word("Allgemein","General","Général"),word("Statusleiste","Status bar","Barre d’état"),
        word("Sperrbild","Lock screen","Veille")};
    lumen_segments("tab",28,131,544,46,tabs,3,tab);
    const int first[]={0,4,9},last[]={4,9,13};
    for(int i=first[tab];i<last[tab];i++) {
        int y=203+(i-first[tab])*68;
        const char *id=preference_names[i];
        if(i<2 || i==9) {
            int n,selected;const char **options=values(i,&n,&selected);
            lumen_select_action(id,y,label(i),options[selected<n ? selected : 0]);
        } else toggle_row(id,y,label(i),prefs[i]);
    }
    if(tab==1)toggle_row(preference_names[PREF_STATUS_WEATHER],543,
        word("Wetter anzeigen","Show weather","Afficher la météo"),prefs[PREF_STATUS_WEATHER]);
    if(!tab) {
        lumen_slider("brightness",28,475,544,56,
            word("Bildschirmbeleuchtung","Screen brightness","Luminosité de l’écran"),
            0,100,5,brightness,brightness>=0,"%",word("Nicht verfügbar","Unavailable","Indisponible"));
        lumen_list_divider(28,536,572);
    }
    if(tab==2) {
        char time[18];
        if(sleep_minutes)snprintf(time,sizeof(time),"%d min",sleep_minutes);
        else snprintf(time,sizeof(time),"%s",word("Nie","Never","Jamais"));
        lumen_select_action("sleep",503,word("Automatisch sperren","Auto sleep","Veille automatique"),time);
    }
}
static void draw_time(void) {
    char value[40];time_t now=time(NULL);struct tm t;localtime_r(&now,&t);
    strftime(value,sizeof(value),"%d.%m.%Y  %H:%M",&t);
    ui_paint_surface(28,140,544,108,16,255,104);
    ui_paint_text(28,140,544,108,value,PAINT_TITLE);
    toggle_row("auto_time",290,label(13),prefs[13]);
    if(prefs[13])lumen_wrapped(30,385,540,104,word("Datum und Uhrzeit werden täglich über WLAN abgeglichen.",
        "Date and time synchronize over Wi-Fi daily.","La date et l’heure sont synchronisées quotidiennement en Wi-Fi."),PAINT_BODY,3);
    else {
        lumen_button_action("time",28,387,544,54,word("Datum und Uhrzeit setzen","Set date and time","Régler la date et l’heure"),0);
        int n,selected;const char **options=values(14,&n,&selected);
        lumen_select_action("time_zone",480,label(14),options[selected<n ? selected : 0]);
    }
}
static const char *restore_apps_label(void) {
    return word("Standard wiederherstellen","Restore defaults","Rétablir les réglages");
}
static void draw_apps(void) {
    lumen_button_action("restore-app-defaults",338,74,234,44,restore_apps_label(),0);
    for(int i=0;i<8 && page*8+i<count;i++) {
        int y=174+i*68;
        lumen_app_icon(30,y+9,44,rows[i].id);
        lumen_text(85,y+4,240,34,rows[i].name,PAINT_BODY,0,1);
        lumen_text(85,y+36,240,24,rows[i].version,PAINT_SECONDARY,-1,1);
        if(rows[i].system) {
            lumen_text_right(321,y+9,192,44,word("System-App","System app","App système"),PAINT_SECONDARY);
            ui_paint_icon_button(526,y+10,IC_LOCK);
            lumen_list_divider(28,y+67,572);
            continue;
        }
        char id[24];
        if(page*8+i>0) {
            snprintf(id,sizeof(id),"up-%d",i);
            lumen_icon_action(id,329,y+10,IC_UP);
        }
        if(page*8+i+1<movable_count) {
            snprintf(id,sizeof(id),"down-%d",i);
            lumen_icon_action(id,375,y+10,IC_DOWN);
        }
        snprintf(id,sizeof(id),"visible-%d",i);
        lumen_toggle_action(id,427,y+14,rows[i].visible);
        if(rows[i].remove) {
            snprintf(id,sizeof(id),"remove-%d",i);
            lumen_icon_action(id,526,y+10,IC_TRASH);
        }
        else ui_paint_icon_button(526,y+10,IC_LOCK);
        lumen_list_divider(28,y+67,572);
    }
    lumen_pager(745,page,(count+7)/8);
}
static const char *management(int i) {
    const char *labels[][3]={{"Konfiguration exportieren","Export configuration","Exporter la configuration"},
        {"Konfiguration importieren","Import configuration","Importer la configuration"},
        {"Amazon öffnen","Open Amazon","Ouvrir Amazon"},
        {"Einstellungen zurücksetzen","Reset settings","Réinitialiser les réglages"}};
    return word(labels[i][0],labels[i][1],labels[i][2]);
}
static void duration_label(char *text,size_t size,int minutes) {
    if(minutes>=1440)snprintf(text,size,"%d %s %d h",minutes/1440,word("T","d","j"),minutes%1440/60);
    else if(minutes>=60)snprintf(text,size,"%d h %02d min",minutes/60,minutes%60);
    else snprintf(text,size,"%d min",minutes);
}
static int battery_chart_y(int level) {
    if(level<0)level=0;
    if(level>100)level=100;
    return 462-level*92/100;
}
static void draw_battery(void) {
    char value[64];
    if(battery_level>=0)snprintf(value,sizeof(value),"%d%%",battery_level);
    else snprintf(value,sizeof(value),"—");
    ui_paint_icon_button(28,124,IC_BATTERY);
    lumen_text(83,122,178,54,value,PAINT_TITLE,0,1);
    lumen_text(83,174,178,34,battery_charging ? word("Wird geladen","Charging","En charge") :
               word("Akkustand","Battery level","Niveau de batterie"),PAINT_SECONDARY,-1,1);
    if(battery_remaining>=0)duration_label(value,sizeof(value),battery_remaining);
    else snprintf(value,sizeof(value),"—");
    lumen_text(304,122,268,54,value,PAINT_TITLE,0,1);
    lumen_text(304,174,268,34,word("Geschätzte aktive Nutzung","Estimated active use","Autonomie en utilisation"),PAINT_SECONDARY,-1,1);
    if(battery_received && battery_remaining<0 && !battery_charging)
        lumen_text(28,220,544,29,word("Noch nicht genug Messwerte bei aktiver Nutzung.",
            "Not enough active use on battery to estimate yet.","Utilisation sur batterie encore insuffisante."),PAINT_SECONDARY,-1,1);
    lumen_list_divider(28,267,572);
    lumen_text(28,276,544,33,word("Akkuverlauf","Battery history","Historique de la batterie"),PAINT_HEADING,0,1);
    const char *ranges[]={word("24 Std.","24 hours","24 heures"),word("7 Tage","7 days","7 jours"),
        word("30 Tage","30 days","30 jours"),word("1 Jahr","1 year","1 an")};
    lumen_segments("battery-range",28,313,544,38,ranges,4,battery_range);
    int has_history=0;
    for(int i=0;battery_ready && i<battery_points;i++)has_history|=battery_values[i]>=0;
    if(has_history) {
        const int ticks[]={100,50,0};
        const char *tick_labels[]={"100%","50%","0%"};
        for(int i=0;i<3;i++) {
            int y=battery_chart_y(ticks[i]);
            ui_paint_line(84,y,560,y,1,218);
            lumen_text_right(28,y-13,48,26,tick_labels[i],PAINT_SECONDARY);
        }
        const char *left[]={word("−24 Std.","−24 h","−24 h"),word("−7 T","−7 d","−7 j"),
            word("−30 T","−30 d","−30 j"),word("−1 J","−1 yr","−1 an")};
        lumen_text(84,472,130,27,left[battery_range],PAINT_SECONDARY,-1,1);
        lumen_text_right(438,472,122,27,word("Jetzt","Now","Maintenant"),PAINT_SECONDARY);
        int previous=-1,px=0,py=0;
        for(int i=0;i<battery_points;i++) {
            if(battery_values[i]<0)continue;
            int x=86+i*472/(battery_points>1 ? battery_points-1 : 1);
            int y=battery_chart_y(battery_values[i]);
            if(previous>=0) {
                if(i==previous+1)ui_paint_line(px,py,x,y,2,0);
                /* A light connection indicates a gap between real readings. */
                else ui_paint_line(px,py,x,y,2,166);
            }
            ui_paint_ellipse(x,y,2,2,0);
            previous=i;px=x;py=y;
        }
    } else {
        lumen_wrapped(28,379,544,60,battery_ready ?
            word("Keine Messwerte in diesem Zeitraum.","No readings in this range.","Aucune mesure sur cette période.") :
            word("Akkuverlauf wird geladen …","Loading battery history…","Chargement de l’historique…"),PAINT_SECONDARY,2);
    }
    lumen_list_divider(28,508,572);
    if(battery_received)duration_label(value,sizeof(value),battery_awake);
    else snprintf(value,sizeof(value),"—");
    lumen_text(28,524,340,36,word("Wachzeit · letzte 7 Tage","Awake · last 7 days","Éveil · 7 derniers jours"),PAINT_BODY,0,1);
    lumen_text_right(381,524,191,36,value,PAINT_HEADING);
    if(battery_received)duration_label(value,sizeof(value),battery_today);
    else snprintf(value,sizeof(value),"—");
    lumen_text(28,565,340,34,word("Heute","Today","Aujourd’hui"),PAINT_SECONDARY,-1,1);
    lumen_text_right(381,565,191,34,value,PAINT_SECONDARY);
    lumen_list_divider(28,617,572);
    toggle_row_plain("low_battery_warnings",631,word("Warnungen bei niedrigem Akkustand",
        "Low battery warnings","Alertes de batterie faible"),low_battery_warnings);
}
static void draw_system(void) {
    const char *tabs[]={word("Update","Update","Mise à jour"),word("Speicher","Storage","Stockage"),
        word("Verwaltung","Management","Gestion"),word("Monitor","Monitor","Moniteur")};
    lumen_segments("tab",28,133,544,44,tabs,4,tab);
    if(tab==SYSTEM_MONITOR_TAB)draw_monitor();
    else if(!tab) {
        char value[48];snprintf(value,sizeof(value),"LUMEN %s",version);
        lumen_text(30,215,540,48,value,PAINT_TITLE,0,1);
        lumen_wrapped(30,276,540,126,word(
            "Entwickelt Ende 2026 von GPT-6.1 Sol unter der Aufsicht von Merlin Hof, der auch die Prompts und die Lizenz bereitstellte.",
            "Developed in late 2026 by GPT-6.1 Sol under the supervision of Merlin Hof, who also provided the prompts and license.",
            "Développé fin 2026 par GPT-6.1 Sol sous la supervision de Merlin Hof, qui a aussi fourni les instructions et la licence."),PAINT_BODY,4);
        toggle_row("beta",426,word("Beta-Updates","Beta updates","Mises à jour bêta"),beta_updates);
        if(release_state==1) {
            lumen_button(28,509,544,56,word("Wird geprüft …","Checking…","Vérification…"),0);
            lumen_schedule(500);
        } else if(release_state>=3) {
            snprintf(value,sizeof(value),"%s %s",word("Jetzt aktualisieren auf","Update now to","Mettre à jour vers"),new_version);
            lumen_button_action("install",28,509,544,56,value,1);
        } else lumen_button_action("check",28,509,544,56,
            word("Nach Updates suchen","Check for updates","Rechercher une mise à jour"),0);
    } else if(tab==1) {
        lumen_text(30,270,540,48,total,PAINT_TITLE,0,1);
        ui_paint_surface(28,370,544,28,10,255,110);
        int x=30;const int colors[]={0,72,120,175,255};
        const char *labels[]={word("Bücher","Books","Livres"),"LUMEN",
            word("Firmware","Firmware","Micrologiciel"),word("Andere","Other","Autres"),word("Frei","Free","Libre")};
        for(int i=0;i<5;i++) {
            int w=540*ratios[i]/1000,xx=30+i%2*282,y=425+i/2*67;
            if(w>2 && x+w<=571)ui_paint_surface(x,372,w-2,24,0,colors[i],-1);
            x+=w;
            ui_paint_surface(xx,y+7,15,15,3,colors[i],105);
            lumen_text(xx+27,y,230,28,labels[i],PAINT_BODY,0,1);
            lumen_text(xx+27,y+29,230,25,sizes[i],PAINT_SECONDARY,-1,1);
        }
    } else {
        toggle_row("autostart",216,word("LUMEN nach dem Booten","Start LUMEN at boot","Lancer LUMEN au démarrage"),autostart);
        const char *actions[]={"export","import","amazon","reset"};
        for(int i=0;i<4;i++)lumen_button_action(actions[i],28,304+i*84,544,60,management(i),0);
    }
}
static void draw_bluetooth(void) {
    if(bluetooth<0) {
        lumen_text(30,244,320,48,enable_label(),PAINT_BODY,120,1);
        lumen_text_right(356,244,212,48,word("Nicht verfügbar","Unavailable","Indisponible"),PAINT_SECONDARY);
        return;
    }
    toggle_row_plain("bluetooth",244,enable_label(),bluetooth);
    if(!bluetooth)return;
    if(bluetooth_discovery>0) {
        const char *title=bluetooth_remote ? word("Lautsprecher des Macs","Mac speaker","Enceinte du Mac") :
            word("Testlautsprecher","Test speaker","Enceinte de test");
        const char *detail=bluetooth_connected==2 ? word("Verbindung wird geändert …","Changing connection…","Connexion en cours…") :
            bluetooth_connected==3 ? word("Verbindung fehlgeschlagen","Connection failed","Échec de la connexion") :
            bluetooth_remote ? (bluetooth_connected==1 ? word("Verbunden","Connected","Connectée") :
                word("Verbinden","Connect","Connecter")) :
            bluetooth_connected==1 ? word("Verbunden · simuliert","Connected · simulated","Connectée · simulation") :
                word("Koppeln · simuliert","Pair · simulated","Associer · simulation");
        lumen_list_action("bluetooth-speaker",315,64,title,detail,IC_NEXT);
        if(bluetooth_connected==2)lumen_schedule(350);
        return;
    }
    if(bluetooth_discovery==0)
        lumen_button_action("bluetooth-scan",28,322,544,50,
            word("Nach Geräten suchen","Find devices","Rechercher des appareils"),0);
}
static void draw_content(void) {
    if(screen==HOME) {
        lumen_form(name(screen));
        const char *hints[]={word("Netzwerke und Funkverbindungen","Networks and wireless devices","Réseaux et appareils sans fil"),
            word("Beleuchtung, Sprache und Sperrbild","Brightness, language and lock screen","Luminosité, langue et veille"),
            word("Zeit, Zeitzone und WLAN-Abgleich","Time, time zone and synchronization","Heure, fuseau et synchronisation"),
            word("Sichtbarkeit & Reihenfolge","Visibility and order","Visibilité et ordre"),
            word("Akkustand, Verlauf und Warnungen","Charge, history and warnings","Charge, historique et alertes"),
            word("Dateien übertragen und Browser verbinden","Transfer files and pair a browser","Transférer des fichiers et connecter un navigateur"),
            word("Speicher, Version und Konfiguration","Storage, updates and configuration","Stockage, mises à jour et configuration")};
        static const int icons[]={IC_WIFI,IC_BRIGHTNESS,IC_CLOCK,IC_GRID,IC_BATTERY,IC_WEB,IC_SETTINGS};
        for(size_t i=0;i<sizeof(section_screens)/sizeof(*section_screens);i++)
            lumen_form_link_icon(section_ids[i],name(section_screens[i]),hints[i],icons[i]);
        return;
    }
    if(screen==WEB){draw_web_interface();return;}
    ui_paint_heading(name(screen),screen==APPS ? 4 : 0);
    if(screen==WIFI) {
        const char *tabs[]={word("WLAN","Wi-Fi","Wi-Fi"),"Bluetooth"};
        toggle_row_plain("airplane",122,word("Flugmodus","Airplane mode","Mode avion"),airplane);
        lumen_segments("tab",28,188,544,44,tabs,2,tab);
        if(airplane)
            lumen_wrapped(30,260,540,95,word("WLAN und Bluetooth sind aus.",
                "Wi-Fi and Bluetooth are off.","Le Wi-Fi et le Bluetooth sont désactivés."),PAINT_BODY,3);
        else if(tab)draw_bluetooth();else draw_wifi();
    }
    else if(screen==APPEARANCE)draw_appearance();
    else if(screen==TIME)draw_time();
    else if(screen==APPS)draw_apps();
    else if(screen==BATTERY)draw_battery();
    else draw_system();
}
static void draw(void) {
    if(screen!=HOME)lumen_set_back_title(reset || remove_row>=0 ? name(screen) : name(HOME));
    if((screen==WIFI && !tab && enabled) || (screen==SYSTEM && tab==0))lumen_schedule(2000);
    if(screen==SYSTEM && tab==SYSTEM_MONITOR_TAB && !reset)lumen_schedule(MONITOR_INTERVAL);
    if(reset==RESET_APPS) {
        ui_paint_heading(name(screen),0);
        ui_paint_surface(24,245,552,256,16,255,105);
        ui_paint_text(35,264,530,48,word("App-Standard wiederherstellen?",
            "Restore app defaults?","Rétablir les réglages des apps ?"),PAINT_HEADING);
        lumen_wrapped(48,323,504,74,word(
            "Reihenfolge und Sichtbarkeit werden zurückgesetzt. Alle Apps und ihre Daten bleiben erhalten.",
            "Reset app order and visibility. Installed apps and their data will be kept.",
            "L’ordre et la visibilité seront réinitialisés. Les apps et leurs données seront conservées."),PAINT_BODY,3);
        lumen_button_action("cancel",38,426,228,52,word("Abbrechen","Cancel","Annuler"),0);
        lumen_button_action("confirm",292,426,270,52,restore_apps_label(),1);
    } else if(reset || remove_row>=0) {
        ui_paint_heading(name(screen),0);
        ui_paint_surface(24,275,552,220,16,255,105);
        ui_paint_text(35,294,530,88,reset ? management(3) :
            word("App endgültig entfernen?","Remove this app?","Supprimer cette application ?"),PAINT_HEADING);
        lumen_button_action("cancel",38,412,250,52,word("Abbrechen","Cancel","Annuler"),0);
        lumen_button_action("confirm",312,412,250,52,word("Bestätigen","Confirm","Confirmer"),1);
    } else draw_content();
}
static void app_change(const char *verb,int i) {
    char data[96];snprintf(data,sizeof(data),"%s %s",verb,rows[i].id);request("app_change",data,5);
}
static void read_rows(void) {
    for(int i=0;i<8;i++) {
        char key[24];
#define GET_TEXT(field) snprintf(key,sizeof(key),#field "%d",i);lumen_string(key,rows[i].field,sizeof(rows[i].field))
#define GET_INT(field) snprintf(key,sizeof(key),#field "%d",i);rows[i].field=lumen_number(key)
        GET_TEXT(id);GET_TEXT(name);GET_TEXT(version);
        GET_INT(saved);GET_INT(locked);GET_INT(connected);GET_INT(visible);GET_INT(remove);GET_INT(system);
#undef GET_TEXT
#undef GET_INT
    }
}
static int row_action(const char *id,const char *prefix,int count) {
    size_t length=strlen(prefix);
    if(strncmp(id,prefix,length) || !id[length] || id[length+1] ||
       id[length]<'0' || id[length]>='0'+count)return -1;
    return id[length]-'0';
}
static int component_input(void) {
    static const int durations[]={5,10,15,30,60,0};
    char id[32],gesture[24],value[8]="";
    if(!wire_bounded_string("id",id,sizeof(id)) ||
       !wire_bounded_string("gesture",gesture,sizeof(gesture)))return 0;
    int clicked=!strcmp(gesture,"clicked");
    lumen_string("text",value,sizeof(value));
    int changed=!strcmp(gesture,"changed") && (value[0]=='0' || value[0]=='1') && !value[1];
    if(reset || remove_row>=0) {
        if(clicked && !strcmp(id,"confirm")) {
            if(reset==RESET_APPS)request("app_defaults","",APP_DEFAULTS_REPLY);
            else if(reset==RESET_SETTINGS)request("reset","",5);
            else app_change("remove",remove_row);
        } else if(!clicked || strcmp(id,"cancel"))return 0;
        reset=0;remove_row=-1;
        return 1;
    }
    if(screen==HOME && clicked) {
        for(size_t i=0;i<sizeof(section_screens)/sizeof(*section_screens);i++)
            if(!strcmp(id,section_ids[i])){show(section_screens[i]);return 1;}
    }
    if(screen==WEB) {
        if(changed && !strcmp(id,"server"))web_request(value[0]=='1' ? "start" : "stop","");
        return 1;
    }
    if((screen==APPEARANCE || screen==SYSTEM || screen==WIFI) && !strcmp(id,"tab") &&
       !strcmp(gesture,"selected") && value[0]>='0' && value[0]<='3' && !value[1]) {
        int next=value[0]-'0';
        if((screen==WIFI && next>1) || (screen==APPEARANCE && next>2))return 0;
        if(next==tab)return 1;
        tab=next;
        if(screen==SYSTEM && tab==SYSTEM_MONITOR_TAB)monitor_request(1);
        else if(screen==SYSTEM || screen==WIFI)load();
        return 1;
    }
    if(screen==WIFI && changed && !strcmp(id,"airplane")) {
        request("airplane",value,5);return 1;
    }
    if(screen==WIFI && tab) {
        if(changed && bluetooth>=0 && !strcmp(id,"bluetooth"))request("bluetooth",value,5);
        else if(clicked && bluetooth>0 && !strcmp(id,"bluetooth-scan"))request("bluetooth_scan","",5);
        else if(clicked && bluetooth>0 && !strcmp(id,"bluetooth-speaker"))request("bluetooth_speaker","",5);
        return 1;
    }
    if(screen==APPEARANCE && !tab && brightness>=0 && !strcmp(id,"brightness") &&
       !strcmp(gesture,"selected")) {
        request("brightness",value,5);return 1;
    }
    if(screen==WIFI) {
        if(joining)return 1;
        int row=row_action(id,"network-",wifi_page_size),forget=row_action(id,"forget-",wifi_page_size);
        if(changed && !strcmp(id,"wifi-power"))request("wifi_power",value,5);
        else if(clicked && enabled && !strcmp(id,"wifi-scan"))request("wifi_scan","",5);
        else if(clicked && enabled && forget>=0 && rows[forget].saved)
            request("wifi_forget",rows[forget].name,5);
        else if(clicked && enabled && !joining && row>=0 && *rows[row].name) {
            if(rows[row].locked && !rows[row].saved) {
                snprintf(network_name,sizeof(network_name),"%s",rows[row].name);
                lumen_request("secret",network_name,"",1);
            } else wifi_join(rows[row].name,"");
        }
    } else if(screen==APPEARANCE || screen==TIME) {
        if(clicked && screen==APPEARANCE && tab==2 && !strcmp(id,"sleep")) {
            const char *options[]={"5 min","10 min","15 min","30 min","60 min",word("Nie","Never","Jamais")};
            int selected=1;
            for(int i=0;i<6;i++)if(durations[i]==sleep_minutes)selected=i;
            lumen_select(options,6,selected,30);
        } else if(screen==APPEARANCE && tab==1 && !strcmp(id,preference_names[PREF_STATUS_WEATHER])) {
            if(changed)preference(PREF_STATUS_WEATHER,value[0]-'0');
        } else if(clicked && screen==TIME && !prefs[13] && !strcmp(id,"time")) {
            time_t now=time(NULL);struct tm t;localtime_r(&now,&t);
            char text[32];strftime(text,sizeof(text),"%Y-%m-%d %H:%M",&t);
            lumen_request("input","YYYY-MM-DD HH:MM",text,2);
        } else {
            const int first[]={0,4,9},last[]={4,9,13};
            int start=screen==TIME ? 13 : first[tab];
            int end=screen==TIME ? (prefs[13] ? 14 : 15) : last[tab];
            int key=start;
            while(key<end && strcmp(id,preference_names[key]))key++;
            if(key==end)return 0;
            if(key<2 || key==9 || key==14) {
                if(clicked) {
                    int n,selected;
                    const char **options=values((int)key,&n,&selected);
                    lumen_select(options,n,selected,10+(int)key);
                }
            } else if(changed)preference((int)key,value[0]-'0');
        }
    } else if(screen==APPS) {
        if(clicked && !strcmp(id,"restore-app-defaults")){reset=RESET_APPS;return 1;}
        int row=row_action(id,"remove-",8);
        if(clicked && row>=0 && rows[row].remove)remove_row=row;
        const char *verbs[]={"up","down","visible"},*prefixes[]={"up-","down-","visible-"};
        for(int i=0;i<3;i++) {
            row=row_action(id,prefixes[i],8);
            if(row>=0 && *rows[row].id && !rows[row].system && (i==2 ? changed : clicked)) {
                app_change(verbs[i],row);
                break;
            }
        }
    } else if(screen==BATTERY) {
        if(!strcmp(id,"battery-range") && !strcmp(gesture,"selected") &&
           value[0]>='0' && value[0]<='3' && !value[1] && battery_range!=value[0]-'0') {
            battery_range=value[0]-'0';battery_ready=0;load();
        }
        if(changed && !strcmp(id,"low_battery_warnings")) {
            char data[32];snprintf(data,sizeof(data),"low_battery_warnings %c",value[0]);
            request("preference",data,5);
        }
    } else if(screen==SYSTEM) {
        if(tab==SYSTEM_MONITOR_TAB) {
            if(!strcmp(id,"monitor-range") && !strcmp(gesture,"selected") &&
               value[0]>='0' && value[0]<='3' && !value[1])monitor_choose_range(value[0]-'0');
            else if(!strcmp(id,"monitor-record") && changed &&
                    (value[0]=='0' || value[0]=='1') && !value[1])monitor_set_recording(value[0]=='1');
            return 1;
        }
        if(!tab && changed && !strcmp(id,"beta"))request("beta",value,5);
        else if(!tab && clicked && !strcmp(id,"check") && release_state!=1) {
            update_check_requested=1;
            release_state=1;
            request("check","",5);
        }
        else if(!tab && clicked && !strcmp(id,"install") && release_state>=3)request("install","",5);
        else if(tab==2 && changed && !strcmp(id,"autostart"))request("autostart",value,5);
        else if(tab==2 && clicked) {
            if(!strcmp(id,"reset"))reset=RESET_SETTINGS;
            else if(!strcmp(id,"export") || !strcmp(id,"import") || !strcmp(id,"amazon"))request(id,"",5);
        }
    }
    return 1;
}
static int input(const Input *in) {
    static const int lock_ids[]={0,5,2,1,4,3},durations[]={5,10,15,30,60,0};
    if(in->kind==INPUT_OPEN || in->kind==INPUT_REFRESH || in->kind==INPUT_RESUME || in->kind==INPUT_TICK){load();return 1;}
    if(in->kind==INPUT_INTENT) {
        char op[32];lumen_string("operation",op,sizeof(op));
        if(!strcmp(op,"settings-home"))show(HOME);
        else if(!strcmp(op,"wifi"))show(WIFI);
        else if(!strcmp(op,"web-interface"))show(WEB);
        else if(!strcmp(op,"battery"))show(BATTERY);
        else if(!strcmp(op,"settings-section")) {
            int dest=lumen_number("section");
            if((dest>=HOME && dest<=WEB) || dest==BATTERY)show(dest);
        }
        return 1;
    }
    if(in->kind==INPUT_BACK) {
        if(reset || remove_row>=0){reset=0;remove_row=-1;}
        else if(screen!=HOME)show(HOME);
        return 1;
    }
    if(in->kind==INPUT_PAGE){page=in->x;load();return 1;}
    if(in->kind==INPUT_COMPONENT)return component_input();
    if(in->kind==INPUT_SELECT && in->y>=0) {
        if(in->x==30 && in->y<6){char value[16];snprintf(value,sizeof(value),"%d",durations[in->y]);request("sleep",value,5);}
        else if(in->x>=10 && in->x<25) {
            int id=in->x-10,n,selected;
            if(values(id,&n,&selected) && in->y<n)preference(id,id==9 ? lock_ids[in->y] : in->y);
        }
        return 1;
    }
    if(in->kind==INPUT_TEXT) {
        char value[512];if(!lumen_string("text",value,sizeof(value)))return 0;
        if(in->x==1){
            wifi_join(network_name,value);
        } else if(in->x==2)request("time",value,5);
        return 1;
    }
    if(in->kind==INPUT_SERVICE) {
        if(in->x==APP_DEFAULTS_REPLY) {
            if(in->y) {
                if(screen==APPS){page=0;load();}
            } else lumen_request("notify",name(APPS),word("App-Standard konnte nicht gespeichert werden.",
                "Could not save app defaults.","Impossible d’enregistrer les réglages des apps."),0);
            return 1;
        }
        if(in->x==WEB_REPLY){web_response(in->y);return 1;}
        if(in->x==SYSTEM_MONITOR_REPLY) {
            if(in->y && screen==SYSTEM && tab==SYSTEM_MONITOR_TAB && !reset)monitor_record();
            return 1;
        }
        if(in->x==1 && in->y) {
            for(size_t i=0;i<sizeof(preference_names)/sizeof(*preference_names);i++)
                prefs[i]=lumen_number(preference_names[i]);
            lumen_language=prefs[0];sleep_minutes=lumen_number("sleep");autostart=lumen_number("autostart");
            release_state=lumen_number("release");beta_updates=lumen_number("beta_updates");
            bluetooth_discovery=lumen_number("emulated") ? lumen_number("bluetooth_discovery") : -1;
            bluetooth_connected=lumen_number("bluetooth_connected");
            bluetooth_remote=lumen_number("bluetooth_remote");
            brightness=lumen_number("hardware_controls") ? lumen_number("brightness") : -1;
            bluetooth=lumen_number("hardware_controls") ? lumen_number("bluetooth") : -1;
            airplane=lumen_number("airplane");
            lumen_string("version",version,sizeof(version));lumen_string("release_version",new_version,sizeof(new_version));
            if(update_check_requested && release_state!=1) {
                update_check_requested=0;
                if(release_state<0) {
                    char error[192];
                    if(!lumen_string("error",error,sizeof(error)) || !*error)
                        snprintf(error,sizeof(error),"%s",word("Update-Prüfung fehlgeschlagen.","Update check failed.","La vérification a échoué."));
                    lumen_request("notify","",error,0);
                } else if(release_state==2)lumen_request("notify","",
                    word("LUMEN ist aktuell.","LUMEN is up to date.","LUMEN est à jour."),0);
            }
        } else if((in->x==2 || in->x==3) && in->y) {
            count=lumen_number("count");page=lumen_number("page");
            if(in->x==3) {
                movable_count=lumen_number("movable");
                /* Older hosts don't report system rows. */
                if(movable_count<=0)movable_count=count;
            }
            read_rows();
            if(in->x==2) {
                wifi_page_size=lumen_number("page_size")==LUMEN_WIFI_PAGE_SIZE ? LUMEN_WIFI_PAGE_SIZE : 6;
                enabled=lumen_number("enabled");busy=lumen_number("busy");airplane=lumen_number("airplane");
                int result=lumen_number("connection");
                if(joining==2 && result!=1 && result!=0) {
                    joining=0;
                    if(result==3 && !lumen_string("connection_error",wifi_error,sizeof(wifi_error)))
                        snprintf(wifi_error,sizeof(wifi_error),"%s",word("Verbindung fehlgeschlagen.","Could not connect.","Connexion impossible."));
                }
            }
        } else if(in->x==7 && in->y) {
            battery_received=1;battery_level=lumen_number("level");
            if(wire_get("low_battery_warnings"))low_battery_warnings=!!lumen_number("low_battery_warnings");
            battery_remaining=lumen_number("remaining");battery_charging=lumen_number("charging");
            battery_awake=lumen_number("awake_week");
            char graph[226];
            if(lumen_number("hours")==battery_hours[battery_range] &&
               wire_bounded_string("battery_graph",graph,sizeof(graph))) {
                const char *cursor=graph;
                battery_points=0;battery_ready=1;
                battery_today=lumen_number("awake_today");
                while(*cursor && battery_points<53) {
                    char *end;
                    long level=strtol(cursor,&end,10);
                    if(end==cursor || (*end && *end!=',') || level<-1 || level>100)break;
                    battery_values[battery_points++]=(int)level;
                    cursor=*end ? end+1 : end;
                }
            }
        } else if(in->x==4 && in->y) {
            lumen_string("total",total,sizeof(total));
            for(int i=0;i<5;i++) {
                char key[16];snprintf(key,sizeof(key),"size%d",i);lumen_string(key,sizes[i],sizeof(sizes[i]));
                snprintf(key,sizeof(key),"ratio%d",i);ratios[i]=lumen_number(key);
            }
        } else if(in->x==6) {
            if(!in->y) {
                joining=0;
                snprintf(wifi_error,sizeof(wifi_error),"%s",word("Verbindung fehlgeschlagen.","Could not connect.","Connexion impossible."));
            } else joining=2;
            load();
        } else if(in->x==5) {
            if(!in->y)lumen_request("notify",name(screen),word("Aktion fehlgeschlagen.","Action failed.","Échec de l’action."),0);
            else load();
        }
        return 1;
    }
    return 0;
}
int main(void){lumen_run(draw,input,NULL);return 0;}
