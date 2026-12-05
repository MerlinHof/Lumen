#include "lumen_app.h"
#include "lumen_http.h"
#include "lumen_worker.h"
#include <stddef.h>
#include "data.h"
#include "providers.h"

enum { VIEW_MAP, VIEW_RESULTS, VIEW_ROUTE, VIEW_INFO };
enum { WORK_NONE, WORK_MAP, WORK_SEARCH, WORK_ROUTE };
enum { TEXT_SEARCH=1, TEXT_FROM, TEXT_TO, PICK_MODE };
static int view,route_mode,map_pick,route_problem;
static int job,request_kind,profile,next_pan,pending,refresh_on_resume;
static int ready,raster_slot,raster_revision,last_error,missing;
static int map_slot,map_sequence,map_needs_load,map_problem;
static int have_from,have_to,route_visible,pinned;
static int64_t last_route;
static pid_t worker;
static Camera camera;
static Point pin;
static Places places;
static Place from,to;
static Route route;
static char label[144],query[144],place_query[3][144];
static unsigned char pixels[MAP_W*MAP_H];
static const char result_leaf[]="map-work-v2.bin";
static const char *map_surface;
typedef struct {uint32_t version;Camera view;char name[144];} SavedCamera;
typedef struct { int slot,sequence,missing,problem,bitmap; } MapResult;
static const char *pick(const char *de,const char *en,const char *fr) {
    return lumen_language==1 ? en : lumen_language==2 ? fr : de;
}
static const char *maps_name(void){return pick("Karten","Maps","Cartes");}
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
static void update_back(void){lumen_back=view!=VIEW_MAP || route_visible || map_pick;}
static void to_view(int screen){view=screen;update_back();}
static void save_camera(void) {
    SavedCamera saved={.version=1,.view=camera};
    snprintf(saved.name,sizeof(saved.name),"%s",label);
    lumen_storage_write("camera-v1.bin",&saved,sizeof(saved));
}
/* Remove only the obsolete map downloads this app created. Never follow
   symlinks or touch the ordinary tile cache/other package settings. */
static void remove_old_maps(void) {
    char leaf[256];
    int data=lumen_storage_parent("areas-v1",0,leaf);
    if(data<0)return;
    int dir=openat(data,leaf,O_RDONLY|O_DIRECTORY|O_NOFOLLOW|O_CLOEXEC);
    if(dir>=0) {
        DIR *opened=fdopendir(dir);
        if(opened) {
            for(int i=0;i<8;i++) {
                char name[16];snprintf(name,sizeof(name),"%d.bin",i);
                unlinkat(dir,name,0);
            }
            struct dirent *entry;
            while((entry=readdir(opened))) {
                const char *name=entry->d_name;
                if(strncmp(name,".lumen-",7))continue;
                const char *pid=name+7,*counter=pid+strspn(pid,"0123456789");
                if(counter==pid || *counter++!='-')continue;
                size_t n=strspn(counter,"0123456789");
                if(n && !counter[n])unlinkat(dir,name,0);
            }
            closedir(opened);
            if(!unlinkat(data,leaf,AT_REMOVEDIR))fsync(data);
        } else close(dir);
    }
    close(data);
}
static void paint_route(unsigned char *dst) {
    if(route_visible) {
        for(int i=1;i<route.count;i++) {
            Point a=route.points[i-1],b=route.points[i];
            a.x+=round(camera.center.x-a.x);
            b.x+=round(a.x-b.x);
            Point aa=screen_point(&camera,a),bb=screen_point(&camera,b);
            segment(dst,aa,bb,255,4);
        }
        for(int i=1;i<route.count;i++) {
            Point a=route.points[i-1],b=route.points[i];
            a.x+=round(camera.center.x-a.x);
            b.x+=round(a.x-b.x);
            segment(dst,screen_point(&camera,a),screen_point(&camera,b),0,2);
        }
    }
    Point marker[2];int count=0;
    if(route_visible && route.count>1){marker[0]=route.points[0];marker[1]=route.points[route.count-1];count=2;}
    else if(pinned){marker[0]=pin;count=1;}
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
static void stop(void) {
    lumen_worker_cancel(&worker);
    map_delete(result_leaf);
    job=WORK_NONE;pending=0;
}
static void set_camera(Camera c) {
    c.center.x=wrap(c.center.x);
    double margin=(MAP_H/2.)/scale(&c);
    c.center.y=clampd(c.center.y,margin,1-margin);
    camera=c;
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
       m.slot==map_slot && m.sequence>0 && m.missing>=0 && m.missing<=20 &&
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
    if(worker<0){worker=0;last_error=task;map_problem=MAP_PROBLEM_MEMORY;route_problem=ROUTE_STORAGE;return 0;}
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
                route_request(from.point,to.point,profile,r);
                ok=map_write(result_leaf,r,route_packet_size(r));
                free(r);
            }
        }
        _exit(ok?0:1);
    }
    return 1;
}
static void load_map(void) {
    last_error=0;
    stop();
    map_needs_load=1;pending=1;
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
    while(c.zoom>2 && ((east-west)*scale(&c)>MAP_W-76 || (south-north)*scale(&c)>MAP_H-300))c.zoom--;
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
            Route *reply=calloc(1,sizeof(*reply));
            ok=reply && map_read(result_leaf,reply,sizeof(*reply),&n) && n>=offsetof(Route,points) &&
               reply->problem>=ROUTE_OK && reply->problem<=ROUTE_STORAGE &&
               reply->count>=0 && reply->count<=ROUTE_POINTS && n==route_packet_size(reply);
            route_problem=ok ? reply->problem : ROUTE_STORAGE;
            ok=ok && route_problem==ROUTE_OK && reply->count>=2;
            if(ok)route=*reply;
            free(reply);
        }
    } else {
        ok=0;
        if(worked==WORK_ROUTE)route_problem=ROUTE_STORAGE;
    }
    map_delete(result_leaf);
    if(!ok) {
        last_error=worked;
        if(worked==WORK_MAP){
            ready=0;missing=0;
            if(!map_sequence && map_problem==MAP_PROBLEM_NONE)map_problem=MAP_PROBLEM_SURFACE;
        }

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
    if(missing)return pick("Einige Kacheln sind nicht verfügbar","Some map tiles are unavailable","Certaines tuiles sont indisponibles");
    return "";
}
static void map_card(int x,int y,int width,int h) {
    ui_paint_surface(x+2,y+3,width,h,14,95,95);
    ui_paint_surface(x,y,width,h,14,255,0);
}
static const char *mode_name(int mode) {
    return mode==0 ? pick("Auto","Drive","Voiture") : mode==1 ?
        pick("Fahrrad","Bike","Vélo") : pick("Zu Fuß","Walk","À pied");
}
static void route_summary(char out[144]) {
    char dist[64],time[64];
    if(route.distance<1000)snprintf(dist,sizeof(dist),"%.0f m",route.distance);
    else snprintf(dist,sizeof(dist),"%.1f km",route.distance/1000.);
    int minutes=(int)lround(route.seconds/60);
    if(minutes==0)snprintf(time,sizeof(time),"< 1 min");
    else if(minutes>=60)snprintf(time,sizeof(time),"%d h %02d min",minutes/60,minutes%60);
    else snprintf(time,sizeof(time),"%d min",minutes);
    snprintf(out,144,"%s  ·  %s  ·  %s",dist,time,mode_name(route_mode));
}
static void draw_map(void) {
    if(ready) {
        char name[32];raster_leaf(name,raster_slot);
        if(map_surface)lumen_transient_bitmap(name,MAP_X,MAP_Y,MAP_W,MAP_H,0,raster_revision);
        else lumen_bitmap(name,MAP_X,MAP_Y,MAP_W,MAP_H,raster_revision);
    } else {
        lumen_asset(MAP_X,MAP_Y,MAP_W,MAP_H,"assets/world-overview.pgm");
        ui_paint_text(34,180,532,42,pick("Weltübersicht","World overview","Carte du monde"),PAINT_HEADING);
        int px=28+(int)lround(camera.center.x*544),py=245+(int)lround((90-to_lat(camera.center.y))/180*272);
        ui_paint_surface(px-5,py-5,11,11,6,0,255);
        if(!worker && !pending)
            lumen_button_action("retry",182,537,236,48,pick("Erneut versuchen","Retry street map","Réessayer"),1);
    }
    if(map_pick) {
        map_card(18,65,564,54);
        text(32,65,536,54,map_pick==TEXT_FROM ? pick("Startpunkt auf der Karte wählen","Tap the map to set the start",
             "Touchez la carte pour choisir le départ") : pick("Ziel auf der Karte wählen","Tap the map to set the destination",
             "Touchez la carte pour choisir l’arrivée"),PAINT_BODY);
    } else {
        lumen_button_action("search",18,65,392,54,*label && !route_visible ? label :
                             pick("Ort suchen","Find a place","Rechercher un lieu"),0);
        lumen_button_action("route",421,65,161,54,pick("Route","Route","Itinéraire"),1);
    }
    if(route_visible && !map_pick) {
        char summary[144];route_summary(summary);
        map_card(18,618,564,62);
        text(35,618,472,62,summary,PAINT_TITLE);
        lumen_rounded_action("fit-route",18,618,489,62,14);
        lumen_icon_action("clear-route",523,627,IC_CLOSE);
    }
    const char *line=status();
    if(*line && !route_visible) {
        map_card(18,628,564,52);
        text(32,629,536,49,line,PAINT_SECONDARY);
    }
    map_card(18,700,324,74);
    text(32,702,296,33,ready ? "© OpenStreetMap contributors" :
        pick("Weltkarte · Natural Earth","World overview · Natural Earth","Carte du monde · Natural Earth"),PAINT_SECONDARY);
    text(32,735,296,31,route_visible ? "OSRM · FOSSGIS · ODbL" : "ODbL · OpenStreetMap",PAINT_SECONDARY);
    lumen_rounded_action("info",18,700,324,74,14);
    lumen_button_action("zoom-out",426,714,71,54,"−",0);
    lumen_button_action("zoom-in",511,714,71,54,"+",0);
    // Keep the floating touch targets outside the gesture capture strip so
    // an ordinary swipe is never consumed by a map button or the launcher.
    if(ready || map_pick)lumen_pointer_area(0,125,MAP_W,ready ? 483 : 400);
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
static const char *route_error(void) {
    switch(route_problem) {
    case ROUTE_NO_PATH:return pick("Kein Weg für dieses Verkehrsmittel. Andere Punkte oder ein anderes Verkehrsmittel wählen.",
        "No route for this travel mode. Try different points or another mode.",
        "Aucun itinéraire pour ce mode. Essayez d’autres points ou un autre mode.");
    case ROUTE_DNS:return pick("Routenserver nicht auffindbar. WLAN prüfen.",
        "Could not find the route server. Check Wi-Fi.","Serveur d’itinéraires introuvable. Vérifiez le Wi-Fi.");
    case ROUTE_TLS:return pick("Sichere Verbindung zum Routenserver fehlgeschlagen. Datum und Uhrzeit prüfen.",
        "Secure route connection failed. Check device date and time.","Connexion sécurisée échouée. Vérifiez la date et l’heure.");
    case ROUTE_TIMEOUT:return pick("Der Routenserver antwortet zu langsam. Erneut versuchen.",
        "The route server timed out. Try again.","Le serveur d’itinéraires n’a pas répondu à temps.");
    case ROUTE_SERVER:return pick("Der Routenserver hat die Anfrage abgelehnt.",
        "The route server rejected the request.","Le serveur d’itinéraires a refusé la demande.");
    case ROUTE_CLIENT:return pick("Die Kindle-Netzwerksoftware konnte die Routenanfrage nicht starten.",
        "Kindle’s network software could not start the route request.","Le logiciel réseau du Kindle n’a pas lancé la demande.");
    case ROUTE_SIZE:return pick("Diese Route ist zu lang zum Anzeigen. Kürzere Abschnitte versuchen.",
        "This route is too large to show. Try shorter sections.","L’itinéraire est trop volumineux. Essayez un trajet plus court.");
    case ROUTE_STORAGE:return pick("Route konnte auf dem Kindle nicht verarbeitet werden. Erneut versuchen.",
        "Kindle could not process the route result. Try again.","Le Kindle n’a pas pu traiter l’itinéraire. Réessayez.");
    case ROUTE_FORMAT:return pick("Der Routenserver hat eine unerwartete Antwort geliefert.",
        "The route server returned an unexpected response.","Le serveur d’itinéraires a renvoyé une réponse inattendue.");
    default:return pick("Keine Verbindung zum Routenserver. WLAN prüfen und erneut versuchen.",
        "Could not connect to the route server. Check Wi-Fi and retry.","Connexion au serveur impossible. Vérifiez le Wi-Fi.");
    }
}
static void draw_route(void) {
    const char *modes[]={pick("Auto","Drive","Voiture"),pick("Fahrrad","Bike","Vélo"),pick("Zu Fuß","Walk","À pied")};
    ui_paint_heading(pick("Route planen","Plan a route","Préparer un itinéraire"),0);
    text(30,129,540,36,pick("Start","From","Départ"),PAINT_HEADING);
    lumen_button_action("from",30,168,540,54,have_from?from.label:pick("Start suchen","Find a starting point","Chercher un départ"),0);
    lumen_button_action("pick-from",30,230,260,46,pick("Auf Karte wählen","Pick on map","Choisir sur la carte"),0);
    lumen_button_action("use-map",304,230,266,46,
        pinned ? pick("Markierung nutzen","Use map pin","Utiliser le repère") :
            pick("Kartenmitte nutzen","Use map center","Utiliser le centre"),0);
    text(30,289,540,36,pick("Ziel","To","Arrivée"),PAINT_HEADING);
    lumen_button_action("to",30,328,540,54,have_to?to.label:pick("Ziel suchen","Find a destination","Chercher une arrivée"),0);
    lumen_button_action("pick-to",30,390,260,46,pick("Auf Karte wählen","Pick on map","Choisir sur la carte"),0);
    if(have_from && have_to)
        lumen_button_action("swap",304,390,266,46,pick("Tauschen","Swap","Inverser"),0);
    lumen_select_action("mode",466,pick("Verkehrsmittel","Travel mode","Mode de transport"),modes[profile]);
    if(job==WORK_ROUTE) {
        text(30,546,540,48,pick("Route wird berechnet …","Planning route…","Calcul d’itinéraire…"),PAINT_SECONDARY);
        lumen_button_action("cancel-route",30,645,540,55,pick("Abbrechen","Cancel","Annuler"),0);
    } else {
        if(last_error==WORK_ROUTE)lumen_wrapped(30,538,540,91,route_error(),PAINT_BODY,3);
        if(have_from && have_to)
            lumen_button_action("plan",30,645,540,55,pick("Route anzeigen","Show route","Afficher l’itinéraire"),1);
        else text(30,648,540,48,pick("Lege Start und Ziel fest.","Choose a start and destination.","Choisissez le départ et l’arrivée."),PAINT_SECONDARY);
    }
    text(30,747,540,32,"FOSSGIS · OSRM · © OpenStreetMap contributors",PAINT_SECONDARY);
}
static void draw_info(void) {
    ui_paint_heading(pick("Kartendienste","Map services","Services de carte"),0);
    lumen_wrapped(30,148,540,265,pick(
        "Online-Karte: OpenStreetMap. Ortsnamen werden an Photon geschickt, Routenkoordinaten an den FOSSGIS-Routingdienst.",
        "Online map: OpenStreetMap. Place searches go to Photon and route coordinates go to FOSSGIS routing.",
        "Carte en ligne : OpenStreetMap. Les recherches passent par Photon et les coordonnées d’itinéraire par FOSSGIS."),PAINT_BODY,10);
    lumen_wrapped(30,415,540,155,pick("Die Weltübersicht ist offline verfügbar. Straßenkarte, Ortsuche und Routenplanung brauchen WLAN.",
        "The world overview works offline. Street maps, place search and route planning need Wi-Fi.",
        "L’aperçu mondial fonctionne hors ligne. Les rues, la recherche et les itinéraires nécessitent le Wi-Fi."),PAINT_BODY,6);
    text(30,584,540,32,"© OpenStreetMap contributors · ODbL",PAINT_BODY);
    text(30,616,540,26,pick("Weltübersicht von Natural Earth","World overview by Natural Earth",
                            "Carte du monde par Natural Earth"),PAINT_SECONDARY);
    lumen_button_action("copyright",30,650,540,47,"openstreetmap.org/copyright",0);
    lumen_button_action("fix-map",30,717,540,54,pick("OpenStreetMap korrigieren","Fix the map on OpenStreetMap","Corriger la carte sur OpenStreetMap"),0);
}
static void draw(void) {
    if(lumen_back)lumen_set_back_title(view==VIEW_RESULTS && request_kind!=TEXT_SEARCH ?
        pick("Route planen","Plan a route","Préparer un itinéraire") : maps_name());
    if(view==VIEW_MAP)draw_map();
    else if(view==VIEW_RESULTS)draw_results();
    else if(view==VIEW_ROUTE)draw_route();
    else if(view==VIEW_INFO)draw_info();
    if(worker)lumen_schedule(250);
    else if(pending)lumen_schedule(160);
}
static void search_input(int target) {
    lumen_request("input",target==TEXT_FROM ? pick("Start","Start","Départ") : target==TEXT_TO ?
        pick("Ziel","Destination","Arrivée") : pick("Ort suchen","Find a place","Trouver un lieu"),place_query[target-1],target);
}
static int map_back(void) {
    if(map_pick){map_pick=0;stop();to_view(VIEW_ROUTE);return 1;}
    if(route_visible){route_visible=0;update_back();ready=0;load_map();return 1;}
    return 0;
}
static void choose_map_point(int x,int y) {
    Point p;
    if(ready) {
        Bounds b=visible(&camera);double s=scale(&camera);
        p=(Point){wrap(b.west+(x-MAP_X)/s),clampd(b.north+(y-MAP_Y)/s,0,1)};
    } else {
        if(x<28 || x>572 || y<245 || y>517)return;
        p=to_world((x-28)*360./544-180,90-(y-245)*180./272);
    }
    Place *selected=map_pick==TEXT_FROM ? &from : &to;
    selected->point=p;
    snprintf(selected->label,sizeof(selected->label),"%.5f, %.5f",to_lat(p.y),to_lon(p.x));
    if(map_pick==TEXT_FROM)have_from=1;else have_to=1;
    map_pick=0;stop();last_error=0;to_view(VIEW_ROUTE);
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
        if(view==VIEW_RESULTS && request_kind!=TEXT_SEARCH){stop();last_error=0;to_view(VIEW_ROUTE);return 1;}
        if(view!=VIEW_MAP) {
            stop();last_error=0;to_view(VIEW_MAP);if(!ready || map_needs_load)load_map();return 1;
        }
        return map_back();
    }
    if(in->kind==INPUT_TEXT) {
        if(in->x>=TEXT_SEARCH && in->x<=TEXT_TO) {
            if(lumen_string("text",query,sizeof(query)) && *query) {
                snprintf(place_query[in->x-1],sizeof(place_query[0]),"%s",query);
                request_kind=in->x;places.count=0;
                to_view(VIEW_RESULTS);start(WORK_SEARCH);
            }
        }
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
    if(in->kind==INPUT_CANCEL || in->kind==INPUT_TAP){
        if(in->kind==INPUT_TAP && next_pan && view==VIEW_MAP && map_pick)choose_map_point(in->x,in->y);
        next_pan=0;return 1;
    }
    if(in->kind==INPUT_MOVE)return 0; // E-ink: update only after the swipe.
    if(in->kind==INPUT_SWIPE && next_pan && view==VIEW_MAP && ready) {
        next_pan=0;
        Camera c=camera;double s=scale(&c);
        c.center.x-=clampd(in->dx,-MAP_W,MAP_W)/s;
        c.center.y-=clampd(in->dy,-MAP_H,MAP_H)/s;
        set_camera(c);if(!route_visible)label[0]=0;save_camera();
        load_map();return 1;
    }
    char id[64];
    if(!lumen_action(in,id,"clicked"))return 0;
    if(view==VIEW_MAP) {
        if(!strcmp(id,"search"))search_input(TEXT_SEARCH);
        else if(!strcmp(id,"route")){stop();last_error=0;to_view(VIEW_ROUTE);}
        else if(!strcmp(id,"info")){stop();to_view(VIEW_INFO);}
        else if(!strcmp(id,"clear-route")){route_visible=0;update_back();ready=0;load_map();}
        else if(!strcmp(id,"fit-route") && route_visible){fit_route();load_map();}
        else if(!strcmp(id,"retry"))load_map();
        else if(!strcmp(id,"zoom-in") || !strcmp(id,"zoom-out")) {
            int z=camera.zoom+(!strcmp(id,"zoom-in")?1:-1);
            if(z>=2 && z<=18) {
                Camera c=camera;c.zoom=z;set_camera(c);
                save_camera();
                load_map();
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
        else if(!strcmp(id,"pick-from") || !strcmp(id,"pick-to")) {
            map_pick=!strcmp(id,"pick-from") ? TEXT_FROM : TEXT_TO;
            to_view(VIEW_MAP);
            if(!ready || map_needs_load)load_map();
        } else if(!strcmp(id,"use-map")) {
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
            if(!last_route || ms-last_route>=1000){last_route=ms;route_problem=ROUTE_NETWORK;start(WORK_ROUTE);}
        }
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
    remove_old_maps();
    lumen_run(draw,input,NULL);
    stop();
    char name[32];for(int i=0;i<2;i++){raster_leaf(name,i);map_delete(name);}
    return 0;
}
