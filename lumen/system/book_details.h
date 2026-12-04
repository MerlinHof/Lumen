#ifndef LUMEN_BOOK_DETAILS_H
#define LUMEN_BOOK_DETAILS_H
typedef struct {
    char summary[2048],language[48],publisher[192],published[64],subjects[256];
} BookDetails;
void engine_book_details(const char *path,int epub,BookDetails *details);
#endif
