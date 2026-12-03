#include "lumen_app.h"
#include "lumen_geometry.h"

enum {BOOK,CONTENTS,SETTINGS,CONTEXT,SELECTION};
static int context_action=100,mention_state,wiki_state,mention_index,mention_count,selection_top,selection_bottom;
static char selected_text[2048];
static char context_term[129],wiki_title[180],wiki_extract[2600];
static struct {char quote[1440];int offset,length;} mentions[24];
static int private_preferences=1,preferences_loaded;
static int book_minutes,chapter_minutes;
static int view,chrome,page,total,preferences[10],settings_page,category,list_page,count,confirm=-1;
static char title[384],labels[8][768];
static int positions[8];
static const char *word(const char *de,const char *en,const char *fr) {
    return lumen_language==1 ? en : lumen_language==2 ? fr : de;
}
static void request(const char *operation,const char *data,int action) {
    lumen_service("document",operation,data,action);
}
static void state(void){request("state","",1);}
static void contents(void) {
    char value[32];snprintf(value,sizeof(value),"%d %d",category,list_page);
    request("contents",value,2);
}
static void number(const char *operation,int value,int action) {
    char data[24];snprintf(data,sizeof(data),"%d",value);request(operation,data,action);
}
static int valid_preferences(const int values[3]) {
    return values[0]>=0 && values[0]<=1 && values[1]>=0 && values[1]<=1 &&
           values[2]>=0 && values[2]<=7;
}
static void setting(int id,int value) {
    if(private_preferences && id>=7 && id<=9) {
        int values[3];
        memcpy(values,preferences+7,sizeof(values));
        values[id-7]=value;
        if(valid_preferences(values) && app_state_save("reader-controls",values,sizeof(values))) {
            memcpy(preferences+7,values,sizeof(values));
            preferences_loaded=1;
        }
        return;
    }
    char data[32];snprintf(data,sizeof(data),"%d %d",id,value);request("setting",data,1);
}
static void import_controls(void) {
    if(!valid_preferences(preferences+7)) {
        preferences[7]=1;preferences[8]=0;preferences[9]=0;
    }
    if(preferences[9]!=5) {
        char text[32];size_t length;
        if(lumen_legacy_read("reader-progress15.txt",text,sizeof(text)-1,&length)) {
            text[length]=0;
            char *end;
            long value=strtol(text,&end,10);
            if(end!=text && value>=0 && value<=7)preferences[9]=(int)value;
        }
    }
    preferences_loaded=1;
}
static void show(int next) {
    view=next;lumen_back=view!=BOOK;
    if(view==CONTENTS){list_page=0;contents();}
    else state();
}
static const char *setting_label(int i) {
    static const char *names[][3]={
      {"Schriftfamilie","Typeface","Police"},{"Schriftgröße","Font size","Taille du texte"},
      {"Zeilenabstand","Line spacing","Interligne"},{"Seitenrand","Margins","Marges"},
      {"Ausrichtung","Alignment","Alignement"},{"Absatzabstand","Paragraph spacing","Espacement des paragraphes"},
      {"Zeichenabstand","Letter spacing","Espacement des lettres"},{"Wischen zum Blättern","Swipe to turn pages","Balayer pour tourner"},
      {"Tippzonen","Tap zones","Zones tactiles"},{"Lesefortschritt","Progress indicator","Progression"}};
    return word(names[i][0],names[i][1],names[i][2]);
}
static const char **choices(int id,int *count) {
    static const char *fonts[]={"Charis","Sans Serif","Monospace","Times","Noto Serif"};
    static const char *values[19];
    static char sizes[19][4];
    if(id==0){*count=5;return fonts;}
    if(id==1){
        *count=19;
        for(int i=0;i<19;i++){snprintf(sizes[i],sizeof(sizes[i]),"%d",i+16);values[i]=sizes[i];}
    }
    else if(id==4) {
        *count=2;values[0]=word("Linksbündig","Left aligned","Aligné à gauche");
        values[1]=word("Blocksatz","Justified","Justifié");
    } else if(id==8) {
        *count=2;values[0]=word("Links / rechts","Left / right","Gauche / droite");
        values[1]=word("Mehr Platz vorwärts","More room forward","Plus d’espace pour avancer");
    } else if(id==9) {
        *count=8;
        values[0]=word("Standard","Default","Par défaut");values[1]=word("Seitenpfeile","Page arrows","Flèches");
        values[2]=word("Prozent","Percentage","Pourcentage");values[3]=word("Seitenzahl","Page number","Numéro de page");
        values[4]=word("Restzeit im Buch","Time left in book","Temps restant dans le livre");values[5]=word("Keine Anzeige","Hidden","Masqué");
        values[6]=word("Fortschrittsbalken","Progress bar","Barre de progression");
        values[7]=word("Restzeit im Kapitel","Time left in chapter","Temps restant dans le chapitre");
    } else return NULL;
    return values;
}
static void draw_settings(void) {
    ui_paint_heading(word("Lesen","Reading","Lecture"),0);
    lumen_text(30,113,540,35,settings_page ? word("Abstände & Gesten","Spacing and gestures","Espacement et gestes") :
        word("Schrift & Satz","Typography","Typographie"),PAINT_SECONDARY,-1,1);
    for(int row=0;row<8 && settings_page*8+row<10;row++) {
        int id=settings_page*8+row,y=155+row*68,n=0;
        const char **options=choices(id,&n);
        char key[16];snprintf(key,sizeof(key),"setting-%d",id);
        if(options) {
            int selected=preferences[id]-(id==1 ? 16 : 0);
            lumen_select_action(key,y,setting_label(id),options[selected>=0 && selected<n ? selected : 0]);
        } else {
            lumen_text(30,y,351,48,setting_label(id),PAINT_BODY,0,1);
            if(id==7) {
                lumen_toggle(492,y+6,preferences[id]);lumen_custom_action(key,470,y,102,48);
            }
            else {
                char value[16];
                if(id==2)snprintf(value,sizeof(value),"%.2f",preferences[id]/100.0);
                else snprintf(value,sizeof(value),"%d",preferences[id]);
                snprintf(key,sizeof(key),"decrease-%d",id);lumen_button_action(key,394,y,48,44,"−",0);
                snprintf(key,sizeof(key),"increase-%d",id);lumen_button_action(key,524,y,48,44,"+",0);
                ui_paint_text(443,y,81,44,value,PAINT_BODY);
            }
        }
        lumen_list_divider(28,y+58,572);
    }
    lumen_pager(745,settings_page,2);
}
static void context_open(const char *text,int lookup) {
    size_t used=strcspn(text,"\n\r");
    if(used>sizeof(context_term)-1)used=sizeof(context_term)-1;
    while(used && ((unsigned char)text[used]&0xc0)==0x80)used--;
    snprintf(context_term,sizeof(context_term),"%.*s",(int)used,text);
    size_t size=strlen(context_term);
    while(size && strchr(".,;:!? ",context_term[size-1]))context_term[--size]=0;
    if(!size)return;
    context_action=context_action>=99000 ? 100 : context_action+2;
    mention_state=1;wiki_state=mention_index=mention_count=0;
    wiki_title[0]=wiki_extract[0]=0;
    view=CONTEXT;lumen_back=1;
    request("mentions",context_term,context_action);
    if(lookup) {
        wiki_state=1;
        lumen_app_service("lumen.wikipedia","summary",context_term,context_action+1);
    }
}
static void context_draw(void) {
    lumen_document_page(0);
    ui_paint_surface(20,124,560,616,16,255,105);
    lumen_text(40,165,470,50,context_term,PAINT_HEADING,0,1);
    lumen_icon_action("context-close",515,159,IC_CLOSE);
    lumen_list_divider(40,222,560);
    char label[96];
    snprintf(label,sizeof(label),"%s",word("Erwähnungen","Mentions","Mentions"));
    lumen_text(40,235,520,31,label,PAINT_SECONDARY,-1,1);
    if(mention_state==2) {
        lumen_excerpt(40,273,515,222,mentions[mention_index].quote,10,
                      mentions[mention_index].offset,mentions[mention_index].length);
        lumen_pager(498,mention_index,mention_count);
    } else lumen_wrapped(40,273,515,95,mention_state==1 ?
        word("Buch wird durchsucht …","Searching the book…","Recherche dans le livre…") :
        word("Keine passende Textstelle gefunden.","No matching passage found.","Aucun passage correspondant."),
        PAINT_BODY,3);
    lumen_list_divider(40,547,560);
    lumen_text(40,558,520,29,"Wikipedia",PAINT_SECONDARY,-1,1);
    if(wiki_state==2) {
        lumen_text(40,583,520,35,wiki_title,PAINT_HEADING,0,1);
        lumen_wrapped(40,620,515,82,wiki_extract,PAINT_BODY,3);
        lumen_text(40,708,520,22,"Wikipedia · CC BY-SA",PAINT_SECONDARY,-1,1);
    } else if(wiki_state==1)lumen_wrapped(40,603,515,92,
        word("Artikel wird geladen …","Looking up the article…","Recherche de l’article…"),PAINT_BODY,3);
    else {
        if(wiki_state==3)lumen_text(40,596,520,32,word("Kein Artikel verfügbar.",
            "No article available.","Aucun article disponible."),PAINT_SECONDARY,-1,1);
        lumen_button_action("context-wiki",40,636,250,48,word("Artikel suchen","Look up article",
            "Rechercher l’article"),0);
    }
}
static void selection_draw(void) {
    lumen_document_page(0);
    int y=lumen_popup_y(selection_top,selection_bottom,60,790,161);
    ui_paint_surface(20,y,560,161,14,255,100);
    lumen_text(36,y+5,490,39,selected_text,PAINT_SECONDARY,-1,1);
    lumen_icon_action("selection-close",525,y+1,IC_CLOSE);
    lumen_button_action("selection-copy",35,y+49,255,45,word("Kopieren","Copy","Copier"),0);
    lumen_button_action("selection-context",310,y+49,255,45,word("Kontext + Wiki","Context + Wiki","Contexte + Wiki"),0);
    lumen_button_action("selection-dictionary",35,y+103,255,45,word("Wörterbuch","Dictionary","Dictionnaire"),0);
    lumen_button_action("selection-mark",310,y+103,255,45,word("Markieren","Highlight","Surligner"),0);
}
static void selection_close(void) {
    view=BOOK;chrome=lumen_back=0;
    request("selection_clear","",0);
}
static int selection_action(const char *id) {
    if(!strcmp(id,"selection-context")) {
        selection_close();
        context_open(selected_text,1);
    } else if(!strcmp(id,"selection-dictionary")) {
        selection_close();
        lumen_service("dictionary","lookup",selected_text,6);
    } else if(!strcmp(id,"selection-copy")) {
        view=BOOK;chrome=lumen_back=0;
        request("selection_copy","",4);
    } else if(!strcmp(id,"selection-mark")) {
        view=BOOK;chrome=lumen_back=0;
        request("selection_mark","",5);
    } else if(!strcmp(id,"selection-close"))selection_close();
    else return 0;
    return 1;
}
static void draw(void) {
    if(view==CONTEXT){context_draw();return;}
    if(view==SELECTION){lumen_fullscreen=1;selection_draw();return;}
    lumen_fullscreen=view==BOOK && !chrome && total>0;
    if(view==SETTINGS){draw_settings();return;}
    if(view==CONTENTS) {
        ui_paint_heading(word("Inhalt","Contents","Sommaire"),1);
        if(confirm<0)lumen_icon_action("bookmark",528,74,IC_PIN);
        const char *tabs[]={word("Kapitel","Chapters","Chapitres"),word("Lesezeichen","Bookmarks","Signets"),
            word("Markierungen","Highlights","Surlignages")};
        if(confirm<0)lumen_segments("contents",28,145,544,48,tabs,3,category);
        for(int row=0;row<8 && list_page*8+row<count;row++) {
            int y=215+row*55;
            if(confirm>=0)continue;
            char id[16];
            if(category==2) {
                snprintf(id,sizeof(id),"delete-%d",row);
                lumen_icon_action(id,522,y+6,IC_TRASH);
            }
            snprintf(id,sizeof(id),"entry-%d",row);
            lumen_compact_list_action(id,y,55,labels[row],category==2 ? -1 : IC_NEXT);
        }
        if(!count)ui_paint_text(28,264,544,70,word("Noch keine Einträge.","No entries yet.","Aucune entrée."),PAINT_BODY);
        lumen_pager(745,list_page,(count+7)/8);
        if(confirm>=0) {
            ui_paint_surface(24,275,552,220,16,255,100);
            ui_paint_text(35,295,530,85,word("Markierung löschen?","Delete highlight?","Supprimer le surlignage ?"),PAINT_HEADING);
            lumen_button_action("cancel",38,412,250,52,word("Abbrechen","Cancel","Annuler"),0);
            lumen_button_action("remove",312,412,250,52,word("Löschen","Delete","Supprimer"),1);
        }
        return;
    }
    if(!lumen_ready)return;
    if(!total) {
        ui_paint_heading(word("Lesen","Reader","Lecture"),0);
        lumen_button_action("resume",28,298,544,54,word("Weiterlesen","Continue reading","Reprendre la lecture"),1);
        lumen_button_action("library",28,369,544,54,word("Bibliothek","Library","Bibliothèque"),0);
        return;
    }
    lumen_document_page(chrome);
    if(chrome) {

        lumen_text(28,70,407,49,title,PAINT_HEADING,0,1);
        lumen_icon_action("contents",468,74,IC_CONTENTS);
        lumen_icon_action("settings",528,74,IC_SETTINGS);
        if(page>0)lumen_custom_action("previous",0,167,122,455);
        lumen_custom_action("return-page",128,163,344,459);
        if(page+1<total)lumen_custom_action("next",478,167,122,455);
        lumen_list_divider(28,647,572);
        char location[40],last[20];
        snprintf(location,sizeof(location),"%d / %d",page+1,total);
        snprintf(last,sizeof(last),"%d",total);
        lumen_slider_full("book-position",28,650,544,46,1,total>1 ? total : 2,1,page+1,total>1);
        lumen_text(32,695,70,30,"1",PAINT_SECONDARY,-1,1);
        lumen_text_right(503,695,65,30,last,PAINT_SECONDARY);
        lumen_button_action("jump",224,699,152,45,location,0);
        return;
    }
    int mode=preferences[9];char indicator[80];
    if(mode==1)lumen_pager(746,page,total);
    else if(mode!=5) {
        if(mode==2)snprintf(indicator,sizeof(indicator),"%d%%",total>1 ? page*100/(total-1) : 100);
        else if(mode==4 || mode==7)
            snprintf(indicator,sizeof(indicator),"~ %d min · %s",mode==4 ? book_minutes : chapter_minutes,
                     mode==4 ? word("Buch","book","livre") : word("Kapitel","chapter","chapitre"));
        else snprintf(indicator,sizeof(indicator),"%d / %d",page+1,total);
        if(mode!=6)lumen_text(mode==3 ? 392 : 180,746,mode==3 ? 180 : 240,35,indicator,PAINT_SECONDARY,mode==3 ? 130 : 0,0);
        if(mode==0 || mode==6) {
            ui_paint_line(28,787,571,787,3,204);
            ui_paint_line(28,787,28+543*(page+1)/total,787,3,0);
        }
    }
}
static int index_for(const char *id,const char *prefix) {
    size_t n=strlen(prefix);
    return !strncmp(id,prefix,n) && strlen(id)==n+1 && id[n]>='0' && id[n]<='9' ? id[n]-'0' : -1;
}
static int activate(const char *id) {
    if(view==CONTEXT) {
        if(!strcmp(id,"context-close"))show(BOOK);
        else if(!strcmp(id,"context-wiki") && wiki_state!=1) {
            wiki_state=1;
            lumen_app_service("lumen.wikipedia","summary",context_term,context_action+1);
        }
        return 1;
    }
    if(view==SETTINGS) {
        int index=index_for(id,"setting-");
        if(index>=0) {
            int count=0;const char **options=choices(index,&count);
            if(index==0)lumen_select_reader_fonts(options,count,preferences[0],10,id);
            else if(options)lumen_select_anchored(options,count,preferences[index]-(index==1 ? 16 : 0),10+index,id);
            else if(index==7)setting(index,!preferences[index]);
        } else {
            static const int step[]={0,2,5,3,0,4,2},low[]={0,16,110,0,0,0,0},
                high[]={0,34,190,30,0,24,20};
            int increase=index_for(id,"increase-"),decrease=index_for(id,"decrease-");
            int index=increase>=0 ? increase : decrease;
            if(index>=0 && index<7 && step[index]) {
                int value=preferences[index]+step[index]*(increase>=0 ? 1 : -1);
                if(value<low[index])value=low[index];
                if(value>high[index])value=high[index];
                setting(index,value);
            }
        }
    } else if(view==CONTENTS) {
        if(confirm>=0) {
            if(!strcmp(id,"remove"))number("remove_annotation",confirm,3);
            if(!strcmp(id,"remove") || !strcmp(id,"cancel"))confirm=-1;
        } else if(!strcmp(id,"bookmark"))request("bookmark","",3);
        else {
            int row=index_for(id,"entry-"),remove=index_for(id,"delete-");
            if(category==2 && remove>=0 && remove<8 && list_page*8+remove<count)confirm=positions[remove];
            else if(row>=0 && row<8 && list_page*8+row<count) {
                view=BOOK;chrome=lumen_back=0;
                if(category==0)number("chapter",list_page*8+row,1);
                else number(category==2 ? "annotation" : "goto",positions[row],1);
            }
        }
    } else if(!total) {
        if(!strcmp(id,"resume"))request("resume_book","",1);
        else if(!strcmp(id,"library")) {
            if(private_preferences)lumen_open_provider("books");
            else lumen_open("lumen.library");
        }
    } else if(chrome) {
        if(!strcmp(id,"settings")){settings_page=0;show(SETTINGS);}
        else if(!strcmp(id,"contents"))show(CONTENTS);
        else if(!strcmp(id,"previous") && page>0)number("goto",page-1,1);
        else if(!strcmp(id,"next") && page+1<total)number("goto",page+1,1);
        else if(!strcmp(id,"return-page"))chrome=0;
        else if(!strcmp(id,"jump")){
            char value[24];snprintf(value,sizeof(value),"%d",page+1);
            lumen_request("input",word("Seite","Page","Page"),value,90);
        }
    }
    return 1;
}
static int input(const Input *in) {
    if(in->kind==INPUT_OPEN) {
        if(lumen_number("api"))private_preferences=!!lumen_number("reader_preferences");
        int values[3];
        if(private_preferences && app_state_load("reader-controls",values,sizeof(values)) && valid_preferences(values)) {
            memcpy(preferences+7,values,sizeof(values));
            preferences_loaded=1;
        }
        lumen_ready=0;state();return 1;
    }
    if(in->kind==INPUT_RESUME || in->kind==INPUT_REFRESH){if(view==CONTENTS)contents();else state();return 1;}
    if(in->kind==INPUT_INTENT) {
        char operation[32];
        if(lumen_string("operation",operation,sizeof(operation)) &&
           (!strcmp(operation,"document-selection") || !strcmp(operation,"selection-context"))) {
            if(!lumen_string("text",selected_text,sizeof(selected_text)) || !*selected_text)return 1;
            if(!strcmp(operation,"selection-context"))context_open(selected_text,lumen_number("lookup"));
            else {selection_top=lumen_number("top");selection_bottom=lumen_number("bottom");view=SELECTION;lumen_back=1;}
            return 1;
        }
        view=BOOK;chrome=0;lumen_back=0;lumen_ready=0;state();return 1;
    }
    if(in->kind==INPUT_BACK && view==SELECTION){selection_close();return 1;}
    if(in->kind==INPUT_BACK && view!=BOOK){if(confirm>=0)confirm=-1;else show(BOOK);return 1;}
    if(in->kind==INPUT_PAGE) {
        if(view==CONTEXT) {
            if(in->x>=0 && in->x<mention_count)mention_index=in->x;
            return 1;
        }
        if(view==SELECTION)return 1;
        if(view==SETTINGS)settings_page=in->x;
        else if(view==CONTENTS){list_page=in->x;contents();}
        else if(total)number("goto",in->x,1);
        return 1;
    }
    if(in->kind==INPUT_SELECT && view==SETTINGS && in->x>=10 && in->x<20 && in->y>=0)
        setting(in->x-10,in->y+(in->x==11 ? 16 : 0));
    if(in->kind==INPUT_TEXT && in->x==90 && view==BOOK && chrome) {
        char value[24],*end;
        if(lumen_string("text",value,sizeof(value))) {
            long target=strtol(value,&end,10);
            if(!*end && target>=1 && target<=total)number("goto",(int)target-1,1);
        }
        return 1;
    }
    if(in->kind==INPUT_SERVICE) {
        if(in->x==0)return 1;
        if(in->x==4 || in->x==5) {
            const char *message=!in->y ? word("Aktion fehlgeschlagen.","Action failed.","Échec de l’action.") :
                in->x==4 ? word("Kopiert.","Copied.","Copié.") :
                            word("Markierung gespeichert.","Highlight saved.","Surlignage enregistré.");
            lumen_request("notify","",message,0);
            return 1;
        }
        if(in->x==6) {
            char definition[2048];
            const char *message=in->y && lumen_string("definition",definition,sizeof(definition)) ? definition :
                word("Kein Eintrag im Offline-Wörterbuch.","No entry in the offline dictionary.","Aucune entrée dans le dictionnaire hors ligne.");
            lumen_request("notify","",message,0);
            return 1;
        }

        if(in->x>=100) {
            if(view!=CONTEXT)return 1;
            if(in->x==context_action) {
                mention_count=lumen_number("mention_count");
                if(!in->y || mention_count<1 || mention_count>(int)(sizeof(mentions)/sizeof(*mentions)))mention_count=0;
                for(int i=0;i<mention_count;i++) {
                    char key[20];
                    snprintf(key,sizeof(key),"quote%d",i);
                    if(!wire_bounded_string(key,mentions[i].quote,sizeof(mentions[i].quote))){mention_count=i;break;}
                    snprintf(key,sizeof(key),"offset%d",i);mentions[i].offset=lumen_number(key);
                    snprintf(key,sizeof(key),"length%d",i);mentions[i].length=lumen_number(key);
                }
                mention_state=mention_count ? 2 : 3;
            } else if(in->x==context_action+1) {
                char data[2850];
                wiki_state=3;
                if(in->y && wire_bounded_string("data",data,sizeof(data))) {
                    char *split=strchr(data,'\n');
                    if(split) {
                        *split++=0;
                        snprintf(wiki_title,sizeof(wiki_title),"%s",data);
                        snprintf(wiki_extract,sizeof(wiki_extract),"%s",split);
                        wiki_state=2;
                    }
                }
            }
            return 1;
        }
        if(in->x==1)lumen_ready=1;
        if(in->y) {
            page=lumen_number("page");total=lumen_number("total");
            book_minutes=lumen_number("book_minutes");chapter_minutes=lumen_number("chapter_minutes");
            lumen_string("title",title,sizeof(title));
            int fields=private_preferences && preferences_loaded ? 7 : 10;
            for(int i=0;i<fields;i++){char key[24];snprintf(key,sizeof(key),"setting%d",i);preferences[i]=lumen_number(key);}
            if(private_preferences && !preferences_loaded)import_controls();
            if(in->x==2) {
                count=lumen_number("count");list_page=lumen_number("list_page");
                for(int i=0;i<8;i++){
                    char key[24];snprintf(key,sizeof(key),"label%d",i);lumen_string(key,labels[i],sizeof(labels[i]));
                    snprintf(key,sizeof(key),"position%d",i);positions[i]=lumen_number(key);
                }
            } else if(in->x==3 && view==CONTENTS)contents();
        }
        return 1;
    }
    if(in->kind==INPUT_COMPONENT) {
        char id[24],gesture[24],value[8];
        if(!lumen_string("id",id,sizeof(id)) || !lumen_string("gesture",gesture,sizeof(gesture)))return 0;
        if(view==BOOK && chrome && !strcmp(id,"book-position") && !strcmp(gesture,"selected") &&
           lumen_string("text",value,sizeof(value))) {
            char *end;long target=strtol(value,&end,10);
            if(!*end && target>=1 && target<=total)number("goto",(int)target-1,1);
            return 1;
        }
        if(!strcmp(gesture,"clicked"))return view==SELECTION ? selection_action(id) : activate(id);
        if(view==CONTENTS && confirm<0 && !strcmp(id,"contents") && !strcmp(gesture,"selected") &&
           lumen_string("text",value,sizeof(value)) && strlen(value)==1 && value[0]>='0' && value[0]<='2') {
            category=value[0]-'0';list_page=0;contents();
        }
        return 1;
    }
    if((in->kind==INPUT_TAP || in->kind==INPUT_SWIPE) && view==SELECTION){selection_close();return 1;}
    if(in->kind==INPUT_SWIPE && view==BOOK && !chrome && total && preferences[7]){
        number("turn",in->dx<0 ? 1 : -1,1);return 1;
    }
    if(in->kind!=INPUT_TAP || view!=BOOK || !total)return 0;
    if(chrome)chrome=0;
    else if(in->y<78 || in->y>=722)chrome=1;
    else {
        char tap[48];snprintf(tap,sizeof(tap),"%d %d %d",in->x,in->y,
                             in->x<(preferences[8] ? 80 : 200) ? -1 : 1);
        request("tap",tap,1);
    }
    return 1;
}
int main(void){lumen_run(draw,input,NULL);return 0;}
