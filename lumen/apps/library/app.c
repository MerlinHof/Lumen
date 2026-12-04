#include "lumen_app.h"

enum {SHELF,DETAIL,PREFERENCES,BOOK_INFO};
static struct {char id[17],title[384],author[256];int pin,progress;} books[7],item;
static char query[128],selected[17],raw_author[192],format[16];
static char delete_id[17],delete_title[384],selected_title[384];
static char summary[2049],book_language[96],publisher[192],published[64],subjects[384];
static int detail_ready,detail_failed,original_cover;
static int view,page,pages,sort=-1,has_recent,query_api=1,grid=1,detail_page,detail_total,kilobytes,supported,confirm;
static const char *word(const char *de,const char *en,const char *fr) {
    return lumen_language==1 ? en : lumen_language==2 ? fr : de;
}
static void set_back(void){lumen_back=view!=SHELF || confirm || *query;}
static void cancel_delete(void) {confirm=0;delete_id[0]=0;}
static void ask_delete(const char *title) {
    if(!*selected)return;
    snprintf(delete_id,sizeof(delete_id),"%s",selected);
    snprintf(delete_title,sizeof(delete_title),"%s",title);
    confirm=1;set_back();
}
static const char *catalog_service(void){return query_api ? "books" : "library";}
static void load(void) {
    if(view==DETAIL) {
        lumen_service(catalog_service(),"detail",selected,2);
    } else if(query_api) {
        char data[280];
        query[strcspn(query,"\r\n")]=0;
        int featured=!grid && !*query;
        int offset=featured && has_recent && page>0 ? 3+(page-1)*6 : page*6;
        snprintf(data,sizeof(data),"%d %d %d %d\n%s\nLUMEN Lesetest.epub\nLUMEN – Willkommen.txt",
                 offset,featured && page==0 && has_recent ? 3 : 6,sort,featured ? 3 : 1,query);
        lumen_service("books","query",data,1);
    } else {
        char data[160];snprintf(data,sizeof(data),"%d\n%s",page,query);
        lumen_service("library","shelf",data,1);
    }
}
static void open_detail(void) {
    detail_ready=detail_failed=0;
    view=DETAIL;set_back();load();
}
static void action(const char *operation,const char *value) {
    char data[448];snprintf(data,sizeof(data),"%s%s%s",selected,value ? "\n" : "",value ? value : "");
    lumen_service(catalog_service(),operation,data,!strcmp(operation,"read") ? 4 : 3);
}
static void cover(int x,int y,int w,int h,const char *id){lumen_book_cover_outline(x,y,w,h,id,198);}
enum { SHELF_ROW=98, FEATURE_ROWS=3 };
static int shelf_row(int index,int top,int featured) {
    const typeof(*books) *book=&books[index];
    int height=featured ? FEATURE_ROWS*SHELF_ROW : SHELF_ROW;
    if(!*book->id)return top+height;
    int w=featured ? 153 : 59,h=featured ? 209 : 80;
    int x=28+w+(featured ? 23 : 15);
    int center=top+height/2;
    cover(28,center-h/2,w,h,book->id);
    if(featured) {
        int y=center-91;
        lumen_text(x,y,515-x,26,word("Weiterlesen","Continue reading","Reprendre la lecture"),PAINT_SECONDARY,-1,1);
        lumen_book_progress(x,y+42,515-x,book->title,book->author,book->progress);
    } else {
        lumen_book_row_label(x,top,(book->pin ? 414 : 451)-x,height,book->title,book->author);
        if(book->pin)ui_paint_icon_button(419,center-22,IC_PIN);
        lumen_progress_ring(493,center,25,book->progress);
    }
    char id[16];
    snprintf(id,sizeof(id),"book-%d",index);
    lumen_rounded_action(id,28,top,492,height-3,9);
    snprintf(id,sizeof(id),"more-%d",index);
    lumen_icon_action(id,528,center-22,IC_MORE_VERTICAL);
    return top+height;
}
static void shelf_grid(int top) {
    enum { COVER_WIDTH=169,COVER_HEIGHT=241,CROP_COVER_HEIGHT=245,ROW_HEIGHT=272 };
    int cover_height=original_cover ? COVER_HEIGHT : CROP_COVER_HEIGHT;
    for(int i=0;i<6;i++) {
        const typeof(*books) *book=&books[i];
        if(!*book->id)continue;
        int x=32+(i%3)*184,y=top+6+(i/3)*ROW_HEIGHT;
        lumen_book_cover_grid(x,y,COVER_WIDTH,cover_height,book->id,original_cover);
        int progress=book->progress<0 ? 0 : book->progress>100 ? 100 : book->progress;
        enum { TRACK_WIDTH=135, TRACK_HEIGHT=4 };
        int track_x=x+(COVER_WIDTH-TRACK_WIDTH)/2,track_y=y+cover_height+9;
        int filled=(TRACK_WIDTH*progress+50)/100;
        ui_paint_surface(track_x,track_y,TRACK_WIDTH,TRACK_HEIGHT,2,190,-1);
        if(filled)ui_paint_surface(track_x,track_y,filled,TRACK_HEIGHT,2,0,-1);
        char id[16];
        snprintf(id,sizeof(id),"book-%d",i);
        lumen_rounded_action(id,x-4,y-4,COVER_WIDTH+8,cover_height+23,12);
    }
}
static const char **layout_modes(void) {
    static const char *modes[2];
    modes[0]=word("Liste","List","Liste");
    modes[1]=word("Cover-Raster","Cover grid","Grille de couvertures");
    return modes;
}
static const char **cover_modes(void) {
    static const char *modes[2];
    modes[0]=word("Zuschneiden","Crop to fill","Recadrer");
    modes[1]=word("Originalformat","Original ratio","Proportions d’origine");
    return modes;
}
static void shelf(void) {
    const int featured=*books[6].id!=0;
    ui_paint_heading(word("Meine Bibliothek","My Library","Ma bibliothèque"),2);
    lumen_icon_action("search",468,74,IC_SEARCH);
    lumen_icon_action("preferences",528,74,IC_SETTINGS);
    if(*query)lumen_text(28,119,544,25,query,PAINT_SECONDARY,-1,1);
    int top=*query ? 148 : 131;
    if(grid) shelf_grid(top);
    else {
        if(featured)top=shelf_row(6,top,1);
        for(int i=0;i<(featured ? 3 : 6);i++)top=shelf_row(i,top,0);
    }
    if(!featured && !*books[0].id)lumen_wrapped(28,180,544,115,
        word("Deine Bücher erscheinen hier.","Your books will appear here.","Vos livres apparaîtront ici."),
        PAINT_TITLE,3);
    lumen_pager(745,page,pages);
}
static const char *book_summary_label(void) {
    return word("Zusammenfassung","Summary","Résumé");
}
static const char *book_no_summary(void) {
    return word("In dieser Datei ist keine Zusammenfassung hinterlegt.",
                "This file does not include a summary.",
                "Ce fichier ne contient pas de résumé.");
}
static void book_info_field(const char *label,const char *value) {
    if(!*value)return;
    lumen_form_text(label,PAINT_HEADING);
    lumen_form_text(value,PAINT_BODY);
}
static void draw_book_info(void) {
    lumen_form(word("Über dieses Buch","About this book","À propos de ce livre"));
    if(*item.title)lumen_form_text(item.title,PAINT_HEADING);
    book_info_field(book_summary_label(),*summary ? summary : book_no_summary());
    book_info_field(word("Sprache","Language","Langue"),book_language);
    book_info_field(word("Verlag","Publisher","Éditeur"),publisher);
    book_info_field(word("Veröffentlicht","Published","Publication"),published);
    book_info_field(word("Themen","Subjects","Sujets"),subjects);
}
static void draw_book_detail(void) {
    ui_paint_heading(word("Buchdetails","Book details","Détails du livre"),0);
    if(!detail_ready) {
        lumen_wrapped(28,182,544,100,detail_failed ?
            word("Buchdetails konnten nicht geladen werden.","Could not load book details.","Impossible de charger les détails du livre.") :
            word("Buchdetails werden geladen …","Loading book details…","Chargement des détails…"),PAINT_BODY,3);
        return;
    }
    cover(28,133,117,161,selected);
    lumen_book_label(167,136,405,*item.title ? item.title : word("Ohne Titel","Untitled","Sans titre"),item.author);
    char details[96],position[64];
    if(*format && kilobytes>0)snprintf(details,sizeof(details),"%s · %.1f MB",format,kilobytes/1024.0);
    else if(*format)snprintf(details,sizeof(details),"%s",format);
    else if(kilobytes>0)snprintf(details,sizeof(details),"%.1f MB",kilobytes/1024.0);
    else details[0]=0;
    if(*details)lumen_text(167,233,288,24,details,PAINT_SECONDARY,0,1);
    if(detail_total>0)snprintf(position,sizeof(position),word("Seite %d von %d","Page %d of %d","Page %d sur %d"),detail_page+1,detail_total);
    else snprintf(position,sizeof(position),"%s",word("Lesefortschritt","Reading progress","Progression"));
    lumen_text(167,259,288,31,position,PAINT_BODY,0,1);
    lumen_progress_ring(541,265,24,item.progress<0 ? 0 : item.progress>100 ? 100 : item.progress);
    lumen_button_action("read",28,314,544,48,supported ? word("Lesen","Read","Lire") :
        word("Im Kindle lesen","Read in Kindle","Lire sur Kindle"),1);
    lumen_text(28,382,544,34,book_summary_label(),PAINT_HEADING,0,1);
    lumen_wrapped(28,427,544,81,*summary ? summary : book_no_summary(),
        *summary ? PAINT_BODY : PAINT_SECONDARY,3);
    if(*summary || *book_language || *publisher || *published || *subjects)
        lumen_button_action("book-info",28,519,544,44,
            word("Über dieses Buch","About this book","À propos de ce livre"),0);
    lumen_list_divider(28,581,572);
    lumen_button_action("pin",28,593,264,48,item.pin ? word("Loslösen","Unpin","Désépingler") : word("Anheften","Pin","Épingler"),0);
    lumen_button_action("delete",308,593,264,48,word("Buch löschen","Delete book","Supprimer le livre"),0);
    lumen_button_action("title",28,650,264,48,word("Titel bearbeiten","Edit title","Modifier le titre"),0);
    lumen_button_action("author",308,650,264,48,word("Autor bearbeiten","Edit author","Modifier l’auteur"),0);
}
static void draw(void) {
    if(lumen_back)lumen_set_back_title(view==BOOK_INFO || (view==DETAIL && confirm) ?
        word("Buchdetails","Book details","Détails du livre") :
        word("Meine Bibliothek","My Library","Ma bibliothèque"));
    if(view==PREFERENCES) {
        const char *modes[]={word("Titel","Title","Titre"),word("Autor","Author","Auteur"),
            word("Zuletzt gelesen","Last read","Dernière lecture"),word("Zuletzt hinzugefügt","Recently added","Ajout récent"),
            word("Dateigröße","Size","Taille"),word("Fortschritt","Progress","Progression")};
        lumen_form(word("Bibliothek","Library","Bibliothèque"));
        if(query_api)lumen_form_choice("layout",word("Ansicht","View","Affichage"),layout_modes()[grid]);
        if(grid)lumen_form_choice("covers",word("Coverformat","Cover fit","Format des couvertures"),cover_modes()[original_cover]);
        lumen_form_choice("sort",word("Sortierung","Sort by","Trier par"),modes[sort<0 ? 0 : sort]);
    } else if(view==DETAIL)draw_book_detail();
    else if(view==BOOK_INFO)draw_book_info();
    else shelf();
    if(confirm) {
        ui_paint_surface(20,274,560,218,16,255,100);
        ui_paint_text(30,294,540,50,word("Buch dauerhaft löschen?","Permanently delete this book?",
            "Supprimer définitivement ce livre ?"),PAINT_HEADING);
        ui_paint_text(36,350,528,44,*delete_title ? delete_title : word("Ohne Titel","Untitled","Sans titre"),PAINT_BODY);
        lumen_button_action("cancel",36,414,250,52,word("Abbrechen","Cancel","Annuler"),0);
        lumen_button_action("confirm",312,414,250,52,word("Buch löschen","Delete book","Supprimer le livre"),1);
    }
}
static void read_row(int row,int field) {
    char key[32];
    snprintf(key,sizeof(key),"id%d",field);lumen_string(key,books[row].id,sizeof(books[row].id));
    snprintf(key,sizeof(key),"title%d",field);lumen_string(key,books[row].title,sizeof(books[row].title));
    snprintf(key,sizeof(key),"author%d",field);lumen_string(key,books[row].author,sizeof(books[row].author));
    snprintf(key,sizeof(key),"pinned%d",field);books[row].pin=lumen_number(key);
    snprintf(key,sizeof(key),"progress%d",field);books[row].progress=lumen_number(key);
}
static int input(const Input *in) {
    if(in->kind==INPUT_OPEN) {
        if(lumen_number("api"))query_api=!!lumen_number("catalog_query");
        if(query_api) {
            lumen_state_register("shelf-sort",0,&sort,sizeof(sort));
            /* The state SDK registers one buffered record per app. Layout
             * was saved separately, so load it directly and preserve list
             * users' explicit zero instead of confusing it with no record. */
            size_t bytes=0;
            int restored;
            grid=1;
            if(lumen_storage_read("shelf-layout",&restored,sizeof(restored),&bytes) &&
               bytes==sizeof(restored) && (restored==0 || restored==1))grid=restored;
            if(!app_state_load("shelf-cover-fit",&original_cover,sizeof(original_cover)) ||
               (original_cover!=0 && original_cover!=1))original_cover=0;
        } else grid=0;
        if(sort<-1 || sort>=6)sort=-1;
    }
    if(in->kind==INPUT_OPEN || in->kind==INPUT_RESUME || in->kind==INPUT_REFRESH){if(view!=BOOK_INFO)load();return 1;}
    if(in->kind==INPUT_INTENT) {
        char operation[24];
        if(lumen_string("operation",operation,sizeof(operation))) {
            if(!strcmp(operation,"search") && lumen_string("text",query,sizeof(query))) {
                cancel_delete();view=SHELF;page=0;set_back();load();
            } else if(!strcmp(operation,"book-detail") && lumen_string("text",selected,sizeof(selected))) {
                cancel_delete();open_detail();
            }
        }
        return 1;
    }
    if(in->kind==INPUT_BACK) {
        if(confirm)cancel_delete();
        else if(view==BOOK_INFO)view=DETAIL;
        else if(view!=SHELF){view=SHELF;load();}
        else if(*query){query[0]=0;page=0;load();}
        set_back();return 1;
    }
    if(in->kind==INPUT_PAGE && !confirm && view==SHELF){page=in->x>=0 && in->x<342 ? in->x : 0;load();return 1;}
    if(confirm && (in->kind==INPUT_SELECT || in->kind==INPUT_TEXT))return 1;
    if(in->kind==INPUT_SELECT) {
        if(view==PREFERENCES && grid && in->x==8 && (in->y==0 || in->y==1)) {
            int value=in->y;
            if(app_state_save("shelf-cover-fit",&value,sizeof(value)))original_cover=value;
            return 1;
        }
        if(query_api && in->x==7 && (in->y==0 || in->y==1)) {
            grid=in->y;
            has_recent=page=0;
            memset(books,0,sizeof(books));
            lumen_state_queue("shelf-layout",&grid,sizeof(grid));
            load();
        }
        if(in->x==2 && in->y>=0 && in->y<6) {
            if(query_api) {
                sort=in->y;
                lumen_state_queue("shelf-sort",&sort,sizeof(sort));
                page=0;load();
            } else {
                char value[2]={(char)('0'+in->y),0};lumen_service("library","sort",value,3);
            }
        }
        if(view==SHELF && in->x==3 && in->y>=0 && in->y<3 && *selected_title) {
            if(in->y==0)action("pin",NULL);
            if(in->y==1)open_detail();
            if(in->y==2)ask_delete(selected_title);
            selected_title[0]=0;
            set_back();
        }
        return 1;
    }
    if(in->kind==INPUT_TEXT) {
        char value[384];
        if(lumen_string("text",value,sizeof(value))) {
            if(in->x==1){snprintf(query,sizeof(query),"%.*s",(int)sizeof(query)-1,value);page=0;set_back();load();}
            if(view==DETAIL && *value && (in->x==5 || in->x==6))action(in->x==5 ? "title" : "author",value);
        }
        return 1;
    }
    if(in->kind==INPUT_SERVICE) {
        if(in->x==1 && in->y) {
            if(!query_api || sort<0)sort=lumen_number("sort");
            if(sort<0 || sort>=6)sort=0;
            if(query_api) {
                int recent=!grid && !*query && !!lumen_number("has_recent"),old=has_recent;
                int count=lumen_number("count");
                has_recent=recent;
                pages=recent ? 1+(count>3 ? (count-3+5)/6 : 0) : count ? (count+5)/6 : 1;
                if(page>=pages){page=pages-1;load();return 1;}
                if(old!=recent && page){load();return 1;}
                memset(books,0,sizeof(books));
                for(int i=0;i<(recent && !page ? 3 : 6);i++)read_row(i,i);
                if(recent && !page)read_row(6,16);
            } else {
                page=lumen_number("page");pages=lumen_number("pages");
                for(int i=0;i<7;i++)read_row(i,i);
            }
        } else if(in->x==2 && view==DETAIL) {
            if(!in->y){detail_failed=1;return 1;}
            typeof(item) original=books[0];read_row(0,0);
            if(strcmp(books[0].id,selected)){books[0]=original;return 1;}
            item=books[0];books[0]=original;
            detail_ready=1;detail_failed=0;
            summary[0]=book_language[0]=publisher[0]=published[0]=subjects[0]=0;
            lumen_string("summary",summary,sizeof(summary));
            lumen_string("language",book_language,sizeof(book_language));
            lumen_string("publisher",publisher,sizeof(publisher));
            lumen_string("published",published,sizeof(published));
            lumen_string("subjects",subjects,sizeof(subjects));
            lumen_string("raw_author",raw_author,sizeof(raw_author));
            lumen_string("format",format,sizeof(format));supported=lumen_number("supported");
            detail_page=lumen_number("page");detail_total=lumen_number("total");kilobytes=lumen_number("kilobytes");
        } else if(in->x==4 && !in->y && view==SHELF){open_detail();}
        else if(in->x==3) {
            if(!in->y)lumen_request("notify","Library",word("Aktion fehlgeschlagen.","Action failed.","Échec de l’action."),0);
            else load();
        }
        return 1;
    }
    char id[64];
    int clicked=lumen_action(in,id,"clicked");
    if(!clicked)return 0;
    if(confirm) {
        if(!strcmp(id,"confirm")) {
            lumen_service(catalog_service(),"delete",delete_id,3);
            view=SHELF;
        }
        else if(!clicked || strcmp(id,"cancel"))return 0;
        cancel_delete();set_back();
        return 1;
    }
    if(view==DETAIL && clicked) {
        if(!detail_ready)return 1;
        if(!strcmp(id,"book-info")){view=BOOK_INFO;set_back();}
        else if(!strcmp(id,"read"))action("read",NULL);
        else if(!strcmp(id,"pin"))action("pin",NULL);
        else if(!strcmp(id,"title"))lumen_request("input",word("Titel","Title","Titre"),item.title,5);
        else if(!strcmp(id,"author"))lumen_request("input",word("Autor","Author","Auteur"),raw_author,6);
        else if(!strcmp(id,"delete"))ask_delete(item.title);
        return 1;
    }
    if(view==PREFERENCES && clicked && query_api && !strcmp(id,"layout")) {
        lumen_select_anchored(layout_modes(),2,grid,7,"layout");return 1;
    }
    if(view==PREFERENCES && clicked && grid && !strcmp(id,"covers")) {
        lumen_select_anchored(cover_modes(),2,original_cover,8,"covers");return 1;
    }
    if(view==PREFERENCES && clicked && !strcmp(id,"sort")) {
        const char *modes[]={word("Titel","Title","Titre"),word("Autor","Author","Auteur"),
            word("Zuletzt gelesen","Last read","Dernière lecture"),word("Zuletzt hinzugefügt","Recently added","Ajout récent"),
            word("Dateigröße","Size","Taille"),word("Fortschritt","Progress","Progression")};
        lumen_select(modes,6,sort<0 ? 0 : sort,2);return 1;
    }
    if(view!=SHELF)return 0;
    if(clicked && !strcmp(id,"preferences")){view=PREFERENCES;set_back();return 1;}
    if(clicked && !strcmp(id,"search")) {
        lumen_request("input",word("Bücher suchen","Search books","Chercher des livres"),query,1);
        return 1;
    }
    int more=!strncmp(id,"more-",5);
    if((!more && strncmp(id,"book-",5)) || strlen(id)!=6 || id[5]<'0' || id[5]>'6')return 0;
    int index=id[5]-'0';
    if(!*books[index].id)return 0;
    snprintf(selected,sizeof(selected),"%s",books[index].id);
    selected_title[0]=0;
    if(more) {
        snprintf(selected_title,sizeof(selected_title),"%s",*books[index].title ? books[index].title : word("Ohne Titel","Untitled","Sans titre"));
        const char *modes[]={books[index].pin ? word("Loslösen","Unpin","Désépingler") :
            word("Anheften","Pin","Épingler"),word("Buchdetails","Book details","Détails"),
            word("Löschen","Delete","Supprimer")};
        const int icons[]={IC_PIN,IC_BOOK,IC_TRASH};
        lumen_select_menu(modes,icons,3,-1,3,id);
    } else if(grid)open_detail();
    else action("read",NULL);
    return 1;
}
int main(void){lumen_run(draw,input,NULL);return 0;}
