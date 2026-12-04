#include <mupdf/ucdn.h>
#include "image.h"
#include "engine.h"
#include "preferences.h"
#include "fonts.h"
#include <math.h>
#include <ctype.h>
#include <time.h>
#include <mupdf/fitz.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
static fz_context *ctx;
static int preferred_font, preferred_align, preferred_spacing, preferred_paragraph = READER_BALANCED_SPACING, preferred_indent;
static int preferred_book_default;
static fz_document *doc;
static fz_stext_page *selection_text;
static int selection_number = -1;
static int count, reflow;
static char error[256];
static unsigned char render_cache[READER_BODY_W * READER_BODY_MAX_H];
static int doc_viewport_h=728;
int engine_viewport_height(void){return doc_viewport_h;}
static int valid_viewport(int height){return height>=728 && height<=READER_BODY_MAX_H ? height : 728;}
static int cached_page = -1, cached_w, cached_h;
static float cached_zoom, cached_x, cached_y;
static void seterr(void) { snprintf(error, sizeof(error), "%s", fz_caught_message(ctx)); }
const char *engine_error(void) { return error; }
int engine_init(void) {
    ctx = fz_new_context(NULL, NULL, 12 * 1024 * 1024);
    if (!ctx)
        return 0;
    lumen_fonts_install(ctx);
    fz_register_document_handlers(ctx);
    return 1;
}
void engine_close(void) {
    fz_drop_stext_page(ctx, selection_text);
    selection_text = NULL;
    selection_number = -1;
    cached_page = -1;
    if (doc)
        fz_drop_document(ctx, doc);
    doc = NULL;
    count = 0;
    fz_empty_store(ctx);
}
/* Release unreferenced decoded resources when leaving the Reader, without
 * closing the book, losing selection position, or invalidating its bitmap. */
void engine_trim_cache(void) {
    if(!ctx || !doc)return;
    fz_drop_stext_page(ctx,selection_text);
    selection_text=NULL;
    selection_number=-1;
    fz_shrink_store(ctx,50);
}
void engine_shutdown(void) {
    engine_close();
    fz_drop_context(ctx);
    ctx = NULL;
}
int engine_count(void) { return count; }
int engine_reflowable(void) { return reflow; }
int engine_metadata(const char *path, char *title, size_t nt, char *author, size_t na) {
    fz_document *d = NULL;
    int ok = 1;
    fz_var(d);
    fz_try(ctx) {
        d = fz_open_document(ctx, path);
        fz_lookup_metadata(ctx, d, FZ_META_INFO_TITLE, title, nt);
        fz_lookup_metadata(ctx, d, FZ_META_INFO_AUTHOR, author, na);
    }
    fz_always(ctx) {
        fz_drop_document(ctx, d);
        fz_empty_store(ctx);
    }
    fz_catch(ctx) {
        seterr();
        ok = 0;
    }
    return ok;
}
static void style_document(fz_document *target,int font,int align,int spacing,
                           int paragraph,int indent,int leading,int margin,int book_default) {
    if(book_default) {
        fz_style_document(ctx,target,1,NULL);
        return;
    }
    char css[2048], paragraph_css[96]="";
    paragraph=lumen_reader_paragraph_normalize(paragraph);
    if (paragraph != READER_PARAGRAPH_AUTO)
        snprintf(paragraph_css, sizeof(paragraph_css),
                 "margin-top:0 !important; margin-bottom:%dpx !important;", paragraph);
    snprintf(css, sizeof(css),
             "%s@page { margin: %dpx !important; } "
             "html, body { margin:0 !important; padding:0 !important; } "
             "body, p, div, span, li { font-family: %s !important; font-size:1em !important; "
             "line-height:%.2f !important; text-align:%s !important; letter-spacing:%.2fpx "
             "!important; } "
             "p { orphans:2; widows:2; %s %s } "
             "em, i { font-style:italic !important; } strong, b { font-weight:bold !important; } "
             "img { max-width:100%%; height:auto; }",
             paragraph == READER_PARAGRAPH_AUTO ? "/* lumen-reader-auto-spacing */" : "",
             margin,
             lumen_reader_font_css(font),
             leading / 100.0, align ? "justify" : "left", spacing / 10.0,
             paragraph_css,
             indent==1 ? "text-indent:1em !important;" :
             indent==2 ? "text-indent:2em !important;" : "");
    fz_style_document(ctx,target,1,css);
}
static void style(int leading,int margin) {
    style_document(doc,preferred_font,preferred_align,preferred_spacing,preferred_paragraph,
                   preferred_indent,leading,margin,preferred_book_default);
}
void engine_book_default(int enabled) {preferred_book_default=!!enabled;}
int engine_reader_sample_viewport(const int values[11],int book_default,int height,unsigned char *pixels) {
    /* Invented words, not an excerpt from the user's book. The heading and
       paragraph elements are genuine and flow through the normal book styles. */
    static const char *const paragraphs[]={
        "Elovar tani vel sarin eloren naru sevidora. Erren nalo sestra vellan ashet novari melin. Vessa lennar tavia remon seli vanora devarin sethi arvel luminor.",
        "Neris talve veno tasin. Esvara lemnari sol venetora milan saverin naletha maresa sen. Ivara rovene cavelin aretho meris valoran sethira.",
        "Vestra elori novera fenn elaya savelin amarin tharessa nalor. Mera selin, mornas vela sinora. Tasher elenin ravessa thava ivora nores.",
        "Larien mereth venora shalen feralis avela. Selven lathori, daven arrelar nodera sarin vellara. Erri mave noral evorin vala senari ithela.",
        "Thalen ashen ava maren tovela sireli elvori. Rennis melar tesha savir lorena. Ovar lennora aravel senethi envar merin savera ovella.",
        "Ravena taren evori malessan atheri lennar. Vala serevin rivora maelin. Elen avem nori tarvel saverin oshel nereth alarin tesvara shelven.",
        "Arel vini nolaren, savora cendri sevara norelin naia. Veller anora tharen veras telin maresa evorin. Savi elenia thestari selvaren.",
        "Vareth olarin envena meren selira selen. Senvereth mari velor lavin ossa thira roshel vaeri. Vessa lavera leni nora salen ethel.",
        "Feral ava oravel aloran naris sarevin. Vesna elvaren roven ashet tasarin levora. Vareni salara sinara thelven naven velari aren maren sen.",
        "Alesa sovan sevarin telara levora reni maris talora. Erevin narava naral telorin amaras. Solvena arin tavesha morin savera elvar."
    };
    if(!ctx || !lumen_reader_style_valid(values))return 0;
    char html[4096];
    int length=snprintf(html,sizeof(html),"<html xmlns=\"http://www.w3.org/1999/xhtml\"><head>"
        "<meta charset=\"utf-8\"/>%s</head><body><h1>Velora Saren</h1>",
        book_default ? "<style>@page{margin:12px} body{font-size:1.75em} p{margin:0 0 .45em}</style>" : "");
    for(size_t i=0;i<sizeof(paragraphs)/sizeof(*paragraphs);i++) {
        if(length<=0 || length>=(int)sizeof(html))return 0;
        int n=snprintf(html+length,sizeof(html)-(size_t)length,"<p>%s</p>",paragraphs[i]);
        if(n<0)return 0;
        length+=n;
    }
    if(length<=0 || length>=(int)sizeof(html)-14)return 0;
    length+=snprintf(html+length,sizeof(html)-(size_t)length,"</body></html>");
    /* A sandboxed, in-memory sample, separate from the active book and its caches. */
    fz_stream *stream=NULL;
    fz_document *sample=NULL;
    fz_page *p=NULL;
    fz_pixmap *pix=NULL;
    fz_device *dev=NULL;
    int ok=0;
    fz_var(stream);fz_var(sample);fz_var(p);fz_var(pix);fz_var(dev);fz_var(ok);
    fz_try(ctx) {
        stream=fz_open_memory(ctx,(const unsigned char *)html,(size_t)length);
        sample=fz_open_document_with_stream(ctx,"xhtml",stream);
        style_document(sample,values[0],values[4],values[6],values[5],values[10],
                       values[2],values[3],book_default);
        /* Scale the whole page, including the real Reader's outer gutters. */
        const float scale=(float)READER_SAMPLE_W/600;
        fz_layout_document(ctx,sample,READER_BODY_W,valid_viewport(height),
                           book_default ? FZ_DEFAULT_LAYOUT_EM : values[1]);
        p=fz_load_page(ctx,sample,0);
        pix=fz_new_pixmap_with_data(ctx,fz_device_gray(ctx),READER_SAMPLE_W,READER_SAMPLE_H,NULL,
                                    0,READER_SAMPLE_W,pixels);
        fz_clear_pixmap_with_value(ctx,pix,255);
        dev=fz_new_draw_device(ctx,fz_identity,pix);
        fz_run_page(ctx,p,dev,fz_make_matrix(scale,0,0,scale,28*scale,12*scale),NULL);
        fz_close_device(ctx,dev);
        ok=1;
    }
    fz_always(ctx) {
        fz_drop_device(ctx,dev);fz_drop_pixmap(ctx,pix);fz_drop_page(ctx,p);
        fz_drop_document(ctx,sample);fz_drop_stream(ctx,stream);
    }
    fz_catch(ctx) {ok=0;}
    return ok;
}
int engine_reader_sample(const int values[11],int book_default,unsigned char *pixels) {
    return engine_reader_sample_viewport(values,book_default,728,pixels);
}
int engine_open_viewport(const char *path,int size,int leading,int margin,int height) {
    engine_close();
    doc_viewport_h=valid_viewport(height);
    error[0] = 0;
    int ok = 1;
    fz_try(ctx) {
        doc = fz_open_document(ctx, path);
        if (fz_needs_password(ctx, doc))
            fz_throw(ctx, FZ_ERROR_ARGUMENT,
                     "Dieses Buch benötigt ein Passwort oder ist geschützt.");
        reflow = fz_is_document_reflowable(ctx, doc);
        style(leading, margin);
        fz_layout_document(ctx, doc, READER_BODY_W, doc_viewport_h, preferred_book_default && reflow ? FZ_DEFAULT_LAYOUT_EM : (float)size);
        count = fz_count_pages(ctx, doc);
        if (count <= 0)
            fz_throw(ctx, FZ_ERROR_FORMAT, "Keine lesbaren Seiten gefunden.");
    }
    fz_catch(ctx) {
        seterr();
        engine_close();
        ok = 0;
    }
    return ok;
}
int engine_open(const char *path,int size,int leading,int margin) {
    return engine_open_viewport(path,size,leading,margin,728);
}
int engine_relayout_viewport(int size,int leading,int margin,int oldpage,int height) {
    if(!doc)return oldpage;
    if(!reflow) {
        doc_viewport_h=valid_viewport(height);
        cached_page=-1;
        return oldpage;
    }
    ReaderPosition position;
    int anchored = engine_position(oldpage, &position);
    cached_page = -1;
    fz_drop_stext_page(ctx, selection_text);
    selection_text = NULL;
    selection_number = -1;
    int page = oldpage;
    int next_height=valid_viewport(height);
    fz_try(ctx) {
        style(leading, margin);
        fz_layout_document(ctx, doc, READER_BODY_W, next_height, preferred_book_default && reflow ? FZ_DEFAULT_LAYOUT_EM : (float)size);
        doc_viewport_h=next_height;
        count = fz_count_pages(ctx, doc);
        if (anchored)
            page = engine_restore(&position);
    }
    fz_catch(ctx) {seterr();}
    if (page < 0)
        page = 0;
    if (page >= count)
        page = count - 1;
    return page;
}
int engine_relayout(int size,int leading,int margin,int oldpage) {
    return engine_relayout_viewport(size,leading,margin,oldpage,doc_viewport_h);
}

static fz_matrix cached_transform;
static int image_rect_count = -1;
static TextRect image_rects[64];

int engine_image_rects(TextRect *out, int cap) {
    if (!doc || cached_page < 0 || cap <= 0) return 0;
    if (image_rect_count < 0) {
        image_rect_count = 0;
        fz_page *p = NULL;
        fz_stext_page *images = NULL;
        fz_var(p);
        fz_var(images);
        fz_try(ctx) {
            p = fz_load_page(ctx, doc, cached_page);
            fz_stext_options opts = {.flags = FZ_STEXT_PRESERVE_IMAGES | FZ_STEXT_IGNORE_ACTUALTEXT};
            images = fz_new_stext_page_from_page(ctx, p, &opts);
            for (fz_stext_block *b = images->first_block; b && image_rect_count < 64; b=b->next)
                if (b->type == FZ_STEXT_BLOCK_IMAGE && fabsf(b->u.i.transform.b) < .01f &&
                    fabsf(b->u.i.transform.c) < .01f) {
                    fz_rect r = fz_transform_rect(b->bbox, cached_transform);
                    image_rects[image_rect_count++] = (TextRect){r.x0,r.y0,r.x1,r.y1};
                }
        }
        fz_always(ctx) {
            fz_drop_stext_page(ctx, images);
            fz_drop_page(ctx, p);
        }
        fz_catch(ctx) { image_rect_count = 0; }
    }
    int n = cap < image_rect_count ? cap : image_rect_count;
    memcpy(out, image_rects, (size_t)n * sizeof(*out));
    return n;
}

int engine_render(int page, unsigned char *pixels, int stride, int width, int height, float zoom,
                  float panx, float pany) {
    if (!doc)
        return 0;
    if (cached_page == page && cached_w == width && cached_h == height && cached_zoom == zoom &&
        cached_x == panx && cached_y == pany) {
        for (int y = 0; y < height; y++)
            memcpy(pixels + y * stride, render_cache + y * width, (size_t)width);
        return 1;
    }
    fz_page *p = NULL;
    fz_pixmap *pix = NULL;
    fz_device *dev = NULL;
    int ok = 1;
    fz_var(p);
    fz_var(pix);
    fz_var(dev);
    fz_try(ctx) {
        p = fz_load_page(ctx, doc, page);
        fz_rect bounds = fz_bound_page(ctx, p);
        float pw = bounds.x1 - bounds.x0, ph = bounds.y1 - bounds.y0;
        if (pw <= 0 || ph <= 0)
            fz_throw(ctx, FZ_ERROR_FORMAT, "Ungültige Seitengröße.");
        float scale = fminf(width / pw, height / ph) * zoom;
        float tx = (width - pw * scale) / 2 - bounds.x0 * scale + panx;
        float ty = (height - ph * scale) / 2 - bounds.y0 * scale + pany;
        pix = fz_new_pixmap_with_data(ctx, fz_device_gray(ctx), width, height, NULL, 0, stride,
                                      pixels);
        fz_clear_pixmap_with_value(ctx, pix, 255);
        dev = fz_new_draw_device(ctx, fz_identity, pix);
        fz_matrix transform = {scale, 0, 0, scale, tx, ty};
        cached_transform = transform;
        fz_run_page(ctx, p, dev, transform, NULL);
        fz_close_device(ctx, dev);
    }
    fz_always(ctx) {
        fz_drop_device(ctx, dev);
        fz_drop_pixmap(ctx, pix);
        fz_drop_page(ctx, p);
    }
    fz_catch(ctx) {
        seterr();
        ok = 0;
    }
    if (ok)
        for (int y = 0; y < height; y++)
            image_contrast_pixels(pixels + y * stride, (size_t)width);
    if (ok && (size_t)width * height <= sizeof(render_cache)) {
        for (int y = 0; y < height; y++)
            memcpy(render_cache + y * width, pixels + y * stride, (size_t)width);
        image_rect_count = -1;
        cached_page = page;
        cached_w = width;
        cached_h = height;
        cached_zoom = zoom;
        cached_x = panx;
        cached_y = pany;
    }
    return ok;
}
/* A standalone illustration may use the whole viewport. Inline images
 * retain their layout, and their text remains selectable in normal view. */
int engine_full_image(int number,unsigned char *pixels,int width,int height) {
    if(!doc || number<0 || number>=count)return 0;
    fz_page *p=NULL;
    fz_stext_page *text=NULL;
    fz_pixmap *pix=NULL;
    fz_device *dev=NULL;
    int ok=0;
    fz_var(p);fz_var(text);fz_var(pix);fz_var(dev);fz_var(ok);
    fz_try(ctx) {
        p=fz_load_page(ctx,doc,number);
        fz_stext_options opts={.flags=FZ_STEXT_PRESERVE_IMAGES};
        text=fz_new_stext_page_from_page(ctx,p,&opts);
        fz_stext_block *image=NULL;
        int other=0;
        for(fz_stext_block *b=text->first_block;b;b=b->next) {
            if(b->type==FZ_STEXT_BLOCK_IMAGE && !image)image=b;
            else {other=1;break;}
        }
        fz_rect bounds=fz_bound_page(ctx,p);
        if(image && !other && fabsf(image->u.i.transform.b)<.01f &&
           fabsf(image->u.i.transform.c)<.01f &&
           image->u.i.transform.a>0 && image->u.i.transform.d>0 &&
           (image->bbox.x1-image->bbox.x0)*(image->bbox.y1-image->bbox.y0)>=
               (bounds.x1-bounds.x0)*(bounds.y1-bounds.y0)*.25f) {
            float iw=image->bbox.x1-image->bbox.x0,ih=image->bbox.y1-image->bbox.y0;
            float scale=fminf(width/iw,height/ih);
            pix=fz_new_pixmap_with_data(ctx,fz_device_gray(ctx),width,height,NULL,0,width,pixels);
            fz_clear_pixmap_with_value(ctx,pix,255);
            dev=fz_new_draw_device(ctx,fz_identity,pix);
            fz_fill_image(ctx,dev,image->u.i.image,
                fz_make_matrix(iw*scale,0,0,ih*scale,(width-iw*scale)*.5f,(height-ih*scale)*.5f),
                1,fz_default_color_params);
            fz_close_device(ctx,dev);
            image_contrast_pixels(pixels,(size_t)width*height);
            ok=1;
        }
    }
    fz_always(ctx){fz_drop_device(ctx,dev);fz_drop_pixmap(ctx,pix);fz_drop_stext_page(ctx,text);fz_drop_page(ctx,p);}
    fz_catch(ctx){ok=0;}
    return ok;
}
int engine_page_words(int number) {
    if(!doc || number<0 || number>=count)return 0;
    fz_page *p=NULL;fz_stext_page *text=NULL;int words=0;
    fz_var(p);fz_var(text);fz_var(words);
    fz_try(ctx) {
        p=fz_load_page(ctx,doc,number);
        text=fz_new_stext_page_from_page(ctx,p,NULL);
        for(fz_stext_block *b=text->first_block;b;b=b->next)if(b->type==FZ_STEXT_BLOCK_TEXT)
            for(fz_stext_line *line=b->u.t.first_line;line;line=line->next) {
                int inside=0;
                for(fz_stext_char *c=line->first_char;c;c=c->next) {
                    int word=ucdn_get_general_category(c->c);
                    int letter=(word>=UCDN_GENERAL_CATEGORY_LL && word<=UCDN_GENERAL_CATEGORY_LU) ||
                               word==UCDN_GENERAL_CATEGORY_ND;
                    if(letter && !inside)words++;
                    inside=letter;
                }
            }
    }
    fz_always(ctx){fz_drop_stext_page(ctx,text);fz_drop_page(ctx,p);}
    fz_catch(ctx){words=0;}
    return words;
}
int engine_link_page(int number,int x,int y) {
    if(!doc || cached_page!=number || cached_w!=READER_BODY_W || cached_h!=doc_viewport_h ||
       x<0 || x>=cached_w || y<0 || y>=cached_h)return -1;
    fz_page *p=NULL;
    fz_link *links=NULL;
    int target=-1;
    fz_var(p);fz_var(links);fz_var(target);
    fz_try(ctx) {
        fz_point point=fz_transform_point(fz_make_point(x,y),fz_invert_matrix(cached_transform));
        p=fz_load_page(ctx,doc,number);
        links=fz_load_links(ctx,p);
        for(fz_link *link=links;link;link=link->next) {
            fz_rect r=link->rect;
            if(point.x<r.x0 || point.x>=r.x1 || point.y<r.y0 || point.y>=r.y1 ||
               !link->uri || fz_is_external_link(ctx,link->uri))continue;
            fz_location loc=fz_resolve_link(ctx,doc,link->uri,NULL,NULL);
            target=fz_page_number_from_location(ctx,doc,loc);
            break;
        }
    }
    fz_always(ctx){fz_drop_link(ctx,links);fz_drop_page(ctx,p);}
    fz_catch(ctx){target=-1;}
    return target>=0 && target<count ? target : -1;
}
static int flatten(fz_outline *o, Chapter *items, int n, int max, int depth) {
    for (; o && n < max; o = o->next) {
        int page = fz_page_number_from_location(ctx, doc, o->page);
        if (o->uri && *o->uri && !fz_is_external_link(ctx,o->uri)) {
            fz_location loc = fz_resolve_link(ctx, doc, o->uri, NULL, NULL);
            int resolved = fz_page_number_from_location(ctx, doc, loc);
            if(resolved>=0 && resolved<count)page=resolved;
        }
        if (page >= 0 && page<count) {
            snprintf(items[n].title, sizeof(items[n].title), "%s", o->title ? o->title : "Kapitel");
            items[n].page = page;
            items[n].depth = depth;
            n++;
        }
        if (o->down)
            n = flatten(o->down, items, n, max, depth + 1);
    }
    return n;
}
int engine_outline(Chapter *items, int max) {
    fz_outline *o = NULL;
    int n = 0;
    fz_var(o);
    fz_try(ctx) {
        o = fz_load_outline(ctx, doc);
        n = flatten(o, items, 0, max, 0);
    }
    fz_always(ctx) { fz_drop_outline(ctx, o); }
    fz_catch(ctx) { seterr(); }
    return n;
}
/* A separate document handle leaves the active reader page and cache intact. */
static int engine_cover_render(const char *path,unsigned char *pixels,int width,int height,
                               const char *native_file) {
    fz_document *book = NULL;
    fz_page *page = NULL;
    fz_stext_page *text = NULL;
    fz_pixmap *pix = NULL;
    fz_device *dev = NULL;
    int ok = 0;
    fz_var(book);
    fz_var(page);
    fz_var(text);
    fz_var(pix);
    fz_var(dev);
    fz_var(ok);
    fz_try(ctx) {
        book = fz_open_document(ctx,path);
        fz_layout_document(ctx,book,544,728,22);
        page = fz_load_page(ctx,book,0);
        fz_rect bounds = fz_bound_page(ctx,page);
        float w = bounds.x1-bounds.x0, h = bounds.y1-bounds.y0;
        fz_image *cover = NULL;
        if (fz_is_document_reflowable(ctx,book)) {
            fz_stext_options opts = {.flags = FZ_STEXT_PRESERVE_IMAGES};
            text = fz_new_stext_page_from_page(ctx,page,&opts);
            float area = w*h/5;
            for (fz_stext_block *block = text->first_block; block; block = block->next) {
                if (block->type != FZ_STEXT_BLOCK_IMAGE) continue;
                float size = (block->bbox.x1-block->bbox.x0)*(block->bbox.y1-block->bbox.y0);
                if (size > area) {
                    cover = block->u.i.image;
                    area = size;
                }
            }
            if (!cover && !native_file)
                fz_throw(ctx,FZ_ERROR_FORMAT,"No embedded cover on the first page");
            if(cover){w=cover->w;h=cover->h;}
        }
        if (w <= 0 || h <= 0) fz_throw(ctx,FZ_ERROR_FORMAT,"Invalid cover dimensions");
        if(native_file) {
            float ratio=fminf(360/w,492/h);
            width=(int)fmaxf(1,roundf(w*ratio));
            height=(int)fmaxf(1,roundf(h*ratio));
            pix=fz_new_pixmap(ctx,fz_device_gray(ctx),width,height,NULL,0);
        } else pix=fz_new_pixmap_with_data(ctx,fz_device_gray(ctx),width,height,NULL,0,width,pixels);
        fz_clear_pixmap_with_value(ctx,pix,255);
        dev = fz_new_draw_device(ctx,fz_identity,pix);
        float scale = native_file ? fminf(width/w,height/h) : fmaxf(width/w,height/h);
        float x = (width-w*scale)/2, y = (height-h*scale)/2;
        if (cover)
            fz_fill_image(ctx,dev,cover,fz_make_matrix(w*scale,0,0,h*scale,x,y),1,fz_default_color_params);
        else
            fz_run_page(ctx,page,dev,fz_make_matrix(scale,0,0,scale,x-bounds.x0*scale,y-bounds.y0*scale),NULL);
        fz_close_device(ctx,dev);
        if(native_file)fz_save_pixmap_as_pnm(ctx,pix,native_file);
        ok = 1;
    }
    fz_always(ctx) {
        fz_drop_device(ctx,dev);
        fz_drop_pixmap(ctx,pix);
        fz_drop_stext_page(ctx,text);
        fz_drop_page(ctx,page);
        fz_drop_document(ctx,book);
    }
    fz_catch(ctx) { ok = 0; }
    return ok;
}

int engine_cover_fill(const char *path,unsigned char *pixels,int width,int height) {
    return engine_cover_render(path,pixels,width,height,NULL);
}
int engine_cover_native(const char *path,const char *output) {
    char temp[2100];
    int n=snprintf(temp,sizeof(temp),"%s.tmp.XXXXXX",output);
    if(n<=0 || (size_t)n>=sizeof(temp))return 0;
    int fd=mkstemp(temp);
    if(fd<0)return 0;
    close(fd);
    if(engine_cover_render(path,NULL,0,0,temp) && !rename(temp,output))return 1;
    unlink(temp);
    return 0;
}

int engine_thumbnail(const char *path, const char *output) {
    if (doc)
        return 0;
    if (!engine_open(path, 22, 145, 10))
        return 0;
    unsigned char pixels[120 * 164];
    int ok = engine_render(0, pixels, 120, 120, 164, 1, 0, 0);
    if (ok) {
        FILE *f = fopen(output, "wb");
        if (f) {
            fprintf(f, "P5\n120 164\n255\n");
            if (fwrite(pixels, 1, sizeof(pixels), f) != sizeof(pixels))
                ok = 0;
            if (fclose(f))
                ok = 0;
        } else
            ok = 0;
    }
    engine_close();
    return ok;
}
int engine_thumbnail_hd(const char *path, const char *output) {
    if (doc)
        return 0;
    if (!engine_open(path, 22, 145, 10))
        return 0;
    unsigned char pixels[360 * 492];
    int ok = engine_render(0, pixels, 360, 360, 492, 1, 0, 0);
    if (ok) {
        FILE *f = fopen(output, "wb");
        if (f) {
            fprintf(f, "P5\n360 492\n255\n");
            if (fwrite(pixels, 1, sizeof(pixels), f) != sizeof(pixels))
                ok = 0;
            if (fclose(f))
                ok = 0;
        } else
            ok = 0;
    }
    engine_close();
    return ok;
}
int engine_image_fit(const char *path, const char *output, int width, int height) {
    fz_image *image = NULL;
    fz_pixmap *source = NULL, *gray = NULL;
    fz_device *dev = NULL;
    fz_path *shape = NULL;
    int ok = 1;
    fz_var(image);
    fz_var(source);
    fz_var(gray);
    fz_var(dev);
    fz_var(shape);
    fz_try(ctx) {
        image = fz_new_image_from_file(ctx, path);
        image->interpolate = 1;
        if (image->w > 10000 || image->h > 10000 || (long long)image->w * image->h > 32000000)
            fz_throw(ctx, FZ_ERROR_LIMIT, "Image too large");
        fz_irect box = {0, 0, width, height};
        gray = fz_new_pixmap_with_bbox(ctx, fz_device_gray(ctx), box, NULL, 0);
        fz_clear_pixmap_with_value(ctx, gray, 255);
        dev = fz_new_draw_device(ctx, fz_identity, gray);
        int orientation = fz_image_orientation(ctx, image);
        int swap = orientation == 2 || orientation == 4 || orientation == 6 || orientation == 8;
        int iw = swap ? image->h : image->w, ih = swap ? image->w : image->h;
        float scale = fminf((float)width / iw, (float)height / ih), w = iw * scale, h = ih * scale;
        fz_matrix fit = {w, 0, 0, h, (width - w) / 2, (height - h) / 2};
        fz_matrix m = fz_concat(fz_image_orientation_matrix(ctx, image), fit);
        fz_fill_image(ctx, dev, image, m, 1, fz_default_color_params);
        fz_close_device(ctx, dev);
        FILE *f = fopen(output, "wb");
        if (!f)
            fz_throw(ctx, FZ_ERROR_SYSTEM, "Cover cache unavailable");
        fprintf(f, "P5\n%d %d\n255\n", width, height);
        int stride = fz_pixmap_stride(ctx, gray);
        unsigned char *samples = fz_pixmap_samples(ctx, gray);
        for (int y = 0; y < height; y++)
            if (fwrite(samples + y * stride, 1, (size_t)width, f) != (size_t)width)
                ok = 0;
        if (fclose(f))
            ok = 0;
    }
    fz_always(ctx) {
        fz_drop_path(ctx, shape);
        fz_drop_device(ctx, dev);
        fz_drop_pixmap(ctx, source);
        fz_drop_pixmap(ctx, gray);
        fz_drop_image(ctx, image);
    }
    fz_catch(ctx) {
        seterr();
        ok = 0;
    }
    return ok;
}

int engine_image_thumbnail(const char *path, const char *output) {
    return engine_image_fit(path, output, 120, 164);
}

void engine_options(int font, int align, int letterspace, int paragraph, int indent) {
    preferred_font = font;
    preferred_align = align;
    preferred_spacing = letterspace;
    preferred_paragraph = paragraph;
    preferred_indent = indent;
}

int engine_position(int page, ReaderPosition *position) {
    memset(position, 0, sizeof(*position));
    if (!doc || page < 0 || page >= count)
        return 0;
    fz_buffer *text = NULL;
    int ok = 1;
    fz_var(text);
    fz_try(ctx) {
        fz_location loc = fz_location_from_page_number(ctx, doc, page);
        position->chapter = loc.chapter;
        position->page = loc.page;
        position->chapter_pages = fz_count_chapter_pages(ctx, doc, loc.chapter);
        if (reflow) {
            text = fz_new_buffer_from_page_number(ctx, doc, page, NULL);
            unsigned char *bytes;
            size_t n = fz_buffer_storage(ctx, text, &bytes), w = 0;
            int space = 0;
            for (size_t i = 0; i < n && w < 96; i++) {
                unsigned char c = bytes[i];
                if (c <= ' ') {
                    space = 1;
                    continue;
                }
                if (space && w)
                    position->quote[w++] = ' ';
                space = 0;
                if (w < 96)
                    position->quote[w++] = (char)c;
            }
            while (w && ((unsigned char)position->quote[w - 1] & 192) == 128)
                w--;
            if (w && (unsigned char)position->quote[w - 1] >= 192)
                w--;
            position->quote[w] = 0;
        }
    }
    fz_always(ctx) { fz_drop_buffer(ctx, text); }
    fz_catch(ctx) {
        seterr();
        ok = 0;
    }
    return ok;
}
int engine_restore(const ReaderPosition *position) {
    if (!doc)
        return 0;
    int page = 0;
    fz_try(ctx) {
        int chapter = position->chapter;
        if (chapter < 0 || chapter >= fz_count_chapters(ctx, doc))
            chapter = 0;
        int chapter_pages = fz_count_chapter_pages(ctx, doc, chapter);
        int guess = position->chapter_pages > 0
                        ? (int)((long long)position->page * chapter_pages / position->chapter_pages)
                        : position->page;
        if (guess >= chapter_pages)
            guess = chapter_pages - 1;
        if (guess < 0)
            guess = 0;
        int first = fz_page_number_from_location(ctx, doc, (fz_location){chapter, 0});
        page = first + guess;
        if (reflow && *position->quote) {
            for (int pass = 0; pass < 2; pass++) {
                char quote[128];
                snprintf(quote, sizeof(quote), "%s", position->quote);
                if (pass && strlen(quote) > 38) {
                    quote[38] = 0;
                    while (strlen(quote) && ((unsigned char)quote[strlen(quote) - 1] & 192) == 128)
                        quote[strlen(quote) - 1] = 0;
                }
                int found = 0;
                for (int delta = 0; delta <= 12 && !found; delta++) {
                    int offset = delta % 2 ? -(delta + 1) / 2 : delta / 2;
                    int candidate = guess + offset;
                    if (candidate < 0 || candidate >= chapter_pages)
                        continue;
                    fz_quad hit[1];
                    int marks[1];
                    if (fz_search_page_number(ctx, doc, first + candidate, quote, marks, hit, 1) >
                        0) {
                        page = first + candidate;
                        found = 1;
                    }
                }
                if (found)
                    break;
            }
        }
    }
    fz_catch(ctx) { seterr(); }
    if (page < 0)
        page = 0;
    if (page >= count)
        page = count - 1;
    return page;
}

static int word_rune(int rune) {
    return fz_isalpha(rune) || (rune>='0' && rune<='9') || rune=='_';
}
static const char *match_term(const char *text,const char *term,const char **end) {
    int previous=0;
    for(const char *at=text;*at;) {
        if(!word_rune(previous)) {
            const char *left=at,*right=term;
            while(*left && *right) {
                int a,b;
                int an=fz_chartorune(&a,left),bn=fz_chartorune(&b,right);
                if(fz_tolower(a)!=fz_tolower(b))break;
                left+=an;right+=bn;
            }
            int next=0;
            if(*left)fz_chartorune(&next,left);
            if(!*right && !word_rune(next)){*end=left;return at;}
        }
        at+=fz_chartorune(&previous,at);
    }
    return NULL;
}
static char *mention_page_text(int number) {
    if(number<0 || number>=count)return NULL;
    char *text=NULL;
    fz_buffer *buffer=NULL;
    fz_var(text);fz_var(buffer);
    fz_try(ctx) {
        fz_stext_options options={.flags=FZ_STEXT_DEHYPHENATE};
        buffer=fz_new_buffer_from_page_number(ctx,doc,number,&options);
        unsigned char *bytes=NULL;
        size_t size=fz_buffer_storage(ctx,buffer,&bytes);
        if(size<2u*1024*1024 && (text=malloc(size+1))) {
            size_t used=0;
            int space=0;
            for(size_t i=0;i<size;i++) {
                unsigned char c=bytes[i];
                if(!c || isspace(c)){space=used!=0;continue;}
                if(space)text[used++]=' ';
                text[used++]=(char)c;
                space=0;
            }
            text[used]=0;
        }
    }
    fz_always(ctx) {fz_drop_buffer(ctx,buffer);}
    fz_catch(ctx) {free(text);text=NULL;}
    return text;
}
static int mention_word(const char *start,const char *end) {
    while(start<end) {
        int rune;
        start+=fz_chartorune(&rune,start);
        if(word_rune(rune))return 1;
    }
    return 0;
}
static const char *mention_left(const char *start,const char *end,int *remaining) {
    while(end>start && *remaining) {
        while(end>start && end[-1]==' ')end--;
        const char *word=end;
        while(end>start && end[-1]!=' ')end--;
        *remaining-=mention_word(end,word);
    }
    return end;
}
static const char *mention_right(const char *start,int *remaining) {
    while(*start && *remaining) {
        while(*start==' ')start++;
        const char *word=start;
        while(*start && *start!=' ')start++;
        *remaining-=mention_word(word,start);
    }
    return start;
}
static int excerpt_side(char *out,size_t cap,int remaining,int limit,const char *first,
                        const char *last,int page,int step,const char *adjacent) {
    int used=0;
    for(int distance=0;distance<=limit && remaining && (size_t)used+1<cap;distance++) {
        char *extra=distance>1 ? mention_page_text(page+distance*step) : NULL;
        if(distance) {
            first=distance==1 ? adjacent : extra;
            if(!first)break;
            last=first+strlen(first);
        }
        if(step<0)first=mention_left(first,last,&remaining);
        else last=mention_right(first,&remaining);
        size_t bytes=(size_t)(last-first);
        if(bytes) {
            size_t room=cap-1-(size_t)used-(distance!=0);
            if(bytes>room) {
                if(step<0) {
                    first=last-room;
                    while(first<last && ((unsigned char)*first&192)==128)first++;
                } else {
                    last=first+room;
                    while(last>first && ((unsigned char)*last&192)==128)last--;
                }
                bytes=(size_t)(last-first);
                remaining=0;
            }
            if(bytes) {
                if(step<0) {
                    memmove(out+bytes+(used!=0),out,(size_t)used);
                    memcpy(out,first,bytes);
                    if(used)out[bytes]=' ';
                    used+=(int)bytes+(used!=0);
                } else {
                    if(used || distance)out[used++]=' ';
                    memcpy(out+used,first,bytes);
                    used+=(int)bytes;
                }
                if(step<0 && distance && used==(int)bytes)out[used++]=' ';
            }
        }
        free(extra);
        if((size_t)used+2>=cap)break;
    }
    out[used]=0;
    return used;
}
static void mention_context(DocumentMention *result,int page,const char *match,const char *last,
                            const char *text,const char *previous,const char *next) {
    char left[640],right[640];
    int before=excerpt_side(left,sizeof(left),25,8,text,match,page,-1,previous);
    excerpt_side(right,sizeof(right),25,8,last,last,page,1,next);
    result->page=page;
    result->offset=4+before;
    result->length=(int)(last-match);
    snprintf(result->quote,sizeof(result->quote),"... %s%.*s%s ...",left,result->length,match,right);
}
/* Scan once to populate a small pager, keeping adjacent pages for context. */
int engine_mentions_scan(const char *term,int through,DocumentMention *out,int capacity,int *complete) {
    if(complete)*complete=0;
    if(!doc || !*term || strlen(term)>128 || through<0 || capacity<1)return 0;
    if(through>=count)through=count-1;
    struct timespec started;
    clock_gettime(CLOCK_MONOTONIC,&started);
    char *previous=NULL,*text=mention_page_text(0);
    int found=0,page=0;
    for(;page<=through && found<capacity;page++) {
        struct timespec now;
        clock_gettime(CLOCK_MONOTONIC,&now);
        if(now.tv_sec-started.tv_sec>7)break;
        char *next=mention_page_text(page+1);
        if(text) {
            const char *match,*end;
            for(const char *at=text;found<capacity && (match=match_term(at,term,&end));at=end)
                mention_context(&out[found++],page,match,end,text,previous ? previous : "",next ? next : "");
        }
        free(previous);previous=text;text=next;
    }
    free(text);free(previous);
    if(complete)*complete=page>through && found<capacity;
    return found;
}
int engine_mentions(const char *term,int through,DocumentMention *out,int capacity) {
    return engine_mentions_scan(term,through,out,capacity,NULL);
}

static fz_stext_page *selection_get(int number, fz_page *p) {
    if (selection_number != number || !selection_text) {
        fz_drop_stext_page(ctx, selection_text);
        selection_text = NULL;
        selection_number = -1;
        selection_text = fz_new_stext_page_from_page(ctx, p, NULL);
        selection_number = number;
    }
    return selection_text;
}
static fz_matrix text_transform(fz_page *p, int width, int height, float zoom, float px, float py) {
    fz_rect b = fz_bound_page(ctx, p);
    float w = b.x1 - b.x0, h = b.y1 - b.y0;
    if (w <= 0 || h <= 0)
        fz_throw(ctx, FZ_ERROR_FORMAT, "Invalid page bounds");
    float scale = fminf(width / w, height / h) * zoom;
    return (fz_matrix){scale,
                       0,
                       0,
                       scale,
                       (width - w * scale) / 2 - b.x0 * scale + px,
                       (height - h * scale) / 2 - b.y0 * scale + py};
}
static void selection_rects(TextSelection *out, fz_quad *q, int n, fz_matrix m) {
    out->count = n;
    for (int i = 0; i < n; i++) {
        fz_rect r = fz_rect_from_quad(fz_transform_quad(q[i], m));
        out->rects[i] = (TextRect){r.x0, r.y0, r.x1, r.y1};
    }
}
int engine_select(int number, float x0, float y0, float x1, float y1, int width, int height,
                  float zoom, float px, float py, TextSelection *out) {
    memset(out, 0, sizeof(*out));
    if (!doc)
        return 0;
    fz_page *p = NULL;
    fz_stext_page *text = NULL;
    char *copy = NULL;
    int ok = 0;
    fz_var(p);
    fz_var(text);
    fz_var(copy);
    fz_var(ok);
    fz_try(ctx) {
        p = fz_load_page(ctx, doc, number);
        fz_matrix m = text_transform(p, width, height, zoom, px, py), inverse = fz_invert_matrix(m);
        text = selection_get(number, p);
        fz_point a = fz_transform_point((fz_point){x0, y0}, inverse),
                 b = fz_transform_point((fz_point){x1, y1}, inverse);
        fz_snap_selection(ctx, text, &a, &b, FZ_SELECT_WORDS);
        fz_quad q[64];
        int n = fz_highlight_selection(ctx, text, a, b, q, 64);
        copy = fz_copy_selection(ctx, text, a, b, 0);
        if (copy && *copy && n > 0) {
            size_t len = strlen(copy);
            if (len >= sizeof(out->text))
                len = sizeof(out->text) - 1;
            while (len && ((unsigned char)copy[len] & 192) == 128)
                len--;
            memcpy(out->text, copy, len);
            out->text[len] = 0;
            selection_rects(out, q, n, m);
            ok = 1;
        }
    }
    fz_always(ctx) {
        fz_free(ctx, copy);
        fz_drop_page(ctx, p);
    }
    fz_catch(ctx) { seterr(); }
    return ok;
}
/* Extract around the actual snapped selection, including repeated phrases on
 * the same page. Only the pages needed for the word window are loaded. */
void engine_selection_context(int number,float x0,float y0,float x1,float y1,float zoom,
                              float panx,float pany,char *before,char *after,size_t cap) {
    if(cap<2)return;
    before[0]=after[0]=0;
    if(!doc || number<0 || number>=count)return;
    fz_page *p=NULL;
    char *left=NULL,*right=NULL,*previous=NULL,*next=NULL;
    fz_var(p);fz_var(left);fz_var(right);fz_var(previous);fz_var(next);
    fz_try(ctx) {
        p=fz_load_page(ctx,doc,number);
        fz_stext_page *text=selection_get(number,p);
        fz_matrix inverse=fz_invert_matrix(text_transform(p,READER_BODY_W,doc_viewport_h,zoom,panx,pany));
        fz_point a=fz_transform_point(fz_make_point(x0,y0),inverse);
        fz_point b=fz_transform_point(fz_make_point(x1,y1),inverse);
        fz_snap_selection(ctx,text,&a,&b,FZ_SELECT_WORDS);
        fz_stext_char *first=NULL,*last=NULL;
        for(fz_stext_block *block=text->first_block;block;block=block->next)
            if(block->type==FZ_STEXT_BLOCK_TEXT)
                for(fz_stext_line *line=block->u.t.first_line;line;line=line->next)
                    for(fz_stext_char *c=line->first_char;c;c=c->next) {
                        if(!first)first=c;
                        last=c;
                    }
        if(first && last) {
            left=fz_copy_selection(ctx,text,first->origin,a,0);
            right=fz_copy_selection(ctx,text,b,last->quad.lr,0);
            for(char *at=left;*at;at++)if(isspace((unsigned char)*at))*at=' ';
            for(char *at=right;*at;at++)if(isspace((unsigned char)*at))*at=' ';
            previous=mention_page_text(number-1);next=mention_page_text(number+1);
            excerpt_side(before,cap,500,24,left,left+strlen(left),number,-1,previous);
            excerpt_side(after,cap,500,24,right,right,number,1,next);
        }
    }
    fz_always(ctx) {
        fz_drop_page(ctx,p);
        fz_free(ctx,left);fz_free(ctx,right);
        free(previous);free(next);
    }
    fz_catch(ctx) {seterr();}
}
int engine_find_text(int number, const char *needle, int width, int height, float zoom, float px,
                     float py, TextSelection *out) {
    memset(out, 0, sizeof(*out));
    if (!doc || !*needle)
        return 0;
    fz_page *p = NULL;
    int ok = 0;
    fz_var(p);
    fz_var(ok);
    fz_try(ctx) {
        p = fz_load_page(ctx, doc, number);
        fz_matrix m = text_transform(p, width, height, zoom, px, py);
        fz_quad q[64];
        int marks[64];
        int n = fz_search_stext_page(ctx, selection_get(number, p), needle, marks, q, 64);
        if (n > 0) {
            selection_rects(out, q, n, m);
            ok = 1;
        }
    }
    fz_always(ctx) { fz_drop_page(ctx, p); }
    fz_catch(ctx) { seterr(); }
    return ok;
}

/* Persistent square thumbnails shared by native Photos and Connect. */
int engine_photo_thumbnail(const char *source, const char *output) {
    FILE *f = fopen(source, "rb");
    if (!f)
        return 0;
    char magic[3];
    int w, h, max;
    int ok = fscanf(f, "%2s %d %d %d", magic, &w, &h, &max) == 4 && !strcmp(magic, "P5") &&
             ((w == 600 && h == 800) || (w == 800 && h == 600)) && max == 255;
    unsigned char *raw = NULL, *tiny = NULL;
    if (ok) {
        fgetc(f);
        raw = malloc(480000);
        tiny = malloc(18496);
        ok = raw && tiny && fread(raw, 1, 480000, f) == 480000;
    }
    fclose(f);
    if (!ok) {
        free(raw);
        free(tiny);
        return 0;
    }
    int top = 0, bot = h-1, left = 0, right = w-1;
    for (; top < h-1; top++) {
        int nonwhite = 0;
        for (int x = 0; x < w; x++)
            if (raw[top * w + x] < 247) {
                nonwhite = 1;
                break;
            }
        if (nonwhite)
            break;
    }
    for (; bot > top; bot--) {
        int nonwhite = 0;
        for (int x = 0; x < w; x++)
            if (raw[bot * w + x] < 247) {
                nonwhite = 1;
                break;
            }
        if (nonwhite)
            break;
    }
    for (; left < w-1; left++) {
        int nonwhite = 0;
        for (int y = top; y <= bot; y++)
            if (raw[y * w + left] < 247) {
                nonwhite = 1;
                break;
            }
        if (nonwhite)
            break;
    }
    for (; right > left; right--) {
        int nonwhite = 0;
        for (int y = top; y <= bot; y++)
            if (raw[y * w + right] < 247) {
                nonwhite = 1;
                break;
            }
        if (nonwhite)
            break;
    }
    if (right - left < 10 || bot - top < 10) {
        top = left = 0;
        bot = h-1;
        right = w-1;
    }
    int side = right - left + 1;
    if (bot - top + 1 < side)
        side = bot - top + 1;
    left += (right - left + 1 - side) / 2;
    top += (bot - top + 1 - side) / 2;
    for (int y = 0; y < 136; y++)
        for (int x = 0; x < 136; x++)
            tiny[y * 136 + x] = raw[(top + y * side / 136) * w + left + x * side / 136];
    char temp[4096];
    snprintf(temp, sizeof(temp), "%s.tmp-XXXXXX", output);
    int fd = mkstemp(temp);
    ok = fd >= 0;
    if (ok) {
        FILE *g = fdopen(fd, "wb");
        if (g) {
            ok = fprintf(g, "P5\n136 136\n255\n") > 0 && fwrite(tiny, 1, 18496, g) == 18496;
            if (fflush(g) || fsync(fd))
                ok = 0;
            if (fclose(g))
                ok = 0;
        } else {
            close(fd);
            ok = 0;
        }
        if (ok)
            ok = rename(temp, output) == 0;
        if (!ok)
            unlink(temp);
    }
    free(raw);
    free(tiny);
    return ok;
}

/* Export a reflowable document with optional greyscale page overlays. */
int engine_document_pdf(const char *html, const char *overlays, const char *output) {
    fz_context *c = fz_new_context(NULL, NULL, 16 * 1024 * 1024);
    if (!c)
        return 0;
    lumen_fonts_install(c);
    fz_register_document_handlers(c);
    fz_document *d = NULL;
    fz_document_writer *w = NULL;
    fz_page *p = NULL;
    fz_buffer *b = NULL;
    fz_image *image = NULL;
    int ok = 0;
    fz_var(d);
    fz_var(w);
    fz_var(p);
    fz_var(b);
    fz_var(image);
    fz_var(ok);
    fz_try(c) {
        d = fz_open_document(c, html);
        fz_layout_document(c, d, 600, 800, 20);
        w = fz_new_document_writer(c, output, "pdf", NULL);
        int pages = fz_count_pages(c, d), inkpages = pages;
        for (int i = 0; i < 512; i++) {
            char path[4096];
            snprintf(path, sizeof(path), "%s/page-%d.raw", overlays, i);
            if (!access(path, R_OK))
                inkpages = i + 1 > inkpages ? i + 1 : inkpages;
        }
        for (int i = 0; i < inkpages; i++) {
            fz_device *dev = fz_begin_page(c, w, fz_make_rect(0, 0, 600, 800));
            if (i < pages) {
                p = fz_load_page(c, d, i);
                fz_run_page(c, p, dev, fz_identity, NULL);
                fz_drop_page(c, p);
                p = NULL;
            }
            char path[4096];
            snprintf(path, sizeof(path), "%s/page-%d.raw", overlays, i);
            FILE *f = fopen(path, "rb");
            if (f) {
                unsigned char *raw = malloc(600 * 688);
                size_t n = raw ? fread(raw, 1, 600 * 688, f) : 0;
                fclose(f);
                if (n == 600 * 688) {
                    /* White pixels are transparent so pen marks overlay text. */
                    fz_pixmap *pix = fz_new_pixmap(c, fz_device_gray(c), 600, 688, NULL, 1);
                    unsigned char *s = fz_pixmap_samples(c, pix);
                    for (int k = 0; k < 600 * 688; k++) {
                        s[k * 2] = 0;
                        s[k * 2 + 1] = 255 - raw[k];
                    }
                    image = fz_new_image_from_pixmap(c, pix, NULL);
                    fz_drop_pixmap(c, pix);
                    fz_fill_image(c, dev, image, fz_make_matrix(600, 0, 0, 688, 0, 54), 1,
                                  fz_default_color_params);
                    fz_drop_image(c, image);
                    image = NULL;
                }
                free(raw);
            }
            fz_end_page(c, w);
        }
        fz_close_document_writer(c, w);
        ok = 1;
    }
    fz_always(c) {
        fz_drop_image(c, image);
        fz_drop_buffer(c, b);
        fz_drop_page(c, p);
        fz_drop_document_writer(c, w);
        fz_drop_document(c, d);
    }
    fz_catch(c) { ok = 0; }
    fz_drop_context(c);
    if (!ok)
        unlink(output);
    return ok;
}
