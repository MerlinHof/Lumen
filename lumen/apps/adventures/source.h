#ifndef LUMEN_INK_SOURCE
#define LUMEN_INK_SOURCE
#include "lumen_http.h"
#include "lumen_markup.h"
#include "lumen_worker.h"
#include <ctype.h>
#include <strings.h>

enum { INK_URL_MAX=1024, ITCH_RESULTS=24 };
typedef struct { char title[144],url[INK_URL_MAX]; } ItchProject;
typedef struct { int count; ItchProject items[ITCH_RESULTS]; } ItchProjects;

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
static const char *itch_path(const char *url,int project) {
    if(!url || strlen(url)>=INK_URL_MAX || strncmp(url,"https://",8))return NULL;
    if(strpbrk(url,"\r\n\t \"\\#"))return NULL;
    const char *host=url+8,*path=strchr(host,'/');
    size_t n=path ? (size_t)(path-host) : 0;
    if(!n || n>150 || !path[1])return NULL;
    for(size_t i=0;i<n;i++)if(!name_char((unsigned char)host[i]) && host[i]!='-' && host[i]!='.')return NULL;
    if(project ? !host_tail(host,n,".itch.io") :
       !host_tail(host,n,".itch.io") && !host_tail(host,n,".itch.zone") &&
       !(n==7 && !strncasecmp(host,"itch.io",7)))return NULL;
    return path;
}
static int itch_json_slug(const char *url,char slug[65]) {
    const char *p=itch_path(url,0);
    if(!p)return 0;
    const char *end=p+strcspn(p,"?");
    const char *name=end;
    while(name>p && name[-1]!='/')name--;
    size_t n=(size_t)(end-name);
    if(n<=5 || strncasecmp(name+n-5,".json",5) || !slug_valid(name,n-5))return 0;
    memcpy(slug,name,n-5);slug[n-5]=0;return 1;
}
static int itch_binary(const char *url,unsigned char *data,size_t cap,size_t *size) {
    if(!itch_path(url,0))return 0;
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
static void itch_title_text(MarkupNode *node,char *out,size_t cap,size_t *used,int depth) {
    for(;node && depth<16;node=node->next) {
        if(node->text) {
            size_t n=strlen(node->text);
            if(n>=cap-*used)n=cap-*used-1;
            while(n && ((unsigned char)node->text[n]&0xc0)==0x80)n--;
            memcpy(out+*used,node->text,n);*used+=n;out[*used]=0;
        }
        itch_title_text(node->child,out,cap,used,depth+1);
    }
}
static void itch_walk(MarkupNode *node,ItchProjects *projects,int depth) {
    for(;node && projects->count<ITCH_RESULTS && depth<60;node=node->next) {
        if(node->tag && !strcmp(node->tag,"a") && node->attribute[0] && node->attribute[1] &&
           strstr(node->attribute[1],"title") && strstr(node->attribute[1],"game_link") &&
           itch_path(node->attribute[0],1)) {
            int duplicate=0;
            for(int i=0;i<projects->count;i++)if(!strcmp(projects->items[i].url,node->attribute[0]))duplicate=1;
            if(!duplicate) {
                ItchProject *item=&projects->items[projects->count];
                size_t used=0;item->title[0]=0;
                itch_title_text(node->child,item->title,sizeof(item->title),&used,0);
                if(used) {
                    snprintf(item->url,sizeof(item->url),"%s",node->attribute[0]);
                    projects->count++;
                }
            }
        }
        itch_walk(node->child,projects,depth+1);
    }
}
static int itch_search(const char *query,ItchProjects *projects) {
    const char *root=getenv("LUMEN_APP_DATA");
    char url[768],term[300],path[2048],leaf[256];
    if(!root || snprintf(path,sizeof(path),"%s/itch-scratch.html",root)>=(int)sizeof(path))return 0;
    if(*query) {
        if(!lumen_url_encode(query,term,sizeof(term)))return 0;
        snprintf(url,sizeof(url),"https://itch.io/search?q=%s",term);
    } else snprintf(url,sizeof(url),"https://itch.io/games/tag-ink");
    int parent=lumen_storage_parent("itch-scratch.html",1,leaf);
    if(parent<0)return 0;
    int fd=openat(parent,leaf,O_WRONLY|O_CREAT|O_TRUNC|O_NOFOLLOW|O_NONBLOCK|O_CLOEXEC,0600);
    close(parent);
    if(fd<0)return 0;
    int ok=lumen_http_download((LumenHttpRequest){.url=url,.timeout=12,.connect_timeout=4,.compressed=1},fd,420*1024);
    close(fd);
    if(ok) {
        static const char *const attributes[]={"href","class"};
        MarkupNode *tree=markup_load(path,1,attributes,2);
        if(tree){itch_walk(tree,projects,0);markup_free(tree);}
        else ok=0;
    }
    unlink(path);
    return ok;
}
#endif
