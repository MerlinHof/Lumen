/* Navigations initiated by the local address bar or search field. */
enum { WEB_SEARCH_WIBY, WEB_SEARCH_GOOGLE, WEB_GOOGLE_BLOCKED=2 };

static int browser_search_url(const char *text,int which,char out[WEB_URL]) {
    const char *prefix=which==WEB_SEARCH_GOOGLE ?
        "https://www.google.com/search?gbv=1&udm=14&q=" : "https://wiby.me/?q=";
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
static int browser_address_url(const char *value,char out[WEB_URL]) {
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
    return browser_search_url(value,WEB_SEARCH_WIBY,out);
}
static int browser_google_interstitial(const char *request,const char *url,const char *body) {
    return same_origin(request,"https://www.google.com") && !strncmp(request+strlen("https://www.google.com"),"/search?",8) &&
        (same_origin(url,"https://consent.google.com") ||
         same_origin(url,"https://sorry.google.com") ||
         strstr(body,"/httpservice/retry/enablejs?")!=NULL ||
         strstr(body,"/sorry/index?")!=NULL);
}
