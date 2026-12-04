#ifndef LUMEN_CITY_TRAFFIC_H
#define LUMEN_CITY_TRAFFIC_H

/* Traffic is sampled once per simulated month from connected, inhabited
 * houses and live jobs. Five short display frames do not change simulation
 * state, consume RNG, or keep the E-Ink screen awake while idle. */
enum {
    CITY_TRAFFIC_SIDE_MAX=12, CITY_TRAFFIC_CELLS_MAX=CITY_TRAFFIC_SIDE_MAX*CITY_TRAFFIC_SIDE_MAX,
    CITY_TRAFFIC_CARS=4, CITY_TRAFFIC_FRAMES=5, CITY_TRAFFIC_FRAME_MS=290
};

typedef struct {
    short road[CITY_TRAFFIC_CELLS_MAX];  /* Ordered centerline cells. */
    unsigned char length, origin, destination;
} CityTrip;
typedef struct {CityTrip trip[CITY_TRAFFIC_CARS];int count, frame;} CityTraffic;

static int traffic_adjacent(int at,int side,int direction) {
    if(direction==0)return at>=side ? at-side : -1;
    if(direction==1)return at%side<side-1 ? at+1 : -1;
    if(direction==2)return at+side<side*side ? at+side : -1;
    return at%side ? at-1 : -1;
}
static void city_traffic_stop(CityTraffic *traffic) {
    traffic->count=traffic->frame=0;
}
static int city_traffic_route(CityTrip *trip,int side,const unsigned char *tiles,
                              const unsigned char *connected,const unsigned char *jobs,
                              int home,int gate,unsigned rotation) {
    /* Multi-source search begins at entrances along the home's own parcel. */
    short predecessor[CITY_TRAFFIC_CELLS_MAX],queue[CITY_TRAFFIC_CELLS_MAX];
    const int count=side*side;
    for(int i=0;i<count;i++)predecessor[i]=-2;
    int tail=0,gate_road=-1,road=-1,destination=-1;
    for(unsigned a=0;a<4;a++) {
        int n=traffic_adjacent(home,side,(int)((rotation+a)&3));
        if(n>=0 && tiles[n]==ROAD && connected[n]) {
            predecessor[n]=-1;
            queue[tail++]=(short)n;
        }
    }
    for(int head=0;head<tail && road<0;head++) {
        int at=queue[head];
        if(at==gate && predecessor[at]>=0)gate_road=at;
        for(unsigned a=0;a<4;a++) {
            int n=traffic_adjacent(at,side,(int)((rotation+a)&3));
            if(n<0)continue;
            /* Skip across-the-road car journeys. They are walkable. */
            if(jobs[n] && connected[n] && predecessor[at]>=0) {
                road=at;destination=n;break;
            }
            if(tiles[n]==ROAD && connected[n] && predecessor[n]==-2) {
                predecessor[n]=(short)at;
                queue[tail++]=(short)n;
            }
        }
    }
    if(road<0) {
        if(gate_road<0)return 0;
        /* Tiny towns still have trips to the external road at their gate. */
        road=destination=gate_road;
    }
    short reversed[CITY_TRAFFIC_CELLS_MAX];
    int length=0;
    for(int p=road;p>=0;p=predecessor[p])reversed[length++]=(short)p;
    if(length<2)return 0;
    for(int i=0;i<length;i++)trip->road[i]=reversed[length-i-1];
    trip->length=(unsigned char)length;
    trip->origin=(unsigned char)home;
    trip->destination=(unsigned char)destination;
    return 1;
}
static void city_traffic_begin(CityTraffic *traffic,int side,const unsigned char *tiles,
                               const unsigned char *people,const unsigned char *connected,
                               const unsigned char *jobs,int gate,unsigned month) {
    city_traffic_stop(traffic);
    if(side<2 || side>CITY_TRAFFIC_SIDE_MAX || gate<0 || gate>=side*side)return;
    const unsigned count=(unsigned)(side*side), start=month%count;
    for(unsigned i=0;i<count && traffic->count<CITY_TRAFFIC_CARS;i++) {
        const int parcel=(int)((start+i)%count);
        if(tiles[parcel]!=HOME || !connected[parcel] || !people[parcel])continue;
        if(city_traffic_route(traffic->trip+traffic->count,side,tiles,connected,jobs,
                              parcel,gate,month+(unsigned)parcel))
            traffic->count++;
    }
}
static int city_traffic_running(const CityTraffic *traffic) {
    return traffic->count && traffic->frame<CITY_TRAFFIC_FRAMES-1;
}
static int city_traffic_tick(CityTraffic *traffic) {
    if(!city_traffic_running(traffic))return 0;
    traffic->frame++;
    return 1;
}
static int city_traffic_position(const CityTrip *trip,int side,int frame,int x,int y,int w,int h,
                                 int *car_x,int *car_y,int *horizontal) {
    if(trip->length<2 || side<2 || frame<0 || frame>=CITY_TRAFFIC_FRAMES)return 0;
    const int steps=CITY_TRAFFIC_FRAMES-1;
    int mark=frame*(trip->length-1),index=mark/steps,fraction=mark%steps;
    if(index>=trip->length-1){index=trip->length-2;fraction=steps;}
    int cell=trip->road[index],next=trip->road[index+1];
    int dx=(next%side-cell%side)*w,dy=(next/side-cell/side)*h;
    *horizontal=dx!=0;
    /* Use the right-hand lane so opposing trips do not overlap centerlines. */
    *car_x=x+(cell%side)*w+w/2+dx*fraction/steps+(dy>0?-2:(dy<0?2:0));
    *car_y=y+(cell/side)*h+h/2+dy*fraction/steps+(dx>0?2:(dx<0?-2:0));
    return 1;
}
static void city_traffic_draw(const CityTraffic *traffic,int side,int x,int y,int w,int h) {
    for(int i=0;i<traffic->count;i++) {
        int cx,cy,horizontal;
        if(!city_traffic_position(traffic->trip+i,side,traffic->frame,x,y,w,h,&cx,&cy,&horizontal))continue;
        /* Black outline, pale body and a windscreen read against pale AND
           dark road ink. Keep sprites small to limit the changed pixels. */
        if(horizontal) {
            ui_paint_surface(cx-5,cy-3,10,7,0,0,-1);
            ui_paint_surface(cx-4,cy-2,8,5,0,250,-1);
            ui_paint_line(cx+1,cy-2,cx+1,cy+2,1,92);
        } else {
            ui_paint_surface(cx-3,cy-5,7,10,0,0,-1);
            ui_paint_surface(cx-2,cy-4,5,8,0,250,-1);
            ui_paint_line(cx-2,cy+1,cx+2,cy+1,1,92);
        }
    }
}
#endif
