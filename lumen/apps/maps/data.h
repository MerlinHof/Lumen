#ifndef LUMEN_MAP_DATA_H
#define LUMEN_MAP_DATA_H

#include <math.h>

enum { MAP_W=540, MAP_H=470, MAP_X=30, MAP_Y=166, TILE=256,
       AREA_SLOTS=8, AREA_SEGMENTS=24000, AREA_MARKS=64, ROUTE_POINTS=4096, SEARCH_MAX=7 };
typedef struct { double x,y; } Point;
typedef struct { double west,north,east,south; } Bounds;
typedef struct { Point center; int zoom; } Camera;
typedef struct { uint16_t x1,y1,x2,y2; uint8_t style,pad; } Segment;
typedef struct { uint16_t x,y; uint8_t style; char label[63]; } AreaMark;
typedef struct { uint32_t version,count,marks; Camera view; Bounds bounds; char name[96];
                 AreaMark names[AREA_MARKS]; } AreaHead;
typedef struct { AreaHead head; Segment items[AREA_SEGMENTS]; } Area;
typedef struct { char label[144]; Point point; } Place;
typedef struct { int count; Place hits[SEARCH_MAX]; } Places;
typedef struct { int count; double distance,seconds; Point points[ROUTE_POINTS]; } Route;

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
static int fits_area(Bounds b) {
    // At most about 7 km × 6 km at the equator; smaller at higher latitudes.
    return b.west>=0 && b.north>=0 && b.east<=1 && b.south<=1 &&
           b.east>b.west && b.south>b.north &&
           b.east-b.west<=MAP_W/4194304.0 && b.south-b.north<=MAP_H/4194304.0;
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
static unsigned short coor(double v,double lo,double hi) {
    return (unsigned short)lround(clampd((v-lo)/(hi-lo),0,1)*65535);
}
static Segment encode_segment(Bounds b,Point a,Point z,int style) {
    return (Segment){coor(a.x,b.west,b.east),coor(a.y,b.north,b.south),
                     coor(z.x,b.west,b.east),coor(z.y,b.north,b.south),style,0};
}
static Point decode_point(Bounds b,uint16_t x,uint16_t y) {
    return (Point){b.west+(b.east-b.west)*x/65535.,b.north+(b.south-b.north)*y/65535.};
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
static void draw_area(unsigned char *pixels,const Camera *c,const Area *a) {
    memset(pixels,241,MAP_W*MAP_H);
    Bounds b=a->head.bounds;
    Point tl=screen_point(c,(Point){b.west,b.north});
    Point br=screen_point(c,(Point){b.east,b.south});
    int x0=(int)clampd(floor(tl.x),0,MAP_W), x1=(int)clampd(ceil(br.x),0,MAP_W);
    int y0=(int)clampd(floor(tl.y),0,MAP_H), y1=(int)clampd(ceil(br.y),0,MAP_H);
    for(int y=y0;y<y1;y++)memset(pixels+y*MAP_W+x0,255,(size_t)(x1-x0));
    // Draw secondary paths first so major roads stay legible in grayscale.
    static const int grays[]={174,90,35};
    for(int pass=0;pass<3;pass++)for(uint32_t i=0;i<a->head.count;i++) {
        const Segment *s=&a->items[i];
        if(s->style!=pass)continue;
        segment(pixels,screen_point(c,decode_point(b,s->x1,s->y1)),
            screen_point(c,decode_point(b,s->x2,s->y2)),grays[pass],pass==2 && c->zoom>=15);
    }
}
#endif
