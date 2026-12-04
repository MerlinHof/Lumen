#include "lumen_app.h"

#include "sim.h"
#include "traffic.h"

enum { MAP_LEFT=30, MAP_TOP=222, CELL_W=54, CELL_H=45 };
enum { MAP, BUDGET, DISTRICT, RESET, REGIONS, EVENT };
enum { VIEW_MAP, VIEW_POWER, VIEW_SERVICES, VIEW_RISK };
enum { NOTE_NONE, NOTE_FUNDS, NOTE_PROTECTED, NOTE_ADVANCED, NOTE_UNDO, NOTE_CONNECTION,
       NOTE_POWER, NOTE_LOCKED, NOTE_BRIDGE, NOTE_UPGRADE, NOTE_EVENT };
static const int tools[]={ROAD,HOME,SHOP,FACTORY,POWER,PARK,CLINIC,REMOVE};
static Region region;
#define city (region.towns[region.active])
static City before_build;
static CityTraffic traffic;
static int dirty, tool=ROAD, view, return_view, notice, can_undo, inspected=-1, layer;

static const char *word(const char *de,const char *en,const char *fr) {
    return lumen_language==1 ? en : lumen_language==2 ? fr : de;
}
static void open_view(int screen) {
    city_traffic_stop(&traffic);
    view=screen;
    lumen_back=screen!=MAP;
}
static void clear_view(void) {
    tool=ROAD;can_undo=0;inspected=-1;notice=NOTE_NONE;layer=VIEW_MAP;
    open_view(MAP);
}
static void new_city(void) {
    city=city_new((int)region.active);
    clear_view();
    dirty=1;
}
static void advance(void) {
    if(city.pending){open_view(EVENT);return;}
    if(city.month==MONTH_LIMIT)return;
    Totals ledger;
    city_advance(&city,(int)region.active,&ledger);
    Totals commute=measure(&city,(int)region.active);
    city_traffic_begin(&traffic,SIDE,city.tile,city.people,commute.road,commute.jobs,ROAD_GATE,city.month);
    notice=NOTE_ADVANCED;
    can_undo=0;
    dirty=1;
}
static void place(int at) {
    int old=city.tile[at];
    notice=NOTE_NONE;
    int terrain=terrain_at((int)region.active,at),cost=build_cost((int)region.active,at,tool);
    if(tool==REMOVE) {
        if(at==ROAD_GATE){notice=NOTE_PROTECTED;return;}
        if(old==EMPTY)return;
    } else {
        if(old!=EMPTY){inspected=at;open_view(DISTRICT);return;}
        if(terrain==WATER && tool!=ROAD){notice=NOTE_BRIDGE;return;}
        if(tool==CLINIC && !city.stage){notice=NOTE_LOCKED;return;}
        if(city.cash<(uint32_t)cost){notice=NOTE_FUNDS;return;}
    }
    before_build=city;
    can_undo=1;
    if(tool==REMOVE) {
        city.tile[at]=EMPTY;
        city.people[at]=city.level[at]=0;
    } else {
        city.cash-=(uint32_t)cost;
        city.tile[at]=(unsigned char)tool;city.level[at]=1;
        Totals t=measure(&city,(int)region.active);
        if(!t.road[at])notice=NOTE_CONNECTION;
        else if(grid_load(&city,at) && !t.powered[at])notice=NOTE_POWER;
    }
    dirty=1;
}
static void upgrade(int at) {
    int type=city.tile[at],level=city.level[at];
    if(type<HOME || level>=3 || city.stage<upgrade_stage(level))return;
    int cost=upgrade_cost(&city,at);
    if(city.cash<(uint32_t)cost){notice=NOTE_FUNDS;return;}
    before_build=city;can_undo=1;
    city.cash-=(uint32_t)cost;city.level[at]++;
    notice=NOTE_UPGRADE;dirty=1;
}
static void undo_build(void) {
    if(!can_undo)return;
    unsigned char taxes=city.taxes,priority=city.priority;
    city=before_build;
    city.taxes=taxes;city.priority=priority;
    can_undo=0;notice=NOTE_UNDO;dirty=1;
}
static void line(int x,int y,int x2,int y2,int w,int gray) {
    ui_paint_line(x,y,x2,y2,w,gray);
}
static void box(int x,int y,int w,int h,int fill,int outline) {
    ui_paint_surface(x,y,w,h,0,fill,outline==0 ? 2 : outline);
}
#include "art.h"

static int road_mask(int i) {
    int mask=i==ROAD_GATE ? 8 : 0;
    for(int d=0;d<4;d++) {
        int n=neighbor(i,d);
        if(n<0)continue;
        if(city.tile[n]==ROAD)mask|=1<<d;
        if(city.tile[i]==ROAD && city.tile[n]>=HOME)mask|=1<<(d+4);
    }
    return mask;
}
static void help(void) {
    const char *title=word("Stadtbau","City Builder","Ma ville");
    lumen_app_open_with("lumen.reader","open_document","",title,word(
        "Baue ab dem westlichen Tor. Jede Zone braucht eine damit verbundene Straße. Straßen über den Fluss sind Brücken. Kraftwerke am Straßennetz versorgen einen Umkreis von drei Feldern; mehrere Kraftwerke erhöhen die verfügbare Gesamtleistung. Nutze die Ebenen Strom, Dienste und Risiko, um freie Bauplätze zu beurteilen.\n\nHandel wächst mit der Bevölkerung. Industrie bietet mehr Arbeit, verursacht aber Umweltbelastung. Parks und Kliniken verbessern Wohngebiete. Tippe auf einen Bezirk, um ihn zu untersuchen oder nach einem Stadtziel auszubauen. Ausgebaute Bezirke leisten mehr, kosten aber mehr Unterhalt, und einige brauchen zusätzlich Strom.\n\nIm Haushalt stellst du Steuern und Strompriorität ein. Der Stadtrat verlangt in regelmäßigen Abständen eine Entscheidung: Finanzen und Lebensqualität können sich für mehrere Monate ändern. Regionen haben getrennte Spielstände. Der nächste Monat berechnet Wachstum und Steuern und zeigt kurz den Verkehr. Rückgängig wirkt bis zum nächsten Monat.",
        "Build out from the western gate. Each district needs a connected road next to it. Roads across the river become bridges. Road-connected power stations serve a radius of three tiles and feed the same grid. Use the Power, Services and Risk layers to judge proposed sites.\n\nShops grow with population. Industry creates more jobs but pollutes nearby homes. Parks and clinics improve housing. Tap a district to inspect it or to upgrade it after a milestone. Upgraded districts do more, cost more to maintain, and may draw more electricity.\n\nIn Budget, set taxes and decide who gets power first when it's scarce. From time to time the council presents a choice with financial or multi-month consequences. Each region has its own saved city. Next month advances residents and finances and shows a brief burst of traffic. Undo applies until the next month.",
        "Construisez depuis la porte à l’ouest. Chaque quartier doit toucher une route reliée à la porte. Les routes traversant le fleuve deviennent des ponts. Les centrales accessibles couvrent trois cases et alimentent un réseau commun. Utilisez les vues Énergie, Services et Risques pour examiner les emplacements.\n\nLe commerce grandit avec la population. L’industrie offre plus d’emplois, mais pollue les logements voisins. Parcs et cliniques améliorent les logements. Touchez un quartier pour l’inspecter ou l’améliorer après un objectif. Une amélioration offre plus de capacité mais coûte plus en entretien et parfois en énergie.\n\nDans Budget, réglez les impôts et la priorité en cas de pénurie. Le conseil soumet des décisions coûteuses ou aux effets durables. Chaque région conserve sa ville. Mois +1 calcule la croissance et le budget, puis affiche brièvement le trafic. Vous pouvez annuler la dernière construction avant le mois suivant."));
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
static const char *council_label(void){return word("Stadtrat","Council","Conseil");}
static const char *regions_label(void){return word("Regionen","Regions","Régions");}
static const char *scenario_label(int scenario) {
    switch(scenario) {
    case RIVER:return word("Flussland","Riverlands","Vallée fluviale");
    case INDUSTRIAL:return word("Industriegürtel","Industrial Belt","Bassin industriel");
    default:return word("Grüntal","Green Valley","Vallée verte");
    }
}
static const char *outlook_label(void) {
    switch(city.effect) {
    case OUTAGE:return word("Stromausfall","Grid outage","Panne électrique");
    case FLOOD:return word("Hochwasser","Flooding","Inondations");
    case HEAT:return word("Hitzewelle","Heat wave","Canicule");
    case SMOG:return word("Smog-Vertrag","Smog contract","Contrat polluant");
    case HOUSING_BOOST:return word("Wohninitiative","Housing drive","Aide au logement");
    default:return "";
    }
}
static int art_active(Totals *t,int at) {
    return !t->road[at] ? 0 : grid_load(&city,at) && !t->powered[at] ? 2 : 1;
}
static void draw_district_tile(int at,int x,int y,Totals *t) {
    int type=city.tile[at],terrain=terrain_at((int)region.active,at),mask=road_mask(at);
    city_art_terrain(x,y,terrain,at);
    city_art_tile(x,y,type,city.level[at],art_active(t,at),mask,at);
    if(type==ROAD && terrain==WATER)city_art_bridge(x,y,mask);
}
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
    ui_paint_heading(budget_label(),2);
    lumen_icon_action("restart",528,74,IC_RESTART);
    lumen_text(28,114,544,32,actual ?
        word("Letzter Monatsabschluss","Last month’s accounts","Comptes du mois dernier") :
        word("Vorschau","Current forecast","Prévision actuelle"),PAINT_HEADING,-1,1);
    pair(146,word("Grundförderung","Base grant","Aide de base"),12,0);
    pair(194,word("Steuereinnahmen","Tax revenue","Recettes fiscales"),income-12,0);
    pair(242,word("Unterhalt","Maintenance","Entretien"),-expense,1);
    pair(290,word("Monatssaldo","Monthly balance","Solde mensuel"),income-expense,1);
    if(city.ledger_grant)pair(338,word("Stadtförderung","Milestone grant","Aide d’objectif"),city.ledger_grant,1);
    lumen_text(28,388,544,29,tax_label(),PAINT_HEADING,-1,1);
    const char *choices[]={"5%","10%","15%"};
    lumen_segments("tax",28,421,544,44,choices,3,city.taxes);
    lumen_text(28,474,544,29,word("Strom zuerst für","Power priority","Priorité électrique"),PAINT_HEADING,-1,1);
    const char *power[]={word("Nähe","Nearest","Proximité"),word("Wohnen","Homes","Logements"),
                         word("Arbeit","Jobs","Emplois")};
    lumen_segments("priority",28,508,544,44,power,3,city.priority);
    lumen_wrapped(28,558,544,52,word("Niedrige Steuern fördern Zuzug. Strompriorität wirkt bei Engpässen.",
        "Low taxes encourage growth. Power priority applies when supply runs short.",
        "Un impôt faible encourage la croissance. La priorité s’applique en cas de pénurie."),PAINT_SECONDARY,2);
    snprintf(line_text,sizeof(line_text),word("Aktuelle Prognose: %+d","Current forecast: %+d","Prévision actuelle : %+d"),t.balance);
    lumen_text(28,609,544,25,line_text,PAINT_SECONDARY,-1,1);
    lumen_text(28,643,544,31,word("Stadtziele","Town milestones","Objectifs de la ville"),PAINT_HEADING,-1,1);
    if(city.stage==TIERS)snprintf(line_text,sizeof(line_text),"%s",word("Alle Stadtziele erreicht.","All milestones reached.","Tous les objectifs sont atteints."));
    else snprintf(line_text,sizeof(line_text),word("Stufe %d: %d Einwohner · Zuschuss %d",
        "Tier %d: %d residents · Grant %d","Palier %d : %d habitants · Aide %d"),
        city.stage+1,targets[region.active][city.stage],grants[city.stage]);
    lumen_text(28,679,544,34,line_text,PAINT_BODY,-1,1);
    if(city.stage==0)
        snprintf(line_text,sizeof(line_text),"%s",word("Schaltet Kliniken und Ausbau frei.","Unlocks clinics and district upgrades.","Débloque les cliniques et les améliorations."));
    else if(city.stage<TIERS)
        snprintf(line_text,sizeof(line_text),city.stage<2 ?
            word("Dazu %d besetzte Stellen.","Also needs %d filled jobs.","Il faut aussi %d emplois occupés.") :
            word("Dazu %d Stellen und Strom für alle.","Also needs %d filled jobs and power for all.","Il faut %d emplois et alimenter chaque bâtiment."),jobs_targets[city.stage]);
    else line_text[0]=0;
    lumen_wrapped(28,718,544,54,line_text,PAINT_SECONDARY,2);
}

static void draw_regions(void) {
    ui_paint_heading(regions_label(),0);
    lumen_wrapped(28,131,544,73,word("Drei Städte, drei getrennte Spielstände.",
        "Three places to build, each with its own city save.","Trois régions, trois sauvegardes distinctes."),PAINT_BODY,2);
    const char *descriptions[]={
        word("Ebenes Land und keine Altlasten.","Open land with no industrial legacy.","Un terrain dégagé, sans héritage industriel."),
        word("Ein Fluss teilt die Karte. Straßen über Wasser werden Brücken.",
             "A river divides the map. Roads across water become bridges.",
             "Une rivière traverse la carte. Les routes sur l’eau deviennent des ponts."),
        word("Günstigere Fabriken auf Altlastenflächen. Wohnen leidet dort.",
             "Cheaper factories on brownfields, but housing there suffers.",
             "Construisez des usines moins chères sur les friches, mais évitez d’y loger.")
    };
    for(int i=0;i<SCENARIOS;i++) {
        const City *site=&region.towns[i];
        int y=215+i*156;
        char id[16],caption[85];
        snprintf(id,sizeof(id),"region:%d",i);
        snprintf(caption,sizeof(caption),word("Monat %u · Stufe %u","Month %u · Tier %u","Mois %u · Palier %u"),
                 site->month,(unsigned)site->stage);
        lumen_button_action(id,28,y,262,46,scenario_label(i),i==(int)region.active);
        lumen_text_right(300,y,272,46,caption,PAINT_SECONDARY);
        lumen_wrapped(28,y+58,544,62,descriptions[i],PAINT_BODY,2);
        line(28,y+130,572,y+130,1,183);
    }
}

static void draw_event(void) {
    const char *name=council_label(),*story,*choices[2],*results[2];
    int event=city.pending;
    if(event==EVENT_GRID) {
        name=word("Netzinspektion","Grid inspection","Inspection du réseau");
        story=word("Bei der Prüfung fiel ein instabiler Transformator auf.",
                   "An inspection found an unstable transformer on the local grid.",
                   "L’inspection a détecté un transformateur instable sur le réseau.");
        choices[0]=word("Jetzt warten","Repair now","Réparer");
        choices[1]=word("Wartung verschieben","Defer repair","Reporter");
        results[0]=word("−105 Kasse. Keine Stromunterbrechung.","−105 funds. Avoid the outage.","−105 fonds. Pas de coupure.");
        results[1]=word("−8 Leistung für zwei Monate.","−8 power capacity for two months.","−8 de puissance pendant deux mois.");
    } else if(event==EVENT_WEATHER && region.active==RIVER) {
        name=word("Der Fluss steigt","Rising river","Montée des eaux");
        story=word("Starker Regen bringt tiefe Ufergrundstücke in Gefahr.",
                   "Heavy rain threatens developed parcels along the riverbanks.",
                   "De fortes pluies menacent les terrains aménagés au bord du fleuve.");
        choices[0]=word("Notdämme errichten","Build temporary levees","Ériger des digues");
        choices[1]=word("Pegel beobachten","Monitor the river","Surveiller le fleuve");
        results[0]=word("−135 Kasse. Schützt alle Ufergrundstücke.","−135 funds. Keep riverbank districts open.","−135 fonds. Protège les quartiers riverains.");
        results[1]=word("Drei Monate Hochwasser, Reparaturen und Ausfälle.",
                         "Three months of flooding, repair costs and outages.",
                         "Trois mois d’inondations, de réparations et de coupures.");
    } else if(event==EVENT_WEATHER) {
        name=word("Hitzewelle","Heat wave","Canicule");
        story=word("Eine Hitzewelle stellt das Stromnetz vor eine Belastungsprobe.",
                   "A heat wave will increase demand and strain the power grid.",
                   "La canicule va augmenter la demande et éprouver le réseau.");
        choices[0]=word("Reserveleistung kaufen","Buy reserve power","Acheter une réserve");
        choices[1]=word("Mit vorhandener Leistung arbeiten","Use existing supply","Garder la puissance actuelle");
        results[0]=word("−90 Kasse. Gleiche die zusätzliche Last aus.","−90 funds. Cover the extra demand.","−90 fonds. Couvre le surcroît de demande.");
        results[1]=word("−5 Leistung für zwei Monate.","−5 power capacity for two months.","−5 de puissance pendant deux mois.");
    } else if(event==EVENT_CONTRACT) {
        name=word("Liefervertrag","Supply contract","Contrat de livraison");
        story=word("Ein neuer Auftrag bringt Geld. In welchem Umfang soll die Industrie liefern?",
                   "A buyer wants a supply contract. How much should local industry commit to?",
                   "Un acheteur demande un contrat. Quel effort demander à l’industrie locale ?");
        choices[0]=word("Kleiner Auftrag","Small contract","Petit contrat");
        choices[1]=word("Großauftrag","Large contract","Grand contrat");
        results[0]=word("+70 Kasse. Keine zusätzlichen Emissionen.","+70 funds. No added pollution.","+70 fonds. Pas de pollution supplémentaire.");
        results[1]=word("+235 Kasse. Größerer Smogradius für drei Monate.",
                         "+235 funds. Wider industrial pollution for three months.",
                         "+235 fonds. Pollution plus étendue pendant trois mois.");
    } else {
        name=word("Wohninitiative","Housing drive","Aide au logement");
        story=word("Eine Bürgerinitiative möchte freien Wohnraum vermitteln.",
                   "A civic group proposes a campaign to fill housing vacancies.",
                   "Une association propose de mieux faire connaître les logements disponibles.");
        choices[0]=word("Initiative finanzieren","Fund the campaign","Financer la campagne");
        choices[1]=word("Ablehnen","Decline","Refuser");
        results[0]=word("−120 Kasse. Mehr Zuzug für drei Monate.",
                         "−120 funds. Faster move-ins for three months.",
                         "−120 fonds. Plus d’emménagements pendant trois mois.");
        results[1]=word("Kein Aufwand. Zuzug bleibt unverändert.",
                         "No cost. Move-ins stay unchanged.","Sans frais. Les emménagements restent inchangés.");
    }
    ui_paint_heading(name,0);
    lumen_wrapped(28,149,544,101,story,PAINT_BODY,3);
    for(int i=0;i<2;i++) {
        int y=267+i*137;
        char id[16];snprintf(id,sizeof(id),"choice:%d",i);
        int affordable=i || city.cash>=(uint32_t)event_price(event,(int)region.active);
        if(affordable)lumen_button_action(id,28,y,544,47,choices[i],i==0);
        else {
            ui_paint_surface(28,y,544,47,6,255,170);
            lumen_text(28,y,544,47,word("Nicht finanzierbar","Not affordable","Trop cher"),PAINT_BODY,110,0);
        }
        lumen_wrapped(28,y+55,544,69,results[i],PAINT_SECONDARY,2);
    }
    lumen_button_action("event-map",28,611,544,48,map_label(),0);
    lumen_wrapped(28,675,544,65,word("Du kannst weiter bauen. Vor dem nächsten Monat muss der Rat entscheiden.",
        "You can keep building. The council must decide before the next month.",
        "Vous pouvez construire. Le conseil doit décider avant le mois suivant."),PAINT_SECONDARY,2);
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
    draw_district_tile(at,502,124,&t);
    district_row(214,word("Straße zum Tor","Road access","Accès routier"),yesno(t.road[at]));
    if(grid_load(&city,at)) {
        district_row(262,word("Stromversorgung","Power supplied","Alimentation"),yesno(t.powered[at]));
        pair(310,word("Strombedarf","Power required","Énergie requise"),grid_load(&city,at),0);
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
        pair(262,word("Netzleistung","Grid capacity added","Puissance ajoutée"),t.road[at] ? plant_output(&city,at) : 0,0);
        pair(310,word("Reichweite in Feldern","Coverage in tiles","Portée en cases"),service_radius(&city,at,3),0);
    } else if(type==PARK || type==CLINIC) {
        pair(type==PARK ? 262 : 358,word("Reichweite in Feldern","Coverage in tiles","Portée en cases"),service_radius(&city,at,type==PARK ? 2 : 3),0);
    }
    int site=terrain_at((int)region.active,at);
    int level=city.level[at];
    if(site!=LAND) {
        const char *land_mark=site==WATER ? word("Brücke","Bridge","Pont") :
            site==FLOODPLAIN ? word("Überschwemmungsgebiet","Floodplain","Zone inondable") :
            word("Altlastenfläche","Brownfield","Friche industrielle");
        district_row(552,word("Gelände","Terrain","Terrain"),land_mark);
    }
    pair(600,word("Monatlicher Unterhalt","Monthly upkeep","Entretien mensuel"),
         tile_upkeep(&city,(int)region.active,at),0);
    if(type>=HOME && level<3 && city.stage>=upgrade_stage(level)) {
        if(city.cash>=(uint32_t)upgrade_cost(&city,at)) {
            snprintf(facts,sizeof(facts),word("Ausbau Stufe %d · %d","Upgrade to level %d · %d","Passer au niveau %d · %d"),
                     level+1,upgrade_cost(&city,at));
            lumen_button_action("upgrade",28,653,340,50,facts,1);
        } else lumen_text(28,653,340,50,word("Nicht genug Geld zum Ausbau.","Not enough funds to upgrade.","Fonds insuffisants pour améliorer."),PAINT_BODY,-1,1);
    } else if(type>=HOME) {
        if(level==3)snprintf(facts,sizeof(facts),"%s",word("Maximale Ausbaustufe","Fully upgraded","Niveau maximum"));
        else snprintf(facts,sizeof(facts),word("Ausbau ab Stadtstufe %d","Upgrade unlocks at town tier %d","Amélioration au palier %d"),upgrade_stage(level));
        lumen_text(28,653,340,50,facts,PAINT_SECONDARY,-1,1);
    }
    lumen_button_action("close-district",405,653,167,50,map_label(),0);
    if(level>1) {
        snprintf(facts,sizeof(facts),word("Gebäudestufe %d","Building level %d","Niveau du bâtiment %d"),level);
        lumen_text(28,176,410,28,facts,PAINT_SECONDARY,-1,1);
    }
}

static void map_mark(int x,int y,char code) {
    int ox=x+CELL_W-21,oy=y+2;
    ui_paint_surface(ox,oy,18,16,3,255,1);
    if(code=='~') {
        line(ox+4,oy+9,ox+7,oy+6,1,0);line(ox+7,oy+6,ox+10,oy+9,1,0);
        line(ox+10,oy+9,ox+13,oy+6,1,0);
    } else {
        line(ox+9,oy+4,ox+9,oy+(code=='+' ? 12 : 8),2,0);
        if(code=='+')line(ox+5,oy+8,ox+13,oy+8,2,0);
        else box(ox+8,oy+11,2,2,0,-1);
    }
}
static int chosen_component(const Input *in,const char *wanted,int count) {
    char id[64],value[8];
    if(!lumen_action(in,id,"selected") || strcmp(id,wanted) ||
       !lumen_string("text",value,sizeof(value)) || value[1] ||
       value[0]<'0' || value[0]>='0'+count)return -1;
    return value[0]-'0';
}

static void draw_map(Totals t) {
    char text[165],hint[128];
    ui_paint_heading(region.active==MEADOW ? word("Stadtbau","City Builder","Ma ville") :
                     scenario_label((int)region.active),can_undo ? 3 : 2);
    lumen_button_action("regions",can_undo ? 329 : 391,74,127,44,regions_label(),0);
    if(can_undo)lumen_icon_action("undo-build",468,74,IC_UNDO);
    lumen_button_action("help",528,74,44,44,"?",0);
    snprintf(text,sizeof(text),word("Monat %u · Kasse %u","Month %u · Funds %u","Mois %u · Fonds %u"),city.month,city.cash);
    lumen_text(28,117,302,26,text,PAINT_BODY,-1,1);
    snprintf(text,sizeof(text),word("%d Einwohner · %d/%d Stellen","%d people · %d/%d jobs","%d habitants · %d/%d emplois"),
             t.residents,t.employed,t.jobs_total);
    lumen_text(28,143,275,26,text,PAINT_SECONDARY,-1,1);
    lumen_button_action("budget",343,119,98,44,budget_label(),0);
    lumen_button_action("advance",450,119,122,44,city.pending ? council_label() :
        word("Monat +1","Next month","Mois +1"),1);
    snprintf(text,sizeof(text),word("W %d · H %d · I %d   |   Strom %d/%d",
        "R %d · C %d · I %d   |   Power %d/%d","R %d · C %d · I %d   |   Énergie %d/%d"),
        t.demand[0],t.demand[1],t.demand[2],t.power_used,t.power_supply);
    lumen_text_right(300,163,272,19,text,PAINT_SECONDARY);
    const char *layers[]={word("Stadt","City","Ville"),word("Strom","Power","Énergie"),
                          word("Dienste","Services","Services"),word("Risiko","Risk","Risques")};
    lumen_segments("layer",28,185,544,37,layers,4,layer);
    for(int i=0;i<CELLS;i++) {
        int x=MAP_LEFT+(i%SIDE)*CELL_W,y=MAP_TOP+(i/SIDE)*CELL_H,type=city.tile[i],
            terrain=terrain_at((int)region.active,i);
        if(terrain!=WATER && type!=ROAD) {
            line(x,y,x+CELL_W,y,1,211);
            line(x,y,x,y+CELL_H,1,211);
        }
        draw_district_tile(i,x,y,&t);
        if(layer==VIEW_POWER) {
            if(type==POWER && t.road[i])map_mark(x,y,'+');
            else if(grid_load(&city,i))map_mark(x,y,t.powered[i] ? '+' : '!');
            else if(type==EMPTY && terrain!=WATER && t.covered[i])
                ui_paint_ellipse(x+CELL_W/2,y+CELL_H/2,2,2,132);
        } else if(layer==VIEW_SERVICES && terrain!=WATER && (type==EMPTY || type==HOME)) {
            if(t.clinics[i])map_mark(x,y,'+');
            else if(t.parks[i])ui_paint_ellipse(x+CELL_W/2,y+CELL_H/2,2,2,95);
        } else if(layer==VIEW_RISK && terrain!=WATER && (t.flooded[i] || terrain==FLOODPLAIN || t.pollution[i]>t.parks[i])) {
            map_mark(x,y,t.flooded[i] ? '!' : terrain==FLOODPLAIN ? '~' : '!');
        }
        lumen_index_action("cell",i,x+1,y+1,CELL_W-2,CELL_H-2);
    }
    city_art_gate(MAP_LEFT,MAP_TOP+(ROAD_GATE/SIDE)*CELL_H);
    box(MAP_LEFT-1,MAP_TOP,1,CELL_H*SIDE,154,-1);
    box(MAP_LEFT+CELL_W*SIDE,MAP_TOP,1,CELL_H*SIDE,154,-1);
    box(MAP_LEFT,MAP_TOP+CELL_H*SIDE,CELL_W*SIDE,1,154,-1);
    if(layer==VIEW_MAP)city_traffic_draw(&traffic,SIDE,MAP_LEFT,MAP_TOP,CELL_W,CELL_H);
    if(city_traffic_running(&traffic))lumen_schedule(CITY_TRAFFIC_FRAME_MS);
    for(int i=0;i<8;i++) {
        int type=tools[i],x=28+i%4*138,y=676+i/4*48;
        char id[16];
        snprintf(id,sizeof(id),"tool:%d",i);
        if(type==CLINIC && !city.stage) {
            ui_paint_surface(x,y,130,44,6,255,172);
            lumen_text(x,y,130,44,label(type),PAINT_SECONDARY,110,0);
            lumen_custom_action(id,x,y,130,44);
        } else lumen_button_action(id,x,y,130,44,label(type),tool==type);
    }
    const char *message=hint;
    switch(notice) {
    case NOTE_FUNDS:message=word("Nicht genug Geld.","Not enough funds.","Fonds insuffisants.");break;
    case NOTE_PROTECTED:message=word("Das Stadttor bleibt bestehen.","The gate cannot be removed.","La porte ne peut pas être retirée.");break;
    case NOTE_UNDO:message=word("Letzten Bau rückgängig gemacht.","Last build undone.","Dernière construction annulée.");break;
    case NOTE_CONNECTION:message=word("Straße zum Stadttor fehlt.","Connect this tile to the city gate.","Reliez cette case à la porte.");break;
    case NOTE_BRIDGE:message=word("Nur Straßen können Wasser überqueren.","Only roads can bridge water.","Seules les routes franchissent l’eau.");break;
    case NOTE_UPGRADE:message=word("Bezirk ausgebaut.","District upgraded.","Quartier amélioré.");break;
    case NOTE_EVENT:message=word("Stadtrat hat entschieden.","Council decision recorded.","Décision du conseil enregistrée.");break;
    case NOTE_POWER:message=word("Dieses Gebäude hat keinen Strom.","This building needs power.","Ce bâtiment manque d’électricité.");break;
    case NOTE_LOCKED:message=word("Klinik ab 16 Einwohnern und positivem Haushalt.","Clinic unlocks at 16 people with a balanced budget.","Clinique : 16 habitants et un budget équilibré.");break;
    case NOTE_ADVANCED:
        if(city.ledger_grant)snprintf(hint,sizeof(hint),word("Stufe %u erreicht! Förderung +%d","Tier %u reached! Grant +%d","Palier %u atteint ! Aide +%d"),(unsigned)city.stage,city.ledger_grant);
        else snprintf(hint,sizeof(hint),word("Monatssaldo: %+d","Monthly balance: %+d","Solde mensuel : %+d"),city.ledger_income-city.ledger_upkeep);
        break;
    default:
        if(city.pending)message=word("Der Stadtrat erwartet deine Entscheidung.","The council is waiting for a decision.","Le conseil attend votre décision.");
        else if(city.remaining)
            snprintf(hint,sizeof(hint),word("%s · %u Monate","%s · %u months","%s · %u mois"),outlook_label(),(unsigned)city.remaining);
        else if(layer==VIEW_POWER)message=word("+ versorgt · ! Ausfall · Punkt: Netzgebiet",
             "+ powered · ! offline · dot: grid coverage","+ alimenté · ! hors service · point : réseau");
        else if(layer==VIEW_SERVICES)message=word("+ Klinik · Punkt: Park","+ clinic · dot: park","+ clinique · point : parc");
        else if(layer==VIEW_RISK)message=word("~ Flutrisiko · ! Schaden oder Umweltbelastung",
             "~ floodplain · ! damage or pollution","~ zone inondable · ! dégâts ou pollution");
        else if(tool==REMOVE)message=word("Tippe ein Feld an, um es zu räumen.","Tap a tile to clear it.","Touchez une case pour la dégager.");
        else if(tool==ROAD && region.active==RIVER)
            snprintf(hint,sizeof(hint),word("Straße %d · Brücke 44","Road %d · Bridge 44","Route %d · Pont 44"),prices[tool]);
        else snprintf(hint,sizeof(hint),word("%s · %d pro Feld","%s · %d per tile","%s · %d par case"),label(tool),prices[tool]);
        break;
    }
    ui_paint_text(28,772,544,25,message,PAINT_SECONDARY);
}

static void draw(void) {
    lumen_view_title(scenario_label((int)region.active));
    if(view!=MAP)lumen_set_back_title(view==RESET ? budget_label() : map_label());
    if(view==RESET) {
        ui_paint_heading(word("Neustart","Start over","Recommencer"),0);
        ui_paint_text(28,215,544,55,word("Neue Stadt beginnen?","Start a new city?","Créer une nouvelle ville ?"),PAINT_HEADING);
        lumen_wrapped(28,275,544,65,word("Nur diese Region wird zurückgesetzt.",
            "Only the city in this region will be reset.","Seule la ville de cette région sera réinitialisée."),PAINT_BODY,2);
        lumen_button_action("cancel",28,359,259,55,word("Abbrechen","Cancel","Annuler"),0);
        lumen_button_action("confirm",313,359,259,55,word("Neu beginnen","Start over","Recommencer"),1);
        return;
    }
    if(view==REGIONS){draw_regions();return;}
    if(view==EVENT){draw_event();return;}
    Totals t=measure(&city,(int)region.active);
    if(view==BUDGET)draw_budget(t);
    else if(view==DISTRICT && inspected>=0)draw_district(t);
    else draw_map(t);
}

static int input(const Input *in) {
    char id[64];
    if(in->kind==INPUT_TICK)return city_traffic_tick(&traffic);
    if(in->kind==INPUT_PAUSE){city_traffic_stop(&traffic);return 1;}
    if(in->kind==INPUT_BACK && view!=MAP){open_view(view==RESET ? return_view : MAP);return 1;}
    if(in->kind==INPUT_COMPONENT || in->kind==INPUT_BACK)city_traffic_stop(&traffic);
    int selected=-1;
    if(view==BUDGET) {
        if((selected=chosen_component(in,"tax",3))>=0) {
            city.taxes=(unsigned char)selected;dirty=1;return 1;
        }
        if((selected=chosen_component(in,"priority",3))>=0) {
            city.priority=(unsigned char)selected;dirty=1;return 1;
        }
    }
    if(view==MAP && (selected=chosen_component(in,"layer",4))>=0) {
        layer=selected;notice=NOTE_NONE;return 1;
    }
    if(!lumen_action(in,id,"clicked"))return 0;
    if(view==RESET) {
        if(!strcmp(id,"cancel"))open_view(return_view);
        else if(!strcmp(id,"confirm"))new_city();
        return 1;
    }
    if(view==EVENT) {
        if(!strcmp(id,"event-map"))open_view(MAP);
        else {
            int choice=lumen_action_index(id,"choice",2);
            if(choice>=0 && city_resolve(&city,(int)region.active,choice)) {
                open_view(MAP);can_undo=0;notice=NOTE_EVENT;dirty=1;
            }
        }
        return 1;
    }
    if(view==REGIONS) {
        int index=lumen_action_index(id,"region",SCENARIOS);
        if(index>=0){region.active=(uint32_t)index;clear_view();dirty=1;}
        return 1;
    }
    if(view==BUDGET) {
        if(!strcmp(id,"restart")){return_view=BUDGET;open_view(RESET);}
        return 1;
    }
    if(view==DISTRICT) {
        if(!strcmp(id,"close-district"))open_view(MAP);
        else if(!strcmp(id,"upgrade"))upgrade(inspected);
        return 1;
    }
    if(!strcmp(id,"help"))help();
    else if(!strcmp(id,"budget"))open_view(BUDGET);
    else if(!strcmp(id,"regions"))open_view(REGIONS);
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
    if(dirty && lumen_state_queue("city-v3.bin",&region,sizeof(region)))dirty=0;
}
int main(void) {
    int present=lumen_state_register("city-v3.bin",0,&region,sizeof(region));
    if(present!=1 || !region_valid(&region)) {
        region=region_new();
        CityV2 previous;
        CityV1 original;
        if(!(app_state_load("city-v2.bin",&previous,sizeof(previous)) && city_import2(&city,&previous)) &&
           app_state_load("city-v1.bin",&original,sizeof(original)))city_import(&city,&original);
        dirty=1;
    }
    lumen_run(draw,input,save);
    return 0;
}
