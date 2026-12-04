/* Keep the current miniature and its neighbors across status/slider redraws. */
enum { PREVIEW_W=344, PREVIEW_H=459,
       PREVIEW_PAGE_X=(28*PREVIEW_W+WIDTH/2)/WIDTH,
       PREVIEW_PAGE_Y=(12*PREVIEW_H+HEIGHT/2)/HEIGHT,
       PREVIEW_PAGE_W=(544*PREVIEW_W+WIDTH/2)/WIDTH,
       PREVIEW_PAGE_H=(728*PREVIEW_H+HEIGHT/2)/HEIGHT };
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
                              PREVIEW_W,PREVIEW_PAGE_W,PREVIEW_PAGE_H,zoom,
                              panx*PREVIEW_W/WIDTH,pany*PREVIEW_H/HEIGHT);
        }
        if(!preview_tiles[id].valid)continue;
        int w=delta ? 270 : PREVIEW_W,h=delta ? 360 : PREVIEW_H;
        int x=delta<0 ? 108-w : delta>0 ? WIDTH-108 : (WIDTH-w)/2;
        int y=163+(PREVIEW_H-h)/2;
        int start=x<0 ? -x : 0,end=x+w>WIDTH ? WIDTH-x : w;
        int radius=delta ? 12 : 16, profile=rounding_profile();
        const unsigned char *corners=profile ? corner_mask(radius,profile) : NULL;
        if(!delta)ui_paint_surface(x+3,y+4,w,h,radius,216,-1);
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
            if(engine_find_text(number,document_search_query,PREVIEW_PAGE_W,PREVIEW_PAGE_H,zoom,
                                panx*PREVIEW_W/WIDTH,pany*PREVIEW_H/HEIGHT,&hits)) {
                unsigned char mask[PREVIEW_PAGE_H][(PREVIEW_PAGE_W+7)/8]={0};
                for(int i=0;i<hits.count;i++) {
                    TextRect r=hits.rects[i];
                    int x0=(int)fmaxf(0,floorf(r.x0)),x1=(int)fminf(PREVIEW_PAGE_W,ceilf(r.x1));
                    int y0=(int)fmaxf(0,floorf(r.y0)),y1=(int)fminf(PREVIEW_PAGE_H,ceilf(r.y1));
                    for(int yy=y0;yy<y1;yy++)for(int xx=x0;xx<x1;xx++)
                        mask[yy][xx/8]|=(unsigned char)(1u<<(xx%8));
                }
                for(int yy=0;yy<PREVIEW_PAGE_H;yy++)for(int xx=0;xx<PREVIEW_PAGE_W;xx++) {
                    if(!(mask[yy][xx/8]&(1u<<(xx%8))))continue;
                    unsigned char *p=&ui_pixels[(y+PREVIEW_PAGE_Y+yy)*WIDTH+x+PREVIEW_PAGE_X+xx];
                    *p=selection_tone(*p);
                }
            }
        }

    }
}
/* App-owned module; assembled by apps/host/compose.h. */
static struct {
    int epoch,page,words,density,samples,wpm,learned;
    int64_t shown;
} reading_pace={.epoch=-1,.page=-1};
static int reading_pace_words(void) {
    if(reading_pace.epoch!=reader_ui.layout_epoch){
        reading_pace.epoch=reader_ui.layout_epoch;
        reading_pace.page=-1;reading_pace.samples=0;reading_pace.density=0;reading_pace.shown=0;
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
        if(reading_pace.wpm<70 || reading_pace.wpm>650)reading_pace.wpm=220;
    }
    return reading_pace.wpm;
}
static void reading_pace_sample(int delta) {
    int words=reading_pace_words();
    int64_t elapsed=extra_millis()-reading_pace.shown;
    if(delta==1 && reading_pace.shown && !reader_ui.reader_chrome && package_document_visible &&
       elapsed>=5000 && elapsed<=180000 && words>=30) {
        int measured=(int)(60000LL*words/elapsed);
        if(measured>=70 && measured<=650) {
            reading_pace.wpm=(reading_pace_rate()*7+measured)/8;
            reading_pace.density=reading_pace.samples ? (reading_pace.density*7+words)/8 : words;
            reading_pace.samples++;
            if(++reading_pace.learned%6==0) {
                char path[2048],value[16];reading_pace_path(path);
                int n=snprintf(value,sizeof(value),"%d\n",reading_pace.wpm);
                atomic_write(path,value,(size_t)n);
            }
        }
    }
    reading_pace.shown=0;
}
static int reading_minutes(int end) {
    int remaining=end-page;
    if(remaining<=0)return 0;
    int words=reading_pace_words();
    int density=reading_pace.samples ? reading_pace.density : words>=45 && words<=350 ? words : 160;
    int wpm=reading_pace_rate();
    long long estimate=(long long)(remaining-1)*density+(words>0 ? words : density);
    return (int)((estimate+wpm-1)/wpm);
}
static int document_full_art;
static int document_surface(void) {
    document_full_art=0;
    if (selected < 0)
        return 0;
    if(reader_ui.reader_chrome){reading_pace.shown=0;document_previews();return 0;}
    reading_pace_words();
    if(!reading_pace.shown)reading_pace.shown=extra_millis();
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
    if (!engine_render(page, ui_pixels + 12 * WIDTH + 28, WIDTH, 544, 728, zoom, panx, pany))
        ui_message("Dieses Buch konnte nicht geöffnet oder dargestellt werden.");
    TextSelection matches;
    int has_matches=page==document_match_page && document_search_epoch==reader_ui.layout_epoch &&
        engine_find_text(page,document_search_query,544,728,zoom,panx,pany,&matches);
    annotations_draw_with_matches(has_matches ? &matches : NULL);
    if (rounding_profile() && engine_reflowable()) {
        TextRect images[64];
        int n = engine_image_rects(images, 64);
        for (int i=0; i<n; i++) {
            TextRect r = images[i];
            if (r.x0 < 0 || r.y0 < 0 || r.x1 > 544 || r.y1 > 728) continue;
            int x = (int)ceilf(r.x0), y = (int)ceilf(r.y0);
            rounded_clip_apply(28+x,12+y,(int)floorf(r.x1)-x,(int)floorf(r.y1)-y,255);
        }
    }
    rect(0, 744, 600, 56, 255);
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
static void document_style_sample(int x,int y,int book_default,const char *profile) {
    static struct {
        int valid,book_default,values[READER_STYLE_FIELDS];
        unsigned char pixels[READER_SAMPLE_W*READER_SAMPLE_H];
    } sample;
    int values[READER_STYLE_FIELDS];
    if(!reader_style_parse(profile,values))return;
    if(!sample.valid || sample.book_default!=book_default || memcmp(sample.values,values,sizeof(values))) {
        sample.valid=engine_reader_sample(values,book_default,sample.pixels);
        sample.book_default=book_default;
        memcpy(sample.values,values,sizeof(values));
    }
    if(sample.valid)document_concept_render(x,y,READER_SAMPLE_W,READER_SAMPLE_H,sample.pixels,0);
}
