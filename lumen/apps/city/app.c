#include "lumen_app.h"

enum { SIDE=8, CELLS=SIDE*SIDE, ROAD_GATE=4*SIDE, GOAL=60, CASH_LIMIT=999999, MONTH_LIMIT=99999 };
enum { EMPTY, ROAD, HOME, SHOP, PARK, REMOVE };
enum { MAP_LEFT=28, MAP_TOP=187, CELL_W=68, CELL_H=64 };
typedef struct {
    uint32_t version, month, cash;
    unsigned char tile[CELLS], people[CELLS];
} City;
typedef struct {int residents,homes,shops,parks,roads;} Totals;

static City city, before_build;
static int dirty, tool=ROAD, reset_open, notice, last_balance, can_undo, inspected=-1;
enum { NOTE_NONE, NOTE_OCCUPIED, NOTE_FUNDS, NOTE_PROTECTED, NOTE_ADVANCED, NOTE_UNDO, NOTE_CONNECTION };
static const int prices[]={0,12,60,85,45};

static const char *word(const char *de,const char *en,const char *fr) {
    return lumen_language==1 ? en : lumen_language==2 ? fr : de;
}
static void new_city(void) {
    city=(City){.version=1,.month=1,.cash=600};
    city.tile[ROAD_GATE]=city.tile[ROAD_GATE+1]=city.tile[ROAD_GATE+2]=ROAD;
    city.tile[ROAD_GATE+SIDE+1]=HOME;
    city.people[ROAD_GATE+SIDE+1]=4;
    tool=ROAD;
    can_undo=0;
    notice=NOTE_NONE;
    dirty=1;
}
static int valid_city(const City *s) {
    if(s->version!=1 || !s->month || s->month>MONTH_LIMIT || s->cash>CASH_LIMIT ||
       s->tile[ROAD_GATE]!=ROAD)return 0;
    for(int i=0;i<CELLS;i++)
        if(s->tile[i]>PARK || s->people[i]>(s->tile[i]==HOME ? 8 : 0))return 0;
    return 1;
}
static int neighbor(int i,int direction) {
    switch(direction) {
    case 0:return i>=SIDE ? i-SIDE : -1;
    case 1:return i%SIDE<SIDE-1 ? i+1 : -1;
    case 2:return i<CELLS-SIDE ? i+SIDE : -1;
    default:return i%SIDE>0 ? i-1 : -1;
    }
}
static Totals measure(unsigned char served[CELLS]) {
    int queue[CELLS], read=0, end=0;
    memset(served,0,CELLS);
    served[ROAD_GATE]=1;
    queue[end++]=ROAD_GATE;
    while(read<end) {
        int i=queue[read++];
        for(int d=0;d<4;d++) {
            int n=neighbor(i,d);
            if(n<0 || served[n])continue;
            served[n]=1;
            if(city.tile[n]==ROAD)queue[end++]=n;
        }
    }
    Totals t={0};
    for(int i=0;i<CELLS;i++) {
        t.residents+=city.people[i];
        if(city.tile[i]==ROAD)t.roads++;
        if(city.tile[i]==PARK)t.parks++;
        if(!served[i])continue;
        if(city.tile[i]==HOME)t.homes++;
        if(city.tile[i]==SHOP)t.shops++;
    }
    return t;
}
static int near_park(int at,const unsigned char served[CELLS]) {
    for(int i=0;i<CELLS;i++)
        if(served[i] && city.tile[i]==PARK &&
           abs(at/SIDE-i/SIDE)+abs(at%SIDE-i%SIDE)<=2)return 1;
    return 0;
}
static void advance(void) {
    unsigned char served[CELLS];
    Totals t=measure(served);
    int target=8+12*t.shops;
    for(int i=0;i<CELLS;i++)if(city.tile[i]==HOME && !served[i]) {
        t.residents-=city.people[i];
        city.people[i]=0;
    }
    /* Distribute jobs-driven growth over the whole town, not just the first house. */
    int start=(int)(city.month%CELLS);
    for(int pass=0;pass<2 && t.residents<target;pass++)
        for(int n=0;n<CELLS && t.residents<target;n++) {
            int i=(n+start)%CELLS;
            if(city.tile[i]==HOME && served[i] && city.people[i]<8 && (!pass || near_park(i,served))) {
                city.people[i]++;
                t.residents++;
            }
        }
    last_balance=12+3*t.residents+8*t.shops-t.roads-2*t.parks;
    int cash=(int)city.cash+last_balance;
    city.cash=cash<0 ? 0 : cash>CASH_LIMIT ? CASH_LIMIT : cash;
    if(city.month<MONTH_LIMIT)city.month++;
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
        if(old!=EMPTY){notice=NOTE_OCCUPIED;inspected=at;return;}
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
        unsigned char served[CELLS];
        measure(served);
        if(!served[at])notice=NOTE_CONNECTION;
    }
    dirty=1;
}
static void undo_build(void) {
    if(!can_undo)return;
    city=before_build;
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
        "Baue Straßen ab dem westlichen Stadttor. Häuser, Läden und Parks müssen direkt an einer verbundenen Straße liegen. Läden schaffen Arbeit für mehr Einwohner, und Parks in der Nähe lassen Häuser schneller wachsen. Tippe auf „Nächster Monat“ für Wachstum und Steuern. Erreiche 60 Einwohner oder baue in Ruhe weiter. Abreißen ist kostenlos. Rückgängig stellt die letzte Änderung und ihre Kosten vor dem nächsten Monat wieder her. Deine Stadt wird lokal gespeichert.",
        "Build roads from the western city gate. Homes, shops and parks need a connected road directly next to them. Shops let more residents move in, and nearby parks make homes fill faster. Tap Next month for growth and taxes. Aim for 60 residents or keep building at your own pace. Demolition is free. Undo restores the last edit and its cost before the next month. Your city is saved locally.",
        "Construisez des routes depuis la porte à l’ouest. Maisons, commerces et parcs doivent toucher une route reliée. Les commerces attirent des habitants et les parcs proches accélèrent leur arrivée. Touchez « Mois suivant » pour la croissance et les impôts. Visez 60 habitants ou continuez à votre rythme. Démolir est gratuit. Avant le mois suivant, annulez la dernière modification et récupérez son coût. Votre ville est sauvegardée localement."));
}
static const char *label(int type) {
    switch(type) {
    case ROAD:return word("Straße","Road","Route");
    case HOME:return word("Haus","Home","Maison");
    case SHOP:return word("Laden","Shop","Boutique");
    case PARK:return word("Park","Park","Parc");
    default:return word("Abriss","Remove","Retirer");
    }
}
static void draw(void) {
    const char *title=word("Stadtbau","City Builder","Ma ville");
    lumen_view_title(title);
    ui_paint_heading(title,2);
    if(reset_open) {
        ui_paint_text(28,220,544,56,word("Neue Stadt beginnen?","Start a new city?","Créer une nouvelle ville ?"),PAINT_HEADING);
        ui_paint_text(28,277,544,45,word("Die aktuelle Stadt wird ersetzt.","This replaces your current city.","Votre ville actuelle sera remplacée."),PAINT_BODY);
        lumen_button_action("cancel",28,339,259,55,word("Abbrechen","Cancel","Annuler"),0);
        lumen_button_action("confirm",313,339,259,55,word("Neu beginnen","Start over","Recommencer"),1);
        return;
    }
    if(can_undo)lumen_icon_action("undo-build",410,74,IC_UNDO);
    lumen_button_action("help",468,74,44,44,"?",0);
    lumen_icon_action("restart",528,74,IC_RESTART);
    unsigned char served[CELLS];
    Totals t=measure(served);
    char summary[112],hint[128];
    snprintf(summary,sizeof(summary),word("Monat %u  ·  Kasse %u","Month %u  ·  Funds %u","Mois %u  ·  Fonds %u"),city.month,city.cash);
    lumen_text(28,119,330,32,summary,PAINT_BODY,-1,1);
    snprintf(summary,sizeof(summary),word("%d / %d Einwohner","%d / %d residents","%d / %d habitants"),t.residents,GOAL);
    lumen_text(28,147,310,27,summary,PAINT_SECONDARY,-1,1);
    /* A real population-to-goal meter; the number remains readable in low contrast. */
    box(28,176,310,4,210,-1);
    int progress=t.residents>GOAL ? GOAL : t.residents;
    if(progress>0)box(28,176,310*progress/GOAL,4,0,-1);
    lumen_button_action("advance",371,127,201,45,word("Nächster Monat","Next month","Mois suivant"),1);
    int bottom=MAP_TOP+CELL_H*SIDE;
    for(int i=0;i<=SIDE;i++) {
        int x=MAP_LEFT+i*CELL_W,y=MAP_TOP+i*CELL_H;
        line(x,MAP_TOP,x,bottom,i==0 || i==SIDE ? 2 : 1,160);
        line(MAP_LEFT,y,MAP_LEFT+CELL_W*SIDE,y,i==0 || i==SIDE ? 2 : 1,160);
    }
    for(int i=0;i<CELLS;i++) {
        int x=MAP_LEFT+(i%SIDE)*CELL_W,y=MAP_TOP+(i/SIDE)*CELL_H;
        draw_tile(i,x,y,served[i],city.tile[i]);
        /* Empty cells and map pieces share the same generous tap target. */
        lumen_index_action("cell",i,x+1,y+1,CELL_W-2,CELL_H-2);
    }
    draw_gate();
    for(int i=0;i<5;i++) {
        static const int ids[]={ROAD,HOME,SHOP,PARK,REMOVE};
        int type=ids[i],x=28+i*110;
        char id[16];
        snprintf(id,sizeof(id),"tool:%d",i);
        lumen_button_action(id,x,710,104,46,label(type),tool==type);
    }
    const char *status=hint;
    switch(notice) {
    case NOTE_OCCUPIED:
        if(inspected>=0 && inspected<CELLS) {
            const int type=city.tile[inspected];
            const char *service=served[inspected] ? word("Verbunden","Connected","Relié") :
                word("Straße zum Tor fehlt","Needs a road to the gate","Route vers la porte requise");
            if(type==HOME)
                snprintf(hint,sizeof(hint),word("Haus · %u/8 Einwohner · %s","Home · %u/8 residents · %s","Maison · %u/8 habitants · %s"),(unsigned)city.people[inspected],service);
            else snprintf(hint,sizeof(hint),"%s · %s",label(type),service);
        } else status=word("Feld schon bebaut.","Tile already built.","Cette case est occupée.");
        break;
    case NOTE_UNDO:status=word("Letzten Bau rückgängig gemacht.","Last build undone.","Dernière construction annulée.");break;
    case NOTE_CONNECTION:status=word("Hier fehlt eine Straße zum Stadttor.","Connect this tile to the city gate.","Reliez cette case à la porte de la ville.");break;
    case NOTE_FUNDS:status=word("Nicht genug Geld.","Not enough funds.","Fonds insuffisants.");break;
    case NOTE_PROTECTED:status=word("Das Stadttor bleibt bestehen.","The city gate cannot be removed.","La porte ne peut pas être retirée.");break;
    case NOTE_ADVANCED:
        if(t.residents>=GOAL)status=word("Stadtziel erreicht! Baue gerne weiter.","Town goal reached! Keep building if you like.","Objectif atteint ! Vous pouvez continuer.");
        else snprintf(hint,sizeof(hint),word("Monatsbilanz: %+d","Monthly balance: %+d","Bilan du mois : %+d"),last_balance);
        break;
    default:
        if(tool==REMOVE)status=word("Tippe ein Feld an, um es zu räumen.","Tap a tile to clear it.","Touchez une case pour la dégager.");
        else if(city.month==1 && t.roads==3 && tool==ROAD)
            snprintf(hint,sizeof(hint),word("Straße: %d · Vom Tor aus weiterbauen","Road: %d · Build from the gate","Route : %d · Construisez depuis la porte"),prices[tool]);
        else snprintf(hint,sizeof(hint),word("Baukosten: %d pro Feld","Build cost: %d per tile","Coût : %d par case"),prices[tool]);
        break;
    }
    ui_paint_text(28,761,544,29,status,PAINT_SECONDARY);
}
static int input(const Input *in) {
    char id[64];
    if(in->kind==INPUT_BACK && reset_open){reset_open=lumen_back=0;return 1;}
    if(!lumen_action(in,id,"clicked"))return 0;
    if(reset_open) {
        if(!strcmp(id,"cancel"))reset_open=lumen_back=0;
        else if(!strcmp(id,"confirm")){new_city();reset_open=lumen_back=0;}
        return 1;
    }
    if(!strcmp(id,"help"))help();
    else if(!strcmp(id,"restart"))reset_open=lumen_back=1;
    else if(!strcmp(id,"advance"))advance();
    else if(!strcmp(id,"undo-build"))undo_build();
    else {
        int item=lumen_action_index(id,"tool",5);
        if(item>=0) {
            static const int ids[]={ROAD,HOME,SHOP,PARK,REMOVE};
            tool=ids[item];
            notice=NOTE_NONE;
        } else {
            int cell=lumen_action_index(id,"cell",CELLS);
            if(cell>=0)place(cell);
        }
    }
    return 1;
}
static void save(void) {
    if(dirty && lumen_state_queue("city-v1.bin",&city,sizeof(city)))dirty=0;
}
int main(void) {
    if(lumen_state_register("city-v1.bin",0,&city,sizeof(city))!=1 || !valid_city(&city))new_city();
    lumen_run(draw,input,save);
    return 0;
}
