#ifndef LUMEN_MAP_PROVIDERS_H
#define LUMEN_MAP_PROVIDERS_H

#define LUMEN_JSON_IMPLEMENTATION
#include "lumen_json.h"

static const char agent[]="LUMEN Maps/1.3.0 (https://github.com/MerlinHof/Lumen)";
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
    for(int y=top;y<bottom;y++)for(int x=left;x<right;x++) {
        int gray=bytes[(y-dy)*TILE+x-dx];
        frame[y*MAP_W+x]=(unsigned char)(gray<=78 ? 0 : gray<177 ? (gray-78)*116/99 :
                            gray<226 ? 116+(gray-177)*139/49 : 255);
    }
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
static int route_delta(const char **at, int64_t *delta) {
    uint32_t bits=0;unsigned shift=0;
    for(;;shift+=5) {
        unsigned c=(unsigned char)**at;
        if(c<63 || c>126 || shift>30 || (shift==30 && c-63>3))return 0;
        (*at)++;
        c-=63;bits|=(c&31u)<<shift;
        if(c<32)break;
    }
    *delta=(bits&1) ? -(int64_t)(bits>>1)-1 : bits>>1;
    return 1;
}
static int route_line(const char *text,Route *out) {
    int count=0;
    // Decode first to count points, then downsample very long routes while
    // retaining both ends. Coordinates are polyline6 latitude, longitude.
    for(int pass=0;pass<2;pass++) {
        int i=0, written=0;
        int stride=count<=ROUTE_POINTS ? 1 : (count-2)/(ROUTE_POINTS-2)+1;
        int64_t lat=0,lon=0;
        const char *at=text;
        while(*at) {
            int64_t a,b;
            if(!route_delta(&at,&a) || !route_delta(&at,&b))return 0;
            lat+=a;lon+=b;
            if(llabs(lat)>90000000 || llabs(lon)>180000000)return 0;
            if(pass && (i%stride==0 || !*at))
                out->points[written++]=to_world(lon/1e6,lat/1e6);
            i++;
        }
        if(!pass)count=i;
        else out->count=written;
    }
    return out->count>=2;
}
static int route_problem_for(LumenHttpResult transfer) {
    switch(transfer) {
    case LUMEN_HTTP_DNS:return ROUTE_DNS;
    case LUMEN_HTTP_TLS:return ROUTE_TLS;
    case LUMEN_HTTP_TIMEOUT:return ROUTE_TIMEOUT;
    case LUMEN_HTTP_SERVER:return ROUTE_SERVER;
    case LUMEN_HTTP_CLIENT:return ROUTE_CLIENT;
    case LUMEN_HTTP_TOO_LARGE:return ROUTE_SIZE;
    case LUMEN_HTTP_BAD_TEXT:return ROUTE_FORMAT;
    case LUMEN_HTTP_IO:return ROUTE_STORAGE;
    default:return ROUTE_NETWORK;
    }
}
static size_t route_packet_size(const Route *route) {
    return offsetof(Route,points)+(size_t)route->count*sizeof(Point);
}
static void route_request(Point a,Point b,int mode,Route *out) {
    memset(out,0,sizeof(*out));
    out->problem=ROUTE_STORAGE;
    if(mode<0 || mode>=3)return;
    char url[430];
    snprintf(url,sizeof(url),"https://routing.openstreetmap.de/routed-%s/route/v1/driving/%.6f,%.6f;%.6f,%.6f?overview=simplified&geometries=polyline6&steps=false&generate_hints=false",
             profiles[mode],to_lon(a.x),to_lat(a.y),to_lon(b.x),to_lat(b.y));
    size_t capacity=164*1024;
    char *body=malloc(capacity);
    if(!body)return;
    // Use a simple HTTPS GET with neither curl's --compressed option nor
    // a --write-out trailer. Parse the API's own status even on HTTP 4xx.
    // These optional curl features are not required on older firmware.
    LumenHttpResult transfer=lumen_http_text_result((LumenHttpRequest){
        .url=url,.timeout=28,.connect_timeout=10,.user_agent=agent,.accept_http_errors=1},body,capacity);
    if(transfer!=LUMEN_HTTP_OK)out->problem=route_problem_for(transfer);
    else {
        JsonToken tokens[320];Json j;
        out->problem=ROUTE_FORMAT;
        if(json_parse(&j,body,tokens,sizeof(tokens)/sizeof(*tokens))) {
            char code[32];
            json_string(&j,json_get(&j,0,"code"),code,sizeof(code));
            if(!strcmp(code,"NoRoute") || !strcmp(code,"NoSegment"))out->problem=ROUTE_NO_PATH;
            else if(*code && strcmp(code,"Ok"))out->problem=ROUTE_SERVER;
            else if(!strcmp(code,"Ok")) {
                int record=json_at(&j,json_get(&j,0,"routes"),0);
                int geometry=json_get(&j,record,"geometry");
                double distance=json_number(&j,json_get(&j,record,"distance"));
                double seconds=json_number(&j,json_get(&j,record,"duration"));
                if(geometry>=0 && j.tokens[geometry].type=='"' &&
                   distance>=0 && distance<=50000000 && seconds>=0 && seconds<=100*86400) {
                    size_t length=(size_t)(j.tokens[geometry].end-j.tokens[geometry].start)+1;
                    char *line=malloc(length);
                    if(line) {
                        json_string(&j,geometry,line,(int)length);
                        if(route_line(line,out)) {
                            out->distance=distance;out->seconds=seconds;out->problem=ROUTE_OK;
                        } else out->count=0;
                        free(line);
                    } else out->problem=ROUTE_STORAGE;
                }
            }
        }
    }
    free(body);
}
#endif
