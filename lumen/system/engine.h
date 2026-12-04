#ifndef LUMEN_ENGINE_H
#define LUMEN_ENGINE_H
#include <stddef.h>
#include <stdint.h>
#include "../../tools/sdk/lumen_reader_styles.h"
typedef struct {
    char title[256];
    int page, depth;
} Chapter;
int engine_init(void);
int engine_document_pdf(const char *html, const char *overlays, const char *output);
int engine_metadata(const char *path, char *title, size_t nt, char *author, size_t na);
int engine_open(const char *path, int size, int leading, int margin);
int engine_open_viewport(const char *path,int size,int leading,int margin,int height);
int engine_viewport_height(void);
void engine_close(void);
void engine_trim_cache(void);
void engine_shutdown(void);
int engine_count(void);
enum { DOCUMENT_MENTION_LIMIT=24 };
typedef struct {int page,offset,length;char quote[1440];} DocumentMention;
int engine_mentions(const char *term,int through,DocumentMention *out,int capacity);
int engine_mentions_scan(const char *term,int through,DocumentMention *out,int capacity,int *complete);
int engine_reflowable(void);
int engine_relayout(int size, int leading, int margin, int oldpage);
int engine_relayout_viewport(int size,int leading,int margin,int oldpage,int height);
int engine_render(int page, unsigned char *pixels, int stride, int width, int height, float zoom,
                  float panx, float pany);
int engine_full_image(int page,unsigned char *pixels,int width,int height);
int engine_page_words(int page);
int engine_link_page(int page,int x,int y);
int engine_outline(Chapter *items, int max);
int engine_thumbnail(const char *path, const char *output);
int engine_cover_fill(const char *, unsigned char *, int, int);
int engine_cover_native(const char *, const char *);
int engine_thumbnail_hd(const char *, const char *);
const char *engine_error(void);
int engine_image_fit(const char *path, const char *output, int width, int height);
int engine_photo_thumbnail(const char *, const char *);
int engine_image_thumbnail(const char *path, const char *output);
void engine_book_default(int enabled);
int engine_reader_sample(const int values[11], int book_default, unsigned char *pixels);
int engine_reader_sample_viewport(const int values[11],int book_default,int height,unsigned char *pixels);
void engine_options(int font, int align, int letterspace, int paragraph, int indent);
#include "contracts.h"
typedef struct {
    float x0, y0, x1, y1;
} TextRect;
int engine_image_rects(TextRect *out, int cap);
typedef struct {
    char text[2048];
    TextRect rects[64];
    int count;
} TextSelection;
int engine_select(int page, float x0, float y0, float x1, float y1, int width, int height,
                  float zoom, float panx, float pany, TextSelection *out);
void engine_selection_context(int page,float x0,float y0,float x1,float y1,float zoom,
                              float panx,float pany,char *before,char *after,size_t size);
int engine_find_text(int page, const char *text, int width, int height, float zoom, float panx,
                     float pany, TextSelection *out);
int engine_position(int page, ReaderPosition *position);
int engine_restore(const ReaderPosition *position);
#endif
