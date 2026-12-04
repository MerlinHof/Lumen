#include "../../lumen/system/engine.h"
#include "../../lumen/system/preferences.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static TextRect locate(const char *text) {
    TextSelection hit;
    assert(engine_find_text(0,text,544,728,1,0,0,&hit) && hit.count==1);
    return hit.rects[0];
}

int main(int argc,char **argv) {
    assert(argc==4 && engine_init());
    engine_options(0,0,0,READER_PARAGRAPH_AUTO,0);
    assert(engine_open(argv[1],26,145,12));
    TextRect plain_a=locate("First"),plain_b=locate("Second");
    assert(plain_a.x0==plain_b.x0);
    float plain_gap=plain_b.y0-plain_a.y0;

    /* A bare external p selector must beat the fallback, even when it sets 0. */
    assert(engine_open(argv[2],26,145,12));
    TextRect styled_a=locate("First"),styled_b=locate("Second");
    assert(styled_a.x0>plain_a.x0+15 && styled_b.x0==styled_a.x0);
    assert(styled_b.y0-styled_a.y0 < plain_gap-5);

    for(int i=1;i<READER_STYLE_COUNT;i++) {
        const int *v=lumen_reader_styles[i];
        assert(v[5]==READER_PARAGRAPH_SMALL || v[5]==READER_PARAGRAPH_MEDIUM ||
               v[5]==READER_PARAGRAPH_LARGE);
        int named=0;
        for(int size=0;size<READER_FONT_SIZE_COUNT;size++)
            named|=lumen_reader_font_sizes[size]==v[1];
        assert(named);
    }
    engine_options(0,0,0,READER_BALANCED_SPACING,0);
    assert(engine_relayout(26,145,12,0)==0);
    TextRect balanced_a=locate("First"),balanced_b=locate("Second");
    assert(balanced_b.y0-balanced_a.y0>styled_b.y0-styled_a.y0+5);
    float gap_before=0;
    const int choices[]={0,READER_PARAGRAPH_SMALL,READER_PARAGRAPH_MEDIUM,READER_PARAGRAPH_LARGE};
    for(size_t i=0;i<sizeof(choices)/sizeof(choices[0]);i++) {
        engine_options(0,0,0,choices[i],0);
        assert(engine_relayout(26,145,12,0)==0);
        float gap=locate("Second").y0-locate("First").y0;
        if(i)assert(gap>gap_before+9);
        gap_before=gap;
    }
    engine_options(0,0,0,8,2); /* legacy explicit positive values get the 24 px minimum */
    assert(engine_relayout(26,145,12,0)==0);
    TextRect custom_a=locate("First"),custom_b=locate("Second");
    assert(custom_a.x0>styled_a.x0+10 && custom_b.y0-custom_a.y0>plain_gap+8);
    static unsigned char first[READER_SAMPLE_W*READER_SAMPLE_H],second[sizeof(first)];
    assert(engine_reader_sample(lumen_reader_styles[1],0,first));
    assert(engine_reader_sample(lumen_reader_styles[5],0,second));
    unsigned ink1=0,ink2=0;
    for(size_t i=0;i<sizeof(first);i++){ink1+=first[i]<120;ink2+=second[i]<120;}
    assert(ink1>200 && ink2>200 && memcmp(first,second,sizeof(first)));
    /* Sample is a full page, with ink in the heading, paragraphs and lower
       half, while the actual Reader gutters remain entirely blank. */
    int ink_top=0,ink_lower=0;
    for(int y=0;y<READER_SAMPLE_H;y++)for(int x=0;x<READER_SAMPLE_W;x++) {
        if(first[y*READER_SAMPLE_W+x]>=120)continue;
        assert(x>=13 && x<READER_SAMPLE_W-13 && y>=5 && y<READER_SAMPLE_H-27);
        ink_top+=y<70;ink_lower+=y>=READER_SAMPLE_H/2;
    }
    assert(ink_top>100 && ink_lower>200);

    assert(locate("First").x0==custom_a.x0);
    engine_book_default(1);
    assert(engine_relayout(34,190,30,0)==0);
    TextRect native_a=locate("First"),native_b=locate("Second");
    assert(native_a.x0!=custom_a.x0 && native_b.y0-native_a.y0<plain_gap);
    assert(engine_open(argv[2],16,120,0));
    assert(locate("First").x0==native_a.x0 && locate("Second").y0==native_b.y0);
    engine_book_default(0);
    assert(engine_relayout(26,145,12,0)==0 && locate("First").x0==custom_a.x0);
    engine_options(0,0,0,0,0);
    int line=reader_body_size(READER_FOOTER_LINE),bar=reader_body_size(READER_FOOTER_BAR_ONLY);
    assert(engine_open_viewport(argv[3],26,145,12,line));
    assert(engine_viewport_height()==line && engine_count()>3);
    int old_words=engine_page_words(0);
    ReaderPosition footer_anchor;
    assert(engine_position(2,&footer_anchor) && *footer_anchor.quote);
    int restored=engine_relayout_viewport(26,145,12,2,bar);
    assert(engine_viewport_height()==bar && bar>line && engine_page_words(0)>old_words);
    assert(restored==engine_restore(&footer_anchor));
    for(int i=1;i<=2;i++) {
        const int *v=lumen_reader_styles[i];
        assert(v[10]==1);
        engine_options(v[0],v[4],v[6],v[5],0);
        assert(engine_open(argv[1],v[1],v[2],v[3]));
        float x_without_indent=locate("First").x0;
        engine_options(v[0],v[4],v[6],v[5],v[10]);
        assert(engine_relayout(v[1],v[2],v[3],0)==0);
        assert(locate("First").x0>x_without_indent+v[1]*.8f);
    }
    engine_shutdown();
    puts("PASS Balanced and Classic render a 1 em first-line indent.");

    puts("PASS Reader dynamic footer grows a real EPUB/HTML viewport, fits more words, and remaps its text anchor.");
    puts("PASS Reader paragraph defaults, explicit publisher zero spacing and indentation, user overrides, isolated sample previews, and Book Default.");
}
