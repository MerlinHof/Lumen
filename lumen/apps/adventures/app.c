#include "lumen_app.h"
#include "engine.h"
#include "source.h"

enum { SHELF, PLAY, DISCOVER, RESTART };
enum { EDIT_SEARCH=11, EDIT_URL=12, MEASURE_BASE=200, ART_W=544, ART_H=188, SHELF_MAX=48 };
enum { JOB_SEARCH=1, JOB_DOWNLOAD, JOB_IMAGE };
typedef struct { char slug[65],title[128]; int choices,complete,started; } Adventure;
static Adventure shelf[SHELF_MAX];
static int shelf_count,view,page,selection=-1;
static InkScene scene;
static char active[65],remote[INK_URL_MAX],query[96],status[176];
static int job,layout_ticket,rows,ready,image_on,revision;
static unsigned short offsets[INK_TEXT_MAX];
static pid_t worker;
static ItchProjects projects;
int ink_image(const unsigned char *,size_t,unsigned char *,int,int);

static const char *word(const char *de,const char *en,const char *fr) {
    return lumen_language==1 ? en : lumen_language==2 ? fr : de;
}
static void set_status(const char *message) {snprintf(status,sizeof(status),"%s",message);}
static void mark_failure(void) {
    set_status(word("Geschichte oder Datei nicht lesbar.","Could not read this story or file.",
        "Impossible de lire cette histoire ou ce fichier."));
}
static void path_for(char out[256],const char *slug,const char *suffix,int incoming) {
    snprintf(out,256,"%s/%s%s",incoming ? "inbox" : "progress",slug,suffix);
}
static int read_head(const char *slug,InkScene *head) {
    char path[256],leaf[256];path_for(path,slug,".state",0);
    int directory=lumen_storage_parent(path,0,leaf);
    if(directory<0)return 0;
    int fd=openat(directory,leaf,O_RDONLY|O_NOFOLLOW|O_NONBLOCK|O_CLOEXEC);
    close(directory);
    if(fd<0)return 0;
    struct stat info;
    int ok=!fstat(fd,&info) && S_ISREG(info.st_mode) && info.st_size>(off_t)sizeof(*head) &&
        info.st_size<=(off_t)(sizeof(*head)+INK_STATE_MAX);
    FILE *stream=ok ? fdopen(fd,"rb") : NULL;
    if(!stream){close(fd);return 0;}
    ok=fread(head,1,sizeof(*head),stream)==sizeof(*head) && head->version==1 &&
       head->count>=0 && head->count<=INK_CHOICE_MAX && head->decisions>=0 &&
       head->decisions<=1000000 && head->page>=0 && head->page<=INK_TEXT_MAX &&
       (head->picking==0 || (head->picking==1 && head->count>0 && head->page<(head->count+5)/6)) &&
       (head->complete==0 || head->complete==1) && (head->more==0 || head->more==1) &&
       memchr(head->title,0,sizeof(head->title)) && memchr(head->art,0,sizeof(head->art)) &&
       memchr(head->text,0,sizeof(head->text));
    for(int i=0;i<head->count && ok;i++)ok=memchr(head->choices[i],0,sizeof(head->choices[i]))!=NULL;
    fclose(stream);
    return ok;
}
static void display_name(char title[128],const char *slug) {
    snprintf(title,128,"%s",slug);
    for(char *p=title;*p;p++)if(*p=='-' || *p=='_')*p=' ';
    if(*title>='a' && *title<='z')*title=(char)(*title-'a'+'A');
}
static int list_one(const char *name,int directory,void *user) {
    (void)user;
    size_t n=strlen(name);
    if(directory || n<=5 || strcmp(name+n-5,".json") || !slug_valid(name,n-5))return 0;
    if(shelf_count>=SHELF_MAX)return 1;
    Adventure *item=&shelf[shelf_count++];
    memset(item,0,sizeof(*item));memcpy(item->slug,name,n-5);
    InkScene head;
    if(read_head(item->slug,&head)) {
        item->started=1;item->choices=head.decisions;item->complete=head.complete;
        if(*head.title)snprintf(item->title,sizeof(item->title),"%s",head.title);
    }
    if(!*item->title)display_name(item->title,item->slug);
    return 0;
}
static int shelf_sort(const void *a,const void *b) {
    return strcasecmp(((const Adventure*)a)->title,((const Adventure*)b)->title);
}
static void reload_shelf(void) {
    shelf_count=0;lumen_storage_list("inbox",list_one,NULL);
    qsort(shelf,(size_t)shelf_count,sizeof(*shelf),shelf_sort);
}
static uint32_t fingerprint(const unsigned char *data,size_t bytes) {
    uint32_t hash=2166136261u;
    for(size_t i=0;i<bytes;i++)hash=(hash^data[i])*16777619u;
    return hash;
}
static int save_play(void) {
    char path[256];path_for(path,active,".state",0);
    unsigned char *data=malloc(sizeof(scene)+INK_STATE_MAX);
    if(!data)return 0;
    memcpy(data,&scene,sizeof(scene));
    char *js=(char*)data+sizeof(scene);
    int ok=ink_save(js,INK_STATE_MAX) &&
        lumen_storage_write(path,data,sizeof(scene)+strlen(js)+1);
    free(data);
    return ok;
}
static int open_play(const char *slug,int reset) {
    char path[256];unsigned char *source=malloc(INK_JSON_MAX+1);
    if(!source)return 0;
    path_for(path,slug,".json",1);
    size_t bytes=0;
    if(!lumen_storage_read(path,source,INK_JSON_MAX,&bytes) || !bytes) {free(source);return 0;}
    source[bytes]=0;
    InkScene draft={0},head;
    draft.version=1;draft.source=fingerprint(source,bytes);
    display_name(draft.title,slug);
    int valid=0,ok=0;
    char *checkpoint=NULL;
    if(!reset && read_head(slug,&head) && head.source==draft.source) {
        checkpoint=malloc(sizeof(InkScene)+INK_STATE_MAX);
        size_t stored=0;path_for(path,slug,".state",0);
        valid=checkpoint && lumen_storage_read(path,checkpoint,sizeof(InkScene)+INK_STATE_MAX,&stored) &&
            stored>sizeof(InkScene) && checkpoint[stored-1]==0;
        if(valid) {
            ok=ink_start((const char*)source,bytes,checkpoint+sizeof(InkScene));
            if(ok)draft=head;
            else valid=0;
        }
    }
    if(!valid)ok=ink_start((const char*)source,bytes,NULL) && ink_advance(&draft,-1);
    free(checkpoint);free(source);
    if(!ok){ink_close();return 0;}
    scene=draft;
    snprintf(active,sizeof(active),"%s",slug);
    if(!valid && !save_play()){ink_close();return 0;}
    path_for(path,slug,".source",0);
    size_t used=0;remote[0]=0;
    if(lumen_storage_read(path,remote,sizeof(remote)-1,&used))remote[used]=0;
    else remote[0]=0;
    return 1;
}
static void measure(void) {
    ready=!*scene.text;rows=0;offsets[0]=0;
    if(!ready) {
        if(++layout_ticket>=90000)layout_ticket=MEASURE_BASE;
        lumen_text_measure(scene.text,528,528,0,15,layout_ticket);
    }
}
static void layout_read(void) {
    char lengths[32768];
    if(!wire_bounded_string("breaks",lengths,sizeof(lengths)))return;
    size_t size=strlen(scene.text),offset=0;
    int n=0;
    for(char *at=lengths;offset<size && n<INK_TEXT_MAX-1;) {
        char *end;long take=strtol(at,&end,10);
        if(end==at || take<1 || (size_t)take>size-offset)return;
        offsets[n++]=(unsigned short)offset;
        offset+=(size_t)take;at=end;
    }
    if(offset!=size)return;
    offsets[n]=(unsigned short)offset;rows=n;ready=1;
}
static int build_art(const unsigned char *data,size_t size) {
    unsigned char *raster=malloc(ART_W*ART_H);
    if(!raster)return 0;
    int ok=ink_image(data,size,raster,ART_W,ART_H) && lumen_storage_write("art.gray",raster,ART_W*ART_H);
    free(raster);return ok;
}
static void stop_job(void) {if(worker>0)lumen_worker_cancel(&worker);job=0;}
static void art_load(void) {
    stop_job();image_on=0;
    if(!art_valid(scene.art))return;
    char path[256];snprintf(path,sizeof(path),"inbox/%s/%s",active,scene.art);
    unsigned char *data=malloc(INK_JSON_MAX);
    if(!data)return;
    size_t size;
    if(lumen_storage_read(path,data,INK_JSON_MAX,&size) && build_art(data,size)) {
        image_on=1;revision++;free(data);return;
    }
    free(data);
    if(!itch_path(remote,0))return;
    char url[INK_URL_MAX];
    size_t end=strcspn(remote,"?");
    while(end && remote[end-1]!='/')end--;
    if(end<=8 || end+strlen(scene.art)>=sizeof(url))return;
    memcpy(url,remote,end);strcpy(url+end,scene.art);
    worker=lumen_worker_start();if(worker<0)return;
    if(!worker) {
        unsigned char *bytes=malloc(INK_JSON_MAX);
        size_t n=0;
        int ok=bytes && itch_binary(url,bytes,INK_JSON_MAX,&n) && build_art(bytes,n);
        free(bytes);
        _exit(ok ? 0 : 1);
    }
    job=JOB_IMAGE;
}
static void enter_adventure(const char *slug,int reset) {
    set_status("");
    if(!open_play(slug,reset)){mark_failure();view=SHELF;reload_shelf();return;}
    view=PLAY;measure();art_load();
}
static void next_passage(int choice) {
    if(!ink_ctx)return;
    InkScene draft=scene;
    if(ink_advance(&draft,choice)) {
        scene=draft;
        if(save_play()){set_status("");measure();art_load();return;}
    }
    char slug[65];snprintf(slug,sizeof(slug),"%s",active);
    enter_adventure(slug,0);
    set_status(word("Diese Passage konnte nicht geöffnet werden.","Could not open that passage.",
        "Impossible d’ouvrir ce passage."));
}
static int text_page_start(int index) {
    int first=image_on ? 9 : 15;
    return index<=0 ? 0 : first+(index-1)*15;
}
static int text_pages(void) {
    int first=text_page_start(1);
    return rows<=first ? 1 : 1+(rows-first+14)/15;
}
static void start_search(void) {
    stop_job();memset(&projects,0,sizeof(projects));page=0;view=DISCOVER;set_status("");
    worker=lumen_worker_start();
    if(worker<0){mark_failure();return;}
    if(!worker) {
        ItchProjects result={0};
        int ok=itch_search(query,&result) && lumen_storage_write("itch.results",&result,sizeof(result));
        _exit(ok ? 0 : 1);
    }
    job=JOB_SEARCH;
}
static void start_download(const char *url) {
    if(worker>0 || shelf_count>=SHELF_MAX)return;
    char slug[65],path[256];
    if(!itch_json_slug(url,slug)) {
        set_status(word("Direkte öffentliche itch.io-JSON-URL nötig.","Paste a direct public itch.io .json URL.",
            "Collez l’URL publique directe du fichier JSON itch.io."));
        return;
    }
    path_for(path,slug,".json",1);
    if(lumen_storage_exists(path)) {
        set_status(word("Diese Datei ist schon vorhanden.","That filename is already in your shelf.",
            "Ce fichier figure déjà dans votre bibliothèque."));
        return;
    }
    worker=lumen_worker_start();
    if(worker<0){mark_failure();return;}
    if(!worker) {
        char *data=malloc(INK_JSON_MAX+1);
        size_t size=0;
        InkScene first={0};
        if(!data || !itch_binary(url,(unsigned char*)data,INK_JSON_MAX,&size))_exit(1);
        data[size]=0;
        if(!ink_start(data,size,NULL) || !ink_advance(&first,-1))_exit(1);
        char leaf[256];int parent=lumen_storage_parent(path,1,leaf);
        int fd=parent<0 ? -1 : openat(parent,leaf,O_WRONLY|O_CREAT|O_EXCL|O_NOFOLLOW|O_CLOEXEC,0600);
        FILE *file=fd<0 ? NULL : fdopen(fd,"wb");
        int ok=file && fwrite(data,1,size,file)==size && !fflush(file) && !fsync(fd);
        if(file && fclose(file))ok=0;
        else if(fd>=0 && !file)close(fd);
        if(fd>=0 && !ok)unlinkat(parent,leaf,0);
        if(parent>=0)close(parent);
        if(ok) {
            path_for(path,slug,".source",0);
            /* Do not retain tokens or signed query strings in app data. */
            size_t base=strcspn(url,"?");
            lumen_storage_write(path,url,base);
        }
        free(data);_exit(ok ? 0 : 1);
    }
    job=JOB_DOWNLOAD;set_status("");
}
static void poll_job(void) {
    if(worker<=0)return;
    int result=lumen_worker_poll(&worker);
    if(!result)return;
    int kind=job;job=0;
    if(kind==JOB_IMAGE) {
        if(result>0){image_on=1;revision++;}
        return;
    }
    if(result<0){mark_failure();return;}
    if(kind==JOB_SEARCH) {
        size_t size;
        if(!lumen_storage_read("itch.results",&projects,sizeof(projects),&size) || size!=sizeof(projects) ||
            projects.count<0 || projects.count>ITCH_RESULTS){projects.count=0;mark_failure();}
        lumen_storage_delete("itch.results");
    } else {
        reload_shelf();view=SHELF;page=0;
        set_status(word("Zum Regal hinzugefügt.","Added to your shelf.","Ajoutée à votre bibliothèque."));
    }
}
static void meter(int y,const Adventure *item) {
    int amount=item->complete ? 100 : item->started ? 14+6*(item->choices<12 ? item->choices : 12) : 0;
    ui_paint_surface(31,y,537,6,3,200,-1);
    if(amount)ui_paint_surface(31,y,537*amount/100,6,3,0,-1);
    char text[100];
    if(item->complete)snprintf(text,sizeof(text),"%s",word("Ein Ende erreicht","Ending reached","Fin atteinte"));
    else if(item->started)snprintf(text,sizeof(text),word("%d Entscheidungen","%d choices made","%d choix effectués"),item->choices);
    else snprintf(text,sizeof(text),"%s",word("Nicht begonnen","Not started","Non commencée"));
    lumen_text(31,y-27,520,22,text,PAINT_SECONDARY,70,1);
}
static void draw_shelf(void) {
    ui_paint_heading(word("Ink-Abenteuer","Ink Adventures","Aventures Ink"),2);
    lumen_icon_action("discover",528,73,IC_SEARCH);
    if(*status)lumen_text(28,114,544,31,status,PAINT_SECONDARY,0,1);
    if(!shelf_count) {
        lumen_wrapped(28,200,544,126,
            word("Dein Regal ist leer. Suche auf itch.io oder importiere eine kompilierte Ink-JSON-Datei über die Web-Oberfläche.",
                 "Your shelf is empty. Find games on itch.io or upload a compiled Ink JSON story in the Web Interface.",
                 "Votre bibliothèque est vide. Cherchez sur itch.io ou importez une histoire Ink JSON depuis l’interface web."),PAINT_BODY,4);
        lumen_button_action("discover",28,345,544,48,word("Geschichten entdecken","Discover stories","Découvrir des histoires"),1);
        lumen_button_action("download",28,407,544,48,word("JSON-Link einfügen","Paste a JSON link","Coller un lien JSON"),0);
    }
    for(int i=0;i<6 && page*6+i<shelf_count;i++) {
        Adventure *item=&shelf[page*6+i];int y=148+i*96;
        char id[24];snprintf(id,sizeof(id),"story-%d",page*6+i);
        lumen_custom_action(id,28,y,544,84);
        lumen_text(31,y,536,42,item->title,PAINT_BODY,0,1);
        meter(y+72,item);
    }
    lumen_pager(746,page,(shelf_count+5)/6);
}
static void draw_search(void) {
    ui_paint_heading("itch.io",2);
    lumen_icon_action("search",528,73,IC_SEARCH);
    lumen_button_action("download",28,126,544,45,word("JSON-Link einfügen","Paste a JSON link","Coller un lien JSON"),0);
    if(worker>0 || *status)
        lumen_text(28,173,544,38,worker>0 ? word("Wird geladen …","Loading…","Chargement…") : status,PAINT_SECONDARY,0,1);
    for(int i=0;i<6 && page*6+i<projects.count;i++) {
        int at=page*6+i,y=220+i*70;
        char id[24];snprintf(id,sizeof(id),"project-%d",at);
        lumen_custom_action(id,28,y,544,66);
        lumen_wrapped(32,y+3,490,58,projects.items[at].title,PAINT_BODY,2);
        ui_paint_icon_button(528,y+9,IC_NEXT);
        lumen_list_divider(28,y+66,572);
    }
    if(worker<=0 && !projects.count && !*status)
        lumen_wrapped(28,230,544,98,word("Keine Projekte gefunden.","No projects found.",
            "Aucun projet trouvé."),PAINT_BODY,3);
    lumen_text(28,676,544,26,word("Nur Spiele mit öffentlicher Ink-JSON sind importierbar.",
        "Only games with public Ink JSON files can be imported.",
        "Seuls les jeux avec un fichier Ink JSON public sont importables."),PAINT_SECONDARY,70,1);
    lumen_pager(746,page,(projects.count+5)/6);
}
static void passage_line(int index,int y) {
    size_t start=offsets[index],end=offsets[index+1];
    while(end>start && (scene.text[end-1]=='\n' || scene.text[end-1]=='\r'))end--;
    if(end<=start)return;
    char line[INK_TEXT_MAX];
    memcpy(line,scene.text+start,end-start);line[end-start]=0;
    lumen_text(29,y,542,26,line,PAINT_BODY,0,1);
}
static void draw_play(void) {
    ui_paint_heading(scene.title,1);
    if(scene.picking) {
        const int per=6;
        for(int i=0;i<per && scene.page*per+i<scene.count;i++) {
            int at=scene.page*per+i,y=155+i*87;
            char id[24];snprintf(id,sizeof(id),"choice-%d",at);
            lumen_custom_action(id,28,y,544,80);
            lumen_wrapped(36,y+7,495,71,scene.choices[at],PAINT_BODY,3);
            ui_paint_icon_button(528,y+17,IC_NEXT);
            lumen_list_divider(28,y+81,572);
        }
        lumen_pager(746,scene.page,(scene.count+per-1)/per);
        return;
    }
    if(!ready){lumen_text(30,159,540,40,word("Seite wird gesetzt …","Laying out the page…","Mise en page…"),PAINT_SECONDARY,0,1);return;}
    int pages=text_pages(),at=scene.page<pages ? scene.page : pages-1;
    int first=text_page_start(at),end=text_page_start(at+1),top=152;
    if(!at && image_on) {lumen_bitmap("art.gray",28,139,ART_W,ART_H,revision);top=337;}
    for(int i=first;i<end && i<rows;i++)passage_line(i,top+(i-first)*29);
    if(at+1==pages) {
        if(scene.more || scene.count)lumen_button_action("next",28,641,544,50,scene.count ?
            word("Entscheidung treffen","Make a choice","Faire un choix") :
            word("Weiterlesen","Continue reading","Continuer la lecture"),1);
        else lumen_button_action("restart",28,641,544,50,word("Neu spielen","Play again","Rejouer"),0);
    }
    if(*status)lumen_text(28,704,544,31,status,PAINT_SECONDARY,0,1);
    lumen_pager(746,at,pages);
}
static void draw(void) {
    lumen_back=view!=SHELF;
    if(view==PLAY || view==DISCOVER)lumen_set_back_title(word("Abenteuer","Adventures","Aventures"));
    if(worker>0)lumen_schedule(250);
    if(view==SHELF)draw_shelf();
    else if(view==DISCOVER)draw_search();
    else if(view==PLAY)draw_play();
    else {
        ui_paint_heading(word("Neu beginnen?","Start over?","Recommencer ?"),0);
        lumen_wrapped(28,230,544,100,word("Dein bisheriger Spielstand wird ersetzt.",
            "This replaces your current playthrough.","Cela remplace votre partie actuelle."),PAINT_BODY,3);
        lumen_button_action("confirm-reset",28,365,544,49,word("Neu beginnen","Start over","Recommencer"),1);
        lumen_button_action("cancel-reset",28,430,544,49,word("Abbrechen","Cancel","Annuler"),0);
    }
}
static int action_index(const char *id,const char *prefix,int count) {
    size_t n=strlen(prefix);if(strncmp(id,prefix,n))return -1;
    const char *p=id+n;if(*p<'0' || *p>'9')return -1;
    char *end;long index=strtol(p,&end,10);
    return !*end && index>=0 && index<count ? (int)index : -1;
}
static int input(const Input *in) {
    if(in->kind==INPUT_OPEN || in->kind==INPUT_RESUME || in->kind==INPUT_REFRESH) {
        if(view==SHELF)reload_shelf();
        else if(in->kind==INPUT_RESUME && (view==PLAY || view==RESTART) && !ink_ctx) {
            char slug[65];snprintf(slug,sizeof(slug),"%s",active);
            int resetting=view==RESTART;
            enter_adventure(slug,0);
            if(view==PLAY && resetting)view=RESTART;
        }
        poll_job();return 1;
    }
    if(in->kind==INPUT_TICK){poll_job();return 1;}
    if(in->kind==INPUT_PAUSE) {
        if((view==PLAY || view==RESTART) && ink_ctx) {
            /* Keep RAM idle while another app is open. If a checkpoint cannot
             * be saved, keep the old live state rather than discard progress. */
            if(save_play()){stop_job();ink_close();}
        }
        return 1;
    }
    if(in->kind==INPUT_BACK && view!=SHELF) {
        if(view==RESTART){view=PLAY;return 1;}
        if(view==PLAY && scene.picking) {scene.picking=0;scene.page=text_pages()-1;return 1;}
        if(view==PLAY){save_play();ink_close();}
        stop_job();view=SHELF;page=0;set_status("");reload_shelf();return 1;
    }
    if(in->kind==INPUT_PAGE) {
        if(in->x<0)return 1;
        if(view==PLAY) {
            const int count=scene.picking ? (scene.count+5)/6 : text_pages();
            if(in->x<count)scene.page=in->x;
        } else if((view==DISCOVER && in->x<(projects.count+5)/6) ||
                  (view==SHELF && in->x<(shelf_count+5)/6))page=in->x;
        return 1;
    }
    if(in->kind==INPUT_SERVICE && (view==PLAY || view==RESTART) && !ready && in->x==layout_ticket) {
        if(in->y)layout_read();
        return 1;
    }
    if(in->kind==INPUT_TEXT) {
        if(in->x==EDIT_SEARCH && view==DISCOVER && wire_bounded_string("text",query,sizeof(query)))start_search();
        else if(in->x==EDIT_URL && (view==DISCOVER || view==SHELF)) {
            char url[INK_URL_MAX];
            if(wire_bounded_string("text",url,sizeof(url)))start_download(url);
        }
        return 1;
    }
    if(in->kind!=INPUT_COMPONENT)return 0;
    char id[64],gesture[24];
    if(!lumen_string("id",id,sizeof(id)) || !lumen_string("gesture",gesture,sizeof(gesture)) || strcmp(gesture,"clicked"))return 0;
    if(!strcmp(id,"download") && (view==DISCOVER || view==SHELF) && !job) {
        if(view==SHELF){view=DISCOVER;projects.count=0;page=0;}
        lumen_request("input",word("Öffentliche Ink-JSON-URL","Public Ink JSON URL","URL publique du fichier Ink JSON"),"",EDIT_URL);
    } else if(view==SHELF) {
        if(!strcmp(id,"discover")) {query[0]=0;start_search();}
        else {
            int index=action_index(id,"story-",shelf_count);
            if(index>=0)enter_adventure(shelf[index].slug,0);
        }
    } else if(view==DISCOVER) {
        if(!strcmp(id,"search"))lumen_request("input",word("Ink auf itch.io suchen","Search itch.io","Rechercher sur itch.io"),query,EDIT_SEARCH);
        else {
            int index=action_index(id,"project-",projects.count);
            if(index>=0 && memchr(projects.items[index].url,0,sizeof(projects.items[index].url)) &&
               itch_path(projects.items[index].url,1))lumen_app_open_with("lumen.browser","open_url","",
                   projects.items[index].title,projects.items[index].url);
        }
    } else if(view==PLAY && ready) {
        if(scene.picking) {
            int index=action_index(id,"choice-",scene.count);
            if(index>=0)next_passage(index);
        } else if(!strcmp(id,"next") && scene.page+1>=text_pages()) {
            if(scene.count)scene.picking=1,scene.page=0;
            else if(scene.more)next_passage(-1);
        } else if(!strcmp(id,"restart") && scene.complete)view=RESTART;
    } else if(view==RESTART) {
        if(!strcmp(id,"confirm-reset")) {
            char slug[65];snprintf(slug,sizeof(slug),"%s",active);enter_adventure(slug,1);
        } else if(!strcmp(id,"cancel-reset"))view=PLAY;
    }
    return 1;
}
int main(void) {
    layout_ticket=MEASURE_BASE;
    lumen_run(draw,input,NULL);
    stop_job();ink_close();return 0;
}
