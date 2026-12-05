#ifndef LUMEN_INK_SOURCE
#define LUMEN_INK_SOURCE
#include "lumen_http.h"
#include "lumen_worker.h"
#include <ctype.h>
#include <strings.h>

enum { INK_URL_MAX=1024 };

static int name_char(unsigned char c) {
    return (c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9');
}
static int slug_valid(const char *s,size_t n) {
    if(!n || n>64)return 0;
    for(size_t i=0;i<n;i++)if(!name_char((unsigned char)s[i]) && s[i]!='-' && s[i]!='_')return 0;
    return 1;
}
static int art_valid(const char *s) {
    size_t n=strlen(s);
    if(!n || n>120 || !name_char((unsigned char)s[0]) || strstr(s,".."))return 0;
    for(size_t i=0;i<n;i++)if(!name_char((unsigned char)s[i]) && s[i]!='-' && s[i]!='_' && s[i]!='.')return 0;
    const char *suffix=strrchr(s,'.');
    return suffix && (!strcasecmp(suffix,".png") || !strcasecmp(suffix,".jpg") || !strcasecmp(suffix,".jpeg"));
}
static int host_tail(const char *host,size_t n,const char *tail) {
    size_t size=strlen(tail);
    return n>size && !strncasecmp(host+n-size,tail,size);
}
static const char *itch_path(const char *url) {
    if(!url || strlen(url)>=INK_URL_MAX || strncmp(url,"https://",8))return NULL;
    if(strpbrk(url,"\r\n\t \"\\#"))return NULL;
    const char *host=url+8,*path=strchr(host,'/');
    size_t n=path ? (size_t)(path-host) : 0;
    if(!n || n>150 || !path[1])return NULL;
    for(size_t i=0;i<n;i++)if(!name_char((unsigned char)host[i]) && host[i]!='-' && host[i]!='.')return NULL;
    if(!host_tail(host,n,".itch.io") && !host_tail(host,n,".itch.zone") &&
       !(n==7 && !strncasecmp(host,"itch.io",7)))return NULL;
    return path;
}
static int itch_json_slug(const char *url,char slug[65]) {
    const char *p=itch_path(url);
    if(!p)return 0;
    const char *end=p+strcspn(p,"?");
    const char *name=end;
    while(name>p && name[-1]!='/')name--;
    size_t n=(size_t)(end-name);
    if(n<=5 || strncasecmp(name+n-5,".json",5) || !slug_valid(name,n-5))return 0;
    memcpy(slug,name,n-5);slug[n-5]=0;return 1;
}
static int itch_binary(const char *url,unsigned char *data,size_t cap,size_t *size) {
    if(!itch_path(url))return 0;
    FILE *file=tmpfile();
    if(!file)return 0;
    int ok=lumen_http_download((LumenHttpRequest){.url=url,.timeout=14,.connect_timeout=4},fileno(file),cap);
    if(ok) {
        size_t n=fread(data,1,cap,file);
        ok=n && !ferror(file);
        if(ok)*size=n;
    }
    fclose(file);
    return ok;
}
#endif
