/* Embedded metadata, read on demand; never contact a book-data service. */
#include "book_details.h"
#include <mupdf/fitz.h>
#include <ctype.h>
#include <string.h>

/* The container and OPF are small XML records. Stream decompression into a
 * bounded buffer, not the whole EPUB or every item in the ZIP archive. */
static fz_xml *metadata_xml(fz_context *ctx,fz_archive *archive,const char *path) {
    enum { METADATA_LIMIT=128*1024 };
    fz_stream *stream=NULL;
    fz_buffer *buffer=NULL;
    fz_xml *xml=NULL;
    fz_var(stream);fz_var(buffer);fz_var(xml);
    fz_try(ctx) {
        stream=fz_open_archive_entry(ctx,archive,path);
        buffer=fz_new_buffer(ctx,4096);
        unsigned char piece[4096];
        size_t used=0,n;
        while((n=fz_read(ctx,stream,piece,sizeof(piece)))>0) {
            if(n>METADATA_LIMIT-used)fz_throw(ctx,FZ_ERROR_LIMIT,"EPUB metadata exceeds limit");
            fz_append_data(ctx,buffer,piece,n);
            used+=n;
        }
        xml=fz_parse_xml(ctx,buffer,1);
    }
    fz_always(ctx) {fz_drop_buffer(ctx,buffer);fz_drop_stream(ctx,stream);}
    fz_catch(ctx) {fz_rethrow(ctx);}
    return xml;
}
static void details_text(char *dst,size_t cap,size_t *used,int *gap,const char *text) {
    while(*text && *used+1<cap) {
        unsigned char c=(unsigned char)*text;
        if(c=='<' && (isalpha((unsigned char)text[1]) || text[1]=='/' || text[1]=='!')) {
            /* Some publishers put escaped HTML inside dc:description. */
            size_t tag=strcspn(text+1,"<>");
            if(tag<256 && text[tag+1]=='>'){text+=tag+2;*gap=1;continue;}
        }
        if(c=='&' && !strncmp(text,"&nbsp;",6)){text+=6;*gap=1;continue;}
        if(c<32 || c==127 || isspace(c)){text++;*gap=1;continue;}
        size_t bytes=c<128 ? 1 : c>=0xc2 && c<=0xdf ? 2 :
                     c>=0xe0 && c<=0xef ? 3 : c>=0xf0 && c<=0xf4 ? 4 : 0;
        int valid=bytes!=0;
        for(size_t i=1;i<bytes && valid;i++)valid=((unsigned char)text[i]&0xc0)==0x80;
        if(!valid){text++;continue;}
        int space=*gap && *used>0;
        if(*used+space+bytes>=cap)break;
        if(space)dst[(*used)++]=' ';
        memcpy(dst+*used,text,bytes);*used+=bytes;text+=bytes;*gap=0;
    }
    dst[*used]=0;
}
static void details_nodes(fz_xml *node,char *dst,size_t cap,size_t *used,int *gap,int depth) {
    if(depth>32)return;
    for(;node && *used+1<cap;node=fz_xml_next(node)) {
        const char *text=fz_xml_text(node);
        if(text)details_text(dst,cap,used,gap,text);
        else {
            if(fz_xml_is_tag(node,"p") || fz_xml_is_tag(node,"br") || fz_xml_is_tag(node,"div"))*gap=1;
            details_nodes(fz_xml_down(node),dst,cap,used,gap,depth+1);
            if(fz_xml_is_tag(node,"p") || fz_xml_is_tag(node,"div"))*gap=1;
        }
    }
}
static void details_field(fz_xml *metadata,const char *name,char *dst,size_t cap) {
    fz_xml *node=fz_xml_find_down(metadata,name);
    if(node){size_t used=0;int gap=0;details_nodes(fz_xml_down(node),dst,cap,&used,&gap,0);}
}
static int archive_path_ok(const char *name) {
    if(!name || !*name || *name=='/' || strlen(name)>=1024 || strchr(name,'\\') || strchr(name,':'))return 0;
    for(const char *p=name;*p;) {
        size_t n=strcspn(p,"/");
        if(!n || (n==2 && !memcmp(p,"..",2)))return 0;
        p+=n+!!p[n];
    }
    return 1;
}
static void epub_details(fz_context *ctx,const char *path,BookDetails *d) {
    fz_archive *archive=NULL;
    fz_xml *container=NULL,*opf=NULL;
    fz_var(archive);fz_var(container);fz_var(opf);
    fz_try(ctx) {
        archive=fz_open_archive(ctx,path);
        container=metadata_xml(ctx,archive,"META-INF/container.xml");
        fz_xml *root=fz_xml_root(container);
        fz_xml *rootfile=fz_xml_find_down(fz_xml_find_down(root,"rootfiles"),"rootfile");
        const char *name=fz_xml_att(rootfile,"full-path");
        if(!archive_path_ok(name))fz_throw(ctx,FZ_ERROR_FORMAT,"Invalid EPUB package path");
        opf=metadata_xml(ctx,archive,name);
        fz_xml *metadata=fz_xml_find_down(fz_xml_root(opf),"metadata");
        details_field(metadata,"description",d->summary,sizeof(d->summary));
        details_field(metadata,"language",d->language,sizeof(d->language));
        details_field(metadata,"publisher",d->publisher,sizeof(d->publisher));
        details_field(metadata,"date",d->published,sizeof(d->published));
        size_t used=0;
        for(fz_xml *s=fz_xml_find_down(metadata,"subject");s;s=fz_xml_find_next(s,"subject")) {
            char subject[128]="";size_t n=0;int gap=0;
            details_nodes(fz_xml_down(s),subject,sizeof(subject),&n,&gap,0);
            if(!n)continue;
            if(used+n+(used?3:0)>=sizeof(d->subjects))break;
            if(used){memcpy(d->subjects+used," / ",3);used+=3;}
            memcpy(d->subjects+used,subject,n+1);used+=n;
        }
    }
    fz_always(ctx) {fz_drop_xml(ctx,opf);fz_drop_xml(ctx,container);fz_drop_archive(ctx,archive);}
    fz_catch(ctx) {fz_ignore_error(ctx);} /* Optional; the Reader is independent. */
}
static void pdf_details(fz_context *ctx,const char *path,BookDetails *d) {
    fz_document *pdf=NULL;
    fz_var(pdf);
    fz_try(ctx) {
        pdf=fz_open_document(ctx,path);
        if(!fz_needs_password(ctx,pdf)) {
            char subject[512]="";
            if(fz_lookup_metadata(ctx,pdf,FZ_META_INFO_SUBJECT,subject,sizeof(subject))>=0) {
                size_t used=0;int gap=0;subject[sizeof(subject)-1]=0;
                details_text(d->subjects,sizeof(d->subjects),&used,&gap,subject);
            }
        }
    }
    fz_always(ctx) {fz_drop_document(ctx,pdf);}
    fz_catch(ctx) {fz_ignore_error(ctx);}
}
void engine_book_details(const char *path,int epub,BookDetails *details) {
    memset(details,0,sizeof(*details));
    if(!path || !*path)return;
    fz_context *local=fz_new_context(NULL,NULL,1024*1024);
    if(!local)return;
    if(epub)epub_details(local,path,details);
    else {
        /* Do not touch the live Reader's document or cache. */
        fz_try(local) {fz_register_document_handlers(local);pdf_details(local,path,details);}
        fz_catch(local) {fz_ignore_error(local);}
    }
    fz_drop_context(local);
}
