/* Central system icon library. All UI modules reference semantic IDs. */
#include "icon_ids.h"

/* One optical grid: 44 px tile, 3 px round-capped ink, soft 5 px corners. */
static void icon_box(int x, int y, int w, int h) {
    control_surface(x, y, w, h, 5, 0);
    control_surface(x + 3, y + 3, w - 6, h - 6, 3, 255);
}
static void icon_chevron(int cx, int cy, int direction) {
    stroke(cx - 4 * direction, cy - 9, cx + 5 * direction, cy, 3);
    stroke(cx + 5 * direction, cy, cx - 4 * direction, cy + 9, 3);
}
static void weather_cloud(int x,int y) {
    /* Make a single outlined silhouette from the lobes and rounded base. */
    disc(x+14,y+20,7,0);disc(x+23,y+17,10,0);disc(x+32,y+21,7,0);
    control_surface(x+5,y+18,34,13,7,0);
    disc(x+14,y+20,4,255);disc(x+23,y+17,7,255);disc(x+32,y+21,4,255);
    control_surface(x+8,y+21,28,7,4,255);
}
static void weather_sun(int cx,int cy,int small) {
    ring(cx,cy,small ? 5 : 8,3);
    const int ray[8][2]={{0,-1},{1,-1},{1,0},{1,1},{0,1},{-1,1},{-1,0},{-1,-1}};
    for(int i=0;i<8;i++) {
        int diag=i&1,inner=small ? (diag ? 6 : 8) : (diag ? 9 : 12);
        int outer=small ? (diag ? 8 : 11) : (diag ? 13 : 18);
        stroke(cx+ray[i][0]*inner,cy+ray[i][1]*inner,cx+ray[i][0]*outer,cy+ray[i][1]*outer,3);
    }
}
static void icon_native(int x, int y, int kind) {
    int c = x + 22, d = y + 22;
    switch (kind) {
    case IC_WEATHER_SUN: weather_sun(c,d,0);break;
    case IC_WEATHER_CLOUD: weather_cloud(x,y+3);break;
    case IC_WEATHER_PARTLY: weather_sun(x+14,y+13,1);weather_cloud(x+2,y+7);break;
    case IC_WEATHER_RAIN:
    case IC_WEATHER_SNOW:
    case IC_WEATHER_STORM:
    case IC_WEATHER_FOG:
        weather_cloud(x,y-3);
        if(kind==IC_WEATHER_FOG) {
            stroke(x+8,y+33,x+35,y+33,3);stroke(x+13,y+39,x+31,y+39,2);
        } else if(kind==IC_WEATHER_RAIN) {
            for(int i=0;i<3;i++)stroke(x+13+i*9,y+33,x+9+i*9,y+40,3);
        } else if(kind==IC_WEATHER_SNOW) {
            for(int i=0;i<3;i++) {
                int p=x+12+i*10;
                stroke(p,y+31,p,y+41,2);
                stroke(p-4,y+33,p+4,y+39,2);stroke(p-4,y+39,p+4,y+33,2);
            }
        } else {
            stroke(x+24,y+29,x+17,y+36,3);
            stroke(x+17,y+36,x+26,y+36,3);stroke(x+26,y+36,x+21,y+42,3);
        }
        break;
    case IC_BATTERY:
        /* Status-bar battery silhouette, scaled onto the 44 px icon grid. */
        control_surface(x+2,y+11,37,22,11,0);
        control_surface(x+5,y+14,31,16,8,255);
        control_surface(x+39,y+19,3,6,2,0);
        control_surface(x+7,y+16,27,12,6,0);
        rect(x+23,y+16,11,12,255);
        break;
    case IC_WEB:
        icon_box(x+4,y+7,36,30);
        stroke(x+6,y+17,x+37,y+17,2);
        control_surface(x+10,y+11,3,3,1,0);
        control_surface(x+16,y+11,3,3,1,0);
        stroke(x+18,y+28,x+25,y+28,2);
        stroke(x+23,y+24,x+27,y+28,2);
        stroke(x+27,y+28,x+23,y+32,2);
        break;
    case IC_REFRESH_SCREEN:
        icon_box(x+5,y+7,34,30);
        stroke(x+14,y+23,x+19,y+28,3);
        stroke(x+19,y+28,x+30,y+17,3);
        break;
    case IC_DICTIONARY:
        /* Two pages and distinct short definition lines. */
        outline_surface(x+5,y+9,34,26,4,0);
        stroke(c,y+10,c,y+34,3);
        stroke(x+11,y+17,x+17,y+17,3);stroke(x+11,y+24,x+17,y+24,3);
        stroke(x+27,y+17,x+33,y+17,3);stroke(x+27,y+24,x+31,y+24,3);
        break;
    case IC_CONTEXT:
        /* Text above and below the highlighted passage. */
        stroke(x+11,y+9,x+33,y+9,3);
        stroke(x+11,y+15,x+29,y+15,3);
        control_surface(x+7,y+20,30,9,2,0);
        stroke_color(x+12,y+24,x+32,y+24,2,255);
        stroke(x+11,y+35,x+33,y+35,3);
        break;
    case IC_COPY:
        /* Two pages and visible ink on the foreground page. */
        outline_surface(x+15,y+5,21,28,3,0);
        control_surface(x+7,y+12,23,28,3,255);
        outline_surface(x+7,y+12,23,28,3,0);
        stroke(x+12,y+23,x+24,y+23,3);
        stroke(x+12,y+29,x+21,y+29,3);
        break;
    case IC_PASTE:
        /* Clipboard clip and the downward insertion arrow. */
        outline_surface(x+9,y+8,26,31,4,0);
        control_surface(x+15,y+5,14,9,3,0);
        stroke(c,y+18,c,y+31,3);
        stroke(x+16,y+25,c,y+31,3);
        stroke(c,y+31,x+28,y+25,3);
        break;
    case IC_SPARKLE:
        /* A speech bubble makes Ask distinct from document actions. */
        outline_surface(x+6,y+7,32,24,5,0);
        stroke(x+14,y+30,x+14,y+37,3);
        stroke(x+14,y+37,x+22,y+30,3);
        disc(x+14,y+19,2,0);disc(c,y+19,2,0);disc(x+30,y+19,2,0);
        break;
    case IC_HIGHLIGHT:
        stroke(x+12,y+28,x+29,y+10,7);
        stroke(x+28,y+10,x+34,y+15,4);
        stroke(x+34,y+15,x+18,y+33,5);
        stroke(x+17,y+32,x+11,y+37,3);
        rect(x+7,y+39,30,3,0);
        break;
    case IC_AIRPLANE:
        stroke(c,y+7,c,y+37,3);
        stroke(c,y+14,x+7,y+26,3);stroke(c,y+14,x+37,y+26,3);
        stroke(c,y+30,x+15,y+36,2);stroke(c,y+30,x+29,y+36,2);
        break;
    case IC_MOON:
        /* A filled crescent: the intersecting discs meet at two tips. */
        disc(c,d,16,0);
        disc(c+9,d-7,14,255);
        break;
    case IC_BLUETOOTH:
        stroke(c,y+6,c,y+38,3);
        stroke(c,y+6,x+31,y+14,3);stroke(x+31,y+14,x+12,y+32,3);
        stroke(c,y+38,x+31,y+30,3);stroke(x+31,y+30,x+12,y+12,3);
        break;
    case IC_BRIGHTNESS:
        ring(c,d,8,2);
        for(int i=0;i<8;i++) {
            double a=i*3.14159265/4;
            aa_stroke(c+12*cos(a),d+12*sin(a),c+17*cos(a),d+17*sin(a),2);
        }
        break;
    case IC_DISH:
        /* Leaf silhouette with an open central vein. */
        for (int i=0;i<32;i++) {
            double t=i/31., u=(i+1)/31.;
            aa_stroke(x+9+27*t, y+34-28*t-10*sin(t*3.14159265),
                      x+9+27*u, y+34-28*u-10*sin(u*3.14159265),3);
            aa_stroke(x+9+27*t, y+34-28*t+10*sin(t*3.14159265),
                      x+9+27*u, y+34-28*u+10*sin(u*3.14159265),3);
        }
        stroke(x+6,y+38,x+31,y+12,3);
        stroke(x+18,y+25,x+18,y+17,2);
        stroke(x+23,y+20,x+30,y+20,2);
        break;
    case IC_FLAG_FILLED:
        stroke(x+12,y+39,x+12,y+5,3);
        if (kind == IC_FLAG_FILLED) control_surface(x+12,y+6,24,17,3,0);
        else outline_surface(x+12,y+8,22,15,3,0);
        break;
    case IC_HOME:
        /* Open doorway, thin roof and walls; same line weight as Settings. */
        stroke(x+5,y+22,c,y+7,3);
        stroke(c,y+7,x+39,y+22,3);
        stroke(x+9,y+19,x+9,y+36,3);
        stroke(x+35,y+19,x+35,y+36,3);
        stroke(x+9,y+36,c-4,y+36,3);
        stroke(c+4,y+36,x+35,y+36,3);
        stroke(c-4,y+36,c-4,y+26,3);
        stroke(c-4,y+26,c+4,y+26,3);
        stroke(c+4,y+26,c+4,y+36,3);
        break;
    case IC_PLUS:
        stroke(c, d - 12, c, d + 12, 3);
        stroke(c - 12, d, c + 12, d, 3);
        break;
    case IC_BACK:
        stroke(c - 12, d, c + 12, d, 3);
        stroke(c - 12, d, c - 2, d - 10, 3);
        stroke(c - 12, d, c - 2, d + 10, 3);
        break;
    case IC_PREV:
    case IC_NEXT:
        icon_chevron(c, d, kind == IC_NEXT ? 1 : -1);
        break;
    case IC_SEARCH:
        ring(c - 3, d - 3, 10, 3);
        stroke(c + 5, d + 5, c + 14, d + 14, 3);
        break;
    case IC_STORE:
        stroke(x + 5, y + 10, x + 10, y + 10, 3);
        stroke(x + 10, y + 10, x + 15, y + 30, 3);
        stroke(x + 13, y + 15, x + 38, y + 15, 3);
        stroke(x + 38, y + 15, x + 34, y + 27, 3);
        stroke(x + 34, y + 27, x + 15, y + 27, 3);
        disc(x + 18, y + 36, 3, 0);
        disc(x + 32, y + 36, 3, 0);
        break;
    case IC_SETTINGS:
        for (int i = 0; i < 3; i++) {
            int yy = y + 10 + i * 12, xx = x + (i == 1 ? 27 : 16);
            stroke(x + 6, yy, x + 38, yy, 3);
            disc(xx, yy, 5, 255);
            ring(xx, yy, 4, 3);
        }
        break;
    case IC_CONNECT:
        icon_box(x + 10, y + 4, 24, 36);
        stroke(x + 17, y + 10, x + 27, y + 10, 3);
        disc(c, y + 33, 2, 0);
        break;
    case IC_POWER:
    case IC_SHUTDOWN:
        aa_arc(c, d + 2, 14, 310, 360, 3);
        aa_arc(c, d + 2, 14, 0, 230, 3);
        stroke(c, y + 5, c, y + 22, 3);
        break;
    case IC_BOOK:
        control_surface(x + 5, y + 6, 34, 33, 5, 0);
        control_surface(x + 8, y + 9, 28, 26, 3, 255);
        stroke(c, y + 9, c, y + 35, 3);
        stroke(x + 12, y + 14, x + 17, y + 14, 2);
        stroke(x + 27, y + 14, x + 32, y + 14, 2);
        break;
    case IC_TYPE:
        stroke(x + 7, y + 33, x + 16, y + 10, 3);
        stroke(x + 16, y + 10, x + 25, y + 33, 3);
        stroke(x + 11, y + 25, x + 21, y + 25, 3);
        ring(x + 33, y + 28, 5, 3);
        stroke(x + 38, y + 23, x + 38, y + 33, 3);
        break;
    case IC_CHAT:
        outline_surface(x + 6, y + 7, 32, 24, 8, 0);
        stroke(x + 11, y + 29, x + 11, y + 36, 2);
        stroke(x + 11, y + 36, x + 19, y + 30, 2);
        stroke(x + 14, y + 16, x + 29, y + 16, 2);
        stroke(x + 14, y + 22, x + 25, y + 22, 2);
        break;
    case IC_SEND:
        stroke(x + 6, y + 10, x + 37, y + 21, 3);
        stroke(x + 37, y + 21, x + 6, y + 34, 3);
        stroke(x + 6, y + 34, x + 13, y + 22, 3);
        stroke(x + 13, y + 22, x + 6, y + 10, 3);
        stroke(x + 13, y + 22, x + 29, y + 21, 2);
        break;
    case IC_CONTENTS:
    case IC_DEVICES:
        for (int i = 0; i < 3; i++) {
            int yy = y + 11 + i * 11;
            if (kind == IC_CONTENTS)
                disc(x + 8, yy, 2, 0);
            else {
                stroke(x + 5, yy, x + 8, yy + 3, 2);
                stroke(x + 8, yy + 3, x + 13, yy - 4, 2);
            }
            stroke(x + 20, yy, x + 37, yy, 3);
        }
        break;
    case IC_MORE:
        for (int i = -1; i <= 1; i++)
            disc(c + i * 10, d, 2, 0);
        break;
    case IC_MORE_VERTICAL:
        for (int i=-1;i<=1;i++)disc(c,d+i*10,2,0);
        break;
    case IC_WIFI:
        for(int radius=8;radius<=24;radius+=8)aa_arc(c,d+12,radius,217,323,3);
        disc(c,d+12,3,0);
        break;
    case IC_BOOKMARK:
        stroke(c-10,d-13,c+10,d-13,2);
        stroke(c-10,d-13,c-10,d+14,2);
        stroke(c+10,d-13,c+10,d+14,2);
        stroke(c-10,d+14,c,d+7,2);
        stroke(c,d+7,c+10,d+14,2);
        break;
    case IC_GRID:
        for (int i = 0; i < 9; i++)
            disc(x + 11 + i % 3 * 11, y + 11 + i / 3 * 11, 3, 0);
        break;
    case IC_DELETE:
        stroke(x + 5, d, x + 15, y + 10, 3);
        stroke(x + 15, y + 10, x + 38, y + 10, 3);
        stroke(x + 38, y + 10, x + 38, y + 34, 3);
        stroke(x + 38, y + 34, x + 15, y + 34, 3);
        stroke(x + 15, y + 34, x + 5, d, 3);
        stroke(x + 23, y + 17, x + 31, y + 27, 3);
        stroke(x + 31, y + 17, x + 23, y + 27, 3);
        break;
    case IC_DONE:
        stroke(x + 9, y + 23, x + 18, y + 31, 3);
        stroke(x + 18, y + 31, x + 36, y + 12, 3);
        break;
    case IC_SPACE:
        stroke(x + 7, y + 19, x + 7, y + 28, 3);
        stroke(x + 7, y + 28, x + 37, y + 28, 3);
        stroke(x + 37, y + 28, x + 37, y + 19, 3);
        break;
    case IC_SHIFT:
    case IC_UP:
    case IC_DOWN: {
        int s = kind == IC_DOWN ? 1 : -1;
        stroke(c, d - s * 12, c, d + s * 12, 3);
        stroke(c, d + s * 12, c - 10, d + s * 2, 3);
        stroke(c, d + s * 12, c + 10, d + s * 2, 3);
        if (kind == IC_SHIFT)
            stroke(x + 13, y + 39, x + 31, y + 39, 3);
        break;
    }
    case IC_TRASH:
        stroke(x + 7, y + 11, x + 37, y + 11, 3);
        stroke(x + 17, y + 6, x + 27, y + 6, 3);
        icon_box(x + 11, y + 11, 22, 28);
        stroke(x + 18, y + 19, x + 18, y + 31, 2);
        stroke(x + 26, y + 19, x + 26, y + 31, 2);
        break;
    case IC_ROTATE:
    case IC_ROTATE_PHOTO:
    case IC_RESTART:
    case IC_REBOOT:
    case IC_UNDO:
        if (kind == IC_UNDO || kind == IC_HISTORY) {
            aa_arc(c, d, 14, 210, 360, 3);
            aa_arc(c, d, 14, 0, 160, 3);
            stroke(x + 9, y + 8, x + 9, y + 19, 3);
            stroke(x + 9, y + 19, x + 20, y + 19, 3);
        } else {
            aa_arc(c, d, 14, 45, 315, 3);
            stroke(x + 32, y + 12, x + 35, y + 15, 3);
            stroke(x + 35, y + 5, x + 35, y + 15, 3);
            stroke(x + 25, y + 15, x + 35, y + 15, 3);
        }
        if (kind == IC_HISTORY) {
            stroke(c, d, c, y + 14, 3);
            stroke(c, d, x + 28, y + 26, 3);
        }
        break;
    case IC_HISTORY:
        aa_arc(c+2,d+1,14,215,360,3);
        aa_arc(c+2,d+1,14,0,175,3);
        stroke(x+7,y+9,x+7,y+20,3);
        stroke(x+7,y+20,x+17,y+20,3);
        stroke(c+2,d+1,c+2,d-7,3);
        stroke(c+2,d+1,c+9,d+5,3);
        break;
    case IC_FLAG:
        stroke(x + 12, y + 5, x + 12, y + 39, 3);
        outline_surface(x + 12, y + 6, 24, 17, 3, 0);
        break;
    case IC_CLOSE:
        stroke(x + 12, y + 12, x + 32, y + 32, 3);
        stroke(x + 32, y + 12, x + 12, y + 32, 3);
        break;
    case IC_CLOCK:
        ring(c, d, 15, 3);
        stroke(c, d, c, y + 12, 3);
        stroke(c, d, x + 30, y + 26, 3);
        break;
    case IC_ENTER:
        stroke(x + 35, y + 10, x + 35, y + 27, 3);
        stroke(x + 35, y + 27, x + 9, y + 27, 3);
        stroke(x + 9, y + 27, x + 18, y + 18, 3);
        stroke(x + 9, y + 27, x + 18, y + 36, 3);
        break;
    case IC_GRAPH:
        stroke(x + 7, y + 6, x + 7, y + 37, 3);
        stroke(x + 7, y + 37, x + 38, y + 37, 3);
        stroke(x + 11, y + 29, x + 20, y + 15, 3);
        stroke(x + 20, y + 15, x + 29, y + 24, 3);
        stroke(x + 29, y + 24, x + 38, y + 9, 3);
        break;
    case IC_FOLDER:
    case IC_FOLDER_PLUS:
        control_surface(x + 5, y + 12, 34, 25, 5, 0);
        control_surface(x + 5, y + 7, 17, 15, 4, 0);
        control_surface(x + 8, y + 15, 28, 19, 3, 255);
        if (kind == IC_FOLDER_PLUS) {
            disc(x + 34, y + 33, 10, 255);
            disc(x + 34, y + 33, 8, 0);
            rect(x + 33, y + 28, 2, 11, 255);
            rect(x + 29, y + 32, 10, 2, 255);
        }
        break;
    case IC_PIN:
        stroke(c-9, y+12, c+9, y+12, 3);
        stroke(c-5, y+12, c-5, y+24, 3);
        stroke(c+5, y+12, c+5, y+24, 3);
        stroke(c-10, y+25, c+10, y+25, 3);
        stroke(c, y+26, c, y+38, 3);
        break;
    case IC_PERCENT:
        ring(c-7, d-8, 4, 2);
        ring(c+7, d+8, 4, 2);
        stroke(c-10, d+13, c+10, d-13, 3);
        break;
    case IC_DIGITAL:
        icon_box(x+4, y+11, 36, 22);
        stroke(c-7,d-4,c-7,d+4,3);
        stroke(c+7,d-4,c+7,d+4,3);
        disc(c,d-3,2,0); disc(c,d+3,2,0);
        break;
    case IC_GLOBE:
        ring(c,d,15,3);
        stroke(c-14,d,c+14,d,2);
        stroke(c,d-14,c,d+14,2);
        break;
    case IC_ALIGN:
        for(int i=0;i<4;i++)
            stroke(x+8,y+10+8*i,x+(i%2?27:36),y+10+8*i,3);
        break;
    case IC_BARS:
        for(int i=0;i<3;i++)
            stroke(x+11+11*i,y+32,x+11+11*i,y+24-i*7,5);
        break;
    case IC_NOTE:
    case IC_NOTE_PLUS:
        icon_box(x + 9, y + 4, 27, 37);
        for (int i = 0; i < 3; i++)
            stroke(x + 15, y + 15 + i * 7, x + 29 - (i == 2 ? 5 : 0), y + 15 + i * 7, 2);
        if (kind == IC_NOTE_PLUS) {
            disc(x + 34, y + 33, 10, 255);
            disc(x + 34, y + 33, 8, 0);
            rect(x + 33, y + 28, 2, 11, 255);
            rect(x + 29, y + 32, 10, 2, 255);
        }
        break;
    case IC_MOVE:
        icon_native(x, y, IC_FOLDER);
        stroke(x + 18, y + 25, x + 29, y + 25, 3);
        stroke(x + 29, y + 25, x + 24, y + 20, 3);
        stroke(x + 29, y + 25, x + 24, y + 30, 3);
        break;
    case IC_MARKDOWN:
        icon_box(x + 3, y + 9, 38, 27);
        stroke(x + 10, y + 28, x + 10, y + 17, 3);
        stroke(x + 10, y + 17, x + 16, y + 23, 3);
        stroke(x + 16, y + 23, x + 22, y + 17, 3);
        stroke(x + 22, y + 17, x + 22, y + 28, 3);
        stroke(x + 32, y + 17, x + 32, y + 28, 3);
        stroke(x + 28, y + 24, x + 32, y + 28, 3);
        stroke(x + 32, y + 28, x + 36, y + 24, 3);
        break;
    case IC_FULLSCREEN:
    case IC_FIT:
        for(int i=0;i<4;i++) {
            int xx=x+(i%2 ? 34 : 10),yy=y+(i/2 ? 34 : 10);
            int sx=i%2 ? -1 : 1,sy=i/2 ? -1 : 1;
            aa_stroke(xx,yy,xx+sx*7,yy,4);
            aa_stroke(xx,yy,xx,yy+sy*7,4);
        }
        break;
    case IC_EDIT:
        stroke(x + 12, y + 29, x + 29, y + 12, 5);
        stroke(x + 29, y + 12, x + 33, y + 16, 5);
        stroke(x + 33, y + 16, x + 16, y + 33, 5);
        stroke(x + 12, y + 29, x + 10, y + 36, 3);
        stroke(x + 10, y + 36, x + 16, y + 33, 3);
        break;
    case IC_LOCK:
        aa_arc(c, y + 19, 9, 180, 360, 3);
        icon_box(x + 8, y + 19, 28, 21);
        disc(c, y + 28, 2, 0);
        stroke(c, y + 28, c, y + 33, 2);
        break;
    case IC_TODAY:
        icon_box(x + 6, y + 9, 32, 30);
        stroke(x + 6, y + 18, x + 38, y + 18, 3);
        stroke(x + 14, y + 5, x + 14, y + 13, 3);
        stroke(x + 30, y + 5, x + 30, y + 13, 3);
        disc(c, y + 28, 4, 0);
        break;
    }
}
/* Canonical masks are cached once; compact actions retain 44px touch targets. */
static void icon_sized_tone(int x, int y, int kind, int size, int tone) {
    static unsigned char tiles[IC_LAST + 1][48 * 48], ready[IC_LAST + 1];
    if (kind < 0 || kind > IC_LAST) return;
    int profile = rounding_profile() + 1;
    if (ready[kind] != profile) {
        unsigned char saved[48 * 48];
        int offset = ui_y_offset;
        ui_y_offset = 0;
        for (int j=0;j<48;j++) {
            memcpy(saved+j*48,ui_pixels+j*WIDTH,48);
            memset(ui_pixels+j*WIDTH,255,48);
        }
        icon_native(2,2,kind);
        for (int j=0;j<48;j++) {
            memcpy(tiles[kind]+j*48,ui_pixels+j*WIDTH,48);
            memcpy(ui_pixels+j*WIDTH,saved+j*48,48);
        }
        ui_y_offset = offset;
        ready[kind]=profile;
    }
    for (int j=0;j<size;j++) for (int i=0;i<size;i++) {
        int u=i*48/size,v=j*48/size,u1=(i+1)*48/size,v1=(j+1)*48/size;
        int sum=0,n=0;
        for(int yy=v;yy<v1;yy++) for(int xx=u;xx<u1;xx++){sum+=tiles[kind][yy*48+xx];n++;}
        blend_pixel(x+i,y+j,(255-sum/(float)n)/255.f,tone);
    }
}
static void icon_sized(int x,int y,int kind,int size) {
    icon_sized_tone(x,y,kind,size,0);
}
static void icon(int x,int y,int kind) { icon_sized(x+4,y+4,kind,36); }
static void icon_button(int x, int y, int kind) {
    region(x, y, 44, 44);
    widget_shape(x,y,44,44,RADIUS_MEDIUM,3,0);
    icon(x, y, kind);
}
