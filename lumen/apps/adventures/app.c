#include "lumen_app.h"
#include "engine.h"
#include "source.h"

enum { SHELF, PLAY, DISCOVER, RESTART, ADD, PROJECT };
enum { CATALOG_PAGE_SIZE=7 };
enum { EDIT_SEARCH=11, EDIT_URL=12, MEASURE_BASE=200, ART_W=504, ART_H=177, CARD_W=248, CARD_H=87, PROJECT_ART_W=528, PROJECT_ART_H=130, SHELF_MAX=48 };
enum { JOB_DOWNLOAD=1, JOB_IMAGE };
typedef struct { char slug[65],title[128]; int choices,complete,started; } Adventure;
static Adventure shelf[SHELF_MAX];
static int shelf_count,view,page,selection=-1,add_from;
static InkScene scene;
static char active[65],remote[INK_URL_MAX],query[96],status[176];
static int job,layout_ticket,rows,ready,image_on,revision,project_revision;
static unsigned short offsets[INK_TEXT_MAX];
static pid_t worker;
int ink_image(const unsigned char *,size_t,unsigned char *,int,int);
typedef struct { const char *id,*title,*author,*summary,*asset,*cover; } CatalogStory;
static const CatalogStory catalog[]={
 {"catalog-the-intercept","The Intercept","inkle","Bletchley Park, 1942. A component from the Bombe machine has vanished, and you are under suspicion.","assets/catalog/the-intercept.json","assets/catalog/the-intercept-cover.png"},
 {"catalog-dark-aisle","Dark Aisle: A Retail Roguelike","Nick Bush","The mall has closed for the night. Find your way out in this replayable Ink mini-roguelike.","assets/catalog/dark-aisle.json",NULL},
 {"catalog-innkeeper","It Is An Innkeeper","IFcoltransG","Run an inn in a land of adventurers. A melancholy tale about the person left behind when heroes go questing.","assets/catalog/innkeeper.json",NULL},
 {"catalog-dream-on","Dream On","bobon4uto","It is late. Go to sleep or wander through a short, strange story with four endings.","assets/catalog/dream-on.json",NULL},
 {"catalog-antiu","Contra la letra veintidós","JumpyLetro","A young newcomer to Madrid has urgent news to share. An interactive story in Spanish.","assets/catalog/antiu.json",NULL},
 {"catalog-station-7","Последний кислород","ttopnikovroma-rgb","The oxygen pump at Station 7 has failed. A science-fiction survival story in Russian.","assets/catalog/station-7.json",NULL},
 {"catalog-cold-case","Cold Case","Olaf Moriarty Solstrand","A detective arrives at an ice cream parlor to investigate its owner’s murder.","assets/catalog/cold-case.json","assets/catalog/cold-case-title-screen.png"}
};
static const CatalogStory *matches[sizeof(catalog)/sizeof(*catalog)];
static int match_count,project_art;
static const CatalogStory *catalog_story(const char *id) {
 for(size_t i=0;i<sizeof(catalog)/sizeof(*catalog);i++)if(!strcmp(catalog[i].id,id))return &catalog[i];
 return NULL;
}


static const char *word(const char *de,const char *en,const char *fr) {
    return lumen_language==1 ? en : lumen_language==2 ? fr : de;
}
static void set_status(const char *message) {snprintf(status,sizeof(status),"%s",message);}
static void save_warning(void) {
    set_status(word("Fortschritt konnte nicht gespeichert werden.","Progress could not be saved.",
        "La progression n’a pas pu être enregistrée."));
}
static void engine_failure(void) {
    if(ink_failure==INK_ENGINE) set_status(word("Ink-Engine konnte nicht starten.","Could not start the Ink engine.","Impossible de démarrer le moteur Ink."));
    else if(ink_failure==INK_FORMAT) set_status(word("Ungültige JSON-Datei.","Invalid JSON file.","Fichier JSON invalide."));
    else set_status(word("Diese Ink-Geschichte ist nicht kompatibel.","This Ink story is not compatible.","Cette histoire Ink n’est pas compatible."));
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
    const CatalogStory *verified=catalog_story(slug);
    if(verified){snprintf(title,128,"%s",verified->title);return;}
    snprintf(title,128,"%s",slug);
    for(char *p=title;*p;p++)if(*p=='-' || *p=='_')*p=' ';
    if(*title>='a' && *title<='z')*title=(char)(*title-'a'+'A');
}
static int list_one(const char *name,int directory,void *user) {
    (void)user;
    size_t n=strlen(name);
    if(directory || n<=5 || strcmp(name+n-5,".json") || !slug_valid(name,n-5))return 0;
    if(shelf_count>=SHELF_MAX)return 1;
    for(int i=0;i<shelf_count;i++)if(strlen(shelf[i].slug)==n-5 && !memcmp(shelf[i].slug,name,n-5))return 0;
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
    for(size_t i=0;i<sizeof(catalog)/sizeof(*catalog);i++) {
        InkScene head;
        if(read_head(catalog[i].id,&head)){char name[80];snprintf(name,sizeof(name),"%s.json",catalog[i].id);list_one(name,0,NULL);}
    }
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
    const CatalogStory *verified=catalog_story(slug);
    path_for(path,slug,".json",1);
    size_t bytes=0;
    if(!source || !(verified ? lumen_storage_read_at(getenv("LUMEN_APP_ASSETS"),verified->asset,source,INK_JSON_MAX,&bytes)
                              : lumen_storage_read(path,source,INK_JSON_MAX,&bytes)) || !bytes) {
        free(source);
        set_status(verified ? word("Ink-Paket unvollständig. Bitte aktualisieren.","Bundled story missing. Update Ink Adventures.","Histoire intégrée manquante. Mettez l’application à jour.")
                            : word("Ink-Datei fehlt, ist zu groß oder nicht lesbar.","Ink file missing, too large, or unreadable.","Fichier Ink absent, trop grand ou illisible."));
        return 0;
    }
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
    if(!ok){engine_failure();ink_close();return 0;}
    if(!strcmp(slug,"catalog-cold-case"))
        for(int i=0;i<draft.count;i++) {
            char *alias=strchr(draft.choices[i],'|');
            if(alias)*alias=0;
        }
    scene=draft;
    snprintf(active,sizeof(active),"%s",slug);
    if(!valid && !save_play())save_warning();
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
        lumen_text_measure(scene.text,474,474,0,14,layout_ticket);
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
static const char *render_root(void) {return getenv("LUMEN_APP_SURFACES");}
static int build_raster(const unsigned char *data,size_t size,const char *path,int width,int height) {
    unsigned char *raster=malloc((size_t)width*height);
    if(!raster)return 0;
    int transient=!strcmp(path,"art.gray") || !strcmp(path,"project.gray");
    const char *root=transient ? render_root() : NULL;
    int ok=ink_image(data,size,raster,width,height) && (root ? lumen_storage_write_at(root,path,raster,(size_t)width*height) : lumen_storage_write(path,raster,(size_t)width*height));
    free(raster);return ok;
}
static void story_cover(const unsigned char *data,size_t size) {
    char path[256];
    path_for(path,active,".cover",0);
    if(!lumen_storage_exists(path))build_raster(data,size,path,CARD_W,CARD_H);
}
static void import_explicit_cover(void) {
    char output[256];path_for(output,active,".cover",0);
    if(lumen_storage_exists(output))return;
    static const char *const names[]={"cover.png","cover.jpg","cover.jpeg"};
    unsigned char *data=malloc(INK_JSON_MAX);
    if(!data)return;
    for(size_t i=0;i<sizeof(names)/sizeof(names[0]);i++) {
        char path[256];size_t size;
        snprintf(path,sizeof(path),"inbox/%s/%s",active,names[i]);
        if(lumen_storage_read(path,data,INK_JSON_MAX,&size) &&
           build_raster(data,size,output,CARD_W,CARD_H))break;
    }
    const CatalogStory *verified=catalog_story(active);
    size_t size=0;
    if(verified && verified->cover && !lumen_storage_exists(output) && lumen_storage_read_at(getenv("LUMEN_APP_ASSETS"),verified->cover,data,INK_JSON_MAX,&size))
        build_raster(data,size,output,CARD_W,CARD_H);
    free(data);
}
static void stop_job(void) {if(worker>0)lumen_worker_cancel(&worker);job=0;}
static void art_load(void) {
    stop_job();image_on=0;
    import_explicit_cover();
    if(!art_valid(scene.art))return;
    char path[256];snprintf(path,sizeof(path),"inbox/%s/%s",active,scene.art);
    unsigned char *data=malloc(INK_JSON_MAX);
    if(!data)return;
    size_t size;
    const CatalogStory *verified=catalog_story(active);
    int bundled=0;
    if(verified && !strcmp(verified->id,"catalog-cold-case") &&
       (!strcmp(scene.art,"title-screen.png") || !strcmp(scene.art,"end-screen.png"))) {
        char asset[128];snprintf(asset,sizeof(asset),"assets/catalog/cold-case-%s",scene.art);
        bundled=lumen_storage_read_at(getenv("LUMEN_APP_ASSETS"),asset,data,INK_JSON_MAX,&size);
    }
    if((bundled || lumen_storage_read(path,data,INK_JSON_MAX,&size)) &&
       build_raster(data,size,"art.gray",ART_W,ART_H)) {
        if(!scene.decisions)story_cover(data,size);
        image_on=1;revision++;free(data);return;
    }
    free(data);
    if(!itch_path(remote))return;
    char url[INK_URL_MAX];
    size_t end=strcspn(remote,"?");
    while(end && remote[end-1]!='/')end--;
    if(end<=8 || end+strlen(scene.art)>=sizeof(url))return;
    memcpy(url,remote,end);strcpy(url+end,scene.art);
    worker=lumen_worker_start();if(worker<0)return;
    if(!worker) {
        unsigned char *bytes=malloc(INK_JSON_MAX);
        size_t n=0;
        int ok=bytes && itch_binary(url,bytes,INK_JSON_MAX,&n) &&
            build_raster(bytes,n,"art.gray",ART_W,ART_H);
        if(ok && !scene.decisions)story_cover(bytes,n);
        free(bytes);
        _exit(ok ? 0 : 1);
    }
    job=JOB_IMAGE;
}
static void enter_adventure(const char *slug,int reset) {
    set_status("");
    if(!open_play(slug,reset)){if(view!=PROJECT){view=SHELF;reload_shelf();}return;}
    view=PLAY;measure();art_load();
}
static void next_passage(int choice) {
    if(!ink_ctx)return;
    InkScene draft=scene;
    if(ink_advance(&draft,choice)) {
        if(!strcmp(active,"catalog-cold-case"))
            for(int i=0;i<draft.count;i++) {
                char *alias=strchr(draft.choices[i],'|');
                if(alias)*alias=0;
            }
        scene=draft;
        if(save_play())set_status("");else save_warning();
        measure();art_load();return;
    }
    char slug[65];snprintf(slug,sizeof(slug),"%s",active);
    enter_adventure(slug,0);
    set_status(word("Diese Passage konnte nicht geöffnet werden.","Could not open that passage.",
        "Impossible d’ouvrir ce passage."));
}
static int text_page_start(int index) {
    int first=image_on ? 8 : 14;
    return index<=0 ? 0 : first+(index-1)*14;
}
static int text_pages(void) {
    int first=text_page_start(1);
    return rows<=first ? 1 : 1+(rows-first+13)/14;
}
static void start_search(void) {
    stop_job();match_count=0;page=0;view=DISCOVER;set_status("");
    for(size_t i=0;i<sizeof(catalog)/sizeof(*catalog);i++) {
        const CatalogStory *story=&catalog[i];
        if(*query && !strcasestr(story->title,query) && !strcasestr(story->author,query))continue;
        matches[match_count++]=story;
    }
}
static int catalog_cover(const CatalogStory *story) {
    if(!story->cover)return 0;
    unsigned char *data=malloc(INK_JSON_MAX);size_t size=0;
    int ok=data && lumen_storage_read_at(getenv("LUMEN_APP_ASSETS"),story->cover,data,INK_JSON_MAX,&size) &&
        build_raster(data,size,"project.gray",PROJECT_ART_W,PROJECT_ART_H);
    free(data);return ok;
}
static void catalog_play(const CatalogStory *story) {
    enter_adventure(story->id,0);
}

static void start_download(const char *url) {
    if(worker>0)return;
    if(shelf_count>=SHELF_MAX) {
        set_status(word("Das Regal ist voll (48 Geschichten).","The shelf is full (48 stories).",
            "La bibliothèque est pleine (48 histoires)."));
        return;
    }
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
    if(worker<0){set_status(word("Download konnte nicht starten.","Could not start the download.","Impossible de démarrer le téléchargement."));return;}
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
        if(result>0 && !scene.page && !scene.picking){image_on=1;revision++;}
        return;
    }
    if(result<0) {
        if(kind==JOB_DOWNLOAD)set_status(word("Download fehlgeschlagen: öffentliche Ink-JSON prüfen.",
            "Download failed. Check that the link is a public Ink JSON file.",
            "Échec du téléchargement. Vérifiez le lien Ink JSON public."));
        return;
    }
    reload_shelf();view=SHELF;page=0;
    set_status(word("Zum Regal hinzugefügt.","Added to your shelf.","Ajoutée à votre bibliothèque."));

}
/* Ink branches have no fixed page count. Discrete milestones avoid promising
   a percentage of endings seen. The decision count is always factual. */
static void meter(int x,int y,const Adventure *item) {
    int step=item->complete ? 2 : item->started ? 1 : 0;
    for(int i=0;i<3;i++)ui_paint_surface(x+i*29,y,24,4,2,i<=step ? 0 : 205,-1);
    char text[112];
    if(item->complete)snprintf(text,sizeof(text),"%s",word("Ein Ende erreicht","Ending reached","Fin atteinte"));
    else if(item->started) {
        if(item->choices)snprintf(text,sizeof(text),item->choices==1 ?
            word("1 Entscheidung getroffen","1 choice made","1 choix effectué") :
            word("%d Entscheidungen getroffen","%d choices made","%d choix effectués"),item->choices);
        else snprintf(text,sizeof(text),"%s",word("Begonnen","In progress","En cours"));
    } else snprintf(text,sizeof(text),"%s",word("Nicht begonnen","Not started","Non commencée"));
    lumen_text(x+92,y-10,153,23,text,PAINT_SECONDARY,70,1);
}
static void shelf_buttons(void) {
    lumen_icon_action("discover",467,73,IC_SEARCH);
    lumen_icon_action("add",527,73,IC_PLUS);
}
static void folio_mark(int x,int y,int width,int height,int icon) {
    ui_paint_surface(x,y,width,height,8,232,-1);
    int middle=x+width/2;
    ui_paint_line(x+18,y+height/2,middle-35,y+height/2,1,145);
    ui_paint_line(middle+35,y+height/2,x+width-18,y+height/2,1,145);
    ui_paint_icon_button(middle-22,y+(height-44)/2,icon);
}
static void draw_shelf(void) {
    ui_paint_heading(word("Ink-Abenteuer","Ink Adventures","Aventures Ink"),2);
    shelf_buttons();
    if(*status)lumen_wrapped(28,114,544,42,status,PAINT_SECONDARY,2);
    if(!shelf_count) {
        folio_mark(96,163,408,102,IC_BOOK);
        lumen_text(28,289,544,48,word("Dein Abenteuerregal","Your adventure shelf","Vos aventures"),PAINT_HEADING,0,0);
        lumen_wrapped(46,351,508,100,
            word("Entdecke interaktive Geschichten oder füge eine Ink-Datei hinzu. Deine Entscheidungen werden gespeichert.",
                 "Discover interactive stories or add an Ink file. Your choices are saved as you go.",
                 "Découvrez des histoires ou ajoutez un fichier Ink. Vos choix sont enregistrés."),PAINT_BODY,4);
        lumen_button_action("discover",28,483,544,50,word("Geschichten entdecken","Discover stories","Découvrir des histoires"),1);
        lumen_button_action("add",28,551,544,50,word("Ink-Datei hinzufügen","Add an Ink story","Ajouter une histoire Ink"),0);
    }
    for(int i=0;i<6 && page*6+i<shelf_count;i++) {
        Adventure *item=&shelf[page*6+i];
        int x=28+i%2*276,y=151+i/2*188;
        char id[24],cover[256];snprintf(id,sizeof(id),"story-%d",page*6+i);
        ui_paint_surface(x,y,268,177,10,255,190);
        lumen_rounded_action(id,x,y,268,177,10);
        path_for(cover,item->slug,".cover",0);
        if(lumen_storage_exists(cover))lumen_bitmap(cover,x+10,y+9,CARD_W,CARD_H,0);
        else folio_mark(x+10,y+9,CARD_W,CARD_H,item->complete ? IC_FLAG : IC_BOOK);
        lumen_wrapped(x+12,y+106,244,48,item->title,PAINT_BODY,2);
        meter(x+12,y+162,item);
    }
    lumen_pager(746,page,(shelf_count+5)/6);
}
static void draw_search(void) {
    ui_paint_heading(word("Entdecken","Discover","Découvrir"),2);
    lumen_icon_action("search",468,73,IC_SEARCH);
    lumen_icon_action("add",528,73,IC_PLUS);
    lumen_text(28,124,544,32,*query ? query : word("Geprüfte Ink-Geschichten","Verified playable stories","Histoires Ink vérifiées"),
        PAINT_BODY,0,1);
    if(worker>0 || *status)
        lumen_text(28,159,544,38,worker>0 ? word("Wird geladen …","Loading stories…","Chargement des histoires…") : status,PAINT_SECONDARY,0,1);
    for(int i=0;i<CATALOG_PAGE_SIZE && page*CATALOG_PAGE_SIZE+i<match_count;i++) {
        int at=page*CATALOG_PAGE_SIZE+i,y=179+i*66;
        char id[24];snprintf(id,sizeof(id),"project-%d",at);
        lumen_rounded_action(id,28,y,544,65,9);
        lumen_text(32,y+4,486,33,matches[at]->title,PAINT_BODY,0,1);
        lumen_text(32,y+36,486,23,matches[at]->author,PAINT_SECONDARY,70,1);
        ui_paint_icon_button(528,y+9,IC_NEXT);
        lumen_list_divider(28,y+65,572);
    }
    if(worker<=0 && !match_count) {
        if(!*status)lumen_wrapped(28,237,544,72,word("Keine passenden Geschichten.","No matching stories.",
            "Aucune histoire correspondante."),PAINT_BODY,3);
        lumen_button_action("search",28,315,544,48,word("Suchbegriff ändern","Change search","Modifier la recherche"),1);
        lumen_button_action("add",28,380,544,48,word("Ink-Datei hinzufügen","Add an Ink file",
            "Ajouter un fichier Ink"),0);
    }
    lumen_wrapped(28,666,544,64,word("Geprüft und ohne Browser spielbar.","Tested and playable without a browser.","Testées et jouables sans navigateur."),PAINT_SECONDARY,2);
    lumen_pager(746,page,(match_count+CATALOG_PAGE_SIZE-1)/CATALOG_PAGE_SIZE);
}
static void draw_add(void) {
    ui_paint_heading(word("Geschichte hinzufügen","Add an Ink story","Ajouter une histoire Ink"),0);
    if(worker>0 || *status)lumen_wrapped(28,126,544,62,worker>0 ? word("Ink-Datei wird geladen und geprüft …",
        "Downloading and checking the Ink file…","Téléchargement et vérification du fichier Ink…") : status,PAINT_BODY,2);
    lumen_text(28,204,544,32,word("Eine Datei auf deinem Gerät?","Have a file on another device?","Un fichier sur un autre appareil ?"),PAINT_HEADING,0,1);
    lumen_wrapped(28,250,544,116,word(
        "Kopple einen Browser mit der Web-Oberfläche. Unter Ink-Abenteuer kannst du die kompilierte JSON-Datei und passende PNG- oder JPEG-Bilder auswählen.",
        "On your phone or computer, pair with the Web Interface. Upload the compiled Ink JSON file and any matching PNG or JPEG illustrations.",
        "Associez un navigateur à l’interface web. Dans Aventures Ink, choisissez le JSON compilé et ses images PNG ou JPEG."),PAINT_BODY,4);
    if(!job)lumen_button_action("pair",28,371,544,49,word("Web-Oberfläche öffnen","Open Web Interface","Ouvrir l’interface web"),1);
    lumen_list_divider(28,462,572);
    lumen_text(28,485,544,38,word("Einen direkten Link?","Have a direct link?","Un lien direct ?"),PAINT_HEADING,0,1);
    lumen_wrapped(28,532,544,92,word(
        "Füge einen öffentlichen itch.io-Link zur .json-Datei ein. Eine Projektseite oder ein eingebetteter Player genügt nicht.",
        "Paste the public itch.io link to the .json file. Project pages and embedded players are not importable.",
        "Collez le lien itch.io public du fichier .json. Les pages de projet et joueurs intégrés ne sont pas importables."),PAINT_BODY,3);
    if(!job) {
        lumen_button_action("download",28,647,544,49,word("JSON-Link einfügen","Paste a JSON link","Coller un lien JSON"),0);
        lumen_button_action("shelf",28,719,544,48,word("Regal öffnen","Open your shelf","Ouvrir la bibliothèque"),0);
    }
}
static void draw_project(void) {
    ui_paint_heading(word("Geschichte","Story details","Fiche d’histoire"),0);
    if(selection<0 || selection>=match_count)return;
    const CatalogStory *story=matches[selection];
    if(!story)return;
    if(project_art && render_root())lumen_transient_bitmap("project.gray",36,125,PROJECT_ART_W,PROJECT_ART_H,0,project_revision);
    else if(project_art)lumen_bitmap("project.gray",36,125,PROJECT_ART_W,PROJECT_ART_H,project_revision);
    else folio_mark(36,125,PROJECT_ART_W,PROJECT_ART_H,IC_BOOK);
    lumen_wrapped(36,273,528,78,story->title,PAINT_HEADING,2);
    lumen_text(36,354,528,30,story->author,PAINT_SECONDARY,70,1);
    lumen_wrapped(36,407,528,105,story->summary,PAINT_BODY,4);
    lumen_text(36,530,528,30,word("Offline spielbar · MIT-Lizenz","Playable offline · MIT licensed","Jouable hors ligne · Licence MIT"),PAINT_SECONDARY,70,1);
    if(*status)lumen_wrapped(36,566,528,60,status,PAINT_SECONDARY,2);
    InkScene head;
    lumen_button_action("verified-play",36,641,528,49,read_head(story->id,&head) ?
        word("Spielen","Play story","Jouer") : word("Hinzufügen und spielen","Add and play","Ajouter et jouer"),1);
}

static void passage_line(int index,int y) {
    size_t start=offsets[index],end=offsets[index+1];
    while(end>start && (scene.text[end-1]=='\n' || scene.text[end-1]=='\r'))end--;
    if(end<=start)return;
    char line[INK_TEXT_MAX];
    memcpy(line,scene.text+start,end-start);line[end-start]=0;
    lumen_text(62,y,476,29,line,PAINT_BODY,0,1);
}
static int inline_choice_y(void) {
    if(!ready || scene.picking || !scene.count || scene.count>3 || scene.page+1!=text_pages())return 0;
    int first=text_page_start(scene.page);
    int top=!scene.page && image_on ? 343 : 159;
    int y=top+(rows-first)*31+16;
    return y+scene.count*70<=687 ? y : 0;
}
static void draw_choice(int index,int y,int height) {
    char id[24];snprintf(id,sizeof(id),"choice-%d",index);
    char number[16];snprintf(number,sizeof(number),"%d",index+1);
    ui_paint_surface(36,y,528,height-7,9,255,168);
    lumen_rounded_action(id,36,y,528,height-7,9);
    ui_paint_surface(48,y+(height-33)/2,29,25,5,0,-1);
    lumen_text(47,y+(height-34)/2,31,27,number,PAINT_SECONDARY,255,0);
    lumen_wrapped(89,y+6,420,height-13,scene.choices[index],PAINT_BODY,height>=78 ? 3 : 2);
    ui_paint_icon_button(516,y+(height-49)/2,IC_NEXT);
}
static void draw_play(void) {
    ui_paint_heading(scene.title,1);
    if(scene.picking) {
        const int per=6;
        lumen_text(28,122,544,33,word("Wie geht es weiter?","What do you do next?","Que faites-vous ensuite ?"),
            PAINT_HEADING,0,1);
        for(int i=0;i<per && scene.page*per+i<scene.count;i++) draw_choice(scene.page*per+i,170+i*80,80);
        lumen_pager(746,scene.page,(scene.count+per-1)/per);
        return;
    }
    if(!ready){lumen_text(30,159,540,40,word("Seite wird gesetzt …","Laying out the page…","Mise en page…"),PAINT_SECONDARY,0,1);return;}
    int pages=text_pages(),at=scene.page<pages ? scene.page : pages-1;
    int first=text_page_start(at),end=text_page_start(at+1),top=159;
    lumen_list_divider(62,133,538);
    if(!at && image_on) {
        if(render_root())lumen_transient_bitmap("art.gray",48,146,ART_W,ART_H,0,revision);
        else lumen_bitmap("art.gray",48,146,ART_W,ART_H,revision);
        top=343;
    }
    for(int i=first;i<end && i<rows;i++)passage_line(i,top+(i-first)*31);
    if(at+1==pages) {
        int inline_y=inline_choice_y();
        if(inline_y) {
            for(int i=0;i<scene.count;i++)draw_choice(i,inline_y+i*70,70);
        } else if(scene.more || scene.count)lumen_button_action("next",28,641,544,50,scene.count ?
            word("Entscheidungen ansehen","See choices","Voir les choix") :
            word("Weiterlesen","Continue reading","Continuer la lecture"),1);
        else {
            lumen_text(28,603,544,30,word("Ein Ende erreicht","Ending reached","Fin atteinte"),PAINT_SECONDARY,0,1);
            lumen_button_action("restart",28,641,264,50,word("Neu spielen","Play again","Rejouer"),0);
            lumen_button_action("shelf",308,641,264,50,word("Zurück zum Regal","Back to shelf","Bibliothèque"),1);
        }
    }
    if(*status)lumen_text(28,704,544,31,status,PAINT_SECONDARY,0,1);
    lumen_pager(746,at,pages);
}
static void draw(void) {
    if(view==PLAY)lumen_set_back_title(scene.picking ? scene.title : word("Abenteuer","Adventures","Aventures"));
    if(view==RESTART)lumen_set_back_title(scene.title);
    if(view==DISCOVER || (view==ADD && add_from==SHELF))
        lumen_set_back_title(word("Abenteuer","Adventures","Aventures"));
    if(view==PROJECT || (view==ADD && add_from==DISCOVER))
        lumen_set_back_title(word("Entdecken","Discover","Découvrir"));
    if(view==ADD && add_from==PROJECT && selection>=0 && selection<match_count)
        lumen_set_back_title(matches[selection]->title);
    if(worker>0)lumen_schedule(250);
    switch(view) {
    case SHELF:draw_shelf();break;
    case DISCOVER:draw_search();break;
    case ADD:draw_add();break;
    case PROJECT:draw_project();break;
    case PLAY:draw_play();break;
    case RESTART:
        ui_paint_heading(word("Neu beginnen?","Start over?","Recommencer ?"),0);
        lumen_wrapped(28,230,544,100,word("Dein bisheriger Spielstand wird ersetzt.",
            "This replaces your current playthrough.","Cela remplace votre partie actuelle."),PAINT_BODY,3);
        lumen_button_action("confirm-reset",28,365,544,49,word("Neu beginnen","Start over","Recommencer"),1);
        lumen_button_action("cancel-reset",28,430,544,49,word("Abbrechen","Cancel","Annuler"),0);
        break;
    }
}
static int action_index(const char *id,const char *prefix,int count) {
    size_t n=strlen(prefix);if(strncmp(id,prefix,n))return -1;
    const char *p=id+n;if(*p<'0' || *p>'9')return -1;
    char *end;long index=strtol(p,&end,10);
    return !*end && index>=0 && index<count ? (int)index : -1;
}
static void leave_to_shelf(void) {
    if(ink_ctx){save_play();ink_close();}
    stop_job();view=SHELF;page=0;set_status("");reload_shelf();
}
static void show_add(int from) {
    stop_job();set_status("");add_from=from;view=ADD;
}
static int handle_input(const Input *in) {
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
        if(view==PROJECT) {stop_job();view=DISCOVER;set_status("");return 1;}
        if(view==ADD) {
            stop_job();view=add_from;set_status("");
            if(view==SHELF)reload_shelf();
            return 1;
        }
        leave_to_shelf();return 1;
    }
    if(in->kind==INPUT_PAGE) {
        if(in->x<0)return 1;
        if(view==PLAY) {
            const int count=scene.picking ? (scene.count+5)/6 : text_pages();
            if(in->x<count)scene.page=in->x;
        } else if((view==DISCOVER && in->x<(match_count+CATALOG_PAGE_SIZE-1)/CATALOG_PAGE_SIZE) ||
                  (view==SHELF && in->x<(shelf_count+5)/6))page=in->x;
        return 1;
    }
    if(in->kind==INPUT_SERVICE && (view==PLAY || view==RESTART) && !ready && in->x==layout_ticket) {
        if(in->y)layout_read();
        if(!ready) {
            /* The shell can reject a measurement; do not trap the reader
             * behind a loading message or let an unseen choice fire. */
            rows=0;ready=1;
            set_status(word("Textdarstellung fehlgeschlagen. Öffne die Geschichte erneut.",
                "Could not lay out the text. Reopen this story.",
                "La mise en page a échoué. Rouvrez l’histoire."));
        } else if(scene.page>=text_pages() && !scene.picking)scene.page=text_pages()-1;
        return 1;
    }
    if(in->kind==INPUT_TEXT) {
        if(in->x==EDIT_SEARCH && view==DISCOVER && wire_bounded_string("text",query,sizeof(query)))start_search();
        else if(in->x==EDIT_URL && view==ADD) {
            char url[INK_URL_MAX];
            if(wire_bounded_string("text",url,sizeof(url)))start_download(url);
        }
        return 1;
    }
    if(in->kind!=INPUT_COMPONENT)return 0;
    char id[64],gesture[24];
    if(!lumen_string("id",id,sizeof(id)) || !lumen_string("gesture",gesture,sizeof(gesture)) || strcmp(gesture,"clicked"))return 0;
    if(!strcmp(id,"add") && (view==DISCOVER || view==SHELF || view==PROJECT)) {
        show_add(view);
    } else if(view==ADD && !job) {
        if(!strcmp(id,"download"))
            lumen_request("input",word("Öffentliche Ink-JSON-URL","Public Ink JSON URL","URL publique du fichier Ink JSON"),"",EDIT_URL);
        else if(!strcmp(id,"shelf"))leave_to_shelf();
        else if(!strcmp(id,"pair")) {
            lumen_app_open_with("lumen.settings","web-interface","",
                word("Web-Oberfläche","Web Interface","Interface web"),"");
        }
    } else if(view==SHELF) {
        if(!strcmp(id,"discover")) {
            if(match_count){view=DISCOVER;page=0;set_status("");}
            else {query[0]=0;start_search();}
        } else {
            int index=action_index(id,"story-",shelf_count);
            if(index>=0)enter_adventure(shelf[index].slug,0);
        }
    } else if(view==DISCOVER) {
        if(!strcmp(id,"search"))
            lumen_request("input",word("Geschichten suchen","Search stories","Rechercher des histoires"),query,EDIT_SEARCH);
        else {
            int index=action_index(id,"project-",match_count);
            if(index>=0) {
                const CatalogStory *story=matches[index];
                if(story) {
                    selection=index;view=PROJECT;set_status("");
                    project_art=catalog_cover(story);project_revision++;
                }
            }
        }
    } else if(view==PROJECT && selection>=0 && selection<match_count) {
        const CatalogStory *story=matches[selection];
        if(story && !strcmp(id,"verified-play"))catalog_play(story);
    } else if(view==PLAY && ready) {
        if(scene.picking || inline_choice_y()) {
            int index=action_index(id,"choice-",scene.count);
            if(index>=0 && (!scene.picking || (index>=scene.page*6 && index<scene.page*6+6)))next_passage(index);
        } else if(!strcmp(id,"next") && scene.page+1>=text_pages() && !(*status && !rows && *scene.text)) {
            if(scene.count)scene.picking=1,scene.page=0;
            else if(scene.more)next_passage(-1);
        } else if(!strcmp(id,"restart") && scene.complete)view=RESTART;
        else if(!strcmp(id,"shelf") && scene.complete)leave_to_shelf();
    } else if(view==RESTART) {
        if(!strcmp(id,"confirm-reset")) {
            char slug[65];snprintf(slug,sizeof(slug),"%s",active);enter_adventure(slug,1);
        } else if(!strcmp(id,"cancel-reset"))view=PLAY;
    }
    return 1;
}
static int input(const Input *in) {
    int handled=handle_input(in);
    lumen_back=view!=SHELF;
    return handled;
}
int main(void) {
    layout_ticket=MEASURE_BASE;
    lumen_run(draw,input,NULL);
    stop_job();ink_close();return 0;
}
