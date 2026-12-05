/* Session-scoped document engine. The Reader app owns navigation and controls. */
static int reader_value(int id) {
    switch(id) {
    case 0:return options[OPT_FONT];
    case 1:return settings.size;
    case 2:return settings.leading;
    case 3:return settings.margin;
    case 4:return options[OPT_ALIGN];
    case 5:return options[OPT_PARAGRAPH];
    case 6:return options[OPT_LETTERSPACE];
    case 7:return options[OPT_SWIPE];
    case 8:return options[OPT_TAP];
    case 10:return options[OPT_PARAGRAPH_INDENT];
    case 9:return options[OPT_PROGRESS] ? 0 : 5;
    default:return 0;
    }
}
static int reader_set_value(int id,int value) {
    if(!lumen_reader_setting_valid(id,value))return 0;
    int controls=id>=7 && id<=9;
    if(!controls && engine_count() && !engine_reflowable())return 0;
    if(!controls)options[OPT_READER_BOOK_DEFAULT]=0;
    switch(id) {
    case 0:options[OPT_FONT]=value;break;
    case 1:settings.size=value;break;
    case 2:settings.leading=value;break;
    case 3:settings.margin=value;break;
    case 4:options[OPT_ALIGN]=value;break;
    case 5:options[OPT_PARAGRAPH]=lumen_reader_paragraph_normalize(value);break;
    case 6:options[OPT_LETTERSPACE]=value;break;
    case 7:options[OPT_SWIPE]=value;break;
    case 8:options[OPT_TAP]=value;break;
    case 9:options[OPT_PROGRESS]=value!=5;break;
    case 10:options[OPT_PARAGRAPH_INDENT]=value;break;
    }
    apply_reading_settings();
    return 1;
}
static int reader_style_parse(const char *data,int values[READER_STYLE_FIELDS]) {
    for(int i=0;i<READER_STYLE_FIELDS;i++) {
        char *end;
        long value=strtol(data,&end,10);
        if(data==end || value<0 || value>190 || !lumen_reader_setting_valid(i,(int)value))
            return 0;
        values[i]=(int)value;
        if(i==READER_STYLE_FIELDS-1)return *end==0;
        if(*end!=' ')return 0;
        data=end+1;
    }
    return 0;
}
static void reader_style_apply(const int *v) {
    options[OPT_READER_BOOK_DEFAULT]=!v;
    if(v) {
        options[OPT_FONT]=v[0];settings.size=v[1];settings.leading=v[2];settings.margin=v[3];
        options[OPT_ALIGN]=v[4];options[OPT_PARAGRAPH]=lumen_reader_paragraph_normalize(v[5]);options[OPT_LETTERSPACE]=v[6];
        options[OPT_SWIPE]=v[7];options[OPT_TAP]=v[8];options[OPT_PROGRESS]=v[9]!=5;
        options[OPT_PARAGRAPH_INDENT]=v[10];
    }
    apply_reading_settings();
}
typedef struct {int count,complete;DocumentMention matches[DOCUMENT_MENTION_LIMIT];} DocumentExcerpt;
static struct {pid_t child;int fd,action,whole_book;int64_t due;size_t received;DocumentExcerpt result;} document_excerpt={.fd=-1};
static void document_excerpt_close(void) {
    if(document_excerpt.fd>=0)close(document_excerpt.fd);
    if(document_excerpt.child>0) {
        kill(document_excerpt.child,SIGKILL);
        while(waitpid(document_excerpt.child,NULL,0)<0 && errno==EINTR){}
    }
    document_excerpt.fd=-1;document_excerpt.child=0;document_excerpt.received=0;
}
static int document_excerpt_start_range(const char *term,int action,int through,int whole_book) {
    document_excerpt_close();
    if(current<0 || !*term || strlen(term)>128)return package_acknowledge(action,0);
    int out[2];
    if(pipe(out))return package_acknowledge(action,0);
    pid_t child=fork();
    if(child==0) {
        close(out[0]);
        app_process_detach_inherited();
        DocumentExcerpt result={0};
        result.count=engine_mentions_scan(term,through,result.matches,DOCUMENT_MENTION_LIMIT,&result.complete);
        ssize_t written=write(out[1],&result,sizeof(result));
        _exit(written==(ssize_t)sizeof(result) ? 0 : 1);
    }
    close(out[1]);
    if(child<0){close(out[0]);return package_acknowledge(action,0);}
    fcntl(out[0],F_SETFL,O_NONBLOCK);
    document_excerpt.child=child;document_excerpt.fd=out[0];
    document_excerpt.action=action;document_excerpt.whole_book=whole_book;document_excerpt.due=extra_millis()+8000;
    return 1;
}
static int document_excerpt_start(const char *term,int action) {
    return document_excerpt_start_range(term,action,page,0);
}
static int document_excerpt_wait(void) {return document_excerpt.child>0 ? 100 : -1;}
static void document_excerpt_poll(void) {
    if(document_excerpt.child<=0)return;
    DocumentExcerpt *pending=&document_excerpt.result;
    size_t offset=document_excerpt.received;
    ssize_t got=read(document_excerpt.fd,(char *)pending+offset,sizeof(*pending)-offset);
    if(got>0)document_excerpt.received+=(size_t)got;
    if(document_excerpt.received<sizeof(*pending) &&
       (got>0 || (got<0 && (errno==EAGAIN || errno==EINTR))) &&
       extra_millis()<document_excerpt.due)return;
    DocumentExcerpt result=*pending;
    int complete_packet=document_excerpt.received==sizeof(result);
    int ok=complete_packet && (result.count>0 || document_excerpt.whole_book) &&
        result.count>=0 && result.count<=DOCUMENT_MENTION_LIMIT;
    int action=document_excerpt.action;
    document_excerpt_close();
    if(!ok){package_acknowledge(action,0);return;}
    char *message=NULL;size_t length=0;
    FILE *out=package_reply(&message,&length,action,1);
    if(out) {
        fprintf(out,",\"mention_count\":%d,\"complete\":%d",result.count,result.complete);
        for(int i=0;i<result.count;i++) {
            char key[20];snprintf(key,sizeof(key),"quote%d",i);
            package_field(out,key,result.matches[i].quote);
            fprintf(out,",\"offset%d\":%d,\"length%d\":%d",i,result.matches[i].offset,i,result.matches[i].length);
            int hit_page=result.matches[i].page;
            fprintf(out,",\"hit_page%d\":%d",i,hit_page);
            const char *chapter="";
            for(int j=0;j<reader_ui.chapter_count;j++)
                if(reader_ui.chapters[j].page<=hit_page)chapter=reader_ui.chapters[j].title;
            snprintf(key,sizeof(key),"hit_chapter%d",i);package_field(out,key,chapter);
        }
        package_reply_end(out,&message);
    }
}
static int document_selection_operation(const char *operation,int action) {
    int ok=current>=0 && reader_ui.selecting==2;
    if(!strcmp(operation,"selection_clear")) {
        reader_ui.selecting=0;
        return package_acknowledge(action,1);
    }
    if(!ok)return package_acknowledge(action,0);
    if(!strcmp(operation,"selection_copy")) {
        snprintf(clipboard_text,sizeof(clipboard_text),"%s",reader_ui.selection.text);
    } else if(!strcmp(operation,"selection_mark")) {
        if(reader_ui.annotation_count>=128)return package_acknowledge(action,0);
        Annotation *annotation=&reader_ui.annotations[reader_ui.annotation_count++];
        memset(annotation,0,sizeof(*annotation));
        engine_position(page,&annotation->position);
        snprintf(annotation->text,sizeof(annotation->text),"%s",reader_ui.selection.text);
        snprintf(annotation->position.quote,sizeof(annotation->position.quote),"%s",reader_ui.selection.text);
        ok=annotations_write();
        if(!ok)reader_ui.annotation_count--;
    } else return package_acknowledge(action,0);
    reader_ui.selecting=0;
    return package_acknowledge(action,ok);
}
static int package_document(const char *operation,const char *data,int action) {
    if(active_app()!=document_provider())return 0;
    if(!strncmp(operation,"selection_",10))return document_selection_operation(operation,action);
    if(!strcmp(operation,"mentions"))return document_excerpt_start(data,action);
    if(!strcmp(operation,"search_book")) {
        if(current<0 || !*data || strlen(data)>128)return package_acknowledge(action,0);
        snprintf(document_search_query,sizeof(document_search_query),"%s",data);
        document_search_epoch=reader_ui.layout_epoch;document_match_page=-1;
        return document_excerpt_start_range(data,action,engine_count()-1,1);
    }
    if(!strcmp(operation,"preview_cancel")) {
        document_preview_target=-1;document_preview_highlight=0;
        return package_acknowledge(action,1);
    }
    if(!strcmp(operation,"preview_page") || !strcmp(operation,"preview_match")) {
        char *end;long target=strtol(data,&end,10);
        if(current<0 || !*data || *end || target<0 || target>=engine_count())
            return package_acknowledge(action,0);
        document_preview_target=(int)target;document_preview_epoch=reader_ui.layout_epoch;
        document_preview_highlight=!strcmp(operation,"preview_match");
        return package_acknowledge(action,1);
    }
    if(!strcmp(operation,"state") && *data) {
        char *end;long reserve=strtol(data,&end,10);
        if(*end || reserve<0 || reserve>READER_FOOTER_FULL || !reader_footer_reserve_valid((int)reserve))
            return package_acknowledge(action,0);
        if((int)reserve!=reader_system_reserve()) {
            options[OPT_READER_FOOTER_RESERVE]=(int)reserve;
            document_excerpt_close();
            apply_reading_settings();
        }
    }
    if(!strcmp(operation,"profile")) {
        int values[READER_STYLE_FIELDS];
        if(current<0 || !engine_reflowable())return package_acknowledge(action,0);
        if(!strcmp(data,"book"))reader_style_apply(NULL);
        else if(reader_style_parse(data,values))reader_style_apply(values);
        else return package_acknowledge(action,0);
    } else if(!strcmp(operation,"preset")) {
        /* Compatible with an older installed Reader package. */
        static const int styles[]={2,3,4,5,1};
        if(data[0]<'0' || data[0]>'4' || data[1] ||
           current<0 || !engine_reflowable())return package_acknowledge(action,0);
        int values[READER_STYLE_FIELDS];
        memcpy(values,lumen_reader_styles[styles[data[0]-'0']],sizeof(values));
        for(int i=7;i<=9;i++)values[i]=reader_value(i);
        reader_style_apply(values);
    } else if(!strcmp(operation,"setting")) {
        int field,value;char tail;
        if(sscanf(data,"%d %d %c",&field,&value,&tail)!=2 || !reader_set_value(field,value))
            return package_acknowledge(action,0);
    } else if(!strcmp(operation,"resume_book")) {
        int last=library_last();
        if(last<0)return package_acknowledge(action,0);
        return ui_open(last) || package_acknowledge(action,0);
    } else if(strcmp(operation,"state") && strcmp(operation,"contents")) {
        if(selected<0 || current<0 || !engine_count())return package_acknowledge(action,0);
        if(!strcmp(operation,"bookmark"))toggle_bookmark();
        else if(!strcmp(operation,"tap")) {
            int x,y,delta;char tail;
            if(sscanf(data,"%d %d %d %c",&x,&y,&delta,&tail)!=3 || x<0 || x>=WIDTH ||
               y<0 || y>=HEIGHT || (delta!=-1 && delta!=1))return package_acknowledge(action,0);
            int linked=document_full_art ? -1 : engine_link_page(page,x-28,y-12);
            turn(linked>=0 ? linked-page : delta,linked<0);
        }
        else {
            char *end;long value=strtol(data,&end,10);
            if(!*data || *end)return package_acknowledge(action,0);
            if(!strcmp(operation,"turn") && (value==-1 || value==1))turn((int)value,1);
            else if(!strcmp(operation,"chapter") && value>=0 && value<reader_ui.chapter_count)
                turn(reader_ui.chapters[value].page-page,0);
            else if((!strcmp(operation,"goto") || !strcmp(operation,"search_continue")) &&
                    value>=0 && value<engine_count()) {
                document_match_page=!strcmp(operation,"search_continue") ? (int)value : -1;
                document_preview_target=-1;document_preview_highlight=0;
                turn((int)value-page,0);
            }
            else if(!strcmp(operation,"annotation") && value>=0 && value<reader_ui.annotation_count)
                turn(engine_restore(&reader_ui.annotations[value].position)-page,0);
            else if(!strcmp(operation,"remove_annotation") && value>=0 && value<reader_ui.annotation_count) {
                int i=(int)value;Annotation saved=reader_ui.annotations[i];
                memmove(reader_ui.annotations+i,reader_ui.annotations+i+1,
                    (size_t)(reader_ui.annotation_count-i-1)*sizeof(saved));
                reader_ui.annotation_count--;
                if(!annotations_write()) {
                    memmove(reader_ui.annotations+i+1,reader_ui.annotations+i,
                        (size_t)(reader_ui.annotation_count-i)*sizeof(saved));
                    reader_ui.annotations[i]=saved;reader_ui.annotation_count++;
                    return package_acknowledge(action,0);
                }
            } else return package_acknowledge(action,0);
        }
    }
    char *message=NULL;size_t length=0;
    FILE *out=package_reply(&message,&length,action,1);
    if(!out)return 0;
    int total=selected>=0 && current>=0 ? engine_count() : 0;
    package_field(out,"title",total>0 ? library[selected].title : "");
    fprintf(out,",\"page\":%d,\"total\":%d,\"footer_layout\":%d",page,total,reader_system_reserve()+1);
    if(total && strcmp(operation,"contents")) {
        int end=total;
        for(int i=0;i<reader_ui.chapter_count;i++)
            if(reader_ui.chapters[i].depth==0 && reader_ui.chapters[i].page>page &&
               reader_ui.chapters[i].page<end)end=reader_ui.chapters[i].page;
        fprintf(out,",\"book_minutes\":%d,\"chapter_minutes\":%d",
                reading_minutes(total),reading_minutes(end));
    }
    fprintf(out,",\"reflowable\":%d",!engine_count() || engine_reflowable());
    fprintf(out,",\"book_default\":%d,\"tap_default\":%d",options[OPT_READER_BOOK_DEFAULT],READER_TAP_EQUAL);
    for(int i=0;i<READER_STYLE_FIELDS;i++)fprintf(out,",\"setting%d\":%d",i,reader_value(i));
    if(!strcmp(operation,"contents") && total>0) {
        int category,list_page;char tail;
        if(sscanf(data,"%d %d %c",&category,&list_page,&tail)==2 && category>=0 &&
           category<=2 && list_page>=0 && list_page<=128) {
            int count=category==0 ? reader_ui.chapter_count : category==1 ?
                library[selected].bookmark_count : reader_ui.annotation_count;
            if(list_page*8>=count)list_page=count ? (count-1)/8 : 0;
            fprintf(out,",\"count\":%d,\"list_page\":%d",count,list_page);
            for(int row=0;row<8 && list_page*8+row<count;row++) {
                int i=list_page*8+row,position=category==0 ? reader_ui.chapters[i].page :
                    category==1 ? library[selected].bookmarks[i] : i;
                char key[24],label[40];snprintf(key,sizeof(key),"label%d",row);
                snprintf(label,sizeof(label),"%d",position+1);
                package_field(out,key,category==0 ? reader_ui.chapters[i].title : category==1 ?
                    label : reader_ui.annotations[i].text);
                fprintf(out,",\"position%d\":%d",row,position);
            }
        }
    }
    package_reply_end(out,&message);
    return 1;
}
