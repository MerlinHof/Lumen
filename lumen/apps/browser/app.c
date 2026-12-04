#include "lumen_app.h"
#include "lumen_http.h"
#include "lumen_worker.h"
#include "lumen_markup.h"
#include <ctype.h>
#include <strings.h>
#include "web_engine.h"
#include "markup.h"
#include "search.h"

enum { WEB_X=8, WEB_Y=56, WEB_W=WEB_VIEW_WIDTH, WEB_H=WEB_VIEW_HEIGHT, WEB_LINKS=64, WEB_HISTORY=32, WEB_ACTIONS=96 };
typedef struct {
    int x,y,w,h;
    char url[WEB_URL];
} WebLink;
typedef struct {
    int page,pages,links,http_status,readable,browser_error;
    char title[128],url[WEB_URL];
    WebLink link[WEB_LINKS];
    int field_count;
    WebField fields[WEB_FIELDS];
    char next_url[WEB_URL],post[WEB_POST];
} WebPage;
static WebPage displayed;
static char history[WEB_HISTORY][WEB_URL],requested[WEB_URL],requested_body[WEB_POST];
static char search_query[WEB_URL];
static int history_count,history_at=-1,history_target;
static int document_slot=-1,raster_slot=1,work_document,work_raster,work_page;
enum {WEB_PAGE, WEB_NAVIGATE, WEB_SCRIPT};
static int operation,error,source_slot=-1,work_source;
static WebAction actions[WEB_ACTIONS],work_action;
static int action_count,editing,edit_submit,redirect_chain;
static pid_t worker;

static const char *word(const char *de,const char *en,const char *fr) {
    return lumen_language==1 ? en : lumen_language==2 ? fr : de;
}
static void cache_name(char out[24],const char *purpose,int slot) {
    snprintf(out,24,"browser-%s-%d",purpose,slot);
}
static int cache_path(char out[4096],const char *leaf) {
    const char *root=getenv("LUMEN_APP_DATA");
    if(!root || !*root)return 0;
    int n=snprintf(out,4096,"%s/%s",root,leaf);
    return n>0 && n<4096;
}
static int compare_link(const void *left,const void *right) {
    const WebLink *a=left,*b=right;
    return a->y!=b->y ? a->y-b->y : a->x-b->x;
}
static const char *render_origin;
static int64_t render_resource_end;
static int render_cache_slot,render_css_next;
enum { WEB_CSS_CACHE=8 };
typedef struct {char url[WEB_URL],final[WEB_URL],text[WEB_CSS+1];} WebStylesheet;
static void stylesheet_name(char out[32],int slot,int index) {
    snprintf(out,32,"browser-css-%d-%d",slot,index);
}
char *web_engine_stylesheet(const char *ref,const char *base,char final[1024]) {
    if(!render_origin || !web_resource_url(base && url_valid(base) ? base : render_origin,ref,final))return NULL;
    WebStylesheet *sheet=malloc(sizeof(*sheet));
    if(!sheet)return NULL;
    char name[32];
    for(int i=0;i<WEB_CSS_CACHE;i++) {
        stylesheet_name(name,render_cache_slot,i);
        size_t bytes=0;
        if(lumen_storage_read(name,sheet,sizeof(*sheet),&bytes) && bytes>2*WEB_URL &&
           sheet->url[WEB_URL-1]==0 && !strcmp(sheet->url,final) &&
           sheet->final[WEB_URL-1]==0 && sheet->text[bytes-2*WEB_URL-1]==0) {
            snprintf(final,WEB_URL,"%s",sheet->final);
            char *body=strdup(sheet->text);
            free(sheet);
            return body;
        }
    }
    memset(sheet,0,2*WEB_URL);
    snprintf(sheet->url,WEB_URL,"%s",final);
    char *body=script_time()<render_resource_end ? malloc(WEB_CSS+WEB_URL+48) : NULL;
    if(body && lumen_http_page((LumenHttpRequest){.url=final,.timeout=4,.redirects=3,.compressed=1,
             .allow_http=!strncmp(final,"http://",7),.user_agent=mobile_agent},body,
             WEB_CSS+WEB_URL+48,sheet->final,WEB_URL)==LUMEN_HTTP_OK &&
             strlen(body)<=WEB_CSS && url_valid(sheet->final)) {
        size_t bytes=strlen(body)+1;
        memcpy(sheet->text,body,bytes);
        stylesheet_name(name,render_cache_slot,render_css_next++%WEB_CSS_CACHE);
        lumen_storage_write(name,sheet,2*WEB_URL+bytes);
        snprintf(final,WEB_URL,"%s",sheet->final);
        free(sheet);
        return body;
    }
    free(sheet);free(body);
    return NULL;
}
unsigned char *web_engine_svg(const unsigned char *bytes,size_t size,size_t *length) {
    *length=0;
    const char *tool=getenv("LUMEN_DOCUMENT_TOOL");
    if(!tool || !size || size>WEB_IMAGE || !memmem(bytes,size,"<svg",4) || script_time()>=render_resource_end)
        return NULL;
    char input[4096],output[4096];
    const char *source="browser-vector.svg",*result="browser-vector.png";
    if(!cache_path(input,source) || !cache_path(output,result) || !lumen_storage_write(source,bytes,size))return NULL;
    lumen_storage_delete(result);
    pid_t child=fork();
    if(!child) {
        alarm(2);
        execl(tool,tool,"--raster-svg",input,output,(char *)NULL);
        _exit(127);
    }
    int converted=wait_success(child);
    lumen_storage_delete(source);
    unsigned char *raster=converted ? malloc(2*WEB_IMAGE) : NULL;
    if(raster && !lumen_storage_read(result,raster,2*WEB_IMAGE,length)){free(raster);raster=NULL;}
    lumen_storage_delete(result);
    return raster;
}
unsigned char *web_engine_image(const char *ref,const char *base,size_t *length) {
    char url[WEB_URL];
    *length=0;
    if(!render_origin || script_time()>=render_resource_end ||
       !web_resource_url(base && url_valid(base) ? base : render_origin,ref,url))return NULL;
    FILE *file=tmpfile();
    if(!file)return NULL;
    unsigned char *buffer=malloc(WEB_IMAGE);
    if(buffer && lumen_http_download((LumenHttpRequest){.url=url,.timeout=3,.redirects=2,
       .allow_http=!strncmp(url,"http://",7),.user_agent=mobile_agent},fileno(file),WEB_IMAGE))
        *length=fread(buffer,1,WEB_IMAGE,file);
    fclose(file);
    if(!*length){free(buffer);buffer=NULL;}
    return buffer;
}
static int render(const char *html,const char *raster,int page,WebPage *result) {
    FILE *metadata=tmpfile();
    if(!metadata)return 0;
    const char *assets=getenv("LUMEN_APP_ASSETS");
    const char *legacy=getenv("LUMEN_LEGACY_DATA");
    char fallback[4096]="";
    if(legacy)snprintf(fallback,sizeof(fallback),"%s/../fonts/DroidSansFallbackFull.ttf",legacy);
    render_origin=result->url;
    render_resource_end=script_time()+6500;
    int rendered=web_engine_render(html,raster,page,WEB_W,WEB_H,assets,fallback,metadata);
    render_origin=NULL;
    if(rendered!=1 || fseek(metadata,0,SEEK_SET)){fclose(metadata);return 0;}
    char line[WEB_URL+80];
    int valid=fgets(line,sizeof(line),metadata) &&
              sscanf(line,"%d",&result->pages)==1 && result->pages>page && result->pages<=4096;
    while(fgets(line,sizeof(line),metadata)) {
        if(!valid || result->links==WEB_LINKS)continue;
        int x,y,right,bottom,offset=0;
        if(sscanf(line,"%d\t%d\t%d\t%d\t%n",&x,&y,&right,&bottom,&offset)!=4 || !offset ||
           x<0 || y<0 || right>WEB_W || bottom>WEB_H || right<=x || bottom<=y)continue;
        char *target=line+offset;
        target[strcspn(target,"\r\n")]=0;
        if(*target!='#' && strncmp(target,"lumen-control:",14) &&
           strncmp(target,"lumen-field:",12) && strncmp(target,"lumen-submit:",13) && !url_valid(target))continue;
        WebLink *link=&result->link[result->links++];
        *link=(WebLink){x,y,right-x,bottom-y,""};
        snprintf(link->url,sizeof(link->url),"%s",target);
    }
    fclose(metadata);
    qsort(result->link,(size_t)result->links,sizeof(result->link[0]),compare_link);
    return valid;
}
static int download_page(const char *url,const char *form,const char *origin,const char *name,WebPage *result) {
    char *body=malloc(WEB_BODY+WEB_URL+48);
    if(!body)return 0;
    int ok=lumen_http_page_status((LumenHttpRequest){.url=url,.form_post=form,.form_origin=origin,.redirects=5,.timeout=18,.compressed=1,.user_agent=mobile_agent,.cookie_jar=web_cookie_jar(),
        .allow_http=!strncmp(url,"http://",7)},body,WEB_BODY+WEB_URL+48,result->url,sizeof(result->url),&result->http_status)==LUMEN_HTTP_OK &&
        url_valid(result->url) && strlen(body)<=WEB_BODY;
    if(browser_google_search(url) &&
       (!ok || result->http_status>=400 || browser_google_interstitial(result->url,body))) {
        result->browser_error=WEB_GOOGLE_BLOCKED;
        ok=1;
    }
    if(ok && !result->browser_error && result->http_status<400)
        ok=*body && lumen_storage_write(name,body,strlen(body));
    free(body);
    return ok;
}
static int begin_request(int kind,int page,const char *url,int target,const char *body,const char *initiator,int readable_mode) {
    if(worker>0)return 0;
    if(kind==WEB_NAVIGATE ? !url_valid(url) : document_slot<0 || page<0 || page>=displayed.pages)return 0;
    if(kind==WEB_SCRIPT && (work_action.id<1 || work_action.id>=SCRIPT_NODES || action_count==WEB_ACTIONS))return 0;
    work_document=kind==WEB_PAGE ? document_slot : document_slot==0 ? 1 : 0;
    work_source=kind==WEB_NAVIGATE ? (source_slot==0 ? 1 : 0) : source_slot;
    work_raster=1-raster_slot;work_page=page;operation=kind;error=0;
    history_target=target;
    if(kind==WEB_NAVIGATE) {
        snprintf(requested,sizeof(requested),"%s",url);
        snprintf(requested_body,sizeof(requested_body),"%s",body ? body : "");
    }
    worker=lumen_worker_start();
    if(worker<0){worker=0;error=1;return 0;}
    if(!worker) {
        alarm(35);
        char html_name[24],readable_name[32],raster_name[24],source_name[24];
        char html[4096],readable[4096],raster[4096],source[4096];
        snprintf(html_name,sizeof(html_name),"browser-%d.html",work_document);
        snprintf(readable_name,sizeof(readable_name),"browser-readable-%d.html",work_document);
        cache_name(raster_name,"raster",work_raster);
        cache_name(source_name,"source",work_source);
        int ok=cache_path(raster,raster_name) && cache_path(html,html_name) &&
               cache_path(readable,readable_name) && cache_path(source,source_name);
        WebPage *result=calloc(1,sizeof(*result));
        if(!result)_exit(1);
        result->page=work_page;
        render_cache_slot=work_source;
        render_css_next=0;
        if(kind==WEB_NAVIGATE) {
            for(int i=0;i<WEB_CSS_CACHE;i++) {
                char cached[32];stylesheet_name(cached,render_cache_slot,i);
                lumen_storage_delete(cached);
            }
            char origin[WEB_URL]="";
            if(body && initiator && url_valid(initiator)) {
                const char *host=strstr(initiator,"://")+3;
                size_t length=(size_t)(host-initiator)+strcspn(host,"/?#");
                snprintf(origin,sizeof(origin),"%.*s",(int)length,initiator);
            }
            ok=ok && download_page(requested,body ? requested_body : NULL,*origin ? origin : NULL,source_name,result);
        }
        else {
            snprintf(result->title,sizeof(result->title),"%s",displayed.title);
            snprintf(result->url,sizeof(result->url),"%s",displayed.url);
        }
        if(kind!=WEB_PAGE && result->http_status<400 && !result->browser_error) {
            int replay=0;
            if(kind==WEB_SCRIPT){actions[action_count]=work_action;replay=action_count+1;}
            *result->title=0;
            ok=ok && ((kind==WEB_NAVIGATE && browser_result_page(source,html,readable,result->url,result->title)) ||
                       web_document(source,html,readable,result->url,result->title,actions,replay,
                                  result->fields,&result->field_count,result->next_url,result->post));
            if(!*result->title)snprintf(result->title,sizeof(result->title),"%.127s",result->url);
        }
        if(kind==WEB_PAGE) {
            result->field_count=displayed.field_count;
            memcpy(result->fields,displayed.fields,sizeof(result->fields));
        }
        if(ok && result->http_status<400 && !result->browser_error && !*result->next_url) {
            result->readable=kind==WEB_PAGE && readable_mode;
            ok=render(result->readable ? readable : html,raster,work_page,result);
            if(!ok && !work_page && !result->readable) {
                result->links=0;
                result->readable=1;
                ok=render(readable,raster,work_page,result);
            }
        }
        ok=ok && lumen_storage_write("browser-result.bin",result,sizeof(*result));
        free(result);_exit(ok ? 0 : 1);
    }
    return 1;
}
static int begin(int kind,int page,const char *url,int target) {
    return begin_request(kind,page,url,target,NULL,NULL,displayed.readable);
}
static void commit_navigation(void) {
    if(history_target>=0)history_at=history_target;
    else {
        history_count=history_at+1;
        if(history_count==WEB_HISTORY) {
            memmove(history,history+1,(WEB_HISTORY-1)*sizeof(history[0]));
            history_count--;
        }
        history_at=history_count++;
    }
    snprintf(history[history_at],sizeof(history[0]),"%s",displayed.url);
}
static void poll_worker(void) {
    int result=lumen_worker_poll(&worker);
    if(!result)return;
    size_t size;
    WebPage *next=malloc(sizeof(*next));
    int ok=result>0 && next && lumen_storage_read("browser-result.bin",next,sizeof(*next),&size) &&
        size==sizeof(*next) && next->links>=0 && next->links<=WEB_LINKS &&
        next->page==work_page && (next->browser_error || next->http_status>=400 || *next->next_url || next->pages>work_page);
    if(ok && *next->next_url) {
        char url[WEB_URL];snprintf(url,sizeof(url),"%s",next->next_url);
        lumen_storage_delete("browser-result.bin");
        if(++redirect_chain>5 || !begin_request(WEB_NAVIGATE,0,url,-1,*next->post ? next->post : NULL,next->url,0))error=1;
        free(next);
        return;
    }
    if(ok && next->browser_error)error=next->browser_error;
    else if(ok && next->http_status>=400)error=next->http_status;
    else if(ok) {
        displayed=*next;
        document_slot=work_document;raster_slot=work_raster;
        if(operation==WEB_NAVIGATE) {
            source_slot=work_source;action_count=0;
            commit_navigation();
        } else if(operation==WEB_SCRIPT)actions[action_count++]=work_action;
    } else error=1;
    free(next);
    lumen_storage_delete("browser-result.bin");
}
static const struct {
    const char *title,*domain,*url;
    int icon;
} shortcuts[]={
    {"Google Search","google.com",NULL,IC_SEARCH},
    {"Wikipedia","wikipedia.org","https://www.wikipedia.org/",IC_GLOBE},
    {"Standard Ebooks","standardebooks.org","https://standardebooks.org/ebooks",IC_BOOK},
    {"Wiby Search","wiby.me",NULL,IC_SEARCH},
    {"MDN Web Docs","developer.mozilla.org","https://developer.mozilla.org/",IC_MARKDOWN}
};
static void go_home(void) {
    lumen_worker_cancel(&worker);
    lumen_storage_delete("browser-result.bin");
    memset(&displayed,0,sizeof(displayed));
    document_slot=source_slot=-1;
    editing=error=action_count=0;
    *requested=0;
}
static void draw_home(void) {
    lumen_text(32,80,536,50,"Browser",PAINT_TITLE,0,1);
    lumen_button_action("search-web",32,140,536,62,
        word("Adresse oder Suchbegriff","Enter address or search","Adresse ou recherche"),1);
    lumen_text(32,203,536,27,
        word("Websuche mit Marginalia","Web search uses Marginalia","Recherche Web avec Marginalia"),PAINT_SECONDARY,0,1);
    for(int i=0;i<(int)(sizeof(shortcuts)/sizeof(*shortcuts));i++) {
        int y=247+77*i;
        ui_paint_icon_button(36,y+19,shortcuts[i].icon);
        lumen_text(94,y+8,460,32,shortcuts[i].title,PAINT_BODY,0,1);
        lumen_text(94,y+42,460,27,shortcuts[i].domain,PAINT_SECONDARY,-1,1);
        lumen_rounded_action((const char *[]){"home-0","home-1","home-2","home-3","home-4"}[i],32,y,536,75,11);
        lumen_list_divider(32,y+75,568);
    }
}
static void draw(void) {
    char failure[96];
    const char *problem=word("Seite nicht geladen","Page could not load","Page indisponible");
    if(error==WEB_GOOGLE_BLOCKED)
        problem=word("Google verlangt einen vollständigeren Browser.","Google did not send search results to this browser.","Google exige un navigateur plus complet.");
    if(error>=400) {
        const char *label=error==429 ? word("Zu viele Anfragen","Too many requests","Trop de requêtes") : problem;
        snprintf(failure,sizeof(failure),"%s · HTTP %d",label,error);
        problem=failure;
    }
    if(*displayed.title && error!=WEB_GOOGLE_BLOCKED)lumen_view_title(displayed.title);
    if(history_at>0 || (document_slot<0 && history_at>=0))lumen_icon_action("previous",8,750,IC_PREV);
    if(document_slot>=0 && history_at+1<history_count)lumen_icon_action("forward",55,750,IC_NEXT);
    lumen_icon_action("home",102,750,IC_HOME);
    const char *address=(worker>0 && operation==WEB_NAVIGATE) || error ? requested : displayed.url;
    const char *separator=strstr(address,"://");
    if(separator)address=separator+3;
    lumen_button_action("address",150,750,document_slot>=0 ? 249 : 297,44,*address ? address :
        word("Webadresse oder Suche","Address or search","Adresse ou recherche"),0);
    if(document_slot>=0 && !worker)
        lumen_icon_action("reader-mode",402,750,displayed.readable ? IC_GLOBE : IC_BOOK);
    if(displayed.page>0)lumen_icon_action("page-prev",451,750,IC_PREV);
    if(displayed.page+1<displayed.pages)lumen_icon_action("page-next",499,750,IC_NEXT);
    if(worker>0)lumen_icon_action("stop",548,750,IC_CLOSE);
    else if(document_slot>=0 || *requested)lumen_icon_action("reload",548,750,IC_RESTART);
    if(error==WEB_GOOGLE_BLOCKED && !worker) {
        lumen_text(32,252,536,52,
            word("Keine Google-Ergebnisse","No Google results","Pas de résultats Google"),PAINT_TITLE,0,1);
        lumen_wrapped(32,312,536,120,problem,PAINT_BODY,4);
        lumen_button_action("search-alternative",32,434,536,56,
            word("Mit Marginalia suchen","Search with Marginalia","Rechercher avec Marginalia"),1);
    } else if(document_slot<0 && !worker && !error)draw_home();
    else if(document_slot<0 || (error && !*displayed.url)) {
        lumen_wrapped(32,280,536,160,worker>0 ?
            word("Seite wird geladen …","Loading page…","Chargement de la page…") :
            error ? problem :
            word("Eine Seite zum Lesen öffnen.","Open a page to read.","Ouvrez une page à lire."),PAINT_TITLE,4);
    } else {
        char raster[24];cache_name(raster,"raster",raster_slot);
        int top=WEB_Y;
        lumen_bitmap(raster,WEB_X,top,WEB_W,WEB_H,raster_slot);
        if(!worker)for(int i=0;i<displayed.links;i++) {
            WebLink *link=&displayed.link[i];
            int w=link->w<18 ? 18 : link->w,h=link->h<18 ? 18 : link->h;
            int x=link->x+w>WEB_W ? WEB_W-w : link->x;
            int y=link->y+h>WEB_H ? WEB_H-h : link->y;
            lumen_index_action("link",i,WEB_X+x,top+y,w,h);
        }
        if(worker>0 || error) {
            ui_paint_surface(105,692,390,46,12,255,150);
            ui_paint_text(108,693,384,44,worker>0 ?
                word("Wird geladen …","Loading…","Chargement…") :
                problem,PAINT_SECONDARY);
        }
    }
    if(worker>0)lumen_schedule(160);
}
static void address_input(int provider) {
    char address[WEB_URL],url[WEB_URL];
    if(!lumen_string("text",address,sizeof(address)))return;
    char *value=address+strspn(address," \t");
    size_t n=strlen(value);
    while(n && isspace((unsigned char)value[n-1]))value[--n]=0;
    if(!*value)return;
    int is_query=provider>=0;
    int ok=is_query ? browser_search_url(value,provider,url) : browser_address_url(value,url,&is_query);
    if(ok && is_query)snprintf(search_query,sizeof(search_query),"%s",value);
    if(!ok || !begin(WEB_NAVIGATE,0,url,-1))error=1;
}
static int input(const Input *in) {
    if(in->kind==INPUT_TICK || in->kind==INPUT_RESUME || in->kind==INPUT_REFRESH) {
        poll_worker();return 1;
    }
    if(in->kind==INPUT_INTENT) {
        char operation[32],url[WEB_URL];
        if(lumen_string("operation",operation,sizeof(operation)) && !strcmp(operation,"open_url") &&
           lumen_string("text",url,sizeof(url)) && !strncmp(url,"https://",8) && url_valid(url)) {
            lumen_worker_cancel(&worker);
            redirect_chain=0;
            if(!begin(WEB_NAVIGATE,0,url,-1))error=1;
        }
        return 1;
    }
    if(in->kind==INPUT_SELECT && in->x==3 && editing) {
        int id=editing;
        editing=0;
        for(int i=0;i<displayed.field_count;i++) {
            const WebField *field=&displayed.fields[i];
            if(field->id==id && in->y>=0 && in->y<field->choice_count) {
                redirect_chain=0;
                work_action=(WebAction){.id=id,.kind=WEB_CHOOSE,.option=field->choices[in->y].id};
                begin(WEB_SCRIPT,displayed.page,NULL,-1);
                break;
            }
        }
        return 1;
    }
    if(in->kind==INPUT_TEXT && (in->x==1 || in->x==4 || in->x==5 || in->x==6)) {
        redirect_chain=0;
        address_input(in->x==1 || in->x==4 ? -1 : in->x==5 ? WEB_SEARCH_GOOGLE : WEB_SEARCH_WIBY);
        return 1;
    }
    if(in->kind==INPUT_TEXT && in->x==2 && editing) {
        redirect_chain=0;
        work_action=(WebAction){.id=editing,.kind=edit_submit ? WEB_SEARCH : WEB_EDIT};
        editing=0;
        if(lumen_string("text",work_action.value,sizeof(work_action.value)))
            begin(WEB_SCRIPT,displayed.page,NULL,-1);
        return 1;
    }
    if(in->kind==INPUT_SWIPE && (abs(in->dy)>50 || abs(in->dx)>50)) {
        int delta=(abs(in->dx)>abs(in->dy) ? in->dx : in->dy)<0 ? 1 : -1;
        begin(WEB_PAGE,displayed.page+delta,NULL,-1);return 1;
    }
    if(in->kind==INPUT_PAGE){begin(WEB_PAGE,in->x,NULL,-1);return 1;}
    char action[64];
    if(!lumen_action(in,action,"clicked"))return 0;
    redirect_chain=0;
    if(!strcmp(action,"home"))go_home();
    else if(!strcmp(action,"search-web"))
        lumen_request("input",word("Adresse oder Suchbegriff","Address or search","Adresse ou recherche"),"",4);
    else if(!strcmp(action,"search-alternative")) {
        char url[WEB_URL];
        if(error==WEB_GOOGLE_BLOCKED && browser_alternate_url(requested,url))
            begin(WEB_NAVIGATE,0,url,-1);
        else lumen_request("input",word("Mit Marginalia suchen","Search with Marginalia","Rechercher avec Marginalia"),"",4);
    }
    else if(!strcmp(action,"home-0"))
        lumen_request("input",word("Google-Suche","Google Search","Recherche Google"),search_query,5);
    else if(!strcmp(action,"home-3"))
        lumen_request("input",word("Wiby-Suche","Wiby Search","Recherche Wiby"),search_query,6);
    else if(!strncmp(action,"home-",5) && action[5]>='1' && action[5]<='4' && !action[6])
        begin(WEB_NAVIGATE,0,shortcuts[action[5]-'0'].url,-1);
    else if(!strcmp(action,"reader-mode"))
        begin_request(WEB_PAGE,0,NULL,-1,NULL,NULL,!displayed.readable);
    else if(!strcmp(action,"stop")) {
        lumen_worker_cancel(&worker);
        lumen_storage_delete("browser-result.bin");
        snprintf(requested,sizeof(requested),"%s",displayed.url);
    }
    else if(!strcmp(action,"address") && !worker)
        lumen_request("input",word("Adresse oder Suchbegriff","Address or search","Adresse ou recherche"),*displayed.url ? displayed.url : requested,1);
    else if(!strcmp(action,"page-prev"))begin(WEB_PAGE,displayed.page-1,NULL,-1);
    else if(!strcmp(action,"page-next"))begin(WEB_PAGE,displayed.page+1,NULL,-1);
    else if(!strcmp(action,"reload") && *requested) {
        char url[WEB_URL];
        snprintf(url,sizeof(url),"%s",error ? requested : displayed.url);
        if(*url)begin(WEB_NAVIGATE,0,url,error ? -1 : history_at);
    }
    else if(!strcmp(action,"previous")) {
        int target=document_slot<0 ? history_at : history_at-1;
        if(target>=0)begin(WEB_NAVIGATE,0,history[target],target);
    }
    else if(!strcmp(action,"forward") && history_at+1<history_count)begin(WEB_NAVIGATE,0,history[history_at+1],history_at+1);
    else {
        int link=lumen_action_index(action,"link",displayed.links);
        if(link>=0) {
            const char *url=displayed.link[link].url;
            if(*url=='#')begin(WEB_PAGE,atoi(url+1),NULL,-1);
            else if(!strncmp(url,"lumen-field:",12)) {
                int id=atoi(url+12);
                for(int i=0;i<displayed.field_count;i++)if(displayed.fields[i].id==id) {
                    WebField *field=&displayed.fields[i];
                    editing=id;edit_submit=field->submit;
                    if(field->choice_count>0 && field->choice_count<=WEB_CHOICES) {
                        const char *choices[WEB_CHOICES];
                        for(int j=0;j<field->choice_count;j++)choices[j]=field->choices[j].label;
                        lumen_select_anchored(choices,field->choice_count,field->choice_selected,3,action);
                    } else if(*field->label)lumen_request("input",field->label,field->value,2);
                    break;
                }
            } else if(!strncmp(url,"lumen-control:",14) || !strncmp(url,"lumen-submit:",13)) {
                int submit=url[6]=='s';
                work_action=(WebAction){.id=atoi(url+(submit ? 13 : 14)),.kind=submit ? WEB_SUBMIT : WEB_CLICK};
                if(!begin(WEB_SCRIPT,displayed.page,NULL,-1))error=1;
            } else begin(WEB_NAVIGATE,0,url,-1);
        }
    }
    return 1;
}
int main(void) {
    umask(077);
    for(unsigned slot=0;slot<WEB_STORAGE_SLOTS;slot++) {
        char name[40];storage_leaf(name,1,slot);lumen_storage_delete(name);
    }
    lumen_run(draw,input,NULL);
    lumen_worker_cancel(&worker);
    return 0;
}
