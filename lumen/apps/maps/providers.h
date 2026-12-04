#ifndef LUMEN_MAP_PROVIDERS_H
#define LUMEN_MAP_PROVIDERS_H

#define LUMEN_JSON_IMPLEMENTATION
#include "lumen_json.h"

static const char agent[]="LUMEN Maps/1.1.1 (https://github.com/MerlinHof/Lumen)";
static const char *profiles[]={"car","bike","foot"};
int map_decode_tile(const unsigned char *png,int size,unsigned char *gray);

typedef struct {int z,x,y;int64_t saved;unsigned char pixels[TILE*TILE];} CachedTile;
enum { CACHE_TILES=128, TILE_MAX=256*1024, CACHE_TTL=7*24*60*60 };
enum { TILE_NONE, TILE_STALE, TILE_FRESH };
enum { MAP_PROBLEM_NONE, MAP_PROBLEM_TRANSPORT, MAP_PROBLEM_TIMEOUT, MAP_PROBLEM_FORMAT,
       MAP_PROBLEM_DNS, MAP_PROBLEM_TLS, MAP_PROBLEM_SERVER,
       MAP_PROBLEM_MEMORY, MAP_PROBLEM_SURFACE };
static int64_t map_millis(void) {
    struct timespec time;
    if(clock_gettime(CLOCK_MONOTONIC,&time))return 0;
    return (int64_t)time.tv_sec*1000+time.tv_nsec/1000000;
}
static int tile(int x,int y,int z,unsigned char *out,int network,int *problem) {
    int bound=1<<z;
    if(y<0 || y>=bound)return 0;
    x=(x%bound+bound)%bound;
    unsigned slot=((unsigned)x*2654435761u^(unsigned)y*2246822519u^(unsigned)z*3266489917u)%CACHE_TILES;
    char name[40];snprintf(name,sizeof(name),"tiles-v1/%u.bin",slot);
    CachedTile *entry=malloc(sizeof(*entry));
    if(!entry){if(network)*problem=MAP_PROBLEM_MEMORY;return TILE_NONE;}
    size_t n=0;
    int hit=lumen_storage_read(name,entry,sizeof(*entry),&n) && n==sizeof(*entry) &&
            entry->z==z && entry->x==x && entry->y==y;
    int64_t now=time(NULL);
    int fresh=hit && entry->saved>0 && entry->saved<=now && now-entry->saved<CACHE_TTL;
    if(hit && (!network || fresh)) {
        memcpy(out,entry->pixels,TILE*TILE);free(entry);
        return fresh ? TILE_FRESH : TILE_STALE;
    }
    int ok=0;
    if(network) {
        char url[160];
        snprintf(url,sizeof(url),"https://tile.openstreetmap.org/%d/%d/%d.png",z,x,y);
        unsigned char *buffer=malloc(TILE_MAX);
        size_t used=0;
        if(!buffer)*problem=MAP_PROBLEM_MEMORY;
        else {
            // Kindle's userstore may not permit unlink of an open file.
            // Stream the bounded PNG through the SDK; transport and decoding
            // do not depend on either the disk cache or temporary filesystem.
            LumenHttpResult transfer=lumen_http_bytes_result((LumenHttpRequest){
                .url=url,.timeout=7,.connect_timeout=4,.user_agent=agent},buffer,TILE_MAX,&used);
            if(transfer==LUMEN_HTTP_OK && map_decode_tile(buffer,(int)used,out)) {
                memset(entry,0,sizeof(*entry));
                entry->z=z;entry->x=x;entry->y=y;entry->saved=now;
                memcpy(entry->pixels,out,TILE*TILE);
                lumen_storage_write(name,entry,sizeof(*entry)); // optional cache, never a render prerequisite
                ok=TILE_FRESH;
            } else *problem=transfer==LUMEN_HTTP_TIMEOUT ? MAP_PROBLEM_TIMEOUT :
                            transfer==LUMEN_HTTP_OK || transfer==LUMEN_HTTP_TOO_LARGE ? MAP_PROBLEM_FORMAT :
                            transfer==LUMEN_HTTP_DNS ? MAP_PROBLEM_DNS :
                            transfer==LUMEN_HTTP_TLS ? MAP_PROBLEM_TLS :
                            transfer==LUMEN_HTTP_SERVER ? MAP_PROBLEM_SERVER :
                            transfer==LUMEN_HTTP_IO ? MAP_PROBLEM_MEMORY : MAP_PROBLEM_TRANSPORT;
        }
        free(buffer);
    }
    if(!ok && hit){memcpy(out,entry->pixels,TILE*TILE);ok=TILE_STALE;}
    free(entry);
    return ok;
}
typedef struct {int x,y,distance,status;} VisibleTile;
static int compare_tiles(const void *av,const void *bv) {
    const VisibleTile *a=av,*b=bv;
    return (a->distance>b->distance)-(a->distance<b->distance);
}
static void compose_tile(unsigned char *frame,const unsigned char *bytes,
                         int dx,int dy) {
    int left=dx<0 ? 0 : dx,right=(dx+TILE>MAP_W ? MAP_W : dx+TILE);
    int top=dy<0 ? 0 : dy,bottom=(dy+TILE>MAP_H ? MAP_H : dy+TILE);
    for(int y=top;y<bottom;y++)
        memcpy(frame+y*MAP_W+left,bytes+(y-dy)*TILE+(left-dx),(size_t)(right-left));
}
typedef int (*RasterPublish)(const unsigned char *,int,int);
static int raster(unsigned char *frame,const Camera *c,RasterPublish publish,int overlay) {
    Bounds b=visible(c);double s=scale(c);
    int x0=lround(b.west*s),y0=lround(b.north*s);
    int firstx=(int)floor((double)x0/TILE),firsty=(int)floor((double)y0/TILE);
    int lastx=(int)floor((double)(x0+MAP_W-1)/TILE),lasty=(int)floor((double)(y0+MAP_H-1)/TILE);
    memset(frame,235,MAP_W*MAP_H);
    enum { VIEW_TILES=((MAP_W+TILE-2)/TILE+1)*((MAP_H+TILE-2)/TILE+1) };
    VisibleTile tiles[VIEW_TILES];
    int count=0,missing=0;
    for(int ty=firsty;ty<=lasty;ty++)for(int tx=firstx;tx<=lastx;tx++) {
        if(ty<0 || ty>=(1<<c->zoom))continue;
        int dx=tx*TILE+TILE/2-x0-MAP_W/2,dy=ty*TILE+TILE/2-y0-MAP_H/2;
        tiles[count++]=(VisibleTile){tx,ty,dx*dx+dy*dy,TILE_NONE};
    }
    qsort(tiles,(size_t)count,sizeof(*tiles),compare_tiles);
    unsigned char *bytes=malloc(TILE*TILE);
    if(!bytes)return publish(NULL,count,MAP_PROBLEM_MEMORY);
    int problem=MAP_PROBLEM_NONE;
    // The local pass is cheap and makes pans in cached areas feel immediate.
    for(int i=0;i<count;i++) {
        VisibleTile *t=&tiles[i];
        t->status=tile(t->x,t->y,c->zoom,bytes,0,&problem);
        if(t->status)compose_tile(frame,bytes,t->x*TILE-x0,t->y*TILE-y0);
        else missing++;
    }
    int changes=0,failed=0,refresh=0;
    for(int i=0;i<count;i++)refresh+=tiles[i].status!=TILE_FRESH;
    int64_t last_paint=0;
    int painted=0,ok=0;
    if(count && missing<count && refresh) {
        ok=publish(frame,missing,MAP_PROBLEM_NONE); painted=ok;last_paint=map_millis();
    }
    // Only tiles intersecting this viewport are fetched; cancellation follows
    // the app's camera/view lifecycle. For E Ink, coalesce quick arrivals.
    for(int i=0;i<count && failed<2;i++) {
        VisibleTile *t=&tiles[i];
        if(t->status==TILE_FRESH)continue;
        int result=tile(t->x,t->y,c->zoom,bytes,1,&problem);
        if(result!=TILE_FRESH){
            if(problem==MAP_PROBLEM_DNS || problem==MAP_PROBLEM_TLS || problem==MAP_PROBLEM_MEMORY)break;
            failed++;continue;
        }
        missing-=t->status==TILE_NONE;
        compose_tile(frame,bytes,t->x*TILE-x0,t->y*TILE-y0);
        changes++;
        int64_t now=map_millis();
        if(missing && (!painted || now-last_paint>=480)) {
            if(publish(frame,missing,MAP_PROBLEM_NONE)){painted=1;ok=1;changes=0;last_paint=now;}
        }
    }
    const unsigned char *visible=(missing<count || overlay) ? frame : NULL;
    if(!painted || changes || problem)
        ok=publish(visible,missing,problem) || ok;
    free(bytes);
    return ok;
}
static int json_point(const Json *j,int t,Point *p) {
    int x=json_at(j,t,0),y=json_at(j,t,1);
    if(x<0 || y<0)return 0;
    double lon=json_number(j,x),lat=json_number(j,y);
    if(!(lon>=-180 && lon<=180 && lat>=-90 && lat<=90))return 0;
    *p=to_world(lon,lat);
    return 1;
}
static int json_count(const Json *j,int t){return t>=0 ? j->tokens[t].count : 0;}
static int search_request(const char *query,Places *places) {
    char encoded[512],url[648],body[22000];
    JsonToken *tokens=malloc(3600*sizeof(*tokens));
    if(!tokens)return 0;
    Json j;
    int ok=lumen_url_encode(query,encoded,sizeof(encoded));
    if(ok) {
        snprintf(url,sizeof(url),"https://photon.komoot.io/api/?q=%s&limit=7",encoded);
        ok=lumen_http_text((LumenHttpRequest){.url=url,.timeout=9,.compressed=1,.user_agent=agent},
            body,sizeof(body)) && json_parse(&j,body,tokens,3600);
    }
    memset(places,0,sizeof(*places));
    if(ok) {
        int found=json_get(&j,0,"features");
        ok=found>=0 && j.tokens[found].type=='[';
        for(int i=0;i<json_count(&j,found) && places->count<SEARCH_MAX;i++) {
            int feature=json_at(&j,found,i),properties=json_get(&j,feature,"properties");
            int geometry=json_get(&j,feature,"geometry");
            Place *p=&places->hits[places->count];
            if(!json_point(&j,json_get(&j,geometry,"coordinates"),&p->point))continue;
            char name[80],city[50],country[40];
            json_string(&j,json_get(&j,properties,"name"),name,sizeof(name));
            json_string(&j,json_get(&j,properties,"city"),city,sizeof(city));
            json_string(&j,json_get(&j,properties,"country"),country,sizeof(country));
            if(!*name) {
                char number[18],street[55];
                json_string(&j,json_get(&j,properties,"housenumber"),number,sizeof(number));
                json_string(&j,json_get(&j,properties,"street"),street,sizeof(street));
                snprintf(name,sizeof(name),"%s%s%s",street,*number?" ":"",number);
            }
            if(!*name)continue;
            if(!strcmp(name,city))city[0]=0;
            snprintf(p->label,sizeof(p->label),"%s%s%.36s%s%.23s",
                   name,*city ? ", " : "",city,*country ? ", " : "",country);
            places->count++;
        }
    }
    free(tokens);
    return ok;
}
static int route_request(Point a,Point b,int mode,Route *out) {
    char url[360];
    snprintf(url,sizeof(url),"https://routing.openstreetmap.de/routed-%s/route/v1/driving/%.6f,%.6f;%.6f,%.6f?overview=simplified&geometries=geojson&steps=false",
             profiles[mode],to_lon(a.x),to_lat(a.y),to_lon(b.x),to_lat(b.y));
    size_t capacity=240*1024;int token_count=20000;
    char *body=malloc(capacity);
    JsonToken *tokens=malloc((size_t)token_count*sizeof(*tokens));Json j;
    int ok=body && tokens &&
           lumen_http_text((LumenHttpRequest){.url=url,.timeout=12,.compressed=1,.user_agent=agent},body,capacity) &&
           json_parse(&j,body,tokens,token_count);
    memset(out,0,sizeof(*out));
    if(ok) {
        int record=json_at(&j,json_get(&j,0,"routes"),0);
        int points=json_get(&j,json_get(&j,record,"geometry"),"coordinates");
        int n=json_count(&j,points);
        out->distance=json_number(&j,json_get(&j,record,"distance"));
        out->seconds=json_number(&j,json_get(&j,record,"duration"));
        ok=n>=2 && n<=ROUTE_POINTS && out->distance>=0 && out->distance<=50000000 &&
           out->seconds>=0 && out->seconds<=100*86400;
        int next=points+1;
        for(int i=0;ok && i<n;i++,next=j.tokens[next].next)ok=json_point(&j,next,&out->points[i]);
        if(ok)out->count=n;
    }
    free(body);free(tokens);
    return ok;
}
static int add_way(Area *out,const Json *j,int way) {
    int geometry=json_get(j,way,"geometry"),tags=json_get(j,way,"tags");
    char highway[32];json_string(j,json_get(j,tags,"highway"),highway,sizeof(highway));
    int style=1;
    if(!*highway || !strcmp(highway,"footway") || !strcmp(highway,"path") ||
       !strcmp(highway,"track") || !strcmp(highway,"cycleway") || !strcmp(highway,"service"))style=0;
    else if(!strcmp(highway,"primary") || !strcmp(highway,"secondary") || !strcmp(highway,"trunk") ||
            !strcmp(highway,"motorway") || !strcmp(highway,"tertiary"))style=2;
    int coords=json_get(j,geometry,"coordinates");
    int prev=0,count=json_count(j,coords),node=coords+1;
    Point last={0},mid={0};double longest=0;
    for(int i=0;i<count && node<j->count;i++,node=j->tokens[node].next) {
        Point here;
        if(!json_point(j,node,&here)){prev=0;continue;}
        if(prev) {
            Point a=last,b=here;
            if(clip(out->head.bounds,&a,&b)) {
                if(out->head.count>=AREA_SEGMENTS)return 0;
                out->items[out->head.count++]=encode_segment(out->head.bounds,a,b,style);
                double len=fabs(a.x-b.x)+fabs(a.y-b.y);
                if(len>longest){longest=len;mid=(Point){(a.x+b.x)/2,(a.y+b.y)/2};}
            }
        }
        last=here;prev=1;
    }
    if(style && longest*scale(&out->head.view)>=16) {
        char label[63];
        json_string(j,json_get(j,tags,"name"),label,sizeof(label));
        int at=-1;
        if(*label) {
            for(uint32_t i=0;i<out->head.marks;i++)
                if(!strcmp(out->head.names[i].label,label))return 1;
            if(out->head.marks<AREA_MARKS)at=out->head.marks++;
            else if(style==2)for(uint32_t i=0;i<out->head.marks;i++)
                if(out->head.names[i].style==1){at=i;break;}
        }
        if(at>=0) {
            Bounds b=out->head.bounds;
            AreaMark mark={coor(mid.x,b.west,b.east),coor(mid.y,b.north,b.south),style,{0}};
            snprintf(mark.label,sizeof(mark.label),"%s",label);
            out->head.names[at]=mark;
        }
    }
    return 1;
}

static int area_request(Area *out,Camera view,const char *name) {
    Bounds b=visible(&view);
    if(!fits_area(b))return 0;
    char bounds[96],query[720],encoded[2180],form[2192];
    snprintf(bounds,sizeof(bounds),"%.7f,%.7f,%.7f,%.7f",to_lat(b.south),to_lon(b.west),
             to_lat(b.north),to_lon(b.east));
    // Send only the tags used for the monochrome style/labels, not full OSM metadata.
    snprintf(query,sizeof(query),"[out:json][timeout:12][maxsize:33554432];(way[\"highway\"](%s);"
             "way[\"railway\"~\"^(rail|light_rail|tram)$\"](%s);way[\"waterway\"~\"^(river|canal|stream)$\"](%s););"
             "convert item ::geom=geom(),highway=t[\"highway\"],name=t[\"name\"];out geom;",
             bounds,bounds,bounds);
    if(!lumen_url_encode(query,encoded,sizeof(encoded)))return 0;
    snprintf(form,sizeof(form),"data=%s",encoded);
    size_t cap=1350*1024;int limit=115000;
    char *body=malloc(cap);JsonToken *tokens=malloc((size_t)limit*sizeof(*tokens));Json j;
    int ok=0;
    if(body && tokens) {
        double lng=to_lon(view.center.x),lat=to_lat(view.center.y);
        // dresel.systems serves continent extracts and permits small API clients.
        // Prefer its European dataset well inside that region; elsewhere use
        // Private.coffee's global service. Always have a global fallback for Europe.
        int europe=lng>=-20 && lng<=38 && lat>=37 && lat<=69;
        const char *sources[]={"https://ovp.dresel.systems/api/interpreter",
                               "https://overpass.private.coffee/api/interpreter"};
        for(int i=europe ? 0 : 1;i<2;i++) {
            LumenHttpResult transfer=lumen_http_text_result((LumenHttpRequest){
                .url=sources[i],.form_post=form,.timeout=30,.compressed=1,.user_agent=agent},body,cap);
            if(transfer==LUMEN_HTTP_TOO_LARGE)break;
            if(transfer==LUMEN_HTTP_OK && json_parse(&j,body,tokens,limit) &&
               json_get(&j,0,"remark")<0 && json_get(&j,0,"elements")>=0) {ok=1;break;}
        }
    }
    memset(&out->head,0,sizeof(out->head));
    out->head.version=1;out->head.bounds=b;out->head.view=view;
    snprintf(out->head.name,sizeof(out->head.name),"%s",name);
    if(ok) {
        int ways=json_get(&j,0,"elements"),count=json_count(&j,ways),child=ways+1;
        ok=ways>=0 && j.tokens[ways].type=='[';
        for(int i=0;ok && i<count && child<j.count;i++,child=j.tokens[child].next)
            ok=add_way(out,&j,child);
    }
    free(tokens);free(body);
    return ok && out->head.count;
}
#endif
