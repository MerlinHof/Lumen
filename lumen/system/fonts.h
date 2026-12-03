#ifndef LUMEN_SYSTEM_FONTS_H
#define LUMEN_SYSTEM_FONTS_H
#include <mupdf/fitz.h>
const char *lumen_reader_font_family(int index);
const char *lumen_reader_font_css(int index);
fz_font *lumen_reader_font_preview(fz_context *ctx,int index);
void lumen_fonts_install(fz_context *ctx);
#endif
