#ifndef LUMEN_MAP_DATA_H
#define LUMEN_MAP_DATA_H

#include <math.h>

enum { MAP_W=600, MAP_H=744, MAP_X=0, MAP_Y=56, TILE=256,
       ROUTE_POINTS=4096, SEARCH_MAX=7 };
typedef struct { double x,y; } Point;
typedef struct { double west,north,east,south; } Bounds;
typedef struct { Point center; int zoom; } Camera;
typedef struct { char label[144]; Point point; } Place;
typedef struct { int count; Place hits[SEARCH_MAX]; } Places;
enum { ROUTE_OK, ROUTE_NO_PATH, ROUTE_NETWORK, ROUTE_FORMAT, ROUTE_DNS,
       ROUTE_TLS, ROUTE_TIMEOUT, ROUTE_SERVER, ROUTE_CLIENT, ROUTE_SIZE, ROUTE_STORAGE };
typedef struct { int count,problem; double distance,seconds; Point points[ROUTE_POINTS]; } Route;

static double clampd(double v,double lo,double hi){return fmax(lo,fmin(v,hi));}
static double scale(const Camera *c){return ldexp(256.0,c->zoom);}
static double wrap(double x){return x-floor(x);}
static Point to_world(double lon,double lat){
    const double rad=0.017453292519943295;
    return (Point){(lon+180)/360, (1-asinh(tan(clampd(lat,-85.05112878,85.05112878)*rad))/M_PI)/2};
}
static double to_lon(double x){return x*360-180;}
static double to_lat(double y){return atan(sinh(M_PI*(1-2*y)))*180/M_PI;}
static Bounds visible(const Camera *c) {
    double s=scale(c);
    // Match the integer tile raster origin so route overlays align.
    double x=floor(c->center.x*s-MAP_W/2.)/s,y=floor(c->center.y*s-MAP_H/2.)/s;
    return (Bounds){x,y,x+MAP_W/s,y+MAP_H/s};
}
static Point screen_point(const Camera *c,Point p) {
    double s=scale(c);Bounds b=visible(c);
    return (Point){(p.x-b.west)*s,(p.y-b.north)*s};
}
static int valid_camera(Camera c){
    return c.zoom>=2 && c.zoom<=18 && c.center.x>=0 && c.center.x<=1 &&
           c.center.y>=0 && c.center.y<=1;
}
static int clip_axis(double p,double q,double *lo,double *hi) {
    if(p==0)return q>=0;
    double t=q/p;
    if(p<0) {
        if(t>*hi)return 0;
        if(t>*lo)*lo=t;
    } else {
        if(t<*lo)return 0;
        if(t<*hi)*hi=t;
    }
    return 1;
}
static int clip(Bounds b,Point *a,Point *z) {
    double low=0,high=1,dx=z->x-a->x,dy=z->y-a->y;
    if(!clip_axis(-dx,a->x-b.west,&low,&high) ||
       !clip_axis( dx,b.east-a->x,&low,&high) ||
       !clip_axis(-dy,a->y-b.north,&low,&high) ||
       !clip_axis( dy,b.south-a->y,&low,&high))return 0;
    *z=(Point){a->x+dx*high,a->y+dy*high};
    *a=(Point){a->x+dx*low,a->y+dy*low};
    return 1;
}
static void dot(unsigned char *pixels,int x,int y,int gray,int radius) {
    for(int j=y-radius;j<=y+radius;j++)for(int i=x-radius;i<=x+radius;i++)
        if((unsigned)j<MAP_H && (unsigned)i<MAP_W) pixels[j*MAP_W+i]=(unsigned char)gray;
}
static void segment(unsigned char *pixels,Point a,Point z,int gray,int radius) {
    if(!clip((Bounds){0,0,MAP_W-1,MAP_H-1},&a,&z))return;
    int x=lround(a.x),y=lround(a.y),xx=lround(z.x),yy=lround(z.y);
    int dx=abs(xx-x),sx=x<xx?1:-1,dy=-abs(yy-y),sy=y<yy?1:-1,err=dx+dy;
    for(;;) {
        dot(pixels,x,y,gray,radius);
        if(x==xx && y==yy)break;
        int e=2*err;
        if(e>=dy){err+=dy;x+=sx;}if(e<=dx){err+=dx;y+=sy;}
    }
}
#endif
