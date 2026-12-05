#include "lumen_app.h"
#include "lumen_geometry.h"
#include "lumen_reader_styles.h"

enum {BOOK,CONTENTS,SETTINGS,CONTEXT,SEARCH};
static int context_action=100,mention_state,wiki_state,mention_index,mention_count;
static char context_term[129],wiki_title[180],wiki_extract[2600];
static struct {char quote[1440],chapter[384];int offset,length,page;} mentions[24];
static int flip_page=-1,flip_match,search_complete;
static char search_query[129];
static int private_preferences=1,preferences_loaded;
static int book_minutes,chapter_minutes;
static int view,chrome,page,total,preferences[READER_STYLE_FIELDS],reflowable=1,category,list_page,count,confirm=-1;
enum { PRESET_LIMIT=12, PRESET_NAME=49, PRESET_SELECT=22, PRESET_DELETE=23, PRESET_SAVE=92, PRESET_APPLY=8 };
enum { GENERAL, PRESETS, ADVANCED };
static int settings_tab,book_default,profile_pending,requested_style,preferred_style=-1,remove_style=-1;
static int footer_flags=-1,legacy_clock,legacy_footer_explicit,host_footer_reserve=-1;
static int footer_mask(void);
static const char *const footer_ids[]={"footer-pages","footer-bar","footer-percent",
    "footer-chapter","footer-book","footer-arrows","footer-clock"};
static struct SavedStyles {
    unsigned count;
    struct NamedStyle {char name[PRESET_NAME];int values[READER_STYLE_FIELDS];} items[PRESET_LIMIT];
} saved_styles;
static char title[384],labels[8][768];
static int positions[8];
static const char *word(const char *de,const char *en,const char *fr) {
    return lumen_language==1 ? en : lumen_language==2 ? fr : de;
}
static void request(const char *operation,const char *data,int action) {
    lumen_service("document",operation,data,action);
}
static void state(void) {
    char reserve[16]="";
    if(host_footer_reserve>=0) {
        int wanted=reader_footer_reserve(footer_mask());
        if(wanted!=host_footer_reserve)lumen_ready=0;
        snprintf(reserve,sizeof(reserve),"%d",wanted);
    }
    request("state",reserve,1);
}
static void contents(void) {
    char value[32];snprintf(value,sizeof(value),"%d %d",category,list_page);
    request("contents",value,2);
}
static void number(const char *operation,int value,int action) {
    char data[24];snprintf(data,sizeof(data),"%d",value);request(operation,data,action);
}
static int valid_preferences(const int values[3]) {
    return values[0]>=0 && values[0]<=1 && values[1]>=0 && values[1]<READER_TAP_COUNT &&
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
    /* Only the modern host marks the new default. Untouched legacy host
       option zero was indistinguishable from an explicit zero; an actual
       app-owned reader-controls choice, including zero, is never migrated. */
    if(preferences[8]==0 && lumen_number("tap_default")==READER_TAP_EQUAL)
        preferences[8]=READER_TAP_EQUAL;
    if(!valid_preferences(preferences+7)) {
        preferences[7]=1;preferences[8]=READER_TAP_EQUAL;preferences[9]=0;
    }
    if(preferences[9]!=5) {
        char text[32];size_t length;
        if(lumen_legacy_read("reader-progress15.txt",text,sizeof(text)-1,&length)) {
            text[length]=0;
            char *end;
            long value=strtol(text,&end,10);
            if(end!=text && value>=0 && value<=7) {
                preferences[9]=(int)value;
                legacy_footer_explicit=1;
            }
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
      {"Tippzonen","Tap zones","Zones tactiles"},{"Lesefortschritt","Progress indicator","Progression"},
      {"Erstzeileneinzug","First-line indent","Retrait de première ligne"}};
    return word(names[i][0],names[i][1],names[i][2]);
}
/* Keep the service sentinel and the persisted pixel values distinct. */
static const int paragraph_sizes[]={24,36,48};
static const int margin_sizes[]={0,6,12,24};
static const int leading_sizes[]={120,145,170};
static const char *style_name(int profile) {
    switch(profile) {
    case 0:return word("Wie im Buch","Book Default","Selon le livre");
    case 1:return word("Ausgewogen","Balanced","Équilibré");
    case 2:return word("Klassisch","Classic","Classique");
    case 3:return word("Modern","Modern","Moderne");
    case 4:return word("Kompakt","Compact","Compact");
    case 5:return word("Groß & luftig","Large & Airy","Grand et aéré");
    default:return saved_styles.items[profile-READER_STYLE_COUNT].name;
    }
}
static const int *style_values(int profile) {
    if(profile<0 || profile>=READER_STYLE_COUNT+(int)saved_styles.count)return NULL;
    return profile<READER_STYLE_COUNT ? lumen_reader_styles[profile] :
        saved_styles.items[profile-READER_STYLE_COUNT].values;
}
static void style_encode(const int *v,char data[64]) {
    snprintf(data,64,"%d %d %d %d %d %d %d %d %d %d %d",
        v[0],v[1],v[2],v[3],v[4],v[5],v[6],v[7],v[8],v[9],v[10]);
}
static int active_style(int profile) {
    if(book_default)return profile==READER_STYLE_BOOK;
    const int *v=style_values(profile);
    /* General controls can change without turning a matching style into Custom. */
    return profile!=READER_STYLE_BOOK && v && !memcmp(v,preferences,7*sizeof(*v)) &&
           v[10]==preferences[10];
}
static int current_style(void) {
    if(book_default)return READER_STYLE_BOOK;
    if(active_style(preferred_style))return preferred_style;
    for(int i=1;i<READER_STYLE_COUNT;i++)
        if(active_style(i))return i;
    for(int i=0;i<(int)saved_styles.count;i++)
        if(active_style(READER_STYLE_COUNT+i))return READER_STYLE_COUNT+i;
    return -1;
}
static void remember_style(int index) {
    preferred_style=index;
    app_state_save("reader-active-style-v1",&preferred_style,sizeof(preferred_style));
}
static void draw_tap_map(int x,int y) {
    int w=READER_MAP_W,h=READER_MAP_H;
    ReaderTapLayout layout=reader_tap_layout(preferences[8]);
    int top=h*READER_ZONE_TOP/800,bottom=h*READER_ZONE_BOTTOM/800;
    int left=w*layout.left/600,right=w*layout.right/600;
    const char *tools=word("Menü","Tools","Outils");
    lumen_cmd("reader_tap_map",x,y,w,h);
    printf(",\"layout\":%d}",preferences[8]);
    lumen_text(x+16,y,w-32,top,tools,PAINT_BODY,0,0);
    lumen_text(x+16,y+bottom,w-32,h-bottom,tools,PAINT_BODY,0,0);
    int middle=y+(top+bottom)/2-18;
    lumen_text(x+left/2-21,middle,42,36,layout.mirrored ? "→" : "←",PAINT_BODY,0,0);
    lumen_text(x+(right+w)/2-21,middle,42,36,layout.mirrored ? "←" : "→",PAINT_BODY,0,0);
    if(right>left)lumen_text(x+left-8,middle,right-left+16,36,tools,PAINT_BODY,0,0);
}
static int footer_mask(void) {
    if(footer_flags>=0)return footer_flags;
    static const int modes[]={(1<<FOOTER_PAGES)|(1<<FOOTER_BAR),
        (1<<FOOTER_PAGES)|(1<<FOOTER_ARROWS),1<<FOOTER_PERCENT,1<<FOOTER_PAGES,
        1<<FOOTER_BOOK,0,1<<FOOTER_BAR,1<<FOOTER_CHAPTER};
    int old=preferences[9];
    int fallback=(1<<FOOTER_BAR)|(1<<FOOTER_CHAPTER);
    if(old>=0 && old<8 && (old!=0 || legacy_footer_explicit))fallback=modes[old];
    return fallback | (legacy_clock ? 1<<FOOTER_CLOCK : 0);
}
static int footer_index(const char *id) {
    for(int i=0;i<FOOTER_COUNT;i++)if(!strcmp(footer_ids[i],id))return i;
    return -1;
}
static void set_footer(int index,int enabled) {
    if(index<0 || index>=FOOTER_COUNT || (enabled!=0 && enabled!=1))return;
    int mask=footer_mask(), bit=1<<index;
    int value=enabled ? mask|bit : mask&~bit;
    if(app_state_save("reader-footer-v1",&value,sizeof(value)))footer_flags=value;
}
static void footer_join(char *s,size_t size,const char *piece) {
    size_t n=strlen(s);
    if(*piece && n<size)snprintf(s+n,size-n,"%s%s",n ? "  ·  " : "",piece);
}
static void footer_time(char *out,size_t cap,int left,int chapter,int compact) {
    const char *format;
    if(compact)
        format=chapter ? word("Kapitel: %d Min.","Chapter: %d min","Chapitre : %d min") :
            word("Buch: %d Min.","Book: %d min","Livre : %d min");
    else if(left<=0)format=chapter ? word("Weniger als eine Minute im Kapitel","Less than a minute left in chapter",
        "Moins d’une minute dans le chapitre") :
        word("Weniger als eine Minute im Buch","Less than a minute left in book","Moins d’une minute dans le livre");
    else if(left==1)format=chapter ? word("1 Minute im Kapitel übrig","1 minute left in chapter",
        "1 minute restante dans le chapitre") :
        word("1 Minute im Buch übrig","1 minute left in book","1 minute restante dans le livre");
    else format=chapter ? word("Noch %d Minuten im Kapitel","%d minutes left in chapter",
        "%d minutes restantes dans le chapitre") :
        word("Noch %d Minuten im Buch","%d minutes left in book","%d minutes restantes dans le livre");
    snprintf(out,cap,format,left);
}
static void footer_words(char metrics[120],char times[180],int m,int page,int total,
                         int minutes,int remaining,int preview) {
    metrics[0]=times[0]=0;
    char part[100];
    if(m&(1<<FOOTER_PAGES)) {
        snprintf(part,sizeof(part),"%d / %d",page+1,total);
        footer_join(metrics,120,part);
    }
    if(m&(1<<FOOTER_PERCENT)) {
        int percent=total>1 ? (int)((long long)page*100/(total-1)) : 100;
        snprintf(part,sizeof(part),"%d%%",percent);
        footer_join(metrics,120,part);
    }
    if(m&(1<<FOOTER_CLOCK)) {
        if(preview)footer_join(metrics,120,"14:30");
        else {
            time_t now=time(NULL);
            struct tm local;
            if(localtime_r(&now,&local) && strftime(part,sizeof(part),"%H:%M",&local)) {
                footer_join(metrics,120,part);
                lumen_schedule((60-(local.tm_sec%60))*1000);
            }
        }
    }
    int chapter=!!(m&(1<<FOOTER_CHAPTER)),book=!!(m&(1<<FOOTER_BOOK));
    if(chapter) {footer_time(part,sizeof(part),remaining,1,book);footer_join(times,180,part);}
    if(book) {footer_time(part,sizeof(part),minutes,0,chapter);footer_join(times,180,part);}
}
static void draw_footer(int x,int y,int w,int page,int total,int minutes,int remaining,int preview) {
    int m=footer_mask(),reserve=reader_footer_reserve(m);
    if(!m) {
        if(preview)lumen_text(x,y+7,w,42,word("Keine Anzeige","No footer items","Aucun élément affiché"),
            PAINT_SECONDARY,0,0);
        return;
    }
    if(!preview)y=800-reserve;
    else y+=(56-reserve)/2;
    int arrows=!!(m&(1<<FOOTER_ARROWS)),pad=arrows ? 48 : 4;
    int content_x=x+pad,content_w=w-2*pad;
    char metrics[120],times[180];
    footer_words(metrics,times,m,page,total,minutes,remaining,preview);
    if(*metrics && *times) {
        lumen_text(content_x,y,content_w,21,metrics,PAINT_BODY,0,0);
        lumen_text(content_x,y+22,content_w,22,times,PAINT_BODY,0,0);
    } else if(*metrics || *times)
        lumen_text(content_x,y,content_w,reserve==READER_FOOTER_LINE ? 34 : 44,
                   *metrics ? metrics : times,PAINT_BODY,0,0);
    if(arrows) {
        if(!preview && page>0)lumen_icon_action("footer-prev",x,y,IC_PREV);
        else if(preview)ui_paint_icon_button(x,y,IC_PREV);
        if(!preview && page+1<total)lumen_icon_action("footer-next",x+w-44,y,IC_NEXT);
        else if(preview)ui_paint_icon_button(x+w-44,y,IC_NEXT);
    }
    if((m&(1<<FOOTER_BAR)) && total>0) {
        int line_y=y+reserve-7;
        ui_paint_line(x,line_y,x+w-1,line_y,3,200);
        ui_paint_line(x,line_y,x+(int)((long long)(w-1)*(page+1)/total),line_y,3,0);
    }
}
static void footer_settings(void) {
    static const char *const labels[][3]={
        {"Seitenzahl","Page number","Numéro de page"},{"Balken","Progress bar","Barre de progression"},
        {"Prozent","Percentage","Pourcentage"},{"Kapitelzeit","Chapter time","Temps du chapitre"},
        {"Buchzeit","Book time","Temps du livre"},{"Seitenpfeile","Page arrows","Flèches de page"},
        {"Uhrzeit","Clock","Heure"}
    };
    lumen_text(28,473,544,45,word("Lesefußzeile","Reading footer","Pied de page"),PAINT_HEADING,-1,1);
    ui_paint_surface(28,527,544,74,12,255,170);
    draw_footer(44,536,512,41,120,48,12,1);
    for(int i=0;i<FOOTER_COUNT;i++)
        lumen_switch_row(footer_ids[i],(i%2) ? 312 : 28,613+(i/2)*46,260,44,
            word(labels[i][0],labels[i][1],labels[i][2]),!!(footer_mask()&(1<<i)));
}
static void draw_presets(void) {
    if(!reflowable) {
        lumen_wrapped(28,199,544,114,word(
            "Dieses Buch hat ein festes Seitenlayout. Die Bedienoptionen findest du unter Allgemein.",
            "This book has a fixed layout. Its reading controls are under General.",
            "Ce livre a une mise en page fixe. Les commandes de lecture sont dans Général."),PAINT_BODY,4);
        return;
    }
    int profile=current_style();
    if(remove_style>=READER_STYLE_COUNT && style_values(remove_style)) {
        ui_paint_surface(28,262,544,218,16,255,140);
        lumen_text(44,280,512,50,word("Vorlage löschen?","Delete preset?","Supprimer le préréglage ?"),PAINT_HEADING,-1,1);
        lumen_text(44,334,512,42,style_name(remove_style),PAINT_BODY,-1,1);
        lumen_button_action("keep-style",44,405,238,49,word("Abbrechen","Cancel","Annuler"),0);
        lumen_button_action("confirm-style-delete",318,405,238,49,word("Löschen","Delete","Supprimer"),1);
        return;
    }
    if(profile_pending)
        lumen_text(28,193,544,46,word("Vorlage wird angewendet …","Applying preset…","Application du préréglage…"),PAINT_BODY,-1,1);
    else lumen_select_action("preset-select",193,word("Aktive Vorlage","Active preset","Préréglage actif"),
        profile>=0 ? style_name(profile) : word("Individuell","Custom","Personnalisé"));
    char data[64];const int *v=profile>=0 ? style_values(profile) : preferences;
    if(v && lumen_reader_style_valid(v)) {
        style_encode(v,data);
        const int flags=footer_mask();
        char metrics[120],times[180];
        footer_words(metrics,times,flags,41,120,48,12,1);
        lumen_cmd("reader_sample",(600-READER_SAMPLE_W)/2,READER_SAMPLE_Y,READER_SAMPLE_W,READER_SAMPLE_H);
        fputs(",\"text\":",stdout);lumen_json(data);
        fputs(",\"metrics\":",stdout);lumen_json(metrics);
        fputs(",\"times\":",stdout);lumen_json(times);
        printf(",\"book_default\":%d,\"footer\":%d}",profile==READER_STYLE_BOOK,flags);
    }
    if(!profile_pending && saved_styles.count)
        lumen_button_action("delete-style",142,747,316,44,
            word("Vorlage löschen","Delete preset","Supprimer le préréglage"),0);

}
/* Visible Default stays first without renumbering persisted gesture modes.
 * This permutation is its own inverse, for displaying and applying choices. */
static const int tap_choices[READER_TAP_COUNT]={READER_TAP_EQUAL,1,0,3,4};
static int choice_index(int id) {
    if(id==8)return preferences[id]>=0 && preferences[id]<READER_TAP_COUNT ? tap_choices[preferences[id]] : 0;
    if(id==1) {
        for(int i=0;i<READER_FONT_SIZE_COUNT;i++)if(preferences[id]==lumen_reader_font_sizes[i])return i;
        return -1;
    }
    if(id==2) {
        for(int i=0;i<3;i++)if(preferences[id]==leading_sizes[i])return i;
        return -1;
    }
    if(id==3) {
        for(int i=0;i<4;i++)if(preferences[id]==margin_sizes[i])return i;
        return -1;
    }
    if(id==5) {
        for(int i=0;i<3;i++)if(preferences[id]==paragraph_sizes[i])return i;
        return -1;
    }
    return preferences[id];
}
static const char **choices(int id,int *count) {
    static const char *fonts[]={"Charis","Sans Serif","Monospace","Times","Noto Serif"};
    static const char *values[19];
    static char sizes[READER_FONT_SIZE_COUNT][64];
    if(id==0){*count=5;return fonts;}
    if(id==1){
        static const char *const size_labels[][3]={
            {"Winzig","Tiny","Minuscule"},{"Sehr klein","Extra small","Très petite"},
            {"Klein","Small","Petite"},{"Normal","Normal","Normale"},
            {"Groß","Big","Grande"},{"Sehr groß","Extra big","Très grande"},{"Riesig","Huge","Énorme"}
        };
        *count=READER_FONT_SIZE_COUNT;
        for(int i=0;i<*count;i++) {
            snprintf(sizes[i],sizeof(sizes[i]),"%s · %d",word(size_labels[i][0],size_labels[i][1],size_labels[i][2]),
                lumen_reader_font_sizes[i]);
            values[i]=sizes[i];
        }
    }
    else if(id==2) {
        *count=3;values[0]=word("Kompakt","Compact","Compact");
        values[1]=word("Normal","Normal","Normal");values[2]=word("Locker","Relaxed","Aéré");
    } else if(id==3) {
        *count=4;values[0]=word("Sehr schmal","Tiny","Très étroites");
        values[1]=word("Schmal","Small","Étroites");
        values[2]=word("Mittel","Medium","Moyennes");values[3]=word("Breit","Large","Larges");
    } else if(id==5) {
        *count=3;
        values[0]=word("Klein · 24 px","Small · 24 px","Petit · 24 px");
        values[1]=word("Mittel · 36 px","Medium · 36 px","Moyen · 36 px");
        values[2]=word("Hoch · 48 px","High · 48 px","Grand · 48 px");
    } else if(id==10) {
        *count=3;values[0]=word("Buchstandard","Book default","Selon le livre");
        values[1]="1 em";values[2]="2 em";
    } else if(id==4) {
        *count=2;values[0]=word("Linksbündig","Left aligned","Aligné à gauche");
        values[1]=word("Blocksatz","Justified","Justifié");
    } else if(id==8) {
        *count=READER_TAP_COUNT;
        values[0]=word("Standard","Default","Par défaut");
        values[1]=word("Mehr Platz vorwärts","More room forward","Plus d’espace pour avancer");
        values[2]=word("Breitere Zurück-Zone","Wider back zone","Zone de retour élargie");
        values[3]=word("Blättern am Rand","Edge turns","Tourner par les bords");
        values[4]=word("Linkshändig","Left-handed","Pour gauchers");
    } else return NULL;
    return values;
}
static int setting_on_tab(int id) {
    if(id<0 || id>=READER_STYLE_FIELDS)return 0;
    if(id==9)return 0; /* Legacy footer index; no longer an editable setting. */
    int controls=id==7 || id==8;
    return settings_tab==GENERAL ? controls : settings_tab==ADVANCED && reflowable && !controls;
}
static void draw_setting(int id,int y) {
    int n=0;
    const char **options=choices(id,&n);
    char key[24];snprintf(key,sizeof(key),"setting-%d",id);
    if(options) {
        int selected=choice_index(id);
        char legacy[48];
        const char *current=selected>=0 && selected<n ? options[selected] :
            word("Individuell","Custom","Personnalisées");
        if(selected<0 && id==1) {
            snprintf(legacy,sizeof(legacy),"%d px",preferences[1]);
            current=legacy;
        }
        if(selected<0 && id==5)current=preferences[5]==READER_PARAGRAPH_AUTO ?
            word("Auto (vorhanden)","Auto (legacy)","Auto (ancien)") :
            word("Ohne Abstand (vorhanden)","No gap (legacy)","Sans espace (ancien)");
        lumen_select_action(key,y,setting_label(id),current);
    } else if(id==7) {
        lumen_switch_row(key,28,y,544,48,setting_label(id),preferences[id]);
    } else {
        lumen_text(30,y,351,48,setting_label(id),PAINT_BODY,0,1);
        char value[16];snprintf(value,sizeof(value),"%d",preferences[id]);
        lumen_button_action("decrease-6",394,y,48,44,"−",0);
        lumen_button_action("increase-6",524,y,48,44,"+",0);
        ui_paint_text(443,y,81,44,value,PAINT_BODY);
    }
}
static void draw_settings(void) {
    ui_paint_heading(word("Lesen","Reading","Lecture"),0);
    const char *tabs[]={word("Allgemein","General","Général"),
        word("Vorlagen","Presets","Préréglages"),word("Erweitert","Advanced","Avancé")};
    if(remove_style<0)lumen_segments("reading-tab",28,128,544,44,tabs,3,settings_tab);
    if(settings_tab==PRESETS){draw_presets();return;}
    if(settings_tab==GENERAL) {
        draw_setting(7,184);
        lumen_list_divider(28,234,572);
        draw_tap_map(59,READER_MAP_Y);
        int n=0;
        const char **layouts=choices(8,&n);
        int selected=preferences[8];
        lumen_text(235,266,337,41,setting_label(8),PAINT_HEADING,-1,1);
        lumen_dropdown_action("setting-8",235,320,337,49,layouts[selected>=0 && selected<n ? selected : 0]);
        lumen_wrapped(235,384,337,69,word("Menü-Zonen öffnen die Lesewerkzeuge.",
            "Tap a Tools zone to open reading controls.","Touchez une zone Outils pour ouvrir les commandes."),
            PAINT_SECONDARY,3);
        lumen_list_divider(28,465,572);
        footer_settings();
        return;
    }
    if(!reflowable) {
        lumen_wrapped(28,199,544,114,word("Dieses Buch hat ein festes Seitenlayout.",
            "Typography is fixed in this book.","La typographie de ce livre est fixe."),PAINT_BODY,4);
        return;
    }
    if(profile_pending) {
        lumen_text(28,217,544,48,word("Vorlage wird angewendet …","Applying preset…",
            "Application du préréglage…"),PAINT_BODY,-1,1);
        return;
    }
    char subtitle[120];
    int profile=current_style();
    if(book_default)snprintf(subtitle,sizeof(subtitle),"%s",word(
        "Buchlayout aktiv · Änderungen verwenden diese Werte",
        "Book layout active · editing uses these values",
        "Mise en page du livre · ces valeurs servent de base"));
    else if(profile>=0)
        snprintf(subtitle,sizeof(subtitle),word("Ausgangsstil: %s","Starting style: %s","Style de départ : %s"),style_name(profile));
    else snprintf(subtitle,sizeof(subtitle),"%s",word("Individuelle Einstellungen","Custom typography","Typographie personnalisée"));
    lumen_text(30,178,540,34,subtitle,PAINT_SECONDARY,-1,1);
    static const int fields[]={0,1,2,3,4,5,10,6};
    for(int row=0;row<8;row++) {
        int y=217+row*58;
        draw_setting(fields[row],y);
        if(row<7)lumen_list_divider(28,y+53,572);
    }
    if(!book_default)lumen_button_action("save-style",28,701,544,48,
        word("Als Vorlage speichern","Save as preset","Enregistrer un préréglage"),0);
}
static void profile_notice(const char *de,const char *en,const char *fr) {
    lumen_request("notify","",word(de,en,fr),0);
}
static void save_named_style(char *name) {
    while(*name==' ')name++;
    size_t length=strlen(name);
    while(length && name[length-1]==' ')name[--length]=0;
    if(!length || !lumen_reader_style_valid(preferences))return;
    for(size_t i=0;i<length;i++)if((unsigned char)name[i]<32 || (unsigned char)name[i]==127)return;
    for(unsigned i=0;i<saved_styles.count;i++) {
        if(strcmp(saved_styles.items[i].name,name))continue;
        profile_notice("Dieser Name ist bereits vergeben.","That preset name is already in use.",
            "Ce nom de préréglage est déjà utilisé.");return;
    }
    if(saved_styles.count>=PRESET_LIMIT) {
        profile_notice("Maximal 12 eigene Vorlagen.","You can keep up to 12 custom presets.",
            "Vous pouvez conserver jusqu’à 12 préréglages.");return;
    }
    struct NamedStyle *item=&saved_styles.items[saved_styles.count++];
    snprintf(item->name,sizeof(item->name),"%s",name);
    memcpy(item->values,preferences,sizeof(item->values));
    if(!app_state_save("reader-presets-v1",&saved_styles,sizeof(saved_styles))) {
        memset(item,0,sizeof(*item));saved_styles.count--;
        profile_notice("Vorlage konnte nicht gespeichert werden.","Could not save preset.",
            "Impossible d’enregistrer le préréglage.");return;
    }
    if(!book_default)remember_style(READER_STYLE_COUNT+(int)saved_styles.count-1);
    settings_tab=PRESETS;
}
static void open_styles(void) {
    const char *names[READER_STYLE_COUNT+PRESET_LIMIT];
    int count=READER_STYLE_COUNT+(int)saved_styles.count;
    for(int i=0;i<count;i++)names[i]=style_name(i);
    lumen_select_anchored(names,count,current_style(),PRESET_SELECT,"preset-select");
}
static void choose_style_to_delete(void) {
    if(saved_styles.count==1) {
        remove_style=READER_STYLE_COUNT;
    } else if(saved_styles.count>1) {
        const char *names[PRESET_LIMIT];
        for(unsigned i=0;i<saved_styles.count;i++)names[i]=saved_styles.items[i].name;
        int current=current_style();
        lumen_select_anchored(names,(int)saved_styles.count,
            current>=READER_STYLE_COUNT ? current-READER_STYLE_COUNT : -1,
            PRESET_DELETE,"delete-style");
    }
}
static void apply_style(int index) {
    const int *v=style_values(index);
    if(!v || !reflowable || profile_pending || current_style()==index)return;
    char data[64];
    profile_pending=1;requested_style=index;
    if(index==READER_STYLE_BOOK)snprintf(data,sizeof(data),"book");
    else {
        int settings[READER_STYLE_FIELDS];
        memcpy(settings,v,sizeof(settings));
        settings[5]=lumen_reader_paragraph_normalize(settings[5]);
        /* Navigation settings belong to General, not to the selected typography. */
        memcpy(settings+7,preferences+7,3*sizeof(*settings));
        style_encode(settings,data);
    }
    request("profile",data,PRESET_APPLY);
}
static void delete_saved_style(void) {
    int index=remove_style-READER_STYLE_COUNT;
    remove_style=-1;
    if(index<0 || index>=(int)saved_styles.count)return;
    struct SavedStyles updated=saved_styles;
    memmove(updated.items+index,updated.items+index+1,
            (updated.count-(unsigned)index-1)*sizeof(*updated.items));
    memset(updated.items+ --updated.count,0,sizeof(*updated.items));
    if(!app_state_save("reader-presets-v1",&updated,sizeof(updated))) {
        profile_notice("Vorlage konnte nicht gelöscht werden.","Could not delete preset.",
            "Impossible de supprimer le préréglage.");
        return;
    }
    saved_styles=updated;
    int removed=READER_STYLE_COUNT+index;
    if(preferred_style==removed)remember_style(-1);
    else if(preferred_style>removed)remember_style(preferred_style-1);
    /* Deleting a saved copy never changes the layout or the current page. */
}
static int wiki_only;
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
    wiki_only=lookup==2;
    if(!wiki_only)request("mentions",context_term,context_action);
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
    if(!wiki_only) {
        lumen_text(40,235,520,31,word("Erwähnungen","Mentions","Mentions"),PAINT_SECONDARY,-1,1);
        if(mention_state==2) {
            lumen_excerpt(40,273,515,310,mentions[mention_index].quote,12,
                          mentions[mention_index].offset,mentions[mention_index].length);
            lumen_pager(656,mention_index,mention_count);
        } else lumen_wrapped(40,273,515,95,mention_state==1 ?
            word("Buch wird durchsucht …","Searching the book…","Recherche dans le livre…") :
            word("Keine passende Textstelle gefunden.","No matching passage found.","Aucun passage correspondant."),
            PAINT_BODY,3);
        return;
    }
    lumen_text(40,242,520,29,"Wikipedia",PAINT_SECONDARY,-1,1);
    if(wiki_state==2) {
        lumen_text(40,277,520,41,wiki_title,PAINT_HEADING,0,1);
        lumen_wrapped(40,333,515,330,wiki_extract,PAINT_BODY,12);
        lumen_text(40,692,520,24,"Wikipedia · CC BY-SA",PAINT_SECONDARY,-1,1);
    } else lumen_wrapped(40,300,515,125,wiki_state==1 ?
        word("Artikel wird geladen …","Looking up the article…","Recherche de l’article…") :
        word("Kein Artikel verfügbar.","No article available.","Aucun article disponible."),
        PAINT_BODY,3);

}
static int previewed_page(void) { return flip_page>=0 ? flip_page : page; }
static void preview(int target,int match) {
    if(target<0 || target>=total)return;
    flip_page=target;flip_match=match;view=BOOK;chrome=lumen_back=1;
    number(match ? "preview_match" : "preview_page",target,0);
}
static void finish_preview(int keep) {
    if(keep && flip_page>=0)number(flip_match ? "search_continue" : "goto",flip_page,1);
    else request("preview_cancel","",0);
    flip_page=-1;flip_match=0;view=BOOK;chrome=lumen_back=0;
}
static void search_begin(void) {
    flip_page=-1;flip_match=0;view=SEARCH;lumen_back=1;
    request("preview_cancel","",0);
    lumen_request("input",word("Im Buch suchen","Search in book","Rechercher dans le livre"),search_query,91);
}
static void search_submit(const char *query) {
    query+=strspn(query," \t\n\r");
    size_t n=strlen(query);
    while(n && strchr(" \t\n\r",query[n-1]))n--;
    if(!n || n>=sizeof(search_query))return;
    snprintf(search_query,sizeof(search_query),"%.*s",(int)n,query);
    mention_count=mention_index=0;mention_state=1;search_complete=0;
    context_action=context_action>=99000 ? 100 : context_action+2;
    request("search_book",search_query,context_action);
}
static void search_draw(void) {
    ui_paint_heading(word("Im Buch suchen","Search in book","Rechercher dans le livre"),0);
    lumen_button_action("search-edit",28,134,544,49,*search_query ? search_query :
        word("Suchbegriff eingeben","Enter a search term","Saisir une recherche"),0);
    if(mention_state==2 && mention_count>0) {
        char position[64];
        snprintf(position,sizeof(position),"%s %d",word("Seite","Page","Page"),mentions[mention_index].page+1);
        lumen_text(28,206,125,34,position,PAINT_SECONDARY,0,1);
        lumen_text(155,206,417,34,mentions[mention_index].chapter,PAINT_SECONDARY,0,1);
        lumen_excerpt(28,249,544,337,mentions[mention_index].quote,11,
                      mentions[mention_index].offset,mentions[mention_index].length);
        lumen_button_action("search-open",28,604,544,50,word("Treffer ansehen","Preview match","Aperçu du résultat"),1);
        lumen_pager(674,mention_index,mention_count);
        if(!search_complete)lumen_text(28,737,544,33,mention_count==24 ?
            word("Erste 24 Treffer","First 24 matches","24 premiers résultats") :
            word("Teilergebnisse","Partial results","Résultats partiels"),PAINT_SECONDARY,-1,1);
    } else lumen_wrapped(28,245,544,135,mention_state==1 ?
        word("Buch wird durchsucht …","Searching the book…","Recherche dans le livre…") :
        *search_query && mention_state!=0 && !search_complete ?
        word("Die Suche konnte nicht abgeschlossen werden.","Search could not finish.","La recherche n’a pas pu aboutir.") :
        *search_query && mention_state!=0 ? word("Keine Treffer gefunden.","No matches found.","Aucun résultat.") :
        word("Suche nach einem Wort oder einer Phrase.","Search for a word or phrase.","Rechercher un mot ou une expression."),
        PAINT_BODY,4);
}
static void draw(void) {
    if(lumen_back) {
        static char back_destination[64];
        if(view==SETTINGS && remove_style>=0)
            lumen_set_back_title(word("Vorlagen","Presets","Préréglages"));
        else if(view==CONTENTS && confirm>=0)
            lumen_set_back_title(word("Inhalt","Contents","Sommaire"));
        else if(total>0) {
            snprintf(back_destination,sizeof(back_destination),word("Seite %d","Page %d","Page %d"),page+1);
            lumen_set_back_title(back_destination);
        } else lumen_set_back_title(word("Lesen","Reader","Lecture"));
    }
    if(view==CONTEXT){context_draw();return;}
    if(view==SEARCH){search_draw();return;}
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

        int shown=previewed_page();
        int away=shown!=page,controls_offset=away ? 0 : 22;
        lumen_text(28,70,365,49,title,PAINT_HEADING,0,1);
        lumen_icon_action("book-search",408,74,IC_SEARCH);
        lumen_icon_action("contents",468,74,IC_CONTENTS);
        lumen_icon_action("settings",528,74,IC_SETTINGS);
        if(shown>0)lumen_custom_action("previous",0,167,122,455);
        lumen_custom_action("dismiss-preview",128,163,344,459);
        if(shown+1<total)lumen_custom_action("next",478,167,122,455);
        char location[40],last[20];
        snprintf(location,sizeof(location),"%d / %d",shown+1,total);
        snprintf(last,sizeof(last),"%d",total);
        lumen_slider_full("book-position",28,636+controls_offset,544,46,1,total>1 ? total : 2,1,shown+1,total>1);
        lumen_text(32,678+controls_offset,70,26,"1",PAINT_SECONDARY,-1,1);
        lumen_text_right(503,678+controls_offset,65,26,last,PAINT_SECONDARY);
        lumen_button_action("jump",224,680+controls_offset,152,42,location,0);
        if(away) {
            char original[64];
            snprintf(original,sizeof(original),word("Zurück zu Seite %d","Back to page %d","Retour à la page %d"),page+1);
            lumen_button_action("return-page",28,730,264,48,original,0);
            lumen_button_action("continue-page",308,730,264,48,word("Hier weiterlesen","Continue here","Continuer ici"),1);
        }
        return;
    }
    draw_footer(28,744,544,page,total,book_minutes,chapter_minutes,0);
}
static int index_for(const char *id,const char *prefix) {
    size_t n=strlen(prefix);
    if(strncmp(id,prefix,n) || id[n]<'0' || id[n]>'9')return -1;
    char *end;long value=strtol(id+n,&end,10);
    return !*end && value>=0 && value<=10 ? (int)value : -1;
}
static int activate(const char *id) {
    if(view==SEARCH) {
        if(!strcmp(id,"search-edit"))
            lumen_request("input",word("Im Buch suchen","Search in book","Rechercher dans le livre"),search_query,91);
        else if(!strcmp(id,"search-open") && mention_state==2 && mention_count>0)
            preview(mentions[mention_index].page,1);
        return 1;
    }
    if(view==CONTEXT) {
        if(!strcmp(id,"context-close"))show(BOOK);
        else if(!strcmp(id,"context-wiki") && wiki_state!=1) {
            wiki_state=1;
            lumen_app_service("lumen.wikipedia","summary",context_term,context_action+1);
        }
        return 1;
    }
    if(view==SETTINGS) {
        if(settings_tab==PRESETS) {
            if(remove_style>=0) {
                if(!strcmp(id,"confirm-style-delete"))delete_saved_style();
                else if(!strcmp(id,"keep-style"))remove_style=-1;
            } else if(reflowable && !profile_pending) {
                if(!strcmp(id,"preset-select"))open_styles();
                else if(!strcmp(id,"delete-style"))choose_style_to_delete();
            }
            return 1;
        }
        int toggle=settings_tab==GENERAL ? footer_index(id) : -1;
        if(toggle>=0) {
            set_footer(toggle,!(footer_mask()&(1<<toggle)));
            return 1;
        }
        if(profile_pending)return 1;
        if(settings_tab==ADVANCED && reflowable && !book_default && !strcmp(id,"save-style")) {
            lumen_request("input",word("Name der Vorlage","Preset name","Nom du préréglage"),"",PRESET_SAVE);
            return 1;
        }
        int index=index_for(id,"setting-");
        if(setting_on_tab(index)) {
            int count=0;const char **options=choices(index,&count);
            if(index==0)lumen_select_reader_fonts(options,count,preferences[0],10,id);
            else if(options)lumen_select_anchored(options,count,choice_index(index),10+index,id);
            else if(index==7)setting(index,!preferences[index]);
        } else if(setting_on_tab(6) && (!strcmp(id,"increase-6") || !strcmp(id,"decrease-6"))) {
            int value=preferences[6]+(!strcmp(id,"increase-6") ? 2 : -2);
            if(value<0)value=0;
            if(value>20)value=20;
            if(value!=preferences[6])setting(6,value);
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
        if(!strcmp(id,"settings")){finish_preview(0);remove_style=-1;show(SETTINGS);}
        else if(!strcmp(id,"contents")){finish_preview(0);show(CONTENTS);}
        else if(!strcmp(id,"book-search")){mention_state=0;search_begin();}
        else if(!strcmp(id,"previous"))preview(previewed_page()-1,0);
        else if(!strcmp(id,"next"))preview(previewed_page()+1,0);
        else if(!strcmp(id,"return-page") || !strcmp(id,"dismiss-preview"))finish_preview(0);
        else if(!strcmp(id,"continue-page"))finish_preview(1);
        else if(!strcmp(id,"jump")){
            char value[24];snprintf(value,sizeof(value),"%d",previewed_page()+1);
            lumen_request("input",word("Seite","Page","Page"),value,90);
        }
    } else if(footer_mask()&(1<<FOOTER_ARROWS)) {
        if(!strcmp(id,"footer-prev") && page>0)number("turn",-1,1);
        else if(!strcmp(id,"footer-next") && page+1<total)number("turn",1,1);
    }
    return 1;
}
static int input(const Input *in) {
    if(in->kind==INPUT_OPEN) {
        host_footer_reserve=-1;
        legacy_footer_explicit=0;
        if(lumen_number("api"))private_preferences=!!lumen_number("reader_preferences");
        if(!app_state_load("reader-clock-v1",&legacy_clock,sizeof(legacy_clock)) ||
           (legacy_clock!=0 && legacy_clock!=1))legacy_clock=0;
        if(!app_state_load("reader-footer-v1",&footer_flags,sizeof(footer_flags)) ||
           footer_flags<0 || footer_flags>=(1<<FOOTER_COUNT))footer_flags=-1;
        if(!app_state_load("reader-presets-v1",&saved_styles,sizeof(saved_styles)) ||
           saved_styles.count>PRESET_LIMIT)memset(&saved_styles,0,sizeof(saved_styles));
        for(unsigned i=0;i<saved_styles.count;i++) {
            struct NamedStyle *item=&saved_styles.items[i];
            if(!item->name[0] || !memchr(item->name,0,sizeof(item->name)) || !lumen_reader_style_valid(item->values)) {
                memset(&saved_styles,0,sizeof(saved_styles));break;
            }
            item->values[5]=lumen_reader_paragraph_normalize(item->values[5]);
        }
        if(!app_state_load("reader-active-style-v1",&preferred_style,sizeof(preferred_style)) ||
           !style_values(preferred_style))preferred_style=-1;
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
        char text[2048];
        if(lumen_string("operation",operation,sizeof(operation)) && !strcmp(operation,"selection-context") &&
           lumen_string("text",text,sizeof(text))) {
            context_open(text,lumen_number("lookup"));
            return 1;
        }
        flip_page=-1;flip_match=0;search_query[0]=0;mention_state=0;remove_style=-1;
        view=BOOK;chrome=0;lumen_back=0;lumen_ready=0;state();return 1;
    }
    if(in->kind==INPUT_BACK && view==BOOK && chrome){finish_preview(0);return 1;}
    if(in->kind==INPUT_BACK && view!=BOOK){
        if(view==SETTINGS && remove_style>=0)remove_style=-1;
        else if(confirm>=0)confirm=-1;
        else show(BOOK);
        return 1;
    }
    if(in->kind==INPUT_PAGE) {
        if(view==CONTEXT || view==SEARCH) {
            if(in->x>=0 && in->x<mention_count)mention_index=in->x;
            return 1;
        }
        if(view==SETTINGS)return 1;
        else if(view==CONTENTS){list_page=in->x;contents();}
        else if(total && chrome)preview(in->x,0);
        else if(total)number("goto",in->x,1);
        return 1;
    }
    if(in->kind==INPUT_SELECT && view==SETTINGS && settings_tab==PRESETS &&
       remove_style<0 && in->x==PRESET_SELECT) {
        apply_style(in->y);
        return 1;
    }
    if(in->kind==INPUT_SELECT && view==SETTINGS && settings_tab==PRESETS &&
       remove_style<0 && !profile_pending && in->x==PRESET_DELETE) {
        if(in->y>=0 && in->y<(int)saved_styles.count)remove_style=READER_STYLE_COUNT+in->y;
        return 1;
    }
    if(in->kind==INPUT_SELECT && view==SETTINGS && !profile_pending && in->x>=10 && in->x<=20 && in->y>=0) {
        int id=in->x-10,count=0;
        if(setting_on_tab(id) && choices(id,&count) && in->y<count)
            setting(id,id==1 ? lumen_reader_font_sizes[in->y] : id==2 ? leading_sizes[in->y] : id==3 ? margin_sizes[in->y] :
                id==5 ? paragraph_sizes[in->y] : id==8 ? tap_choices[in->y] : in->y);
    }
    if(in->kind==INPUT_TEXT && in->x==PRESET_SAVE && view==SETTINGS && settings_tab==ADVANCED && reflowable && !book_default && !profile_pending) {
        char name[PRESET_NAME];
        if(wire_bounded_string("text",name,sizeof(name)))save_named_style(name);
        else profile_notice("Der Name ist zu lang.","The preset name is too long.","Le nom est trop long.");
        return 1;
    }
    if(in->kind==INPUT_TEXT && in->x==91 && view==SEARCH) {
        char query[129];
        if(wire_bounded_string("text",query,sizeof(query)))search_submit(query);
        else lumen_request("notify","",word("Bitte kürzeren Suchbegriff eingeben.",
            "Enter a shorter search term.","Saisissez un terme plus court."),0);
        return 1;
    }
    if(in->kind==INPUT_TEXT && in->x==90 && view==BOOK && chrome) {
        char value[24],*end;
        if(lumen_string("text",value,sizeof(value))) {
            long target=strtol(value,&end,10);
            if(!*end && target>=1 && target<=total)preview((int)target-1,0);
        }
        return 1;
    }
    if(in->kind==INPUT_SERVICE) {
        if(in->x==0)return 1;
        if(in->x==PRESET_APPLY && profile_pending) {
            profile_pending=0;
            if(!in->y) {
                profile_notice("Vorlage konnte nicht angewendet werden.","Could not apply preset.",
                    "Impossible d’appliquer le préréglage.");return 1;
            }
            remember_style(requested_style);

        }
        if(in->x==4 || in->x==5) {
            const char *message=!in->y ? word("Aktion fehlgeschlagen.","Action failed.","Échec de l’action.") :
                in->x==4 ? word("Kopiert.","Copied.","Copié.") :
                            word("Markierung gespeichert.","Highlight saved.","Surlignage enregistré.");
            lumen_request("notify","",message,0);
            return 1;
        }
        if(in->x>=100) {
            if(view!=CONTEXT && view!=SEARCH)return 1;
            if(in->x==context_action) {
                mention_count=lumen_number("mention_count");
                if(view==SEARCH)search_complete=in->y && lumen_number("complete");
                if(!in->y || mention_count<1 || mention_count>(int)(sizeof(mentions)/sizeof(*mentions)))mention_count=0;
                for(int i=0;i<mention_count;i++) {
                    char key[20];
                    snprintf(key,sizeof(key),"quote%d",i);
                    if(!wire_bounded_string(key,mentions[i].quote,sizeof(mentions[i].quote))){mention_count=i;break;}
                    snprintf(key,sizeof(key),"offset%d",i);mentions[i].offset=lumen_number(key);
                    snprintf(key,sizeof(key),"length%d",i);mentions[i].length=lumen_number(key);
                    snprintf(key,sizeof(key),"hit_page%d",i);mentions[i].page=lumen_number(key);
                    snprintf(key,sizeof(key),"hit_chapter%d",i);lumen_string(key,mentions[i].chapter,sizeof(mentions[i].chapter));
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
            book_default=!!lumen_number("book_default");
            int fields=private_preferences && preferences_loaded ? 7 : 10;
            for(int i=0;i<fields;i++){char key[24];snprintf(key,sizeof(key),"setting%d",i);preferences[i]=lumen_number(key);}
            preferences[10]=lumen_number("setting10");
            /* An older host doesn't send this flag: keep its original UI. */
            reflowable=lumen_number("reflowable")==1;
            if(private_preferences && !preferences_loaded)import_controls();
            if(in->x==1) {
                int reserve=lumen_number("footer_layout")-1;
                if(reader_footer_reserve_valid(reserve)) {
                    host_footer_reserve=reserve;
                    if(reserve!=reader_footer_reserve(footer_mask()))state();
                }
            }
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
            if(!*end && target>=1 && target<=total)preview((int)target-1,0);
            return 1;
        }
        if(view==SETTINGS && remove_style<0 && !strcmp(id,"reading-tab") && !strcmp(gesture,"selected") &&
           lumen_string("text",value,sizeof(value)) && value[0]>='0' && value[0]<='2' && !value[1]) {
            settings_tab=value[0]-'0';
            return 1;
        }
        if(view==SETTINGS && settings_tab==GENERAL && !strcmp(gesture,"changed") &&
           lumen_string("text",value,sizeof(value)) && (value[0]=='0' || value[0]=='1') && !value[1]) {
            if(!strcmp(id,"setting-7"))setting(7,value[0]-'0');
            else set_footer(footer_index(id),value[0]-'0');
            return 1;
        }
        if(!strcmp(gesture,"clicked"))return activate(id);
        if(view==CONTENTS && confirm<0 && !strcmp(id,"contents") && !strcmp(gesture,"selected") &&
           lumen_string("text",value,sizeof(value)) && strlen(value)==1 && value[0]>='0' && value[0]<='2') {
            category=value[0]-'0';list_page=0;contents();
        }
        return 1;
    }
    if(in->kind==INPUT_SWIPE && view==BOOK && total) {
        if(preferences[7] && llabs((long long)in->dx)>=35 &&
           llabs((long long)in->dx)>llabs((long long)in->dy)) {
            int direction=in->dx<0 ? 1 : -1;
            if(chrome)preview(previewed_page()+direction,0);
            else number("turn",direction,1);
        }
        return 1;
    }
    if(in->kind!=INPUT_TAP || view!=BOOK || !total)return 0;
    if(chrome)finish_preview(0);
    else {
        int zone=reader_tap_zone(reader_tap_layout(preferences[8]),in->x,in->y,600,800);
        if(zone==READER_TOOLS){chrome=1;lumen_back=flip_page>=0;}
        else {
            char tap[48];snprintf(tap,sizeof(tap),"%d %d %d",in->x,in->y,zone);
            request("tap",tap,1);
        }
    }
    return 1;
}
int main(void){lumen_run(draw,input,NULL);return 0;}
