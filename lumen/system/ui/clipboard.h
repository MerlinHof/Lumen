static int text_editable_hit(const Input *in) {
    if (editor_ui.keyboard)
        return keyboard_multiline() ? (in->y >= 54 && in->y < 458) : (in->y >= 452 && in->y < 501);
    return 0;
}
/* Shared editable-text clipboard and word selection. UI buttons never become selection targets. */
static int clip_s, clip_e;
static char clipboard_text[8192], clip_source[8192];
static void selection_span(int left, int top, const Font *font, const char *text, int start,
                           int end, int first, int last, int width) {
    if (last <= start || first >= end)
        return;
    int a = first > start ? first : start, b = last < end ? last : end;
    char prefix[8192];
    snprintf(prefix, sizeof(prefix), "%.*s", a - start, text + start);
    int x = left + textwidth_raw(prefix, font);
    snprintf(prefix, sizeof(prefix), "%.*s", b - start, text + start);
    int right = left + textwidth_raw(prefix, font);
    if (right > left + width)
        right = left + width;
    selection_contrast(x,top,right-x,font->h-4);
}
static int clip_anchor,clip_dragged,clip_x,clip_y,clip_word;
static SelectionMenu clipboard_menu(void) {
    int dictionary=clip_e>clip_s && selection_dictionary_word(clip_source+clip_s,(size_t)(clip_e-clip_s));
    if(!keyboard_multiline())return selection_menu(0,clip_e>clip_s,*clipboard_text!=0,dictionary,clip_x,452,501,501);
    if(clip_e==clip_s)
        return selection_menu(0,0,*clipboard_text!=0,0,clip_x,clip_y-13,clip_y+13,458);
    int top=458,bottom=54;
    for(int r=0;r<14 && editor_first18+r<editor_count18;r++) {
        FlowLine line=editor_lines18[editor_first18+r];
        if(clip_e<=line.start || clip_s>=line.end)continue;
        int y=54+r*29;
        if(y<top)top=y;
        if(y+29>bottom)bottom=y+29;
    }
    if(top<60)top=60;
    return selection_menu(0,clip_e>clip_s,*clipboard_text!=0,dictionary,clip_x,top,bottom,458);
}
static void clipboard_draw(void) {
    if (!editor_ui.clip_active)
        return;
    if (editor_ui.keyboard && keyboard_multiline()) {
        for (int r = 0; r < 14 && editor_first18 + r < editor_count18; r++) {
            FlowLine line = editor_lines18[editor_first18 + r];
            selection_span(28 + (editor_ui.line_numbers ? 20 : 0), 54 + r * 29, &small, editor_ui.edit,
                           line.start, line.end, clip_s, clip_e,
                           544 - (editor_ui.line_numbers ? 20 : 0));
        }
    } else if (editor_ui.keyboard)
        selection_span(28, 459, &body, editor_ui.edit, editor_ui.keyboard_view18, strlen(editor_ui.edit), clip_s, clip_e, 535);
    if (editor_ui.clip_active == 1 || dictionary_card.active)
        return;
    selection_menu_draw(clipboard_menu());
}
static char *clipboard_edit_buffer18(void) {
    return editor_ui.keyboard ? editor_ui.edit : NULL;
}
static int *clipboard_edit_cursor18(void) {
    return &editor_ui.note_cursor;
}
static void clipboard_paste(void) {
    if (!clipboard_edit_buffer18() || !*clipboard_text) {
        ui_message("Zum Einfügen zuerst ein Textfeld öffnen.");
        return;
    }
    if (!text_insert(clipboard_edit_buffer18(), keyboard_capacity(),
                     clipboard_edit_cursor18(), clipboard_text))
        ui_message("Text passt nicht in dieses Feld.");
}
static int clipboard_position(int x, int y) {
    if (editor_ui.keyboard) {
        if (keyboard_multiline())
            editor_place18(x, y);
        else
            keyboard_place18(x);
        return editor_ui.note_cursor;
    }
    return 0;
}
/* A caret hit is allowed to snap to line ends. Word selection is not:
 * check the actual glyph cell, excluding spaces and empty rows. */
static int clipboard_space(unsigned c) {
    return c<=32 || c==0xA0 || (c>=0x2000 && c<=0x200B) ||
           c==0x202F || c==0x205F || c==0x3000;
}
static int clipboard_word_at(int x,int y) {
    const char *p=editor_ui.edit+editor_ui.keyboard_view18;
    const char *end=editor_ui.edit+strlen(editor_ui.edit);
    int left=28,top=459;
    const Font *font=&body;
    if(keyboard_multiline()) {
        editor_layout18();
        int slot=(y-54)/29,row=editor_first18+slot;
        if(row>=editor_count18)return -1;
        FlowLine line=editor_lines18[row];
        p=editor_ui.edit+line.start;end=editor_ui.edit+line.end;
        left+=editor_ui.line_numbers ? 20 : 0;
        top=54+slot*29;font=&small;
    }
    if(x<left || x>=563 || y<top || y>=top+font->h)return -1;
    while(p<end) {
        const char *next=p;
        unsigned c=glyph(&next);
        left+=glyph_advance(font,c);
        if(x<left)return clipboard_space(c) ? -1 : (int)(p-editor_ui.edit);
        p=next;
    }
    return -1;
}
static int clipboard_input(const Input *in) {
    if (editor_ui.clip_active == 1) {
        if (in->kind == INPUT_MOVE || in->kind == INPUT_TAP || in->kind == INPUT_SWIPE) {
            int end = clipboard_position(in->x, in->y);
            clip_s = end < clip_anchor ? end : clip_anchor;
            clip_e = end > clip_anchor ? end : clip_anchor;
            clip_dragged |= end != clip_anchor;
            if (in->kind != INPUT_MOVE) {
                if (!clip_dragged && clip_word>=0) {
                    clip_s=clip_e=clip_word;
                    while(clip_s>0) {
                        int prev=text_boundary(clip_source,(size_t)clip_s-1);
                        const char *p=clip_source+prev;
                        if(clipboard_space(glyph(&p)))break;
                        clip_s=prev;
                    }
                    const char *p=clip_source+clip_e;
                    while(*p) {
                        const char *q=p;
                        if(clipboard_space(glyph(&q)))break;
                        p=q;
                    }
                    clip_e=p-clip_source;
                }
                editor_ui.clip_active = 2;
                pressed = -1;
            }
            return 1;
        }
        return 1;
    }
    if(editor_ui.clip_active==2) {
        if(in->kind==INPUT_TAP || in->kind==INPUT_SWIPE) {
            SelectionMenu menu=clipboard_menu();
            enum SelectionAction action=in->kind==INPUT_TAP ? selection_menu_action(menu,in->x,in->y) : SELECTION_NONE;
            if(action==SELECTION_DICTIONARY) {
                char word[129];
                snprintf(word,sizeof(word),"%.*s",clip_e-clip_s,clip_source+clip_s);
                dictionary_card_open(menu,word,1);
                return 1;
            }
            editor_ui.clip_active=0;
            if(action==SELECTION_PASTE) {
                char *buffer=clipboard_edit_buffer18();
                if(buffer && strlen(buffer)-(size_t)(clip_e-clip_s)+strlen(clipboard_text)<keyboard_capacity()) {
                    text_erase(buffer,clipboard_edit_cursor18(),clip_s,clip_e);
                    clipboard_paste();
                } else ui_message("Text passt nicht in dieses Feld.");
            } else if(action!=SELECTION_NONE) {
                char selected[sizeof(clip_source)];
                memcpy(selected,clip_source+clip_s,(size_t)(clip_e-clip_s));
                selected[clip_e-clip_s]=0;
                if(action==SELECTION_COPY) {
                    snprintf(clipboard_text,sizeof(clipboard_text),"%s",selected);
                    ui_message("Kopiert.");
                } else if(action==SELECTION_AI)selection_open_app(app_package_provider(PROVIDER_ASSISTANT),"selection",selected);
                else if(action==SELECTION_WIKI)selection_open_app(app_package_provider(PROVIDER_ENCYCLOPEDIA),"search",selected);
            }
        }
        return in->kind==INPUT_DOWN || in->kind==INPUT_MOVE || in->kind==INPUT_TAP ||
               in->kind==INPUT_SWIPE || in->kind==INPUT_HOLD;
    }
    if (in->kind != INPUT_HOLD || active_app()==document_provider() || !text_editable_hit(in))
        return 0;
    if (editor_ui.keyboard && (text_input_spec(editor_ui.keyboard_target).secret || editor_ui.keyboard_target == 176))
        return 0;
    char *buffer = clipboard_edit_buffer18();
    if (!buffer)
        return 0;
    clip_x=in->x;clip_y=in->y;
    clip_word=clipboard_word_at(in->x,in->y);
    clip_anchor = clipboard_position(in->x, in->y);
    clip_s = clip_e = clip_anchor;
    clip_dragged = 0;
    snprintf(clip_source, sizeof(clip_source), "%s", buffer);
    editor_ui.clip_active = 1;
    pressed = -1;
    return 1;
}
