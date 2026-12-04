#include "../../lumen/system/refresh.h"
#include <assert.h>
#include <stdio.h>

enum {W=600,H=800,BAR=56};
static unsigned char before[W*H],after[W*H];

static RefreshPlan plan(int full) {return refresh_plan(before,after,W,H,BAR,1,full);}
static void clear_frames(void) {
    memset(before,255,sizeof(before));
    memset(after,255,sizeof(after));
}
#include "../../lumen/system/display_viewport.h"

static void test_display_viewports(void) {
    DisplayViewport view;
    assert(!display_viewport(&view,1440,1080));
    assert(!display_viewport(&view,1,800));
    assert(display_viewport(&view,600,800));
    assert(display_damage(&view,(LumenRect){19,37,30,29}).x==19);
    assert(display_viewport(&view,1080,1440));
    assert(view.box.x==0 && view.box.y==0 && view.box.w==1080 && view.box.h==1440);
    assert(display_viewport(&view,1072,1448));
    assert(view.box.x==0 && view.box.y==9 && view.box.w==1072 && view.box.h==1429);
    assert(display_viewport(&view,1920,2560));
    assert(display_viewport(&view,800,800));
    assert(view.box.x==100 && view.box.y==0);
    assert(display_axis(-1000,-1000,1000,800)==0);
    assert(display_axis(1000,-1000,1000,800)==799);
    assert(display_to_logical(0,100,600,600)==0);
    assert(display_to_logical(799,100,600,600)==599);
    assert(display_viewport(&view,1072,1448));
    for(int y=0;y<LUMEN_SURFACE_HEIGHT;y++) {
        LumenRect box=display_damage(&view,(LumenRect){0,y,LUMEN_SURFACE_WIDTH,1});
        for(int pixel=box.y;pixel<box.y+box.h;pixel++)
            assert(display_to_logical(pixel,view.box.y,view.box.h,LUMEN_SURFACE_HEIGHT)==y);
    }
    assert(!display_contains(&view,10,0));
    assert(display_contains(&view,0,view.box.y));
    assert(!display_contains(&view,0,view.box.y+view.box.h));
    uint32_t palette[256];
    assert(display_gray_palette(16,(DisplayChannel[]){{11,5},{5,6},{0,5},{0,0}},palette));
    assert(palette[0]==0 && palette[255]==0xffff && palette[128]==0x8410);
    assert(display_gray_palette(32,(DisplayChannel[]){{16,8},{8,8},{0,8},{24,8}},palette));
    assert(palette[0]==0xff000000 && palette[128]==0xff808080 && palette[255]==0xffffffff);
    assert(!display_gray_palette(16,(DisplayChannel[]){{10,5},{9,6},{0,5},{0,0}},palette));
    LumenRect relative=lumen_fraction_rect(50,100,950,900);
    assert(relative.x==30 && relative.y==80 && relative.w==540 && relative.h==640);
}
static void test_damage_bands(void) {
    enum { WIDTH=137, HEIGHT=91 };
    unsigned char a[WIDTH*HEIGHT],b[WIDTH*HEIGHT];
    uint32_t rng=711;
    memset(a,255,sizeof(a));
    for(int sample=0;sample<160;sample++) {
        memset(b,255,sizeof(b));
        RefreshBounds expect={WIDTH,HEIGHT,0,0};
        for(int i=0;i<sample%37;i++) {
            rng=rng*1664525u+1013904223u;
            unsigned offset=rng%sizeof(a);
            int x=offset%WIDTH,y=offset/WIDTH;
            b[offset]=(unsigned char)(rng%255);
            if(x<expect.left)expect.left=x;
            if(x>=expect.right)expect.right=x+1;
            if(y<expect.top)expect.top=y;
            if(y>=expect.bottom)expect.bottom=y+1;
        }
        RefreshBounds got=refresh_bounds(a,b,WIDTH,HEIGHT);
        assert(got.left==expect.left && got.right==expect.right);
        assert(got.top==expect.top && got.bottom==expect.bottom);
    }
}
static RefreshPlan theme_plan(int full,int dark) {
    return refresh_plan_mode(before,after,W,H,BAR,1,full,dark);
}
static void same_result(RefreshPlan a,RefreshPlan b) {
    assert(a.waveform==b.waveform);
    assert(a.area.left==b.area.left && a.area.top==b.area.top &&
           a.area.right==b.area.right && a.area.bottom==b.area.bottom);
}
static void test_dark_refresh(void) {
    memset(before,0,sizeof(before));memset(after,0,sizeof(after));
    same_result(theme_plan(0,1),plan(0));
    assert(theme_plan(0,1).waveform==REFRESH_NONE);
    assert(refresh_plan_mode(before,after,W,H,BAR,0,0,1).waveform==REFRESH_CLEAR);
    after[100*W+17]=255;
    assert(theme_plan(0,0).waveform==REFRESH_DU && theme_plan(0,1).waveform==REFRESH_GL16);
    same_result(theme_plan(0,0),plan(0));
    same_result(theme_plan(1,1),plan(1));

    /* A real inverted page change erases old light glyphs in a dark area. */
    memset(after,0,sizeof(after));
    for(int y=170;y<530;y+=18)for(int x=54;x<495;x+=10)
        for(int r=0;r<8;r++)for(int c=0;c<3;c++)
            before[(y+r)*W+x+c]=220;
    RefreshPlan light=theme_plan(0,0),dark=theme_plan(0,1);
    same_result(light,plan(0));
    assert(light.waveform==REFRESH_GL16 && dark.waveform==REFRESH_GC16);
    assert(dark.area.left==light.area.left && dark.area.right==light.area.right &&
           dark.area.top==light.area.top && dark.area.bottom==light.area.bottom);
    same_result(theme_plan(1,1),plan(1));
    /* Conversely, brightening dark content doesn't count as erasure. */
    memcpy(after,before,sizeof(after));memset(before,0,sizeof(before));
    assert(theme_plan(0,1).waveform==REFRESH_GL16);
    /* A sparse, wide region is not enough on its own. */
    memset(after,0,sizeof(after));before[0]=255;before[W*H-1]=255;
    assert(theme_plan(0,1).waveform==REFRESH_GL16);
}
int main(void) {
    test_display_viewports();
    test_damage_bands();
    test_dark_refresh();
    clear_frames();
    assert(plan(0).waveform==REFRESH_NONE && plan(1).waveform==REFRESH_GC16);
    assert(refresh_plan(before,after,W,H,BAR,0,0).waveform==REFRESH_CLEAR);
    after[100*W+17]=0;after[102*W+26]=0;
    RefreshPlan small=plan(0);
    assert(small.waveform==REFRESH_DU && small.area.left==16 && small.area.right==32);
    assert(small.area.top==100 && small.area.bottom==104);
    before[101*W+20]=after[101*W+20]=140;
    assert(plan(0).waveform==REFRESH_DU);
    after[101*W+20]=100;
    assert(plan(0).waveform==REFRESH_GL16);
    clear_frames();
    after[20*W+58]=0;
    RefreshPlan header=plan(0);
    assert(header.waveform==REFRESH_DU && header.area.left==56 && header.area.right==64);
    after[20*W+58]=160;
    header=plan(0);
    assert(header.area.top==0 && header.area.left==0 && header.area.right==W && header.area.bottom==BAR);
    clear_frames();
    after[0]=0;after[W*H-1]=0;
    assert(plan(0).waveform==REFRESH_GL16);
    clear_frames();
    for(int y=0;y<780;y+=24)for(int x=0;x<588;x+=12)
        for(int j=0;j<10;j++)for(int i=0;i<3;i++) {
            before[(y+j)*W+x+i]=0;
            after[(y+j+2)*W+x+i+3]=0;
        }
    assert(plan(0).waveform==REFRESH_GL16);
    clear_frames();
    /* Returning to Home adds an illustration and changes widely spaced labels,
       but removes very little ink from the old screen. */
    for(int y=65;y<415;y++)for(int x=0;x<W;x++)
        after[y*W+x]=(x+y)%7 ? 210 : 45;
    for(int x=0;x<W;x+=50)after[730*W+x]=0;
    before[10*W+60]=0;
    assert(plan(0).waveform!=REFRESH_CLEAR);
    clear_frames();
    memset(after,40,sizeof(after));
    assert(plan(0).waveform==REFRESH_GC16);
    memset(before,40,sizeof(before));memset(after,255,sizeof(after));
    assert(plan(0).waveform==REFRESH_CLEAR);
    for(int y=0;y<H;y++)for(int x=0;x<W;x++) {
        before[y*W+x]=x<W/2 ? 10 : 240;
        after[y*W+x]=x<W/2 ? 240 : 10;
    }
    assert(plan(0).waveform==REFRESH_CLEAR);
    puts("PASS shared refresh planner: sparse bounds, alignment, text motion and waveform selection.");
}
