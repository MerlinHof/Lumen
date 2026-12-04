/* Included by Connect after the authenticated upload helpers.
 * Keep paired story files inert and separate from executable packages. */
static int story_component(const char *s,int dots) {
    for(size_t i=0;s[i];i++) {
        const unsigned char c=(unsigned char)s[i];
        if((c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9'))continue;
        if(!i || (c!='-' && c!='_' && (!dots || c!='.')))return 0;
    }
    return *s!=0;
}
static int story_subdir(int parent,const char *name) {
    if(mkdirat(parent,name,0700) && errno!=EEXIST)return -1;
    return openat(parent,name,O_RDONLY|O_DIRECTORY|O_NOFOLLOW|O_CLOEXEC);
}
static int story_upload(int fd,const char *query,uint64_t size,const char *initial,size_t initial_bytes) {
    enum { MIB=1024*1024 };
    char slug[65],name[121],type[12],parent[2048],temp[48];
    const char *app=app_story_inbox_key();
    if(!*app)return 404;
    if(!size || initial_bytes>size || !arg(query,"slug",slug,sizeof(slug)) ||
       !story_component(slug,0) || !arg(query,"kind",type,sizeof(type)))return 400;
    int story=!strcmp(type,"story");
    if(story)snprintf(name,sizeof(name),"%s.json",slug);
    else if(strcmp(type,"image") || !arg(query,"name",name,sizeof(name)) ||
            (!story_component(name,1) || strstr(name,"..")))return 400;
    const char *ext=strrchr(name,'.');
    int png=ext && !strcasecmp(ext,".png");
    if(!story && !png && (!ext || (strcasecmp(ext,".jpg") && strcasecmp(ext,".jpeg"))))return 400;
    if(size>MIB)return 413;
    const int root_length=snprintf(parent,sizeof(parent),"%s/..",data_root);
    if(root_length<=0 || (size_t)root_length>=sizeof(parent))return 500;
    int dir=open(parent,O_RDONLY|O_DIRECTORY|O_CLOEXEC);
    if(dir<0)return 500;
    const char *path[]={"appdata",app,"inbox",NULL};
    for(int i=0;path[i];i++) {
        int sub=story_subdir(dir,path[i]);close(dir);dir=sub;
        if(dir<0)return 500;
    }
    int result=500,tmp=-1,existing=-1,have_temp=0;
    struct statvfs space;
    if(fstatvfs(dir,&space) || (uint64_t)space.f_bavail*space.f_frsize<size+4*MIB){result=507;goto done;}
    {
        int duplicate=dup(dir);
        DIR *listing=duplicate<0 ? NULL : fdopendir(duplicate);
        if(!listing){if(duplicate>=0)close(duplicate);goto done;}
        struct dirent *entry;int count=0;
        while((entry=readdir(listing)))if(entry->d_name[0]!='.')count++;
        closedir(listing);
        struct stat st;
        const char *target=story ? name : slug;
        if(count>=64 && fstatat(dir,target,&st,AT_SYMLINK_NOFOLLOW)) {result=507;goto done;}
    }
    if(!story) {
        int images=story_subdir(dir,slug);close(dir);dir=images;
        if(dir<0)return 500;
    }
    existing=openat(dir,name,O_RDONLY|O_NOFOLLOW|O_NONBLOCK|O_CLOEXEC);
    if(existing<0 && errno!=ENOENT){result=409;goto done;}
    if(existing>=0) {
        struct stat old;
        if(fstat(existing,&old) || !S_ISREG(old.st_mode) || (uint64_t)old.st_size!=size){result=409;goto done;}
    } else if(!story) {
        int duplicate=dup(dir);
        DIR *listing=duplicate<0 ? NULL : fdopendir(duplicate);
        if(!listing){if(duplicate>=0)close(duplicate);goto done;}
        struct dirent *entry;uint64_t total=size;int count=0;
        while((entry=readdir(listing))) {
            if(entry->d_name[0]=='.')continue;
            struct stat st;
            if(!fstatat(dir,entry->d_name,&st,AT_SYMLINK_NOFOLLOW) && S_ISREG(st.st_mode)) {
                if(st.st_size>4*MIB){total=5*MIB;break;}
                total+=(uint64_t)st.st_size;count++;
            }
        }
        closedir(listing);
        if(count>=8 || total>4*MIB){result=413;goto done;}
    }
    snprintf(temp,sizeof(temp),".story-upload-%ld",(long)getpid());
    if(existing<0) {
        tmp=openat(dir,temp,O_CREAT|O_EXCL|O_WRONLY|O_NOFOLLOW|O_CLOEXEC,0600);
        if(tmp<0)goto done;
        have_temp=1;
    }
    unsigned char header[8]={0};
    size_t header_size=0;
    int first=0,bom=0;
    for(uint64_t left=size;left;) {
        unsigned char block[8192], old[8192];
        size_t n=initial_bytes;
        const unsigned char *src=(const unsigned char *)initial;
        if(n>sizeof(block))n=sizeof(block);
        if(n){initial+=n;initial_bytes-=n;}
        else {
            ssize_t got=recv(fd,block,left<sizeof(block)?(size_t)left:sizeof(block),0);
            if(got<0 && errno==EINTR)continue;
            if(got<=0){result=400;goto done;}
            src=block;n=(size_t)got;
        }
        if(n>left){result=400;goto done;}
        for(size_t i=0;i<n && header_size<sizeof(header);i++)header[header_size++]=src[i];
        if(story && !first)for(size_t i=0;i<n;i++) {
            const unsigned char c=src[i];
            if(bom==0 && left==size && i==0 && c==0xef){bom=1;continue;}
            if(bom==1 && c==0xbb){bom=2;continue;}
            if(bom==2 && c==0xbf){bom=3;continue;}
            if(bom==1 || bom==2 || !isspace(c)){first=c ? c : -1;break;}
        }
        if(existing>=0) {
            for(size_t at=0;at<n;) {
                ssize_t got=read(existing,old+at,n-at);
                if(got<0 && errno==EINTR)continue;
                if(got<=0){result=409;goto done;}
                at+=(size_t)got;
            }
            if(memcmp(old,src,n)){result=409;goto done;}
        } else for(size_t at=0;at<n;) {
            ssize_t written=write(tmp,src+at,n-at);
            if(written<0 && errno==EINTR)continue;
            if(written<=0)goto done;
            at+=(size_t)written;
        }
        left-=n;
    }
    if((story && first!='{') ||
       (!story && (png ? header_size<8 || memcmp(header,"\x89PNG\r\n\x1a\n",8) :
                  header_size<3 || memcmp(header,"\xff\xd8\xff",3)))){result=400;goto done;}
    if(existing>=0){result=200;goto done;}
    int stored=!fsync(tmp);if(close(tmp))stored=0;tmp=-1;
    struct stat check;
    if(!stored)goto done;
    if(!fstatat(dir,name,&check,AT_SYMLINK_NOFOLLOW) || errno!=ENOENT){result=409;goto done;}
    /* Connect serializes requests. FAT does not support hard links. */
    if(!renameat(dir,temp,dir,name)){have_temp=0;result=201;}
done:
    if(tmp>=0)close(tmp);
    if(existing>=0)close(existing);
    if(have_temp)unlinkat(dir,temp,0);
    close(dir);
    return result;
}
