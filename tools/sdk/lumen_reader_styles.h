#ifndef LUMEN_READER_STYLES_H
#define LUMEN_READER_STYLES_H

/* Stable app/service order, including the three per-user reading controls. */
enum { READER_STYLE_FIELDS=11, READER_STYLE_CUSTOM=-1, READER_STYLE_BOOK=0, READER_STYLE_COUNT=6,
       READER_PARAGRAPH_AUTO=25 };
static const int lumen_reader_styles[READER_STYLE_COUNT][READER_STYLE_FIELDS]={
    /* Typeface, size, leading, margins, align, paragraph, tracking, swipe, tap, progress, indent */
    {0,26,145,12,0,READER_PARAGRAPH_AUTO,0,1,0,0,0}, /* Book Default (layout ignores these) */
    {0,26,145,12,0,READER_PARAGRAPH_AUTO,0,1,0,0,0}, /* Balanced */
    {0,24,145,12,1, 4,0,1,0,0,1},                    /* Classic */
    {1,25,170,12,0,16,0,1,0,0,0},                    /* Modern */
    {0,20,120, 6,1, 4,0,1,0,0,1},                    /* Compact */
    {1,32,170,24,0,18,4,1,1,0,0}                     /* Large & airy */
};
static inline int lumen_reader_setting_valid(int id,int value) {
    static const int min[]={0,16,110,0,0,0,0,0,0,0,0};
    static const int max[]={4,34,190,30,1,READER_PARAGRAPH_AUTO,20,1,1,7,2};
    return id>=0 && id<READER_STYLE_FIELDS && value>=min[id] && value<=max[id];
}
static inline int lumen_reader_style_valid(const int values[READER_STYLE_FIELDS]) {
    for(int i=0;i<READER_STYLE_FIELDS;i++)if(!lumen_reader_setting_valid(i,values[i]))return 0;
    return 1;
}
#endif
