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
    assert(argc==3 && engine_init());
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

    engine_options(0,0,0,20,2);
    assert(engine_relayout(26,145,12,0)==0);
    TextRect custom_a=locate("First"),custom_b=locate("Second");
    assert(custom_a.x0>styled_a.x0+10 && custom_b.y0-custom_a.y0>plain_gap+8);
    static unsigned char first[READER_SAMPLE_W*READER_SAMPLE_H],second[sizeof(first)];
    assert(engine_reader_sample(lumen_reader_styles[1],0,1,first));
    assert(engine_reader_sample(lumen_reader_styles[5],0,1,second));
    unsigned ink1=0,ink2=0;
    for(size_t i=0;i<sizeof(first);i++){ink1+=first[i]<120;ink2+=second[i]<120;}
    assert(ink1>200 && ink2>200 && memcmp(first,second,sizeof(first)));
    assert(locate("First").x0==custom_a.x0);
    engine_book_default(1);
    assert(engine_relayout(34,190,30,0)==0);
    TextRect native_a=locate("First"),native_b=locate("Second");
    assert(native_a.x0!=custom_a.x0 && native_b.y0-native_a.y0<plain_gap);
    assert(engine_open(argv[2],16,120,0));
    assert(locate("First").x0==native_a.x0 && locate("Second").y0==native_b.y0);
    engine_book_default(0);
    assert(engine_relayout(26,145,12,0)==0 && locate("First").x0==custom_a.x0);
    engine_shutdown();
    puts("PASS Reader paragraph defaults, explicit publisher zero spacing and indentation, user overrides, isolated sample previews, and Book Default.");
}
