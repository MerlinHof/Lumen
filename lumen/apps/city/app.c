#include "lumen_app.h"

#include "sim.h"

enum { MAP_LEFT=28, MAP_TOP=202, CELL_W=68, CELL_H=58 };
enum { MAP, BUDGET, DISTRICT, RESET };
enum { NOTE_NONE, NOTE_FUNDS, NOTE_PROTECTED, NOTE_ADVANCED, NOTE_UNDO, NOTE_CONNECTION, NOTE_POWER, NOTE_LOCKED };
static const int tools[]={ROAD,HOME,SHOP,FACTORY,POWER,PARK,CLINIC,REMOVE};
static City city, before_build;
static int dirty, tool=ROAD, view, return_view, notice, can_undo, inspected=-1;

static const char *word(const char *de,const char *en,const char *fr) {
    return lumen_language==1 ? en : lumen_language==2 ? fr : de;
}
static void open_view(int screen) {
    view=screen;
    lumen_back=screen!=MAP;
}
static void new_city(void) {
    city=city_new();
    tool=ROAD;
    can_undo=0;
    inspected=-1;
    notice=NOTE_NONE;
    dirty=1;
}
static void advance(void) {
    Totals ledger;
    city_advance(&city,&ledger);
    notice=NOTE_ADVANCED;
    can_undo=0;
    dirty=1;
}
static void place(int at) {
    int old=city.tile[at];
    notice=NOTE_NONE;
    if(tool==REMOVE) {
        if(at==ROAD_GATE){notice=NOTE_PROTECTED;return;}
        if(old==EMPTY)return;
    } else {
        if(old!=EMPTY){inspected=at;open_view(DISTRICT);return;}
        if(tool==CLINIC && !city.stage){notice=NOTE_LOCKED;return;}
        if(city.cash<(uint32_t)prices[tool]){notice=NOTE_FUNDS;return;}
    }
    before_build=city;
    can_undo=1;
    if(tool==REMOVE) {
        city.tile[at]=EMPTY;
        city.people[at]=0;
    } else {
        city.cash-=prices[tool];
        city.tile[at]=tool;
        Totals t=measure(&city);
        if(!t.road[at])notice=NOTE_CONNECTION;
        else if(loads[tool] && !t.powered[at])notice=NOTE_POWER;
    }
    dirty=1;
}
static void undo_build(void) {
    if(!can_undo)return;
    /* Undo restores construction spending, never a later finance choice. */
    unsigned char taxes=city.taxes;
    city=before_build;
    city.taxes=taxes;
    can_undo=0;
    notice=NOTE_UNDO;
    dirty=1;
}
static void line(int x,int y,int x2,int y2,int w,int gray) {
    ui_paint_line(x,y,x2,y2,w,gray);
}
static void box(int x,int y,int w,int h,int fill,int outline) {
    ui_paint_surface(x,y,w,h,0,fill,outline==0 ? 2 : outline);
}
/* Hand-drawn map glyphs use distinct monochrome silhouettes. */
static void draw_tile(int i,int x,int y,int served,int type) {
    int cx=x+CELL_W/2,cy=y+CELL_H/2,ink=served ? 0 : 125;
    if(type==ROAD) {
        int ends=0;
        for(int d=0;d<4;d++) {
            int n=neighbor(i,d);
            if((n>=0 && city.tile[n]==ROAD) || (i==ROAD_GATE && d==3)) {
                static const int dx[]={0,1,0,-1},dy[]={-1,0,1,0};
                int w=dx[d] ? CELL_W/2 : 12,h=dy[d] ? CELL_H/2 : 12;
                box(cx+(dx[d]<0 ? -w : dx[d] ? 0 : -6),
                    cy+(dy[d]<0 ? -h : dy[d] ? 0 : -6),w,h,ink,-1);
                ends++;
            }
        }
        box(cx-6,cy-6,12,12,ink,-1);
        if(ends<2)ui_paint_ellipse(cx,cy,2,2,255);
    } else if(type==HOME) {
        line(cx-17,cy-3,cx,cy-18,4,ink);line(cx,cy-18,cx+17,cy-3,4,ink);
        box(cx-12,cy-3,25,20,255,ink);
        box(cx-4,cy+4,8,12,city.people[i] ? ink : 255,ink);
    } else if(type==SHOP) {
        box(cx-17,cy-9,35,27,255,ink);
        box(cx-19,cy-13,39,11,ink,-1);
        box(cx-12,cy+3,12,9,ink,-1);
        line(cx+7,cy+3,cx+7,cy+17,2,ink);
        for(int s=-1;s<=1;s++)box(cx+s*10-1,cy-12,3,7,255,-1);
    } else if(type==FACTORY) {
        box(cx-18,cy-2,36,19,255,ink);
        box(cx+11,cy-17,7,16,ink,-1);
        for(int s=0;s<3;s++) {
            int x=cx-17+s*10;
            line(x,cy-3,x+8,cy-11,2,ink);line(x+8,cy-11,x+8,cy-3,2,ink);
            box(x+2,cy+4,5,5,ink,-1);
        }
    } else if(type==POWER) {
        box(cx-17,cy-15,34,32,255,ink);
        line(cx+2,cy-10,cx-7,cy+1,4,ink);line(cx-7,cy+1,cx+6,cy+1,4,ink);
        line(cx+6,cy+1,cx-2,cy+12,4,ink);
    } else if(type==CLINIC) {
        box(cx-17,cy-15,34,32,255,ink);
        box(cx-3,cy-9,6,20,ink,-1);box(cx-10,cy-2,20,6,ink,-1);
    } else if(type==PARK) {
        line(cx-11,cy+2,cx-11,cy+16,3,ink);
        line(cx+10,cy,cx+10,cy+16,3,ink);
        ui_paint_ellipse(cx-11,cy-2,9,11,ink);
        ui_paint_ellipse(cx+10,cy-5,10,14,ink);
    }
}
static void draw_gate(void) {
    const int y=MAP_TOP+(ROAD_GATE/SIDE)*CELL_H+CELL_H/2;
    box(MAP_LEFT+5,y-14,4,24,0,-1);
    line(MAP_LEFT+8,y-13,MAP_LEFT+21,y-13,2,0);
    line(MAP_LEFT+21,y-13,MAP_LEFT+18,y-8,2,0);
    line(MAP_LEFT+18,y-8,MAP_LEFT+8,y-8,2,0);
}
static void help(void) {
    const char *title=word("Stadtbau","City Builder","Ma ville");
    lumen_app_open_with("lumen.reader","open_document","",title,word(
        "Baue ab dem westlichen Tor. Zonen brauchen eine benachbarte Straße, die zum Tor führt. Der Anschluss am Tor versorgt nahe Gebäude. Kraftwerke mit Straßenanbindung erweitern das Netz um 18 Einheiten im Umkreis von drei Feldern. Häuser brauchen 1 Einheit, Läden und Kliniken 2, Industrie 3.\n\nLäden bieten bei mehr Einwohnern mehr Arbeit. Industrie schafft mehr Stellen, belastet aber Häuser bis zwei Felder entfernt. Parks gleichen einen Teil der Belastung aus; Kliniken helfen im Umkreis von drei Feldern. Tippe auf ein Gebäude für seine Daten.\n\nIm Haushalt änderst du die Steuern. Niedrige Steuern fördern Zuzug; hohe finanzieren Dienste, bremsen aber Wachstum. Der nächste Monat berechnet Zuzug und den Haushalt. Stadtziele schalten die Klinik frei und bringen Zuschüsse. Abriss ist kostenlos; Rückgängig wirkt bis zum nächsten Monat.",
        "Build out from the western gate. Districts need a road next to them that connects to the gate. The gate supplies nearby buildings. Road-connected power stations add 18 units and reach three tiles. Housing uses 1 unit, shops and clinics use 2, and industry uses 3.\n\nShops add jobs as the town grows. Industry creates more jobs but pollutes homes within two tiles. Parks offset some pollution; powered clinics serve a three-tile radius. Tap an existing building to inspect it.\n\nUse Budget to set tax. Low taxes attract residents; high taxes fund services but slow growth. Next month advances residents and finances. Milestones award grants and unlock clinics. Demolition is free; you can undo your last build until the next month.",
        "Construisez depuis la porte à l’ouest. Chaque quartier doit toucher une route reliée à la porte. La porte alimente les bâtiments proches. Les centrales accessibles ajoutent 18 unités et couvrent trois cases. Les logements utilisent une unité, les commerces et cliniques deux, l’industrie trois.\n\nLes commerces créent des emplois avec la croissance. L’industrie en crée davantage mais pollue les logements à deux cases. Les parcs atténuent la pollution et les cliniques alimentées couvrent trois cases. Touchez un bâtiment pour le voir en détail.\n\nRéglez l’impôt dans Budget. Un impôt faible attire les habitants ; un impôt élevé finance les services mais ralentit la croissance. Le mois suivant calcule le budget et la croissance. Les objectifs débloquent les cliniques et rapportent des aides. La démolition est gratuite. Vous pouvez annuler la dernière construction avant le mois suivant."));
}

static const char *label(int type) {
    switch(type) {
    case ROAD:return word("Straße","Road","Route");
    case HOME:return word("Wohnen","Housing","Logement");
    case SHOP:return word("Handel","Shops","Commerce");
    case FACTORY:return word("Industrie","Industry","Industrie");
    case POWER:return word("Stromwerk","Power","Centrale");
    case PARK:return word("Park","Park","Parc");
    case CLINIC:return word("Klinik","Clinic","Clinique");
    default:return word("Abriss","Remove","Démolir");
    }
}
static const char *budget_label(void){return word("Haushalt","Budget","Budget");}
static const char *map_label(void){return word("Stadtplan","City map","Plan de ville");}
static const char *tax_label(void){return word("Steuersatz","Tax rate","Taux d’imposition");}

static void pair(int y,const char *name,int amount,int signed_number) {
    char value[24];
    snprintf(value,sizeof(value),signed_number ? "%+d" : "%d",amount);
    lumen_text(28,y,410,48,name,PAINT_BODY,-1,1);
    lumen_text_right(432,y,140,48,value,PAINT_HEADING);
    line(28,y+47,572,y+47,1,190);
}
static void draw_budget(Totals t) {
    int actual=city.ledger_income>=12;
    int income=actual ? city.ledger_income : t.income;
    int expense=actual ? city.ledger_upkeep : t.upkeep;
    char line_text[130];
    ui_paint_heading(budget_label(),1);
    lumen_icon_action("restart",528,74,IC_RESTART);
    lumen_text(28,124,544,42,actual ?
        word("Letzter Monatsabschluss","Last month’s accounts","Comptes du mois dernier") :
        word("Vorschau","Current forecast","Prévision actuelle"),PAINT_HEADING,-1,1);
    pair(172,word("Grundförderung","Base grant","Aide de base"),12,0);
    pair(220,word("Steuereinnahmen","Tax revenue","Recettes fiscales"),income-12,0);
    pair(268,word("Unterhalt","Maintenance","Entretien"),-expense,1);
    pair(316,word("Monatssaldo","Monthly balance","Solde mensuel"),income-expense,1);
    if(city.ledger_grant)pair(364,word("Stadtförderung","Milestone grant","Aide d’objectif"),city.ledger_grant,1);
    lumen_text(28,423,544,34,tax_label(),PAINT_HEADING,-1,1);
    const char *choices[]={"5%","10%","15%"};
    lumen_segments("tax",28,463,544,49,choices,3,city.taxes);
    lumen_wrapped(28,524,544,62,word("Niedrige Steuern ziehen Einwohner an. Hohe Steuern bremsen den Zuzug.",
        "Low taxes attract residents. High taxes slow growth.","Un impôt faible attire les habitants. Un impôt élevé freine la croissance."),PAINT_BODY,2);
    snprintf(line_text,sizeof(line_text),word("Aktuelle Prognose: %+d","Current forecast: %+d","Prévision actuelle : %+d"),t.balance);
    lumen_text(28,570,544,25,line_text,PAINT_SECONDARY,-1,1);
    lumen_text(28,600,544,35,word("Stadtziele","Town milestones","Objectifs de la ville"),PAINT_HEADING,-1,1);
    if(city.stage==3)snprintf(line_text,sizeof(line_text),"%s",word("Alle Stadtziele erreicht.","All milestones reached.","Tous les objectifs sont atteints."));
    else snprintf(line_text,sizeof(line_text),word("Stufe %d: %d Einwohner · Zuschuss %d",
        "Tier %d: %d residents · Grant %d","Palier %d : %d habitants · Aide %d"),city.stage+1,targets[city.stage],grants[city.stage]);
    lumen_text(28,640,544,35,line_text,PAINT_BODY,-1,1);
    if(city.stage==0)
        snprintf(line_text,sizeof(line_text),"%s",word("Schaltet Kliniken frei.","Unlocks clinics.","Débloque les cliniques."));
    else if(city.stage==1)
        snprintf(line_text,sizeof(line_text),"%s",word("Dazu 12 besetzte Stellen.","Also needs 12 filled jobs.","Il faut aussi 12 emplois occupés."));
    else if(city.stage==2)
        snprintf(line_text,sizeof(line_text),"%s",word("Dazu 24 besetzte Stellen und Strom für alle.","Also needs 24 filled jobs and power for all.","Il faut 24 emplois occupés et alimenter chaque bâtiment."));
    else line_text[0]=0;
    lumen_wrapped(28,677,544,55,line_text,PAINT_SECONDARY,2);
}

static const char *yesno(int value){return value ? word("Ja","Yes","Oui") : word("Nein","No","Non");}
static void district_row(int y,const char *name,const char *value) {
    lumen_text(28,y,350,48,name,PAINT_BODY,-1,1);
    lumen_text_right(372,y,200,48,value,PAINT_BODY);
    line(28,y+47,572,y+47,1,190);
}
static void draw_district(Totals t) {
    const int at=inspected,type=city.tile[at];
    char facts[60];
    ui_paint_heading(label(type),0);
    snprintf(facts,sizeof(facts),word("Bezirk %c%d","District %c%d","Quartier %c%d"),'A'+at%SIDE,1+at/SIDE);
    lumen_text(28,130,320,36,facts,PAINT_BODY,-1,1);
    draw_tile(at,476,124,t.road[at],type);
    district_row(214,word("Straße zum Tor","Road access","Accès routier"),yesno(t.road[at]));
    if(loads[type]) {
        district_row(262,word("Stromversorgung","Power supplied","Alimentation"),yesno(t.powered[at]));
        pair(310,word("Strombedarf","Power required","Énergie requise"),loads[type],0);
    }
    if(type==HOME) {
        snprintf(facts,sizeof(facts),"%u / %u",city.people[at],t.housing[at]);
        district_row(358,word("Einwohner / Kapazität","Residents / capacity","Habitants / capacité"),facts);
        district_row(406,word("Park in der Nähe","Park nearby","Parc à proximité"),yesno(t.parks[at]));
        district_row(454,word("Klinik erreichbar","Clinic coverage","Accès à une clinique"),yesno(t.clinics[at]));
        district_row(502,word("Industrielle Belastung","Industrial pollution","Pollution industrielle"),
                     yesno(t.pollution[at]>t.parks[at]));
    } else if(type==SHOP || type==FACTORY) {
        pair(358,word("Stellen","Job capacity","Postes disponibles"),t.jobs[at],0);
        lumen_wrapped(28,421,544,100,type==FACTORY ?
            word("Versorgte Industrie belastet Wohngebiete bis zu zwei Felder entfernt.",
                 "Powered industry pollutes housing within two tiles.",
                 "L’industrie alimentée pollue les logements à deux cases.") :
            word("Mehr Einwohner bedeuten mehr Stellen im Handel.",
                 "More residents create more jobs in shops.",
                 "Plus d’habitants créent plus d’emplois dans les commerces."),PAINT_BODY,3);
    } else if(type==POWER) {
        pair(262,word("Netzleistung","Grid capacity added","Puissance ajoutée"),t.road[at] ? 18 : 0,0);
        pair(310,word("Reichweite in Feldern","Coverage in tiles","Portée en cases"),3,0);
    } else if(type==PARK || type==CLINIC) {
        pair(type==PARK ? 262 : 358,word("Reichweite in Feldern","Coverage in tiles","Portée en cases"),type==PARK ? 2 : 3,0);
    }
    pair(588,word("Monatlicher Unterhalt","Monthly upkeep","Entretien mensuel"),upkeep[type],0);
    lumen_button_action("close-district",28,656,544,53,map_label(),0);
}

static void draw_map(Totals t) {
    char text[165],hint[128];
    ui_paint_heading(word("Stadtbau","City Builder","Ma ville"),can_undo ? 2 : 1);
    if(can_undo)lumen_icon_action("undo-build",468,74,IC_UNDO);
    lumen_button_action("help",528,74,44,44,"?",0);
    snprintf(text,sizeof(text),word("Monat %u  ·  Kasse %u","Month %u  ·  Funds %u","Mois %u  ·  Fonds %u"),city.month,city.cash);
    lumen_text(28,117,300,30,text,PAINT_BODY,-1,1);
    snprintf(text,sizeof(text),word("%d Einwohner · %d/%d Stellen","%d people · %d/%d jobs","%d habitants · %d/%d emplois"),
             t.residents,t.employed,t.jobs_total);
    lumen_text(28,147,300,25,text,PAINT_SECONDARY,-1,1);
    lumen_button_action("budget",343,123,98,45,budget_label(),0);
    lumen_button_action("advance",450,123,122,45,word("Monat +1","Next month","Mois +1"),1);
    snprintf(text,sizeof(text),word("Bedarf W %d · H %d · I %d    |    Strom %d/%d",
        "Demand R %d · C %d · I %d    |    Power %d/%d","Demande R %d · C %d · I %d    |    Énergie %d/%d"),
        t.demand[0],t.demand[1],t.demand[2],t.power_used,t.power_supply);
    lumen_text(28,173,544,25,text,PAINT_SECONDARY,-1,1);
    int bottom=MAP_TOP+CELL_H*SIDE;
    for(int i=0;i<=SIDE;i++) {
        int x=MAP_LEFT+i*CELL_W,y=MAP_TOP+i*CELL_H;
        line(x,MAP_TOP,x,bottom,i==0 || i==SIDE ? 2 : 1,160);
        line(MAP_LEFT,y,MAP_LEFT+CELL_W*SIDE,y,i==0 || i==SIDE ? 2 : 1,160);
    }
    for(int i=0;i<CELLS;i++) {
        int x=MAP_LEFT+(i%SIDE)*CELL_W,y=MAP_TOP+(i/SIDE)*CELL_H,type=city.tile[i];
        draw_tile(i,x,y,t.road[i] && (!loads[type] || t.powered[i]),type);
        if(type!=EMPTY && !t.road[i]) {
            line(x+6,y+6,x+12,y+12,1,84);line(x+6,y+12,x+12,y+6,1,84);
        } else if(loads[type] && !t.powered[i]) {
            line(x+11,y+5,x+6,y+11,2,70);line(x+6,y+11,x+12,y+11,2,70);line(x+12,y+11,x+7,y+16,2,70);
        }
        lumen_index_action("cell",i,x+1,y+1,CELL_W-2,CELL_H-2);
    }
    draw_gate();
    for(int i=0;i<8;i++) {
        int type=tools[i],x=28+i%4*138,y=676+i/4*48;
        char id[16];
        snprintf(id,sizeof(id),"tool:%d",i);
        if(type==CLINIC && !city.stage) {
            ui_paint_surface(x,y,130,43,6,255,172);
            lumen_text(x,y,130,43,label(type),PAINT_SECONDARY,110,0);
            lumen_custom_action(id,x,y,130,43);
        } else lumen_button_action(id,x,y,130,43,label(type),tool==type);
    }
    const char *message=hint;
    switch(notice) {
    case NOTE_FUNDS:message=word("Nicht genug Geld.","Not enough funds.","Fonds insuffisants.");break;
    case NOTE_PROTECTED:message=word("Das Stadttor bleibt bestehen.","The gate cannot be removed.","La porte ne peut pas être retirée.");break;
    case NOTE_UNDO:message=word("Letzten Bau rückgängig gemacht.","Last build undone.","Dernière construction annulée.");break;
    case NOTE_CONNECTION:message=word("Straße zum Stadttor fehlt.","Connect this tile to the city gate.","Reliez cette case à la porte.");break;
    case NOTE_POWER:message=word("Dieses Gebäude hat keinen Strom.","This building needs power.","Ce bâtiment manque d’électricité.");break;
    case NOTE_LOCKED:message=word("Klinik ab 16 Einwohnern und positivem Haushalt.","Clinic unlocks at 16 people with a balanced budget.","Clinique : 16 habitants et un budget équilibré.");break;
    case NOTE_ADVANCED:
        if(city.ledger_grant)snprintf(hint,sizeof(hint),word("Stufe %u erreicht! Förderung +%d","Tier %u reached! Grant +%d","Palier %u atteint ! Aide +%d"),(unsigned)city.stage,city.ledger_grant);
        else snprintf(hint,sizeof(hint),word("Monatssaldo: %+d","Monthly balance: %+d","Solde mensuel : %+d"),city.ledger_income-city.ledger_upkeep);
        break;
    default:
        if(tool==REMOVE)message=word("Tippe ein Feld an, um es zu räumen.","Tap a tile to clear it.","Touchez une case pour la dégager.");
        else snprintf(hint,sizeof(hint),word("%s · %d pro Feld","%s · %d per tile","%s · %d par case"),label(tool),prices[tool]);
        break;
    }
    ui_paint_text(28,772,544,25,message,PAINT_SECONDARY);
}

static void draw(void) {
    lumen_view_title(word("Stadtbau","City Builder","Ma ville"));
    if(view!=MAP)lumen_set_back_title(view==RESET ? budget_label() : map_label());
    if(view==RESET) {
        ui_paint_heading(word("Neustart","Start over","Recommencer"),0);
        ui_paint_text(28,220,544,56,word("Neue Stadt beginnen?","Start a new city?","Créer une nouvelle ville ?"),PAINT_HEADING);
        ui_paint_text(28,277,544,45,word("Die aktuelle Stadt wird ersetzt.","This replaces your current city.","Votre ville actuelle sera remplacée."),PAINT_BODY);
        lumen_button_action("cancel",28,339,259,55,word("Abbrechen","Cancel","Annuler"),0);
        lumen_button_action("confirm",313,339,259,55,word("Neu beginnen","Start over","Recommencer"),1);
        return;
    }
    Totals t=measure(&city);
    if(view==BUDGET)draw_budget(t);
    else if(view==DISTRICT && inspected>=0)draw_district(t);
    else draw_map(t);
}

static int input(const Input *in) {
    char id[64];
    if(in->kind==INPUT_BACK && view!=MAP){open_view(view==RESET ? return_view : MAP);return 1;}
    if(view==BUDGET && lumen_action(in,id,"selected") && !strcmp(id,"tax")) {
        char value[8];
        if(lumen_string("text",value,sizeof(value)) && value[0]>='0' && value[0]<='2' && !value[1]) {
            city.taxes=(unsigned char)(value[0]-'0');
            dirty=1;
        }
        return 1;
    }
    if(!lumen_action(in,id,"clicked"))return 0;
    if(view==RESET) {
        if(!strcmp(id,"cancel"))open_view(return_view);
        else if(!strcmp(id,"confirm")){new_city();open_view(MAP);}
        return 1;
    }
    if(view==BUDGET) {
        if(!strcmp(id,"restart")){return_view=BUDGET;open_view(RESET);}
        return 1;
    }
    if(view==DISTRICT) {
        if(!strcmp(id,"close-district"))open_view(MAP);
        return 1;
    }
    if(!strcmp(id,"help"))help();
    else if(!strcmp(id,"budget"))open_view(BUDGET);
    else if(!strcmp(id,"advance"))advance();
    else if(!strcmp(id,"undo-build"))undo_build();
    else {
        int item=lumen_action_index(id,"tool",(int)(sizeof(tools)/sizeof(*tools)));
        if(item>=0) {
            if(tools[item]==CLINIC && !city.stage)notice=NOTE_LOCKED;
            else {tool=tools[item];notice=NOTE_NONE;}
        } else {
            int cell=lumen_action_index(id,"cell",CELLS);
            if(cell>=0)place(cell);
        }
    }
    return 1;
}
static void save(void) {
    if(dirty && lumen_state_queue("city-v2.bin",&city,sizeof(city)))dirty=0;
}
int main(void) {
    int present=lumen_state_register("city-v2.bin",0,&city,sizeof(city));
    if(present!=1 || !city_valid(&city)) {
        CityV1 original;
        if(present!=1 && app_state_load("city-v1.bin",&original,sizeof(original)) && city_import(&city,&original))
            dirty=1;
        else new_city();
    }
    lumen_run(draw,input,save);
    return 0;
}
