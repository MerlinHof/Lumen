#include "../../lumen/system/book_details.h"
#include "../../lumen/system/engine.h"
#include <assert.h>
#include <unistd.h>
#include <stdio.h>
#include <string.h>
int main(int argc,char **argv) {
    assert(argc==5);
    BookDetails d;
    engine_book_details(argv[1],1,&d);
    assert(!strcmp(d.summary,"Eine Reise über das Meer. Bücher & Karten."));
    assert(!strcmp(d.language,"de-DE") && !strcmp(d.publisher,"Testverlag"));
    assert(!strcmp(d.published,"2025-02-25") && !strcmp(d.subjects,"Reise / Fiktion"));
    engine_book_details(argv[2],1,&d);
    assert(!*d.summary && !*d.language && !*d.subjects);
    engine_book_details(argv[3],1,&d);
    assert(!*d.summary && !*d.language);
    engine_book_details(argv[4],0,&d);
    assert(!*d.summary && !strcmp(d.subjects,"An embedded PDF subject"));
    assert(engine_init());
    char cover[2048];
    assert(snprintf(cover,sizeof(cover),"%s.pgm",argv[4])<(int)sizeof(cover));
    assert(engine_cover_native(argv[4],cover));
    FILE *image=fopen(cover,"rb");
    int w,h,max;
    char magic[3];
    assert(image && fscanf(image,"%2s %d %d %d",magic,&w,&h,&max)==4);
    assert(!strcmp(magic,"P5") && w==360 && h==360 && max==255);
    assert(fclose(image)==0 && unlink(cover)==0);
    engine_shutdown();
    puts("PASS square native PDF cover and optional embedded EPUB and PDF metadata, plus missing and oversized fields.");
}
