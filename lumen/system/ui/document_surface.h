/* Keep the current miniature and its neighbors across status/slider redraws. */
enum { PREVIEW_W=344, PREVIEW_H=459,
       PREVIEW_PAGE_X=(28*PREVIEW_W+WIDTH/2)/WIDTH,
       PREVIEW_PAGE_Y=(12*PREVIEW_H+HEIGHT/2)/HEIGHT,
       PREVIEW_PAGE_W=(544*PREVIEW_W+WIDTH/2)/WIDTH,
       PREVIEW_PAGE_H_MAX=(READER_BODY_MAX_H*PREVIEW_H+HEIGHT/2)/HEIGHT };
static struct { int page,valid,image; unsigned char pixels[PREVIEW_W*PREVIEW_H]; } preview_tiles[3];
static int preview_epoch=-1;
static int document_preview_target=-1,document_preview_epoch=-1,document_preview_highlight;
static char document_search_query[129];
static int document_search_epoch=-1,document_match_page=-1;
static int document_preview_number(void) {
    return document_preview_epoch==reader_ui.layout_epoch && document_preview_target>=0?
        document_preview_target : page;
}
static float preview_zoom,preview_panx,preview_pany;
static void document_previews(void) {
    if(preview_epoch!=reader_ui.layout_epoch || zoom!=preview_zoom ||
       panx!=preview_panx || pany!=preview_pany) {
        memset(preview_tiles,0,sizeof(preview_tiles));preview_epoch=reader_ui.layout_epoch;
        preview_zoom=zoom;preview_panx=panx;preview_pany=pany;
    }
    int body_h=(engine_viewport_height()*PREVIEW_H+HEIGHT/2)/HEIGHT;
    int center=document_preview_number();
    for(int delta=-1;delta<=1;delta++) {
        int number=center+delta;
        if(number<0 || number>=engine_count())continue;
        int id=number%3;
        unsigned char *pixels=preview_tiles[id].pixels;
        if(!preview_tiles[id].valid || preview_tiles[id].page!=number) {
            preview_tiles[id].page=number;
            memset(pixels,255,sizeof(preview_tiles[id].pixels));
            preview_tiles[id].image=engine_full_image(number,pixels,PREVIEW_W,PREVIEW_H);
            preview_tiles[id].valid=preview_tiles[id].image ||
                engine_render(number,pixels+PREVIEW_PAGE_Y*PREVIEW_W+PREVIEW_PAGE_X,
                              PREVIEW_W,PREVIEW_PAGE_W,body_h,zoom,
                              panx*PREVIEW_W/WIDTH,pany*PREVIEW_H/HEIGHT);
        }
        if(!preview_tiles[id].valid)continue;
        int w=delta ? 270 : PREVIEW_W,h=delta ? 360 : PREVIEW_H;
        int x=delta<0 ? 108-w : delta>0 ? WIDTH-108 : (WIDTH-w)/2;
        int y=163+(PREVIEW_H-h)/2;
        int start=x<0 ? -x : 0,end=x+w>WIDTH ? WIDTH-x : w;
        int radius=delta ? 12 : 16, profile=rounding_profile();
        const unsigned char *corners=profile ? corner_mask(radius,profile) : NULL;
        for(int row=0;row<h;row++)
            for(int col=start;col<end;col++) {
                int shade=pixels[(row*PREVIEW_H/h)*PREVIEW_W+col*PREVIEW_W/w];
                if(delta)shade=95+shade*160/255;
                unsigned char *pixel=ui_pixels+(y+row)*WIDTH+x+col;
                int edge_x=col<w/2 ? col : w-1-col,edge_y=row<h/2 ? row : h-1-row;
                *pixel=corners && edge_x<radius && edge_y<radius ?
                    corner_blend(*pixel,shade,corners[edge_y*radius+edge_x]) : shade;
            }
        /* Match the rounded paper silhouette with a two-pixel black outline. */
        outline_surface(x-2,y-2,w+4,h+4,radius+2,0);
        if(!delta && !preview_tiles[id].image && document_preview_highlight &&
           document_search_epoch==reader_ui.layout_epoch && document_preview_epoch==reader_ui.layout_epoch) {
            TextSelection hits;
            if(engine_find_text(number,document_search_query,PREVIEW_PAGE_W,body_h,zoom,
                                panx*PREVIEW_W/WIDTH,pany*PREVIEW_H/HEIGHT,&hits)) {
                unsigned char mask[PREVIEW_PAGE_H_MAX][(PREVIEW_PAGE_W+7)/8]={0};
                for(int i=0;i<hits.count;i++) {
                    TextRect r=hits.rects[i];
                    int x0=(int)fmaxf(0,floorf(r.x0)),x1=(int)fminf(PREVIEW_PAGE_W,ceilf(r.x1));
                    int y0=(int)fmaxf(0,floorf(r.y0)),y1=(int)fminf(body_h,ceilf(r.y1));
                    for(int yy=y0;yy<y1;yy++)for(int xx=x0;xx<x1;xx++)
                        mask[yy][xx/8]|=(unsigned char)(1u<<(xx%8));
                }
                for(int yy=0;yy<body_h;yy++)for(int xx=0;xx<PREVIEW_PAGE_W;xx++) {
                    if(!(mask[yy][xx/8]&(1u<<(xx%8))))continue;
                    unsigned char *p=&ui_pixels[(y+PREVIEW_PAGE_Y+yy)*WIDTH+x+PREVIEW_PAGE_X+xx];
                    *p=selection_tone(*p);
                }
            }
        }

    }
}
/* App-owned module; assembled by apps/host/compose.h. */
enum { READING_BASE_WPM=220, READING_SLOW_WPM=200, READING_FAST_WPM=240 };
static struct {
    int epoch,page,words,wpm,learned;
    int64_t shown;
} reading_pace={.epoch=-1,.page=-1};
static int reading_pace_words(void) {
    if(reading_pace.epoch!=reader_ui.layout_epoch){
        reading_pace.epoch=reader_ui.layout_epoch;
        reading_pace.page=-1;reading_pace.shown=0;
    }
    if(reading_pace.page!=page){
        reading_pace.page=page;
        reading_pace.words=engine_page_words(page);
    }
    return reading_pace.words;
}
static void reading_pace_path(char path[2048]) {
    snprintf(path,2048,"%s/reading-pace.txt",data_root);
}
static int reading_pace_rate(void) {
    if(!reading_pace.wpm){
        char path[2048];reading_pace_path(path);
        FILE *in=fopen(path,"r");
        if(in){if(fscanf(in,"%d",&reading_pace.wpm)!=1)reading_pace.wpm=0;fclose(in);}
        /* Old firmware could learn very fast/slow rates from navigation.
         * Keep the file format, but only trust values inside the new band. */
        if(reading_pace.wpm<READING_SLOW_WPM || reading_pace.wpm>READING_FAST_WPM)
            reading_pace.wpm=READING_BASE_WPM;
    }
    return reading_pace.wpm;
}
static int reading_pace_unobstructed(void) {
    return !reader_ui.reader_chrome && !reader_ui.selecting && !editor_ui.keyboard &&
           !dropdown && !status_sheet_open();
}
static void reading_pace_sample(int adjacent_forward) {
    int64_t elapsed=extra_millis()-reading_pace.shown;
    if(adjacent_forward && reading_pace.shown && package_document_visible &&
       reading_pace_unobstructed() && elapsed>=12000 && elapsed<=180000) {
        int words=reading_pace_words();
        int measured=(int)(60000LL*words/elapsed),old=reading_pace_rate();
        if(reading_pace.shown && words>=40 && measured>=100 && measured<=400) {
            if(measured<READING_SLOW_WPM)measured=READING_SLOW_WPM;
            if(measured>READING_FAST_WPM)measured=READING_FAST_WPM;
            int shift=measured-old;
            reading_pace.wpm=old+(shift>0 ? (shift+7)/8 : (shift-7)/8);
            if(++reading_pace.learned%6==0) {
                char path[2048],value[16];reading_pace_path(path);
                int n=snprintf(value,sizeof(value),"%d\n",reading_pace.wpm);
                atomic_write(path,value,(size_t)n);
            }
        }
    }
    reading_pace.shown=0;
}
static int reading_baseline_page_words(void) {
    if(!engine_reflowable())return 160; /* Includes image-only PDFs. */
    ReaderPreferences p=preferences_reader();
    int size=p.book_default ? 22 : p.size,leading=p.book_default ? 145 : p.leading;
    int margin=p.book_default ? 12 : p.margin, height=engine_viewport_height();
    /* Estimate the capacity of an unseen page. Never extrapolate from the
     * current page: chapter starts and artworks can be almost empty. */
    if(size<16 || size>34 || leading<110 || leading>190)return 160;
    if(height<600)height=720;
    int64_t words=160LL*26*26*145*(READER_BODY_W-2*margin)*(height-2*margin)/
                  ((int64_t)size*size*leading*(READER_BODY_W-24)*(732-24));
    return words<60 ? 60 : words>480 ? 480 : (int)words;
}
static int reading_minutes(int end) {
    int remaining=end-page;
    if(remaining<=0)return 0;
    int words=reading_pace_words(),density=reading_baseline_page_words();
    if(words<=0)words=density;
    int wpm=reading_pace_rate();
    int64_t estimate=(int64_t)(remaining-1)*density+words;
    return (int)((estimate+wpm-1)/wpm);
}
static int document_full_art;
static int document_surface(void) {
    document_full_art=0;
    if (selected < 0)
        return 0;
    if(reader_ui.reader_chrome){reading_pace.shown=0;document_previews();return 0;}
    reading_pace_words();
    if(!reading_pace_unobstructed())reading_pace.shown=0;
    else if(!reading_pace.shown)reading_pace.shown=extra_millis();
    static unsigned epoch;
    static int image_page=-1,standalone;
    static unsigned char full_image[WIDTH*HEIGHT];
    if(epoch!=reader_ui.layout_epoch || image_page!=page) {
        epoch=reader_ui.layout_epoch;image_page=page;
        standalone=engine_full_image(page,full_image,WIDTH,HEIGHT);
    }
    if(standalone) {
        document_full_art=1;
        memcpy(ui_pixels,full_image,sizeof(full_image));
        return 1;
    }
    int body_h=engine_viewport_height();
    if (!engine_render(page, ui_pixels+READER_BODY_Y*WIDTH+READER_BODY_X, WIDTH,
                       READER_BODY_W,body_h,zoom,panx,pany))
        ui_message("Dieses Buch konnte nicht geöffnet oder dargestellt werden.");
    TextSelection matches;
    int has_matches=page==document_match_page && document_search_epoch==reader_ui.layout_epoch &&
        engine_find_text(page,document_search_query,READER_BODY_W,body_h,zoom,panx,pany,&matches);
    annotations_draw_with_matches(has_matches ? &matches : NULL);
    if (rounding_profile() && engine_reflowable()) {
        TextRect images[64];
        int n = engine_image_rects(images, 64);
        for (int i=0; i<n; i++) {
            TextRect r = images[i];
            if (r.x0 < 0 || r.y0 < 0 || r.x1 > 544 || r.y1 > body_h) continue;
            int x = (int)ceilf(r.x0), y = (int)ceilf(r.y0);
            rounded_clip_apply(28+x,12+y,(int)floorf(r.x1)-x,(int)floorf(r.y1)-y,255);
        }
    }
    int end=READER_BODY_Y+body_h;
    rect(0,end,WIDTH,HEIGHT-end,255);
    return 0;
}

enum { DOCUMENT_CONCEPT_INK=25, DOCUMENT_ZONE_INK=182 };
static int document_concept_dimension(int w,int measure) {return (measure*w+300)/600;}
static void document_concept_mark(int center,int top,int chin) {
    /* Five tiny uppercase glyphs, crisp at either preview scale. */
    static const unsigned char glyphs[5][7]={
        {16,16,16,16,16,16,31},  /* L */
        {17,17,17,17,17,17,14},  /* U */
        {17,27,21,21,17,17,17},  /* M */
        {31,16,16,30,16,16,31},  /* E */
        {17,25,25,21,19,19,17}   /* N */
    };
    int scale=chin>=50 ? 2 : 1, y=top+(chin-7*scale)/2;
    int pitch=scale==2 ? 8 : 7;
    int x=center-(4*pitch+5)*scale/2;
    for(int n=0;n<5;n++)for(int j=0;j<7;j++) {
        unsigned bits=glyphs[n][j];
        for(int i=0;i<5;i++)if(bits & (16u>>i))rect(x+(pitch*n+i)*scale,y+j*scale,scale,scale,145);
    }
}
static void document_concept_render(int x,int y,int w,int h,const unsigned char *pixels,int zones) {
    int side=document_concept_dimension(w,READER_CASE_SIDE);
    int chin=document_concept_dimension(w,READER_CASE_CHIN);
    int radius=document_concept_dimension(w,READER_CASE_SCREEN_RADIUS);
    if(x<side || x>WIDTH-w-side || y<STATUS_HEIGHT+side || y>HEIGHT-h-chin)return;
    /* Circular arcs share a center at each top corner. The lower arc centers
       move down by the extra chin, so the case sides remain straight. */
    rounded_surface_profile(x-side,y-side,w+2*side,h+side+chin,radius+side,
                            DOCUMENT_CONCEPT_INK,3,CORNER_CIRCLE);
    const unsigned char *mask=corner_mask(radius,CORNER_CIRCLE);
    ReaderTapLayout layout=reader_tap_layout(zones);
    for(int row=0;row<h;row++) {
        unsigned char *dest=ui_pixels+(y+row)*WIDTH+x;
        if(pixels)memcpy(dest,pixels+row*w,w);
        else for(int col=0;col<w;col++) {
            int zone=reader_tap_zone(layout,col,row,w,h);
            dest[col]=zone==READER_TOOLS ? DOCUMENT_ZONE_INK :
                zone==READER_PREVIOUS ? 225 : 255;
            if(zone!=READER_TOOLS && layout.left==layout.right && col==w*layout.left/600)
                dest[col]=160;
        }
        int r=row<h/2 ? row : h-1-row;
        if(r>=radius)continue;
        for(int i=0;i<radius;i++) {
            int alpha=mask[r*radius+i],right=w-1-i;
            dest[i]=corner_blend(DOCUMENT_CONCEPT_INK,dest[i],alpha);
            dest[right]=corner_blend(DOCUMENT_CONCEPT_INK,dest[right],alpha);
        }
    }
    document_concept_mark(x+w/2,y+h,chin);
}
static void document_sample_footer(unsigned char *pixels,int flags,const char *metrics,const char *times) {
    int reserve=reader_footer_reserve(flags);
    if(!reserve)return;
    const int top=HEIGHT-reserve,x=READER_BODY_X,w=READER_BODY_W;
    unsigned char saved[WIDTH * READER_FOOTER_FULL];
    int bytes=WIDTH*reserve,previous_ink=ink_color;
    /* Draw with the actual e-ink UI font, then scale exactly like the page.
       The staging strip is restored before the device preview is painted. */
    memcpy(saved,ui_pixels+top*WIDTH,(size_t)bytes);
    memset(ui_pixels+top*WIDTH,255,(size_t)bytes);
    int arrows=!!(flags&(1<<FOOTER_ARROWS)),pad=arrows ? 48 : 4;
    ink_color=0;
    if(*metrics && *times) {
        centered(x+pad,top,w-2*pad,21,metrics,ui_font(UI_BODY));
        centered(x+pad,top+22,w-2*pad,22,times,ui_font(UI_BODY));
    } else if(*metrics || *times)
        centered(x+pad,top,w-2*pad,reserve==READER_FOOTER_LINE ? 34 : 44,
                 *metrics ? metrics : times,ui_font(UI_BODY));
    if(arrows) {
        icon_sized(x+4,top+4,IC_PREV,36);
        icon_sized(x+w-40,top+4,IC_NEXT,36);
    }
    if(flags&(1<<FOOTER_BAR)) {
        int line_y=top+reserve-7;
        ui_paint_line(x,line_y,x+w-1,line_y,3,200);
        ui_paint_line(x,line_y,x+(w-1)*42/120,line_y,3,0);
    }
    for(int yy=0;yy<READER_SAMPLE_H;yy++) {
        int y0=yy*HEIGHT/READER_SAMPLE_H,y1=(yy+1)*HEIGHT/READER_SAMPLE_H;
        if(y0<top)continue;
        for(int xx=0;xx<READER_SAMPLE_W;xx++) {
            int x0=xx*WIDTH/READER_SAMPLE_W,x1=(xx+1)*WIDTH/READER_SAMPLE_W,ink=0;
            for(int sy=y0;sy<y1;sy++)
                for(int sx=x0;sx<x1;sx++)ink+=ui_pixels[sy*WIDTH+sx];
            pixels[yy*READER_SAMPLE_W+xx]=(unsigned char)(ink/((x1-x0)*(y1-y0)));
        }
    }
    memcpy(ui_pixels+top*WIDTH,saved,(size_t)bytes);
    ink_color=previous_ink;
}
static void document_style_sample(int x,int y,int book_default,const char *profile,
                                  int footer,const char *metrics,const char *times) {
    static struct {
        int valid,book_default,footer,values[READER_STYLE_FIELDS];
        char metrics[120],times[180];
        unsigned char pixels[READER_SAMPLE_W*READER_SAMPLE_H];
    } sample;
    int values[READER_STYLE_FIELDS];
    if(!reader_style_parse(profile,values) || footer<0 || footer>=(1<<FOOTER_COUNT))return;
    if(!sample.valid || sample.book_default!=book_default || sample.footer!=footer ||
       strcmp(sample.metrics,metrics) || strcmp(sample.times,times) ||
       memcmp(sample.values,values,sizeof(values))) {
        int body_h=reader_body_size(reader_footer_reserve(footer));
        sample.valid=engine_reader_sample_viewport(values,book_default,body_h,sample.pixels);
        sample.book_default=book_default;
        sample.footer=footer;
        snprintf(sample.metrics,sizeof(sample.metrics),"%s",metrics);
        snprintf(sample.times,sizeof(sample.times),"%s",times);
        memcpy(sample.values,values,sizeof(values));
        if(sample.valid)document_sample_footer(sample.pixels,footer,metrics,times);
    }
    if(sample.valid)document_concept_render(x,y,READER_SAMPLE_W,READER_SAMPLE_H,sample.pixels,0);
}
