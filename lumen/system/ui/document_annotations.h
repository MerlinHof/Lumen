static void annotations_load(void) {
    reader_ui.annotation_count = 0;
    if (current < 0)
        return;
    char path[2048];
    snprintf(path, sizeof(path), "%s/books/%016llx.notes-v1", data_root,
             (unsigned long long)library[current].id);
    FILE *f = fopen(path, "rb");
    if (!f)
        return;
    reader_ui.annotation_count = (int)fread(reader_ui.annotations, sizeof(Annotation), 128, f);
    fclose(f);
    for (int i = 0; i < reader_ui.annotation_count; i++) {
        reader_ui.annotations[i].text[2047] = 0;
        reader_ui.annotations[i].position.quote[127] = 0;
        if (reader_ui.annotations[i].position.chapter < 0 || reader_ui.annotations[i].position.chapter > 100000)
            reader_ui.annotations[i].position.chapter = 0;
    }
}
typedef struct { int x0,y0,x1,y1; } HighlightBounds;
static int highlight_bound(HighlightBounds *box,TextRect r) {
    if(!isfinite(r.x0) || !isfinite(r.y0) || !isfinite(r.x1) || !isfinite(r.y1))return 0;
    *box=(HighlightBounds){
        28+(int)floorf(fmaxf(0,fminf(544,r.x0))),12+(int)floorf(fmaxf(0,fminf(engine_viewport_height(),r.y0))),
        28+(int)ceilf(fmaxf(0,fminf(544,r.x1))),12+(int)ceilf(fmaxf(0,fminf(engine_viewport_height(),r.y1)))};
    return box->x0<box->x1 && box->y0<box->y1;
}
static void paint_highlight_union(const TextSelection *saved,const TextSelection *active,
                                  const TextSelection *matches) {
    const TextSelection *selections[]={saved,active,matches};
    HighlightBounds bounds[192];
    int count=0,y0=READER_BODY_Y+engine_viewport_height(),y1=READER_BODY_Y;
    for(unsigned set=0;set<3;set++)if(selections[set]) {
        const TextSelection *group=selections[set];
        for(int i=0;i<group->count && i<64;i++)
            if(highlight_bound(bounds+count,group->rects[i])) {
                if(bounds[count].y0<y0)y0=bounds[count].y0;
                if(bounds[count].y1>y1)y1=bounds[count].y1;
                count++;
            }
    }
    /* Union rectangles on each affected scanline; applying contrast twice
       would turn a selected word back to dark text on a light background. */
    for(int y=y0;y<y1;y++) {
        short edges[WIDTH+1]={0};
        int left=572,right=28;
        for(int i=0;i<count;i++)if(y>=bounds[i].y0 && y<bounds[i].y1) {
            edges[bounds[i].x0]++;edges[bounds[i].x1]--;
            if(bounds[i].x0<left)left=bounds[i].x0;
            if(bounds[i].x1>right)right=bounds[i].x1;
        }
        int inside=0;
        for(int x=left;x<right;x++)if((inside+=edges[x])>0) {
            unsigned char *pixel=ui_pixels+y*WIDTH+x;
            *pixel=selection_tone(*pixel);
        }
    }
}
static void annotations_draw_with_matches(const TextSelection *matches) {
    if (!reader_ui.annotation_count) {
        paint_highlight_union(NULL,reader_ui.selecting ? &reader_ui.selection : NULL,matches);
        return;
    }
    if (reader_ui.shading_page != page || reader_ui.shading_notes != reader_ui.annotation_count ||
        reader_ui.shading_epoch != reader_ui.layout_epoch || reader_ui.shading_zoom != zoom || reader_ui.shading_panx != panx ||
        reader_ui.shading_pany != pany) {
        reader_ui.saved_shading.count = 0;
        ReaderPosition pos;
        if (current >= 0 && engine_position(page, &pos)) {
            for (int i = 0; i < reader_ui.annotation_count && reader_ui.saved_shading.count < 64; i++)
                if (reader_ui.annotations[i].position.chapter == pos.chapter) {
                    TextSelection found;
                    if (engine_find_text(page, reader_ui.annotations[i].text, READER_BODY_W, engine_viewport_height(), zoom, panx, pany,
                                         &found))
                        for (int j = 0; j < found.count && reader_ui.saved_shading.count < 64; j++)
                            reader_ui.saved_shading.rects[reader_ui.saved_shading.count++] = found.rects[j];
                }
        }
        reader_ui.shading_page = page;
        reader_ui.shading_notes = reader_ui.annotation_count;
        reader_ui.shading_epoch = reader_ui.layout_epoch;
        reader_ui.shading_zoom = zoom;
        reader_ui.shading_panx = panx;
        reader_ui.shading_pany = pany;
    }
    paint_highlight_union(&reader_ui.saved_shading,
                           reader_ui.selecting ? &reader_ui.selection : NULL,matches);
}

static int annotations_write(void) {
    if (current < 0)
        return 0;
    char path[2048];
    snprintf(path, sizeof(path), "%s/books/%016llx.notes-v1", data_root,
             (unsigned long long)library[current].id);
    return atomic_write(path, reader_ui.annotations, sizeof(Annotation) * (size_t)reader_ui.annotation_count);
}
