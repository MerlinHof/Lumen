/* Navigations initiated by the local address bar or search field. */
enum { WEB_SEARCH_MARGINALIA, WEB_SEARCH_GOOGLE, WEB_SEARCH_WIBY, WEB_GOOGLE_BLOCKED=2 };
static const char marginalia_origin[]="https://old-search.marginalia.nu";

static int browser_search_url(const char *text,int which,char out[WEB_URL]) {
    const char *prefix=which==WEB_SEARCH_GOOGLE ? "https://www.google.com/search?q=" :
        which==WEB_SEARCH_WIBY ? "https://wiby.me/?q=" :
        "https://old-search.marginalia.nu/search?query=";
    static const char hex[]="0123456789ABCDEF";
    size_t at=strlen(prefix);
    memcpy(out,prefix,at);
    for(const unsigned char *p=(const unsigned char *)text;*p;p++) {
        unsigned c=*p;
        if((c>='a'&&c<='z') || (c>='A'&&c<='Z') || (c>='0'&&c<='9') || strchr("-._~",c)) {
            if(at+1>=WEB_URL)return 0;
            out[at++]=(char)c;
        } else {
            if(at+3>=WEB_URL)return 0;
            out[at++]='%';out[at++]=hex[c>>4];out[at++]=hex[c&15];
        }
    }
    out[at]=0;
    return at>strlen(prefix);
}
static int browser_bare_host(const char *input) {
    if(!*input || strpbrk(input," \t\r\n"))return 0;
    size_t n=strcspn(input,"/?:#");
    if(n==9 && !strncasecmp(input,"localhost",n))return 1;
    if(input[0]=='[' && strchr(input,']'))return 1;
    if(!n || input[0]=='.' || input[n-1]=='.')return 0;
    int dots=0;
    for(size_t i=0;i<n;i++) {
        unsigned c=(unsigned char)input[i];
        if(c=='.') {
            if(i && input[i-1]=='.')return 0;
            dots++;
        } else if(!((c>='a' && c<='z') || (c>='A' && c<='Z') ||
                    (c>='0' && c<='9') || c=='-'))return 0;
    }
    return dots>0;
}
static int browser_address_url(const char *value,char out[WEB_URL],int *is_query) {
    *is_query=0;
    if(!strncasecmp(value,"https://",8) || !strncasecmp(value,"http://",7)) {
        int tls=tolower((unsigned char)value[4])=='s';
        int n=snprintf(out,WEB_URL,"%s%s",tls ? "https://" : "http://",value+(tls ? 8 : 7));
        return n>=0 && n<WEB_URL && url_valid(out);
    }
    if(!strpbrk(value," \t\r\n") &&
       (!strncasecmp(value,"file:",5) || !strncasecmp(value,"javascript:",11) ||
        !strncasecmp(value,"data:",5) || strstr(value,"://")))return 0;
    if(browser_bare_host(value)) {
        int n=snprintf(out,WEB_URL,"https://%s",value);
        return n>=0 && n<WEB_URL && url_valid(out);
    }
    *is_query=1;
    return browser_search_url(value,WEB_SEARCH_MARGINALIA,out);
}
static int browser_alternate_url(const char *request,char out[WEB_URL]) {
    const char *q=strchr(request,'?');
    if(!q)return 0;
    for(q++;*q && *q!='#';) {
        size_t length=strcspn(q,"&#");
        if(length>2 && !strncmp(q,"q=",2)) {
            int n=snprintf(out,WEB_URL,"%s/search?query=%.*s",marginalia_origin,(int)length-2,q+2);
            return n>0 && n<WEB_URL && url_valid(out);
        }
        q+=length;
        if(*q=='&')q++;
    }
    return 0;
}
static int browser_google_search(const char *request) {
    const char *origin="https://www.google.com";
    return same_origin(request,origin) && !strncmp(request+strlen(origin),"/search?",8);
}
static int browser_google_interstitial(const char *url,const char *body) {
    return (same_origin(url,"https://consent.google.com") ||
         same_origin(url,"https://sorry.google.com") ||
         strstr(body,"/httpservice/retry/enablejs?")!=NULL ||
         strstr(body,"/sorry/index?")!=NULL);
}


/* Flatten trusted provider result markup to a bounded, single-column page.
 * Links and text are escaped; provider CSS, scripts and images never run here.
 * If the provider changes its HTML or returns no matches, use the normal renderer. */
static const MarkupNode *result_child(const MarkupNode *node,const char *tag,const char *class_name) {
    for(const MarkupNode *p=node->child;p;p=p->next) {
        if(p->tag && !strcmp(p->tag,tag) && (!class_name ||
           (p->attribute[2] && !strcmp(p->attribute[2],class_name))))return p;
    }
    return NULL;
}
static void result_text(FILE *out,const MarkupNode *node,int depth) {
    if(depth>8)return;
    for(const MarkupNode *p=node->child;p;p=p->next) {
        if(p->text)web_escape(out,p->text);
        else if(p->tag && (!strcmp(p->tag,"b") || !strcmp(p->tag,"em") ||
                 !strcmp(p->tag,"strong") || !strcmp(p->tag,"span") || !strcmp(p->tag,"mark")))
            result_text(out,p,depth+1);
    }
}
static const MarkupNode *result_next(const MarkupNode *p) {
    if(p->child)return p->child;
    for(;p;p=p->parent)if(p->next)return p->next;
    return NULL;
}
static int result_sheet(const char *path,const MarkupNode *root,const char *title) {
    FILE *f=fopen(path,"w");
    if(!f)return 0;
    fputs("<!doctype html><html><head><meta charset=\"utf-8\"><title>",f);
    web_escape(f,title);
    fputs("</title><style>body{margin:0;padding:16px;font-family:sans-serif;color:#111;background:#fff}"
          "h1{font-size:25px;margin:0 0 18px}h2{font-size:22px;margin:0 0 6px}"
          "p{font-size:18px;margin:6px 0 0;line-height:1.26}.site{font-size:16px}"
          ".result{padding:10px 0;border-bottom:1px solid #444;margin:0 0 5px}"
          "a{color:#111;text-decoration:underline}</style></head><body><h1>",f);
    web_escape(f,title);
    fputs("</h1>",f);
    int count=0;
    for(const MarkupNode *p=root;p && count<36;p=result_next(p)) {
        if(!p->tag || strcmp(p->tag,"section") || !p->attribute[2] ||
           strcmp(p->attribute[2],"card search-result"))continue;
        const MarkupNode *heading=result_child(p,"h2",NULL),*desc=result_child(p,"p","description");
        const MarkupNode *link=heading ? result_child(heading,"a","title") : NULL;
        const char *target=link ? link->attribute[ATTR_HREF] : NULL;
        if(!target || !url_valid(target) || !link->child)continue;
        const char *host=strstr(target,"://")+3;
        char domain[WEB_URL];snprintf(domain,sizeof(domain),"%.*s",(int)strcspn(host,"/?#"),host);
        fputs("<div class=\"result\"><h2><a href=\"",f);
        web_escape(f,target);
        fputs("\">",f);result_text(f,link,0);fputs("</a></h2><p class=\"site\">",f);
        web_escape(f,domain);fputs("</p>",f);
        if(desc){fputs("<p>",f);result_text(f,desc,0);fputs("</p>",f);}
        fputs("</div>",f);
        count++;
    }
    for(const MarkupNode *p=root;count && p;p=result_next(p)) {
        const char *label=p->attribute[ATTR_ARIA_LABEL];
        if(!p->tag || strcmp(p->tag,"nav") || !label || strcmp(label,"pagination"))continue;
        int pages=0;
        fputs("<p>",f);
        for(const MarkupNode *a=p->child;a && pages<12;a=a->next) {
            const char *url=a->attribute[ATTR_HREF];
            if(!a->tag || strcmp(a->tag,"a") || !url || !url_valid(url) || !same_origin(url,marginalia_origin))continue;
            fputs("<a href=\"",f);web_escape(f,url);fputs("\">",f);
            result_text(f,a,0);fputs("</a> &nbsp; ",f);
            pages++;
        }
        fputs("</p>",f);
        break;
    }
    fputs("</body></html>",f);
    int ok=!ferror(f);
    if(fclose(f))ok=0;
    return ok && count;
}
static int browser_result_page(const char *source,const char *clean,const char *readable,const char *url,char title[128]) {
    const char *origin=marginalia_origin;
    if(!same_origin(url,origin))return 0;
    const char *path=url+strlen(origin);
    if(!strncmp(path,"//",2))path++;
    if(strncmp(path,"/search?",8))return 0;
    MarkupNode *root=markup_load(source,1,attributes,WEB_ATTRIBUTES);
    if(!root)return 0;
    snprintf(title,128,"%s","Marginalia Search");
    int ok=result_sheet(clean,root,title) && result_sheet(readable,root,title);
    markup_free(root);
    if(!ok)*title=0;
    return ok;
}
