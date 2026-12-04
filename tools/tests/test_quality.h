/* Output-equivalence checks for hot rendering paths and shared row contracts. */
static void reference_text(int x, int y, const char *s, const Font *f, int maxw) {
    y += ui_y_offset;
    int start = x;
    while (*s) {
        unsigned c = glyph(&s);
        if (c == '\n')
            break;
        int a = glyph_advance(f, c);
        if (x + a > start + maxw)
            break;
        const unsigned char *p = glyph_pixels(f, c);
        for (int j = 0; j < f->h && y + j < HEIGHT; j++)
            if (y + j >= 0)
                for (int i = 0; i < f->w && x + i < WIDTH; i++)
                    if (x + i >= 0 && p[j * f->w + i] < 255) {
                        int v = p[j * f->w + i], old = ui_pixels[(y + j) * WIDTH + x + i];
                        int color = ink_color == 0 && f == &caption ? UI_SECONDARY_INK
                                    : ink_color < 0                 ? 0
                                                                    : ink_color;
                        ui_pixels[(y + j) * WIDTH + x + i] = old + (color - old) * (255 - v) / 255;
                    }
        x += a;
    }
}
static void quality_tests(void) {
    static unsigned char expected[WIDTH * HEIGHT], cached[WIDTH * HEIGHT];
    const Font *faces[] = {&small, &body, &title, &editorial, &caption};
    /* Full atlas hashes from the canonical uncompressed font_data.h. This
       ensures every packed pixel, including non-Latin glyphs, survives. */
    const uint64_t raw_hash[]={UINT64_C(0x19a7c97d3dbe018f),UINT64_C(0x3febb0b13eb35337),
        UINT64_C(0x74c873742d50c77c),UINT64_C(0x4381e60703be6664),UINT64_C(0xc01b6dc1b9410bfc)};
    for(unsigned f=0;f<sizeof(faces)/sizeof(*faces);f++) {
        const Font *font=faces[f];
        uint64_t hash=UINT64_C(14695981039346656037);
        for(unsigned c=0;c<sizeof(small_advance);c++) {
            const unsigned char *p=glyph_pixels(font,c);
            for(int i=0;i<font->w*font->h;i++)hash=(hash^p[i])*UINT64_C(1099511628211);
        }
        assert(hash==raw_hash[f]);
    }
    puts("PASS all packed font atlases reproduce the exact original pixels.");
    const char *texts[] = {"Ag Wi-Fi 07:04", "Öl, cœur, français · 20%", "sin(π/3) + √25", "    ",
                           "A\nB"};
    for (int f = 0; f < 5; f++)
        for (int t = 0; t < 5; t++)
            for (int edge = 0; edge < 4; edge++) {
                int x = edge == 0   ? -9
                        : edge == 1 ? 580
                                    : 23,
                    y = edge == 2   ? -17
                        : edge == 3 ? 788
                                    : 120;
                ink_color = t == 1 ? 112 : 0;
                ui_y_offset = edge == 2 ? 3 : 0;
                memset(ui_pixels, 233, sizeof(ui_pixels));
                reference_text(x, y, texts[t], faces[f], 520);
                memcpy(expected, ui_pixels, sizeof(expected));
                memset(ui_pixels, 233, sizeof(ui_pixels));
                drawtext_raw(x, y, texts[t], faces[f], 520);
                assert(!memcmp(expected, ui_pixels, sizeof(expected)));
            }
    ink_color = ui_y_offset = 0;
    for (int h = 68; h <= 113; h++)
        for (int lines = 1; lines <= 2; lines++) {
            ListLayout l = list_layout(28, 150, 544, h, 1, 76, lines, 1, &small);
            assert(l.x == 84 && l.x + l.width <= 496 && l.icon_y >= 154);
            assert(l.detail_y >= l.title_y + l.title_h && l.detail_y + l.detail_h < 150 + h);
            assert(l.action_y >= 150 && l.action_y + 44 <= 150 + h);
        }
    /* The cache retains exact dither phase and notices atomic cover replacement. */
    Book book = {0};
    book.id = 0x123456;
    snprintf(book.title, sizeof(book.title), "Cache test");
    char dir[2048];
    snprintf(dir, sizeof(dir), "%s/covers", data_root);
    mkdir(dir, 0700);
    char path[2048];
    library_cover_path(&book, path, sizeof(path));
    unsigned char pgm[120 * 164 + 32];
    const char *header = "P5\n120 164\n255\n";
    size_t head = strlen(header);
    memcpy(pgm, header, head);
    for (int i = 0; i < 120 * 164; i++)
        pgm[head + i] = i % 239;
    assert(atomic_write(path, pgm, head + 120 * 164));
    memset(ui_pixels, 255, sizeof(ui_pixels));
    cover_size(&book, 28, 150, 140, 191);
    memcpy(cached, ui_pixels, sizeof(cached));
    memset(ui_pixels, 255, sizeof(ui_pixels));
    cover_size(&book, 28, 150, 140, 191);
    assert(!memcmp(cached, ui_pixels, sizeof(cached)));
    for (int i = 0; i < 120 * 164; i++)
        pgm[head + i] = 255 - pgm[head + i];
    assert(atomic_write(path, pgm, head + 120 * 164));
    memset(ui_pixels, 255, sizeof(ui_pixels));
    cover_size(&book, 28, 150, 140, 191);
    assert(memcmp(cached, ui_pixels, sizeof(cached)));
    /* A 2:1 source fits the slot without cropping or stretching, aligned
       close to the progress meter. Crop to fill uses the same slot instead. */
    unsigned char wide[120*60+32];
    const char *wide_header="P5\n120 60\n255\n";
    size_t wide_head=strlen(wide_header);
    memcpy(wide,wide_header,wide_head);
    memset(wide+wide_head,80,120*60);
    assert(atomic_write(path,wide,wide_head+120*60));
    memset(ui_pixels,255,sizeof(ui_pixels));
    cover_draw_mode(&book,28,150,169,241,0,COVER_FIT);
    assert(ui_pixels[(150+130)*WIDTH+112]==255);
    assert(ui_pixels[(150+200)*WIDTH+112]<150);
    memcpy(cached,ui_pixels,sizeof(cached));
    memset(ui_pixels,255,sizeof(ui_pixels));
    cover_draw_mode(&book,28,150,169,241,0,COVER_FIT);
    assert(!memcmp(cached,ui_pixels,sizeof(cached)));
    cover_draw_mode(&book,28,150,169,241,0,COVER_CROP);
    assert(ui_pixels[(150+130)*WIDTH+112]<150);
    unlink(path);
    cover_tiles_clear();
    assert(app_package_installed(app_package_find("lumen.2048")));
    assert(app_package_installed(app_package_find("lumen.solitaire")));
    activate_app(app_package_find("lumen.maze"));
    settle_app();
    assert(strstr(app_process_frame(),"\"id\":\"help\""));
    /* Weather imports the existing cache directly. */
    extra_write_text("weather.json",
                     "{\"current\":{\"temperature_2m\":18,\"weather_code\":0,\"apparent_"
                     "temperature\":17,\"wind_speed_10m\":4,\"is_day\":1},\"daily\":{\"time\":[\"2026-11-12\"]}}");
    activate_app(app_package_find("lumen.weather"));
    settle_app();
    assert(strstr(app_process_frame(),"18 °C"));
    ui_draw();
    activate_app(app_package_find("lumen.calculator"));editor_ui.keyboard=0;alarm_ring=power_menu=0;
    ui_message("Notification test");
    for(int i=0;i<100 && !notification_visible();i++){usleep(5000);notification_poll();}
    assert(notification_visible());ui_draw();
    Input down={.kind=INPUT_DOWN,.x=550,.y=95},up=down;up.kind=INPUT_TAP;
    ui_input(&down);ui_input(&up);
    for(int i=0;i<100 && notification_visible();i++){usleep(5000);notification_poll();}
    assert(active_app()==app_package_find("lumen.calculator") && !notification_visible());
    ui_message("Capture test");
    for(int i=0;i<100 && !notification_visible();i++){usleep(5000);notification_poll();}
    assert(notification_visible());ui_draw();ui_input(&down);
    notification_dismiss();up.x=300;up.y=600;ui_input(&up);assert(active_app()==app_package_find("lumen.calculator"));
    assert(image_contrast(128)==128 && image_contrast(80)<80 && image_contrast(180)>180);
    /* Cached compact icons must never damage the framebuffer scratch area. */
    memset(ui_pixels,237,sizeof(ui_pixels));
    icon(70,200,IC_BACK);memcpy(expected,ui_pixels,sizeof(expected));
    for(int yy=0;yy<HEIGHT;yy++)for(int xx=0;xx<WIDTH;xx++)
        if(xx<74 || xx>=110 || yy<204 || yy>=240)assert(ui_pixels[yy*WIDTH+xx]==237);
    memset(ui_pixels,237,sizeof(ui_pixels));icon(70,200,IC_BACK);
    assert(!memcmp(expected,ui_pixels,sizeof(expected)));
    assert(dropdown_option_icon(2001,0,"Buch")==IC_BOOK);
    assert(dropdown_option_icon(2001,1,"Löschen")==IC_TRASH);
    /* Native import boundary: atomic output, cached reuse and invalidation. */
    char importer[2048], source[2048], imported[2048];
    snprintf(importer,sizeof(importer),"%s/fake-converter.sh",data_root);
    snprintf(source,sizeof(source),"%s/source.kfx",data_root);
    const char *script="#!/bin/sh\nprintf 'synthetic epub fixture' > \"$2\"\n";
    assert(atomic_write(importer,script,strlen(script)));chmod(importer,0700);
    assert(atomic_write(source,"original",8));
    Book fake={.id=0x123456,.size=8,.modified=7,.protected_format=1};
    snprintf(fake.path,sizeof(fake.path),"%s",source);strcpy(fake.format,"kfx");
    setenv("LUMEN_KFX_CONVERTER",importer,1);
    assert(library_supported(&fake));assert(amazon_prepare(&fake,imported,sizeof(imported)));
    unlink(importer);unsetenv("LUMEN_KFX_CONVERTER");
    assert(amazon_prepare(&fake,imported,sizeof(imported)));
    fake.modified++;assert(!library_import_path(&fake,imported,sizeof(imported)));
    unlink(source);
    puts("PASS quality: 100 pixel-identical clipped text cases, shared row geometry, exact cover "
         "cache/invalidation, non-overlapping game actions and package-owned weather cache migration.");
}
