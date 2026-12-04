#include "../../lumen/system/book_details.h"
#include <assert.h>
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
    puts("PASS optional embedded EPUB and PDF metadata, plus missing and oversized fields.");
}
