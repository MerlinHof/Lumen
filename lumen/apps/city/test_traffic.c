/* Exercise traffic paths separately from the native drawing regression. */
#include "lumen_app.h"
#include <assert.h>

enum { EMPTY, ROAD, HOME, SHOP };
#include "traffic.h"

int main(void) {
    CityTraffic traffic;
    unsigned char tiles[100]={0},people[100]={0},road[100]={0},jobs[100]={0};
    for(int x=0;x<=6;x++)tiles[50+x]=ROAD,road[50+x]=1;
    tiles[42]=HOME;people[42]=4;road[42]=1;
    tiles[46]=SHOP;jobs[46]=9;road[46]=1;
    /* A closer job across an unconnected road must not be used. */
    tiles[32]=ROAD;tiles[22]=SHOP;jobs[22]=99;
    city_traffic_begin(&traffic,10,tiles,people,road,jobs,50,5);
    assert(traffic.count==1 && traffic.trip[0].length==5 && traffic.trip[0].destination==46);
    assert(traffic.trip[0].road[0]==52 && traffic.trip[0].road[4]==56);
    int sx,sy,ex,ey,horizontal;
    assert(city_traffic_position(traffic.trip,10,0,28,200,54,46,&sx,&sy,&horizontal));
    assert(horizontal && sy==455);
    int frames=1;
    while(city_traffic_tick(&traffic))frames++;
    assert(frames==CITY_TRAFFIC_FRAMES && !city_traffic_running(&traffic));
    assert(city_traffic_position(traffic.trip,10,traffic.frame,28,200,54,46,&ex,&ey,&horizontal));
    assert(horizontal && ex-sx==216 && ey==sy);
    city_traffic_stop(&traffic);
    assert(!traffic.count && !city_traffic_tick(&traffic));
    jobs[46]=0;
    city_traffic_begin(&traffic,10,tiles,people,road,jobs,50,6);
    assert(traffic.count==1 && traffic.trip[0].destination==50 && traffic.trip[0].length==3);
    memset(road,0,sizeof(road));
    city_traffic_begin(&traffic,10,tiles,people,road,jobs,50,6);
    assert(!traffic.count);
    city_traffic_begin(&traffic,512,tiles,people,road,jobs,50,6);
    assert(!traffic.count);
    puts("PASS City traffic: routed commuters, isolated roads, outside trips, finite motion, idle stop.");
    return 0;
}
