#include "../../../tools/sdk/lumen_geometry.h"

enum SelectionAction { SELECTION_NONE, SELECTION_COPY, SELECTION_PASTE, SELECTION_AI,
                       SELECTION_WIKI, SELECTION_CONTEXT, SELECTION_MARK, SELECTION_DICTIONARY };
enum { SELECTION_HEIGHT=65, SELECTION_CELL=87 };
typedef struct {
    enum SelectionAction actions[6];
    int count,x,y,paste_enabled,anchor_x,anchor_top,anchor_bottom,limit;
} SelectionMenu;
static int selection_app_available(PackageProvider role) {
    int app=app_package_find(app_package_provider(role));
    return app>=0 && app!=(int)active_app() && app_package_foreground(app);
}
static int selection_dictionary_word(const char *text,size_t bytes) {
    if(!text || !bytes || bytes>128)return 0;
    int seen=0,gap=0;
    const char *end=text+bytes;
    while(text<end && *text) {
        unsigned c=glyph(&text);
        int space=c<=32 || c==0xA0 || (c>=0x2000 && c<=0x200B) ||
                  c==0x202F || c==0x205F || c==0x3000;
        if(space){gap=seen;continue;}
        if(gap)return 0;
        if((c>='a' && c<='z') || (c>='A' && c<='Z') || (c>=0xC0 && c<=0x24F))seen=1;
    }
    return seen;
}
static SelectionMenu selection_menu(int book,int has_text,int can_paste,int dictionary,int center,
                                    int top,int bottom,int limit) {
    SelectionMenu menu={.anchor_x=center,.anchor_top=top,.anchor_bottom=bottom,.limit=limit};
    if(has_text)menu.actions[menu.count++]=SELECTION_COPY;
    if(!book)menu.actions[menu.count++]=SELECTION_PASTE;
    menu.paste_enabled=can_paste;
    if(has_text && dictionary)menu.actions[menu.count++]=SELECTION_DICTIONARY;
    if(has_text && selection_app_available(PROVIDER_ASSISTANT))menu.actions[menu.count++]=SELECTION_AI;
    if(has_text && selection_app_available(PROVIDER_ENCYCLOPEDIA))menu.actions[menu.count++]=SELECTION_WIKI;
    if(has_text && book) {
        menu.actions[menu.count++]=SELECTION_CONTEXT;
        menu.actions[menu.count++]=SELECTION_MARK;
    }
    int w=menu.count*SELECTION_CELL+12;
    menu.x=center-w/2;
    if(menu.x<20)menu.x=20;
    if(menu.x+w>WIDTH-20)menu.x=WIDTH-20-w;
    menu.y=lumen_popup_y(top,bottom,60,limit,SELECTION_HEIGHT);
    return menu;
}
static void selection_menu_draw(SelectionMenu menu) {
    if(!menu.count)return;
    const int icons[]={0,IC_COPY,IC_PASTE,IC_SPARKLE,IC_GLOBE,IC_CONTEXT,IC_HIGHLIGHT,IC_DICTIONARY};
    const char *labels[]={"","Kopieren","Einfügen","AI","Wikipedia","Context","Markieren","Wörterbuch"};
    const char *context[]={"Kontext","Context","Contexte"};
    const char *assistant[]={"KI","AI","IA"};
    int lang=options[OPT_LANGUAGE];
    if(lang<0 || lang>2)lang=0;
    raised_surface(menu.x,menu.y,menu.count*SELECTION_CELL+12,SELECTION_HEIGHT);
    for(int i=0;i<menu.count;i++) {
        int left=menu.x+6+i*SELECTION_CELL;
        enum SelectionAction action=menu.actions[i];
        if(i)rect(left,menu.y+15,1,35,0);
        icon_sized(left+(SELECTION_CELL-30)/2,menu.y+5,icons[action],30);
        const char *label=action==SELECTION_CONTEXT ? context[lang] :
                          action==SELECTION_AI ? assistant[lang] : tr(labels[action]);
        type_centered(left+2,menu.y+37,SELECTION_CELL-4,21,label,
                      action==SELECTION_PASTE && !menu.paste_enabled ? UI_SECONDARY : UI_CONTROL);
    }
}
static enum SelectionAction selection_menu_action(SelectionMenu menu,int x,int y) {
    int offset=x-menu.x-6;
    if(y<menu.y || y>=menu.y+SELECTION_HEIGHT || offset<0 || offset>=menu.count*SELECTION_CELL)
        return SELECTION_NONE;
    enum SelectionAction action=menu.actions[offset/SELECTION_CELL];
    return action==SELECTION_PASTE && !menu.paste_enabled ? SELECTION_NONE : action;
}
enum { DICTIONARY_WIDTH=364, DICTIONARY_LINES=4, DICTIONARY_MAX_PAGES=64 };
static struct {
    int active,editor,x,y,height,page,pages;
    int offsets[DICTIONARY_MAX_PAGES];
    char word[129], definition[2048];
} dictionary_card;

static void dictionary_card_open(SelectionMenu menu,const char *selected,int editor) {
    size_t bytes=strlen(selected);
    if(!selection_dictionary_word(selected,bytes))return;
    dictionary_card.active=1;dictionary_card.editor=editor;dictionary_card.page=0;
    const char *start=selected,*end=selected+bytes;
    while(start<end && (unsigned char)*start<=32)start++;
    while(end>start && (unsigned char)end[-1]<=32)end--;
    snprintf(dictionary_card.word,sizeof(dictionary_card.word),"%.*s",(int)(end-start),start);
    const char *definition=dictionary_lookup(dictionary_card.word,options[OPT_LANGUAGE],NULL);
    char translation[420];
    if(!definition && dictionary_translate(dictionary_card.word,options[OPT_LANGUAGE],translation,sizeof(translation)))
        definition=translation;
    snprintf(dictionary_card.definition,sizeof(dictionary_card.definition),"%s",
             definition ? definition : tr("Kein Eintrag im Offline-Wörterbuch."));
    const Font *font=ui_font(UI_BODY);
    const char *next=dictionary_card.definition;
    int rows=0;
    dictionary_card.pages=0;
    while(*next && dictionary_card.pages<DICTIONARY_MAX_PAGES) {
        dictionary_card.offsets[dictionary_card.pages++]=next-dictionary_card.definition;
        int n=wrapped_emphasis(-1,0,next,font,DICTIONARY_WIDTH-34,DICTIONARY_LINES,0,0,&next);
        if(n>rows)rows=n;
    }
    dictionary_card.height=52+rows*(font->h-4)+12+(dictionary_card.pages>1 ? 44 : 0);
    dictionary_card.x=menu.anchor_x-DICTIONARY_WIDTH/2;
    if(dictionary_card.x<14)dictionary_card.x=14;
    if(dictionary_card.x+DICTIONARY_WIDTH>WIDTH-14)dictionary_card.x=WIDTH-14-DICTIONARY_WIDTH;
    dictionary_card.y=lumen_popup_y(menu.anchor_top,menu.anchor_bottom,60,menu.limit,dictionary_card.height);
    pressed=-1;
}
static void dictionary_card_draw(void) {
    if(!dictionary_card.active)return;
    const int x=dictionary_card.x,y=dictionary_card.y,w=DICTIONARY_WIDTH;
    raised_surface(x,y,w,dictionary_card.height);
    icon_sized(x+13,y+10,IC_DICTIONARY,28);
    drawtext_raw(x+48,y+9,dictionary_card.word,ui_font(UI_HEADING),w-101);
    icon_sized(x+w-37,y+12,IC_CLOSE,24);
    rect(x+15,y+46,w-30,1,0);
    wrapped_raw(x+17,y+53,dictionary_card.definition+dictionary_card.offsets[dictionary_card.page],
                ui_font(UI_BODY),w-34,DICTIONARY_LINES);
    if(dictionary_card.pages>1) {
        int bottom=y+dictionary_card.height-44;
        if(dictionary_card.page>0)icon_sized(x+17,bottom+9,IC_PREV,26);
        if(dictionary_card.page+1<dictionary_card.pages)icon_sized(x+w-43,bottom+9,IC_NEXT,26);
        char counter[24];snprintf(counter,sizeof(counter),"%d / %d",dictionary_card.page+1,dictionary_card.pages);
        type_centered(x+61,bottom,w-122,44,counter,UI_CONTROL);
    }
}
static void dictionary_card_close(void);
static int dictionary_card_input(const Input *in) {
    if(!dictionary_card.active)return 0;
    if(in->kind==INPUT_DOWN || in->kind==INPUT_HOLD || in->kind==INPUT_MOVE)return 2;
    if(in->kind!=INPUT_TAP && in->kind!=INPUT_SWIPE)return 0;
    int x=in->x-dictionary_card.x,y=in->y-dictionary_card.y;
    if(x<0 || y<0 || x>=DICTIONARY_WIDTH || y>=dictionary_card.height ||
       (y<45 && x>=DICTIONARY_WIDTH-49)) {
        dictionary_card_close();
        return 1;
    }
    int delta=0;
    if(in->kind==INPUT_SWIPE)delta=in->dy<0 || in->dx<0 ? 1 : -1;
    else if(y>=dictionary_card.height-44) {
        if(x<62)delta=-1;
        if(x>=DICTIONARY_WIDTH-62)delta=1;
    }
    int page=dictionary_card.page+delta;
    if(page>=0 && page<dictionary_card.pages)dictionary_card.page=page;
    return 1;
}
static void selection_open_app(const char *key,const char *operation,const char *text);
static void selection_send_intent(const char *operation,const char *text,int lookup);
