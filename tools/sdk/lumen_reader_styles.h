#ifndef LUMEN_READER_STYLES_H
#define LUMEN_READER_STYLES_H

/* Stable app/service order, including the three per-user reading controls. */
enum { READER_STYLE_FIELDS=11, READER_STYLE_CUSTOM=-1, READER_STYLE_BOOK=0, READER_STYLE_COUNT=6,
       /* Serialized Auto must remain 25; 0–24 are legacy explicit pixels. */
       READER_PARAGRAPH_SMALL=24, READER_PARAGRAPH_AUTO=25,
       READER_PARAGRAPH_MEDIUM=36, READER_PARAGRAPH_LARGE=48,
       READER_BALANCED_SPACING=READER_PARAGRAPH_SMALL, READER_BALANCED_INDENT=1,
       READER_TAP_EQUAL=2, READER_TAP_EDGE=3, READER_TAP_LEFT_HAND=4,
       READER_TAP_COUNT=5 };
enum { READER_ZONE_TOP=78, READER_ZONE_BOTTOM=722, READER_MAP_W=132, READER_MAP_H=176,
       READER_PREVIOUS=-1, READER_TOOLS=0, READER_NEXT=1 };
typedef struct { int left,right,mirrored; } ReaderTapLayout;
static inline ReaderTapLayout reader_tap_layout(int mode) {
    switch(mode) {
    case 1:return (ReaderTapLayout){80,80,0};
    case READER_TAP_EQUAL:return (ReaderTapLayout){200,400,0};
    case READER_TAP_EDGE:return (ReaderTapLayout){120,480,0};
    case READER_TAP_LEFT_HAND:return (ReaderTapLayout){520,520,1};
    default:return (ReaderTapLayout){200,200,0};
    }
}
static inline int reader_tap_zone(ReaderTapLayout layout,int x,int y,int width,int height) {
    if(y<height*READER_ZONE_TOP/800 || y>=height*READER_ZONE_BOTTOM/800)return READER_TOOLS;
    if(x<width*layout.left/600)return layout.mirrored ? READER_NEXT : READER_PREVIOUS;
    if(x>=width*layout.right/600)return layout.mirrored ? READER_PREVIOUS : READER_NEXT;
    return READER_TOOLS;
}
/* Preview at 48% of the physical 600 × 800 display, including its gutters. */
enum { READER_SAMPLE_W=288, READER_SAMPLE_H=384, READER_SAMPLE_Y=280, READER_MAP_Y=246 };
/* Concept device proportions per 600 px of screen width. */
enum { READER_CASE_SIDE=38, READER_CASE_CHIN=138, READER_CASE_SCREEN_RADIUS=19 };
enum { READER_BODY_W=544, READER_BODY_X=28, READER_BODY_Y=12, READER_BODY_MAX_H=776,
       READER_FOOTER_EMPTY=0, READER_FOOTER_BAR_ONLY=12, READER_FOOTER_LINE=44, READER_FOOTER_FULL=56 };
enum { FOOTER_PAGES,FOOTER_BAR,FOOTER_PERCENT,FOOTER_CHAPTER,FOOTER_BOOK,FOOTER_ARROWS,FOOTER_CLOCK,
       FOOTER_COUNT };
static inline int reader_footer_reserve_valid(int h) {
    return h==READER_FOOTER_EMPTY || h==READER_FOOTER_BAR_ONLY ||
           h==READER_FOOTER_LINE || h==READER_FOOTER_FULL;
}
static inline int reader_footer_reserve(int flags) {
    int metrics=flags&((1<<FOOTER_PAGES)|(1<<FOOTER_PERCENT)|(1<<FOOTER_CLOCK));
    int times=flags&((1<<FOOTER_CHAPTER)|(1<<FOOTER_BOOK));
    if((metrics && times) || (flags&(1<<FOOTER_ARROWS)))return READER_FOOTER_FULL;
    if(metrics || times)return READER_FOOTER_LINE;
    return (flags&(1<<FOOTER_BAR)) ? READER_FOOTER_BAR_ONLY : READER_FOOTER_EMPTY;
}
static inline int reader_body_size(int reserve) {
    return 800-READER_BODY_Y-(reserve+4>12 ? reserve+4 : 12);
}
enum { READER_FONT_SIZE_COUNT=7 };
static const int lumen_reader_font_sizes[READER_FONT_SIZE_COUNT]={16,18,20,23,26,30,34};

static const int lumen_reader_styles[READER_STYLE_COUNT][READER_STYLE_FIELDS]={
    /* Typeface, size, leading, margins, align, paragraph, tracking, swipe, tap, progress, indent */
    {0,26,145,12,0,READER_PARAGRAPH_AUTO,0,1,0,0,0}, /* Book Default (layout ignores these) */
    {0,26,145,12,0,READER_BALANCED_SPACING,0,1,0,0,READER_BALANCED_INDENT}, /* Balanced */
    {0,23,145,12,1,READER_PARAGRAPH_SMALL,0,1,0,0,1},                    /* Classic */
    {1,26,170,12,0,READER_PARAGRAPH_MEDIUM,0,1,0,0,0},                    /* Modern */
    {0,20,120, 6,1,READER_PARAGRAPH_SMALL,0,1,0,0,1},                    /* Compact */
    {1,34,170,24,0,READER_PARAGRAPH_LARGE,4,1,1,0,0}                     /* Large & airy */
};
static inline int lumen_reader_paragraph_valid(int pixels) {
    return (pixels>=0 && pixels<=READER_PARAGRAPH_AUTO) ||
           pixels==READER_PARAGRAPH_MEDIUM || pixels==READER_PARAGRAPH_LARGE;
}
static inline int lumen_reader_paragraph_normalize(int pixels) {
    return pixels>0 && pixels<READER_PARAGRAPH_SMALL ? READER_PARAGRAPH_SMALL : pixels;
}
static inline int lumen_reader_setting_valid(int id,int value) {
    static const int min[]={0,16,110,0,0,0,0,0,0,0,0};
    static const int max[]={4,34,190,30,1,READER_PARAGRAPH_LARGE,20,1,READER_TAP_COUNT-1,7,2};
    if(id==5)return lumen_reader_paragraph_valid(value);
    return id>=0 && id<READER_STYLE_FIELDS && value>=min[id] && value<=max[id];
}
static inline int lumen_reader_style_valid(const int values[READER_STYLE_FIELDS]) {
    for(int i=0;i<READER_STYLE_FIELDS;i++)if(!lumen_reader_setting_valid(i,values[i]))return 0;
    return 1;
}
#endif
