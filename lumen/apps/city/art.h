#ifndef LUMEN_CITY_ART_H
#define LUMEN_CITY_ART_H

/* Map coordinates are shared with the app's semantic hit grid. No per-pixel
 * IPC: the district atlas costs one command per occupied plot, and terrain
 * and streets use a bounded number of native drawing primitives. */
static void city_art_line(int x,int y,int x2,int y2,int w,int gray) {
    ui_paint_line(x,y,x2,y2,w,gray);
}
static void city_art_box(int x,int y,int w,int h,int gray) {
    ui_paint_surface(x,y,w,h,0,gray,-1);
}
/* LAND / WATER / FLOODPLAIN / BROWNFIELD are stable parcel types. */
static void city_art_terrain(int x,int y,int ground,unsigned variant) {
    int a=(int)(variant%3),b=(int)((variant/3)%3);
    switch(ground) {
    case 1:
        city_art_box(x,y,CELL_W,CELL_H,214);
        city_art_line(x+6+4*a,y+12,x+20+4*a,y+12,1,118);
        city_art_line(x+27+4*b,y+31,x+44+4*b,y+31,1,118);
        city_art_line(x+34+2*a,y+33,x+42+2*a,y+33,1,250);
        break;
    case 2:
        city_art_box(x,y,CELL_W,CELL_H,239);
        city_art_line(x+8+3*a,y+32,x+11+3*a,y+28,1,129);
        city_art_line(x+12+3*a,y+32,x+15+3*a,y+29,1,129);
        city_art_line(x+38+2*b,y+9,x+42+2*b,y+9,1,174);
        break;
    case 3:
        city_art_box(x,y,CELL_W,CELL_H,228);
        for(int i=0;i<3;i++)city_art_line(x+7+4*a+5*i,y+31,x+10+4*a+5*i,y+27,1,142);
        city_art_line(x+34+3*b,y+12,x+40+3*b,y+9,1,167);
        break;
    default:
        /* Broad white land with occasional little survey-engraving marks. */
        if((variant*13u+11u)%5u>1) {
            city_art_line(x+12+2*a,y+24+4*b,x+16+2*a,y+23+4*b,1,181);
            city_art_line(x+39+2*b,y+10+3*a,x+43+2*b,y+9+3*a,1,194);
        } else if((variant*7u+19u)%3u==0) {
            city_art_line(x+30+3*b,y+20,x+33+3*b,y+16,1,172);
            city_art_line(x+33+3*b,y+20,x+36+3*b,y+18,1,172);
        }
        break;
    }
}
/* The square junction and its arms meet neighboring roads exactly at the
 * parcel edges. Inactive streets retain their geometry but are visibly pale. */
static void city_art_street_arms(int x,int y,unsigned mask,int margin,int ink) {
    int hx=CELL_W/2,hy=CELL_H/2,d=2*margin+1;
    if(mask&5) {
        int first=mask&1 ? 0 : hy-margin,last=mask&4 ? CELL_H : hy+margin+1;
        city_art_box(x+hx-margin,y+first,d,last-first,ink);
    }
    if(mask&10) {
        int first=mask&8 ? 0 : hx-margin,last=mask&2 ? CELL_W : hx+margin+1;
        city_art_box(x+first,y+hy-margin,last-first,d,ink);
    }
    if(!(mask&15))city_art_box(x+hx-margin,y+hy-margin,d,d,ink);
}
/* Narrow paved approaches meet at the same parcel-edge midpoint as the
 * access arm from the adjacent street. A parcel's foundation covers the
 * inside ends, leaving a continuous approach from the curb to the building. */
static void city_art_paths(int x,int y,unsigned mask,int xreach,int yreach) {
    int cx=x+CELL_W/2,cy=y+CELL_H/2;
    if(mask&1) {
        city_art_box(cx-3,y,7,yreach,166);
        city_art_box(cx-2,y,5,yreach,226);
    }
    if(mask&2) {
        city_art_box(x+CELL_W-xreach,cy-3,xreach,7,166);
        city_art_box(x+CELL_W-xreach,cy-2,xreach,5,226);
    }
    if(mask&4) {
        city_art_box(cx-3,y+CELL_H-yreach,7,yreach,166);
        city_art_box(cx-2,y+CELL_H-yreach,5,yreach,226);
    }
    if(mask&8) {
        city_art_box(x,cy-3,xreach,7,166);
        city_art_box(x,cy-2,xreach,5,226);
    }
}
static void city_art_street(int x,int y,unsigned mask,int active) {
    int cx=x+CELL_W/2,cy=y+CELL_H/2;
    city_art_paths(x,y,(mask>>4)&15,CELL_W/2,CELL_H/2);
    city_art_street_arms(x,y,mask,7,179);
    city_art_street_arms(x,y,mask,5,active ? 47 : 133);
    if(mask&1)city_art_line(cx,y+3,cx,y+8,1,239);
    if(mask&2)city_art_line(x+CELL_W-9,cy,x+CELL_W-4,cy,1,239);
    if(mask&4)city_art_line(cx,y+CELL_H-9,cx,y+CELL_H-4,1,239);
    if(mask&8)city_art_line(x+3,cy,x+8,cy,1,239);
    if((mask&15)==5)city_art_line(cx,cy-3,cx,cy+3,1,239);
    if((mask&15)==10)city_art_line(cx-3,cy,cx+3,cy,1,239);
    if(!mask)city_art_box(cx-1,cy-1,3,3,232);
}
/* Water stays exposed next to distinct bridge rails. Hatching reads as wood
 * and the avenue center line still aligns with roads on the two banks. */
static void city_art_bridge(int x,int y,unsigned mask) {
    int cx=x+CELL_W/2,cy=y+CELL_H/2;
    if(mask&5) {
        int first=mask&1 ? y : cy;
        int last=mask&4 ? y+CELL_H-1 : cy;
        city_art_line(cx-7,first,cx-7,last,2,35);
        city_art_line(cx+7,first,cx+7,last,2,35);
        city_art_line(cx-4,(first+last)/2,cx+4,(first+last)/2,1,141);
    }
    if(mask&10) {
        int first=mask&8 ? x : cx;
        int last=mask&2 ? x+CELL_W-1 : cx;
        city_art_line(first,cy-7,last,cy-7,2,35);
        city_art_line(first,cy+7,last,cy+7,2,35);
        city_art_line((first+last)/2,cy-4,(first+last)/2,cy+4,1,141);
    }
}
/* X: no route from the town gate. Lightning: road served, but no power.
 * The white-backed black marks stay unambiguous in every terrain and style. */
static void city_art_status(int x,int y,int active) {
    if(active==1)return;
    ui_paint_surface(x+3,y+3,13,13,0,255,1);
    if(active==2) {
        city_art_line(x+11,y+5,x+7,y+10,1,0);
        city_art_line(x+7,y+10,x+12,y+10,1,0);
        city_art_line(x+12,y+10,x+8,y+14,1,0);
    } else {
        city_art_line(x+6,y+6,x+12,y+12,1,0);
        city_art_line(x+12,y+6,x+6,y+12,1,0);
    }
}
/* Keep this type order, density and variant in sync with generate_art.py. */
static int city_art_family(int type) {
    switch(type) {
    case HOME:return 0;
    case SHOP:return 1;
    case PARK:return 2;
    case FACTORY:return 3;
    case POWER:return 4;
    case CLINIC:return 5;
    default:return -1;
    }
}
static void city_art_tile(int x,int y,int type,int level,int active,unsigned road_mask,unsigned variant) {
    if(type==ROAD)city_art_street(x,y,road_mask,active);
    else {
        int family=city_art_family(type);
        if(family<0)return;
        int density=level<1 ? 0 : level>3 ? 2 : level-1;
        int size=(CELL_W<CELL_H ? CELL_W : CELL_H)-2;
        if(size<1)return;
        city_art_paths(x,y,road_mask&15,CELL_W/2,CELL_H/2);
        lumen_sprite("assets/city-districts.pgm",x+(CELL_W-size)/2,y+(CELL_H-size)/2,
            size,6*family+2*density+(int)(variant&1u),2);
    }
    city_art_status(x,y,active);
}
/* Gate pylons sit beside the incoming street, without interrupting either lane. */
static void city_art_gate(int x,int y) {
    int cy=y+CELL_H/2;
    city_art_box(x+3,cy-14,4,8,90);
    city_art_box(x+3,cy+6,4,8,90);
    city_art_box(x+2,cy-15,6,2,27);
    city_art_box(x+2,cy+13,6,2,27);
    city_art_line(x+6,cy-16,x+14,cy-16,1,21);
    city_art_line(x+14,cy-16,x+12,cy-13,1,21);
    city_art_line(x+12,cy-13,x+6,cy-13,1,21);
}

#endif
