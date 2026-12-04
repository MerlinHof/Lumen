#include "lumen_app.h"
#include "lumen_http.h"
#include "lumen_worker.h"
#include "data.h"
#include "providers.h"

enum { VIEW_MAP, VIEW_RESULTS, VIEW_ROUTE, VIEW_DOWNLOADS, VIEW_INFO, VIEW_DELETE };
enum { WORK_NONE, WORK_MAP, WORK_SEARCH, WORK_ROUTE, WORK_AREA };
enum { TEXT_SEARCH=1, TEXT_FROM, TEXT_TO, TEXT_AREA, PICK_MODE };
static int view,offline=-1,remove_slot=-1,area_page,route_mode;
static int job,request_kind,saved_slot=-1,profile,next_pan,pending,refresh_on_resume;
static int ready,raster_slot,raster_revision,last_error,missing;
static int map_slot,map_sequence,map_needs_load,map_problem;
static int have_from,have_to,route_visible,pinned;
static int64_t last_route;
static pid_t worker;
static Camera camera,online;
static Point pin;
static Area *area;
static AreaHead areas[AREA_SLOTS];
static Places places;
static Place from,to;
static Route route;
static char label[144],query[144],place_query[3][144],area_title[96];
static unsigned char pixels[MAP_W*MAP_H];
static const char result_leaf[]="map-work-v2.bin";
static const char *map_surface;
typedef struct {uint32_t version;Camera view;char name[144];} SavedCamera;
typedef struct { int slot,sequence,missing,problem,bitmap; } MapResult;
static const char *pick(const char *de,const char *en,const char *fr) {
    return lumen_language==1 ? en : lumen_language==2 ? fr : de;
}
static const char *maps_name(void){return pick("Karten","Maps","Cartes");}
static void area_leaf(char out[40],int slot){snprintf(out,40,"areas-v1/%d.bin",slot);}
static void raster_leaf(char out[32],int slot){snprintf(out,32,"map-raster-v1-%d.bin",slot);}
static const char *surface_root(void) {
    return map_surface ? map_surface : getenv("LUMEN_APP_DATA");
}
static int map_write(const char *name,const void *bytes,size_t size) {
    return lumen_storage_write_at(surface_root(),name,bytes,size);
}
static int map_read(const char *name,void *bytes,size_t size,size_t *actual) {
    return lumen_storage_read_at(surface_root(),name,bytes,size,actual);
}
static void map_delete(const char *name) {
    char leaf[256];
    int fd=lumen_storage_parent_at(surface_root(),name,0,leaf);
    if(fd>=0){unlinkat(fd,leaf,0);close(fd);}
}
static void update_back(void){lumen_back=view!=VIEW_MAP || offline>=0 || route_visible;}
static void to_view(int screen){view=screen;update_back();}
static void save_camera(void) {
    SavedCamera saved={.version=1,.view=online};
    snprintf(saved.name,sizeof(saved.name),"%s",label);
    lumen_storage_write("camera-v1.bin",&saved,sizeof(saved));
}
static void scan_areas(void) {
    char name[40],leaf[256];
    for(int i=0;i<AREA_SLOTS;i++) {
        areas[i]=(AreaHead){0};
        area_leaf(name,i);
        int root=lumen_storage_parent(name,0,leaf);
        if(root<0)continue;
        int fd=openat(root,leaf,O_RDONLY|O_NOFOLLOW|O_CLOEXEC|O_NONBLOCK);
        close(root);
        if(fd<0)continue;
        struct stat st;AreaHead h={0};
        if(!fstat(fd,&st) && S_ISREG(st.st_mode) && read(fd,&h,sizeof(h))==sizeof(h) &&
           h.version==1 && h.count && h.count<=AREA_SEGMENTS && h.marks<=AREA_MARKS &&
           st.st_size==(off_t)(sizeof(h)+h.count*sizeof(Segment)) &&
           valid_camera(h.view) && fits_area(h.bounds) && h.name[sizeof(h.name)-1]==0 && *h.name)
            areas[i]=h;
        close(fd);
    }
}
static void paint_route(unsigned char *dst) {
    if(route_visible) {
        for(int i=1;i<route.count;i++) {
            Point a=route.points[i-1],b=route.points[i];
            a.x+=round(camera.center.x-a.x);
            b.x+=round(a.x-b.x);
            Point aa=screen_point(&camera,a),bb=screen_point(&camera,b);
            segment(dst,aa,bb,251,3);
        }
        for(int i=1;i<route.count;i++) {
            Point a=route.points[i-1],b=route.points[i];
            a.x+=round(camera.center.x-a.x);
            b.x+=round(a.x-b.x);
            segment(dst,screen_point(&camera,a),screen_point(&camera,b),20,1);
        }
    }
    Point marker[2];int count=0;
    if(route_visible && route.count>1){marker[0]=route.points[0];marker[1]=route.points[route.count-1];count=2;}
    else if(pinned && offline<0){marker[0]=pin;count=1;}
    for(int i=0;i<count;i++) {
        marker[i].x+=round(camera.center.x-marker[i].x);
        Point p=screen_point(&camera,marker[i]);
        if(p.x<-12 || p.x>=MAP_W+12 || p.y<-12 || p.y>=MAP_H+12)continue;
        int cx=lround(p.x),cy=lround(p.y);
        for(int y=-8;y<=8;y++)for(int x=-8;x<=8;x++) {
            int r=x*x+y*y;
            if(r<=64)dot(dst,cx+x,cy+y,r<23 ? 255 : 15,0);
        }
    }
}
static void commit_raster(void) {
    char name[32];int slot=1-raster_slot;
    raster_leaf(name,slot);
    if(map_write(name,pixels,sizeof(pixels))) {
        raster_slot=slot;raster_revision++;ready=1;
    } else { ready=0;last_error=WORK_MAP;map_problem=MAP_PROBLEM_SURFACE; }
}
static void draw_offline(void) {
    if(!area)return;
    draw_area(pixels,&camera,area);
    missing=0;last_error=0;map_problem=MAP_PROBLEM_NONE;
    commit_raster();
}
static void stop(void) {
    lumen_worker_cancel(&worker);
    map_delete(result_leaf);
    job=WORK_NONE;pending=0;
}
static void set_camera(Camera c) {
    c.center.x=wrap(c.center.x);
    double margin=(MAP_H/2.)/scale(&c);
    c.center.y=clampd(c.center.y,margin,1-margin);
    if(area) {
        Bounds b=area->head.bounds;
        double mx=MAP_W/(2*scale(&c)),my=MAP_H/(2*scale(&c));
        c.center.x=clampd(c.center.x,b.west+mx,b.east-mx);
        c.center.y=clampd(c.center.y,b.north+my,b.south-my);
    }
    camera=c;
    if(offline<0)online=c;
}
static int publish_view(const unsigned char *frame,int absent,int problem) {
    char name[32];raster_leaf(name,map_slot);
    int bitmap=0;
    if(frame) {
        // Keep route strokes out of the working canvas so later tiles don't
        // cut through the overlay. Raster and IPC are transient, not writes
        // to the Kindle's persistent userstore on each E Ink update.
        memcpy(pixels,frame,sizeof(pixels));
        paint_route(pixels);
        bitmap=map_write(name,pixels,sizeof(pixels));
        if(!bitmap)problem=MAP_PROBLEM_SURFACE;
    }
    MapResult m={map_slot,++map_sequence,absent,problem,bitmap};
    return map_write(result_leaf,&m,sizeof(m));
}
static int poll_view(void) {
    MapResult m;size_t n=0;
    if(map_read(result_leaf,&m,sizeof(m),&n) && n==sizeof(m) &&
       m.slot==map_slot && m.sequence>0 && m.missing>=0 && m.missing<=12 &&
       m.problem>=MAP_PROBLEM_NONE && m.problem<=MAP_PROBLEM_SURFACE &&
       (m.bitmap==0 || m.bitmap==1)) {
        if(m.sequence!=map_sequence) {
            map_sequence=m.sequence;
            if(m.bitmap){raster_slot=m.slot;raster_revision++;}
            missing=m.missing;
            map_problem=m.problem;
            ready=m.bitmap;
        }
        return 1;
    }
    return 0;
}
static int start(int task) {
    stop();
    if(task==WORK_MAP){map_slot=1-raster_slot;map_sequence=0;map_problem=MAP_PROBLEM_NONE;}
    worker=lumen_worker_start();
    if(worker<0){worker=0;last_error=task;map_problem=MAP_PROBLEM_MEMORY;return 0;}
    job=task;last_error=0;
    if(!worker) {
        int ok=0;
        if(task==WORK_MAP) {
            unsigned char *frame=malloc(sizeof(pixels));
            if(frame) {
                ok=raster(frame,&camera,publish_view,route_visible || pinned);
                free(frame);
            }
        } else if(task==WORK_SEARCH) {
            Places result;
            ok=search_request(query,&result) && map_write(result_leaf,&result,sizeof(result));
        } else if(task==WORK_ROUTE) {
            Route *r=malloc(sizeof(*r));
            if(r) {
                ok=route_request(from.point,to.point,profile,r) &&
                    map_write(result_leaf,r,sizeof(*r));free(r);
            }
        } else if(task==WORK_AREA) {
            Area *record=malloc(sizeof(*record));
            if(record) {
                ok=area_request(record,camera,area_title);
                if(ok) {
                    char name[40];area_leaf(name,saved_slot);
                    ok=lumen_storage_write(name,record,sizeof(record->head)+record->head.count*sizeof(Segment));
                }
                free(record);
            }
        }
        _exit(ok?0:1);
    }
    return 1;
}
static void load_map(void) {
    last_error=0;
    if(offline>=0){map_needs_load=0;draw_offline();return;}
    stop();
    map_needs_load=1;pending=1;
}
static void area_close(void) {
    free(area);area=NULL;offline=-1;camera=online;
}
static void area_open(int i) {
    char name[40];size_t n=0;
    if(!areas[i].count)return;
    Area *record=malloc(sizeof(*record));
    area_leaf(name,i);
    if(!record || !lumen_storage_read(name,record,sizeof(*record),&n) ||
       n!=sizeof(record->head)+areas[i].count*sizeof(Segment) ||
       memcmp(&record->head,&areas[i],sizeof(AreaHead))) {
        free(record);last_error=WORK_AREA;return;
    }
    stop();area_close();
    area=record;offline=i;camera=record->head.view;
    pinned=route_visible=0;ready=0;
    to_view(VIEW_MAP);load_map();
}
static void fit_route(void) {
    if(!route.count)return;
    Point prev=route.points[0];
    double west=prev.x,east=prev.x,north=prev.y,south=prev.y;
    for(int i=1;i<route.count;i++) {
        Point p=route.points[i];p.x+=round(prev.x-p.x);prev=p;
        west=fmin(west,p.x);east=fmax(east,p.x);
        north=fmin(north,p.y);south=fmax(south,p.y);
    }
    Camera c={.center={(west+east)/2,(north+south)/2},.zoom=16};
    while(c.zoom>2 && ((east-west)*scale(&c)>MAP_W-76 || (south-north)*scale(&c)>MAP_H-76))c.zoom--;
    set_camera(c);
}
static void poll(void) {
    if(pending&&!worker) {
        pending=0;
        if(!start(WORK_MAP)){map_needs_load=0;ready=0;}
        return;
    }
    int ok=lumen_worker_poll(&worker);
    if(job==WORK_MAP)poll_view();
    if(!ok)return;
    int worked=job;job=WORK_NONE;
    if(worked==WORK_MAP)map_needs_load=0;
    size_t n=0;
    if(ok>0) {
        if(worked==WORK_MAP) {
            ok=map_sequence>0 && ready;
        } else if(worked==WORK_SEARCH) {
            ok=map_read(result_leaf,&places,sizeof(places),&n) &&
               n==sizeof(places) && places.count>=0 && places.count<=SEARCH_MAX;
            if(!ok)places.count=0;
        } else if(worked==WORK_ROUTE) {
            ok=map_read(result_leaf,&route,sizeof(route),&n) &&
               n==sizeof(route) && route.count>=2 && route.count<=ROUTE_POINTS;
        } else if(worked==WORK_AREA) {
            scan_areas();
            ok=saved_slot>=0 && areas[saved_slot].count;
        }
    } else ok=0;
    map_delete(result_leaf);
    if(!ok) {
        last_error=worked;
        if(worked==WORK_MAP){
            ready=0;missing=0;
            if(!map_sequence && map_problem==MAP_PROBLEM_NONE)map_problem=MAP_PROBLEM_SURFACE;
        }
    } else if(worked==WORK_AREA) {
        to_view(VIEW_DOWNLOADS);area_page=saved_slot/4;
    } else if(worked==WORK_ROUTE) {
        route_visible=1;route_mode=profile;pinned=0;ready=0;
        to_view(VIEW_MAP);fit_route();load_map();
    }
}
static void text(int x,int y,int w,int h,const char *s,PaintText role) {
    lumen_text(x,y,w,h,s,role,-1,1);
}
static const char *status(void) {
    if(pending||job==WORK_MAP)return pick("Straßenkarte wird geladen …","Loading streets…","Chargement des rues…");
    if(job==WORK_AREA)return pick("Gebiet wird geladen …","Downloading area…","Téléchargement de la zone…");
    if(last_error==WORK_MAP || (!ready && map_problem)) {
        switch(map_problem) {
        case MAP_PROBLEM_TIMEOUT:return pick("Kartendienst antwortet nicht.","The map service timed out.","Le service cartographique ne répond pas.");
        case MAP_PROBLEM_FORMAT:return pick("Ungültige Kartendaten vom Server.","The map service returned unreadable tiles.","Tuiles illisibles reçues du service.");
        case MAP_PROBLEM_DNS:return pick("Kartendienst nicht auffindbar. WLAN prüfen.",
            "Could not find the map server. Check Wi-Fi.","Serveur introuvable. Vérifiez le Wi-Fi.");
        case MAP_PROBLEM_TLS:return pick("Sichere Verbindung fehlgeschlagen. Prüfe Datum und Uhrzeit.",
            "Secure connection failed. Check device date and time.","Connexion sécurisée échouée. Vérifiez la date.");
        case MAP_PROBLEM_SERVER:return pick("Der Kartendienst hat die Anfrage abgelehnt.",
            "The map service refused the request.","Le service cartographique a refusé la demande.");
        case MAP_PROBLEM_MEMORY:return pick("Karte konnte nicht geladen werden.","Unable to start the map download.","Impossible de lancer le téléchargement.");
        case MAP_PROBLEM_SURFACE:return pick("Karte konnte nicht angezeigt werden.","Unable to display the street map.","Impossible d’afficher les rues.");
        default:return pick("Straßenkarte nicht erreichbar. WLAN prüfen.",
            "Street maps unavailable. Check Wi-Fi.","Rues indisponibles. Vérifiez le Wi-Fi.");
        }
    }
    if(last_error==WORK_AREA)return pick("Download fehlgeschlagen. Näher heranzoomen und erneut versuchen.",
        "Could not save this area. Try zooming in and retry.","Échec du téléchargement. Zoomez et réessayez.");
    if(offline>=0)return pick("Offline · Gespeicherte Straßen und Wege","Offline · Saved streets and paths","Hors ligne · Routes et chemins");
    if(missing)return pick("Einige Kacheln sind nicht verfügbar","Some map tiles are unavailable","Certaines tuiles sont indisponibles");
    return "";
}
static void draw_street_names(void) {
    if(!area)return;
    LumenRect seen[14];int count=0;
    for(int pass=2;pass>0;pass--)for(uint32_t i=0;i<area->head.marks && count<14;i++) {
        const AreaMark *m=&area->head.names[i];
        if(m->style!=pass || !m->label[0] || m->label[sizeof(m->label)-1])continue;
        Point anchor=screen_point(&camera,decode_point(area->head.bounds,m->x,m->y));
        int w=(int)clampd(strlen(m->label)*9+14,60,205);
        LumenRect r={(int)lround(anchor.x)-w/2,(int)lround(anchor.y)-27,w,24};
        if(r.x<3 || r.y<3 || r.x+r.w>=MAP_W-3 || r.y+r.h>=MAP_H-3)continue;
        int clear=1;
        for(int j=0;j<count;j++) {
            LumenRect q=seen[j];
            if(r.x<q.x+q.w+6 && r.x+r.w+6>q.x && r.y<q.y+q.h+4 && r.y+r.h+4>q.y){clear=0;break;}
        }
        if(!clear)continue;
        seen[count++]=r;
        int x=MAP_X+r.x,y=MAP_Y+r.y;
        ui_paint_surface(x,y,r.w,r.h,4,255,255);
        text(x+4,y,r.w-8,r.h,m->label,PAINT_SECONDARY);
    }
}
static void draw_map(void) {
    ui_paint_heading(maps_name(),offline>=0 ? 1 : 5);
    if(offline<0) {
        lumen_button_action("route",282,73,125,48,pick("Route","Route","Itinéraire"),0);
        lumen_button_action("search",417,73,153,48,pick("Ort suchen","Find place","Rechercher"),1);
    }
    const char *location=offline>=0 && area ? area->head.name : label;
    if(route_visible) {
        char summary[144];double km=route.distance/1000.;
        int minutes=(int)lround(route.seconds/60);
        if(minutes<1)minutes=1;
        snprintf(summary,sizeof(summary),"%.1f km · %d min · %s",km,minutes,
                 route_mode==0 ? pick("Auto","Drive","Voiture") : route_mode==1 ?
                 pick("Fahrrad","Bike","Vélo") : pick("Zu Fuß","Walk","À pied"));
        text(30,124,467,36,summary,PAINT_BODY);
        lumen_icon_action("clear-route",522,115,IC_CLOSE);
    } else text(30,124,540,36,*location ? location : pick("Karte verschieben","Swipe to explore","Glissez pour explorer"),PAINT_BODY);
    ui_paint_surface(MAP_X-1,MAP_Y-1,MAP_W+2,MAP_H+2,0,255,190);
    if(ready) {
        char name[32];raster_leaf(name,raster_slot);
        if(map_surface)lumen_transient_bitmap(name,MAP_X,MAP_Y,MAP_W,MAP_H,0,raster_revision);
        else lumen_bitmap(name,MAP_X,MAP_Y,MAP_W,MAP_H,raster_revision);
        if(offline>=0)draw_street_names();
    }
    if(!ready) {
        // A genuine, bundled read-only map remains visible even if the device
        // is offline or cannot create any temporary or persistent files.
        lumen_asset(MAP_X,MAP_Y,MAP_W,MAP_H,"assets/world-overview.pgm");
        ui_paint_text(55,191,490,40,pick("Weltübersicht","World overview","Carte du monde"),PAINT_HEADING);
        const char *notice=status();
        if(*notice)ui_paint_text(52,226,496,40,notice,PAINT_SECONDARY);
        int px=MAP_X+10+(int)lround(camera.center.x*520);
        int py=MAP_Y+102+(int)lround((90-to_lat(camera.center.y))/180*260);
        ui_paint_surface(px-5,py-5,11,11,6,0,255);
        if(!worker && !pending && offline<0)
            lumen_button_action("retry",182,555,236,48,pick("Erneut versuchen","Retry street map","Réessayer"),0);
    }
    if(ready) {
        const char *line=status();
        if(*line)text(30,640,540,28,line,PAINT_SECONDARY);
    }
    text(30,676,540,28,ready ? "© OpenStreetMap contributors · ODbL" :
        pick("Weltkarte · Natural Earth","World overview · Natural Earth","Carte du monde · Natural Earth"),PAINT_SECONDARY);
    lumen_rounded_action("info",30,670,540,39,6);
    if(job==WORK_AREA)
        lumen_button_action("cancel",30,724,240,54,pick("Abbrechen","Cancel download","Annuler"),0);
    else {
        lumen_button_action("downloads",30,724,174,54,
            pick("Offline-Gebiete","Offline areas","Zones hors ligne"),0);
        if(offline>=0)
            lumen_button_action("online",216,724,180,54,pick("Online-Karte","Online map","Carte en ligne"),0);
        else lumen_button_action("download",216,724,180,54,pick("Gebiet speichern","Save this area","Enregistrer"),0);
    }
    lumen_button_action("zoom-out",409,724,74,54,"−",0);
    lumen_button_action("zoom-in",496,724,74,54,"+",0);
    if(ready && !last_error && job!=WORK_AREA)
        lumen_pointer_area(MAP_X,MAP_Y,MAP_W,MAP_H);
}
static void draw_results(void) {
    ui_paint_heading(request_kind==TEXT_FROM ? pick("Start wählen","Choose start","Choisir un départ") :
        request_kind==TEXT_TO ? pick("Ziel wählen","Choose destination","Choisir une arrivée") :
        pick("Orte suchen","Find a place","Trouver un lieu"),1);
    lumen_icon_action("search-again",531,74,IC_SEARCH);
    text(30,125,540,35,query,PAINT_HEADING);
    if(job==WORK_SEARCH || last_error || !places.count) {
        const char *msg=job==WORK_SEARCH ? pick("Suche läuft …","Searching…","Recherche…") :
            last_error ? pick("Suche nicht verfügbar. WLAN prüfen.","Search unavailable. Check Wi-Fi.",
                              "Recherche indisponible. Vérifiez le Wi-Fi.") :
            pick("Keine Orte gefunden.","No places found.","Aucun lieu trouvé.");
        lumen_wrapped(30,193,540,110,msg,PAINT_BODY,4);
    } else for(int i=0;i<places.count;i++) {
        int y=176+i*70;
        text(42,y+5,498,52,places.hits[i].label,PAINT_BODY);
        ui_paint_icon_button(528,y+9,IC_NEXT);
        lumen_index_action("place",i,30,y,540,62);
        if(i+1<places.count)lumen_list_divider(30,y+67,570);
    }
    text(30,746,540,32,"Photon · © OpenStreetMap contributors",PAINT_SECONDARY);
}
static void draw_route(void) {
    const char *modes[]={pick("Auto","Drive","Voiture"),pick("Fahrrad","Bike","Vélo"),pick("Zu Fuß","Walk","À pied")};
    ui_paint_heading(pick("Route planen","Plan a route","Préparer un itinéraire"),0);
    text(30,139,540,36,pick("Start","From","Départ"),PAINT_HEADING);
    lumen_button_action("from",30,180,540,56,have_from?from.label:pick("Start suchen","Find a starting point","Chercher un départ"),0);
    lumen_button_action("use-map",30,249,351,49,
        pinned ? pick("Kartenmarkierung verwenden","Use map pin","Utiliser le repère") :
            pick("Kartenmitte verwenden","Use map center","Utiliser le centre"),0);
    if(have_from && have_to)
        lumen_button_action("swap",395,249,175,49,pick("Tauschen","Swap","Inverser"),0);
    text(30,325,540,36,pick("Ziel","To","Arrivée"),PAINT_HEADING);
    lumen_button_action("to",30,366,540,56,have_to?to.label:pick("Ziel suchen","Find a destination","Chercher une arrivée"),0);
    lumen_select_action("mode",459,pick("Verkehrsmittel","Travel mode","Mode de transport"),modes[profile]);
    if(job==WORK_ROUTE) {
        text(30,546,540,48,pick("Route wird berechnet …","Planning route…","Calcul d’itinéraire…"),PAINT_SECONDARY);
        lumen_button_action("cancel-route",30,645,540,55,pick("Abbrechen","Cancel","Annuler"),0);
    } else {
        if(last_error==WORK_ROUTE)
            lumen_wrapped(30,538,540,91,pick("Keine Route. Start, Ziel und WLAN prüfen.",
                "No route found. Check the places and Wi-Fi.","Pas d’itinéraire. Vérifiez les lieux et le Wi-Fi."),PAINT_BODY,3);
        if(have_from && have_to)
            lumen_button_action("plan",30,645,540,55,pick("Route anzeigen","Show route","Afficher l’itinéraire"),1);
        else text(30,648,540,48,pick("Lege Start und Ziel fest.","Choose a start and destination.","Choisissez le départ et l’arrivée."),PAINT_SECONDARY);
    }
    text(30,747,540,32,"FOSSGIS · OSRM · © OpenStreetMap contributors",PAINT_SECONDARY);
}
static void draw_downloads(void) {
    ui_paint_heading(pick("Offline-Gebiete","Offline areas","Zones hors ligne"),0);
    int count=0;unsigned size=0;
    for(int i=0;i<AREA_SLOTS;i++)if(areas[i].count){count++;size+=sizeof(AreaHead)+areas[i].count*sizeof(Segment);}
    char totals[72];snprintf(totals,sizeof(totals),pick("%d von %d gespeichert · %u KiB","%d of %d saved · %u KiB","%d sur %d · %u Kio"),
                             count,AREA_SLOTS,(size+1023)/1024);
    text(30,129,540,36,totals,PAINT_SECONDARY);
    if(!count)lumen_wrapped(30,232,540,145,pick("Keine Offline-Gebiete. Zoome in der Online-Karte hinein und speichere den sichtbaren Bereich.",
        "No offline areas yet. Zoom in on the online map and save the visible area.",
        "Aucune zone hors ligne. Zoomez sur la carte en ligne et enregistrez la zone visible."),PAINT_BODY,6);
    if(last_error==WORK_AREA)text(30,181,540,36,pick("Gebiet konnte nicht geöffnet werden.","Could not open this area.","Impossible d’ouvrir cette zone."),PAINT_BODY);
    int row=0;
    for(int i=4*area_page;i<4*area_page+4;i++)if(areas[i].count) {
        int y=229+row++*100;
        char size_label[40];snprintf(size_label,sizeof(size_label),"%lu KiB",
            (unsigned long)((sizeof(AreaHead)+areas[i].count*sizeof(Segment)+1023)/1024));
        text(38,y+7,474,37,areas[i].name,PAINT_BODY);
        text(38,y+41,474,30,size_label,PAINT_SECONDARY);
        lumen_index_action("area",i,30,y,475,82);
        char action[32];snprintf(action,sizeof(action),"delete:%d",i);
        lumen_icon_action(action,522,y+17,IC_DELETE);
        lumen_list_divider(30,y+84,570);
    }
    int later=0;
    for(int i=4;i<AREA_SLOTS;i++)later|=areas[i].count!=0;
    if(!count)lumen_button_action("open-map",30,706,540,54,pick("Karte öffnen","Open map","Ouvrir la carte"),1);
    if(later) {
        if(area_page)lumen_icon_action("prev-areas",225,724,IC_PREV);
        else lumen_icon_action("next-areas",330,724,IC_NEXT);
        snprintf(totals,sizeof(totals),"%d / 2",area_page+1);
        ui_paint_text(270,724,60,45,totals,PAINT_SECONDARY);
    }
}
static void draw_info(void) {
    ui_paint_heading(pick("Kartendienste","Map services","Services de carte"),0);
    lumen_wrapped(30,148,540,265,pick(
        "Online-Karte: OpenStreetMap. Ortsnamen werden an Photon geschickt, Routenkoordinaten an den FOSSGIS-Routingdienst. Offline-Gebiete werden als Straßendaten von Dresel Systems oder Private.coffee Overpass gespeichert.",
        "Online map: OpenStreetMap. Place searches go to Photon and route coordinates go to FOSSGIS routing. Offline areas save street data from Dresel Systems or Private.coffee Overpass.",
        "Carte en ligne : OpenStreetMap. Les recherches passent par Photon et les coordonnées d’itinéraire par FOSSGIS. Les zones hors ligne utilisent les données d’Overpass Dresel Systems ou Private.coffee."),PAINT_BODY,10);
    lumen_wrapped(30,415,540,155,pick("Offline kannst du Straßen und Wege ansehen. Ortsuche und Routenplanung brauchen WLAN.",
        "Browse saved streets and paths offline. Place search and route planning need Wi-Fi.",
        "Consultez les routes et chemins enregistrés hors ligne. La recherche et les itinéraires nécessitent le Wi-Fi."),PAINT_BODY,6);
    text(30,584,540,32,"© OpenStreetMap contributors · ODbL",PAINT_BODY);
    text(30,616,540,26,pick("Weltübersicht von Natural Earth","World overview by Natural Earth",
                            "Carte du monde par Natural Earth"),PAINT_SECONDARY);
    lumen_button_action("copyright",30,650,540,47,"openstreetmap.org/copyright",0);
    lumen_button_action("fix-map",30,717,540,54,pick("OpenStreetMap korrigieren","Fix the map on OpenStreetMap","Corriger la carte sur OpenStreetMap"),0);
}
static void draw(void) {
    if(lumen_back)lumen_set_back_title(view==VIEW_DELETE ? pick("Offline-Gebiete","Offline areas","Zones hors ligne") :
        view==VIEW_RESULTS && request_kind!=TEXT_SEARCH ? pick("Route planen","Plan a route","Préparer un itinéraire") : maps_name());
    if(view==VIEW_MAP)draw_map();
    else if(view==VIEW_RESULTS)draw_results();
    else if(view==VIEW_ROUTE)draw_route();
    else if(view==VIEW_DOWNLOADS)draw_downloads();
    else if(view==VIEW_INFO)draw_info();
    else if(view==VIEW_DELETE) {
        ui_paint_heading(pick("Gebiet löschen?","Delete area?","Supprimer la zone ?"),0);
        if(remove_slot>=0)text(30,167,540,50,areas[remove_slot].name,PAINT_BODY);
        lumen_button_action("keep",30,297,246,52,pick("Behalten","Keep area","Conserver"),0);
        lumen_button_action("confirm-delete",294,297,276,52,pick("Gebiet löschen","Delete area","Supprimer la zone"),1);
    }
    if(worker)lumen_schedule(250);
    else if(pending)lumen_schedule(160);
}
static void search_input(int target) {
    lumen_request("input",target==TEXT_FROM ? pick("Start","Start","Départ") : target==TEXT_TO ?
        pick("Ziel","Destination","Arrivée") : pick("Ort suchen","Find a place","Trouver un lieu"),place_query[target-1],target);
}
static int input(const Input *in) {
    if(in->kind==INPUT_OPEN){to_view(VIEW_MAP);if(!ready || map_needs_load)load_map();return 1;}
    if(in->kind==INPUT_TICK || in->kind==INPUT_RESUME || in->kind==INPUT_REFRESH) {
        poll();
        if(in->kind==INPUT_RESUME && view==VIEW_MAP && !worker && !pending &&
           (refresh_on_resume || map_needs_load || (!ready && !last_error))) {refresh_on_resume=0;load_map();}
        return 1;
    }
    if(in->kind==INPUT_PAUSE) {
        next_pan=0;
        if(job==WORK_MAP || pending) {stop();refresh_on_resume=1;}
        return 1;
    }
    if(in->kind==INPUT_BACK) {
        if(view==VIEW_DELETE){to_view(VIEW_DOWNLOADS);return 1;}
        if(view==VIEW_RESULTS && request_kind!=TEXT_SEARCH){stop();last_error=0;to_view(VIEW_ROUTE);return 1;}
        if(view!=VIEW_MAP) {
            stop();last_error=0;to_view(VIEW_MAP);if(!ready || map_needs_load)load_map();return 1;
        }
        if(offline>=0){area_close();ready=0;to_view(VIEW_DOWNLOADS);return 1;}
        if(route_visible){route_visible=0;update_back();ready=0;load_map();return 1;}
        return 0;
    }
    if(in->kind==INPUT_TEXT) {
        if(in->x>=TEXT_SEARCH && in->x<=TEXT_TO) {
            if(lumen_string("text",query,sizeof(query)) && *query) {
                snprintf(place_query[in->x-1],sizeof(place_query[0]),"%s",query);
                request_kind=in->x;places.count=0;
                to_view(VIEW_RESULTS);start(WORK_SEARCH);
            }
        } else if(in->x==TEXT_AREA && offline<0 && saved_slot>=0 && fits_area(visible(&camera)) &&
                  lumen_string("text",area_title,sizeof(area_title)) && *area_title)start(WORK_AREA);
        return 1;
    }
    if(in->kind==INPUT_SELECT && in->x==PICK_MODE) {
        if(in->y>=0 && in->y<3)profile=in->y;
        return 1;
    }
    if(in->kind==INPUT_DOWN && view==VIEW_MAP) {
        next_pan=in->x>=MAP_X && in->x<MAP_X+MAP_W && in->y>=MAP_Y && in->y<MAP_Y+MAP_H;
        return 0;
    }
    if(in->kind==INPUT_CANCEL || in->kind==INPUT_TAP){next_pan=0;return 0;}
    if(in->kind==INPUT_MOVE)return 0; // E-ink: update only after the swipe.
    if(in->kind==INPUT_SWIPE && next_pan && view==VIEW_MAP && job!=WORK_AREA) {
        next_pan=0;
        Camera c=camera;double s=scale(&c);
        c.center.x-=clampd(in->dx,-MAP_W,MAP_W)/s;
        c.center.y-=clampd(in->dy,-MAP_H,MAP_H)/s;
        set_camera(c);if(offline<0){if(!route_visible)label[0]=0;save_camera();}
        load_map();return 1;
    }
    char id[64];
    if(!lumen_action(in,id,"clicked"))return 0;
    if(view==VIEW_MAP) {
        if(job==WORK_AREA) { if(!strcmp(id,"cancel"))stop();return 1; }
        if(!strcmp(id,"search"))search_input(TEXT_SEARCH);
        else if(!strcmp(id,"route")){stop();last_error=0;to_view(VIEW_ROUTE);}
        else if(!strcmp(id,"info")){stop();to_view(VIEW_INFO);}
        else if(!strcmp(id,"downloads")){stop();scan_areas();area_page=0;last_error=0;to_view(VIEW_DOWNLOADS);}
        else if(!strcmp(id,"clear-route")){route_visible=0;update_back();ready=0;load_map();}
        else if(!strcmp(id,"online")){area_close();ready=0;update_back();load_map();}
        else if(!strcmp(id,"retry"))load_map();
        else if(!strcmp(id,"zoom-in") || !strcmp(id,"zoom-out")) {
            int z=camera.zoom+(!strcmp(id,"zoom-in")?1:-1),minimum=area ? area->head.view.zoom : 2;
            if(z>=minimum && z<=18) {
                Camera c=camera;c.zoom=z;set_camera(c);
                if(offline<0)save_camera();
                load_map();
            }
        } else if(!strcmp(id,"download")) {
            if(ready && map_needs_load && (pending || !map_sequence))lumen_request("notify","",pick(
                "Warte, bis die neue Kartenansicht geladen ist.","Wait for the new map view before saving.",
                "Attendez la nouvelle vue avant d’enregistrer."),0);
            else if(!fits_area(visible(&camera)))lumen_request("notify","",pick(
                "Zoome weiter hinein, um dieses Gebiet zu speichern.","Zoom in further to save this area.",
                "Zoomez davantage pour enregistrer cette zone."),0);
            else {
                scan_areas();saved_slot=-1;
                for(int i=0;i<AREA_SLOTS;i++)if(!areas[i].count){saved_slot=i;break;}
                if(saved_slot<0)lumen_request("notify","",pick("Lösche zuerst ein Offline-Gebiet.",
                    "Delete an existing offline area first.","Supprimez d’abord une zone hors ligne."),0);
                else {
                    char suggested[96];
                    if(*label)snprintf(suggested,sizeof(suggested),"%.90s",label);
                    else snprintf(suggested,sizeof(suggested),"%.4f, %.4f",to_lat(camera.center.y),to_lon(camera.center.x));
                    lumen_request("input",pick("Offline-Gebiet benennen","Name offline area","Nommer la zone"),suggested,TEXT_AREA);
                }
            }
        }
        return 1;
    }
    if(view==VIEW_RESULTS) {
        if(!strcmp(id,"search-again"))search_input(request_kind);
        int i=lumen_action_index(id,"place",places.count);
        if(i>=0 && job!=WORK_SEARCH) {
            Place hit=places.hits[i];
            if(request_kind==TEXT_SEARCH) {
                area_close();
                set_camera((Camera){.center=hit.point,.zoom=15});
                pin=hit.point;pinned=1;route_visible=0;ready=0;
                snprintf(label,sizeof(label),"%s",hit.label);save_camera();
                to_view(VIEW_MAP);load_map();
            } else {
                if(request_kind==TEXT_FROM){from=hit;have_from=1;}
                else {to=hit;have_to=1;}
                last_error=0;to_view(VIEW_ROUTE);
            }
        }
        return 1;
    }
    if(view==VIEW_ROUTE) {
        if(job==WORK_ROUTE) {
            if(!strcmp(id,"cancel-route"))stop();
            return 1;
        }
        if(!strcmp(id,"from"))search_input(TEXT_FROM);
        else if(!strcmp(id,"to"))search_input(TEXT_TO);
        else if(!strcmp(id,"use-map")) {
            from.point=pinned ? pin : camera.center;have_from=1;last_error=0;
            snprintf(from.label,sizeof(from.label),"%s",pinned && *label ? label : pinned ?
                pick("Kartenmarkierung","Map pin","Repère") : pick("Kartenmitte","Map center","Centre de la carte"));
        } else if(!strcmp(id,"swap") && have_from && have_to) {
            Place hold=from;from=to;to=hold;last_error=0;
            char saved[sizeof(place_query[1])];memcpy(saved,place_query[1],sizeof(saved));
            memcpy(place_query[1],place_query[2],sizeof(saved));memcpy(place_query[2],saved,sizeof(saved));
        } else if(!strcmp(id,"mode")) {
            const char *modes[]={pick("Auto","Drive","Voiture"),pick("Fahrrad","Bike","Vélo"),pick("Zu Fuß","Walk","À pied")};
            lumen_select_anchored(modes,3,profile,PICK_MODE,id);
        } else if(!strcmp(id,"plan") && have_from && have_to) {
            struct timespec now;clock_gettime(CLOCK_MONOTONIC,&now);
            int64_t ms=(int64_t)now.tv_sec*1000+now.tv_nsec/1000000;
            if(!last_route || ms-last_route>=1000){last_route=ms;start(WORK_ROUTE);}
        }
        return 1;
    }
    if(view==VIEW_DOWNLOADS) {
        if(!strcmp(id,"open-map")){to_view(VIEW_MAP);if(!ready || map_needs_load)load_map();return 1;}
        if(!strcmp(id,"prev-areas"))area_page=0;
        else if(!strcmp(id,"next-areas"))area_page=1;
        int i=lumen_action_index(id,"area",AREA_SLOTS);
        if(i>=0)area_open(i);
        i=lumen_action_index(id,"delete",AREA_SLOTS);
        if(i>=0 && areas[i].count){remove_slot=i;to_view(VIEW_DELETE);}
        return 1;
    }
    if(view==VIEW_DELETE) {
        if(!strcmp(id,"confirm-delete") && remove_slot>=0 && remove_slot<AREA_SLOTS) {
            char name[40];area_leaf(name,remove_slot);
            if(lumen_storage_delete(name)) {
                if(offline==remove_slot){area_close();ready=0;}
                scan_areas();
                int later=0;
                for(int i=4;i<AREA_SLOTS;i++)later|=areas[i].count!=0;
                if(!later)area_page=0;
            } else last_error=WORK_AREA;
            to_view(VIEW_DOWNLOADS);
        } else if(!strcmp(id,"keep"))to_view(VIEW_DOWNLOADS);
        return 1;
    }
    if(view==VIEW_INFO && !strcmp(id,"copyright")) {
        lumen_app_open_with("lumen.browser","open_url","","OpenStreetMap","https://www.openstreetmap.org/copyright");
        return 1;
    }
    if(view==VIEW_INFO && !strcmp(id,"fix-map")) {
        char url[188];
        snprintf(url,sizeof(url),"https://www.openstreetmap.org/#map=%d/%.6f/%.6f",camera.zoom,
                 to_lat(camera.center.y),to_lon(camera.center.x));
        lumen_app_open_with("lumen.browser","open_url","","OpenStreetMap",url);
        return 1;
    }
    return 0;
}
int main(void) {
    umask(077);
    const char *surface=getenv("LUMEN_APP_SURFACES");
    if(surface && *surface)map_surface=surface;
    SavedCamera saved={0};size_t n=0;
    if(lumen_storage_read("camera-v1.bin",&saved,sizeof(saved),&n) && n==sizeof(saved) &&
       saved.version==1 && valid_camera(saved.view) && saved.name[sizeof(saved.name)-1]==0) {
        set_camera(saved.view);snprintf(label,sizeof(label),"%s",saved.name);
    } else set_camera((Camera){.center=to_world(12,48),.zoom=6});
    scan_areas();
    lumen_run(draw,input,NULL);
    stop();area_close();
    char name[32];for(int i=0;i<2;i++){raster_leaf(name,i);map_delete(name);}
    return 0;
}
