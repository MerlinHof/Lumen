#include "lumen_app.h"
#include "catalog.h"

enum {GALLERY,PHOTO,SETTINGS};
static char ids[16][17],media_ids[512][17];
static int media_count,media_api=2;
static int memberships[16],menu_ids[17];
static int page,count,folder,view,selected,confirm,fullscreen,slideshow,fill,rotation,seconds=10;
static int photo_fill,photo_controls;
static const char *word(const char *de,const char *en,const char *fr) {
    return lumen_language==1 ? en : lumen_language==2 ? fr : de;
}
static void load(void) {
    if(!media_api) {
        char data[32];
        snprintf(data,sizeof(data),"%d %d",folder,page);
        lumen_service("photos","list",data,1);
        return;
    }
    photo_catalog_load();
    seconds=photo_catalog.seconds;
    fill=photo_catalog.fill;
    rotation=photo_catalog.landscape;
    int visible[512];
    count=0;
    for(int i=0;i<media_count;i++) {
        uint64_t id=strtoull(media_ids[i],NULL,16);
        PhotoMembership *member=photo_membership(id,0);
        if(folder && (!member || !(member->folders & (1u<<(folder-1)))))continue;
        visible[count++]=i;
    }
    if(page<0)page=0;
    if(page*16>=count)page=count ? (count-1)/16 : 0;
    memset(ids,0,sizeof(ids));
    memset(memberships,0,sizeof(memberships));
    for(int i=0;i<16 && page*16+i<count;i++) {
        const char *key=media_ids[visible[page*16+i]];
        memcpy(ids[i],key,sizeof(ids[i]));
        PhotoMembership *member=photo_membership(strtoull(key,NULL,16),0);
        if(member)memberships[i]=member->folders;
    }
}
static void request(const char *operation,const char *data,int action) {
    lumen_service(media_api ? "media" : "photos",operation,data,action);
}
static void create_album(const char *label) {
    if(!media_api){request("album",label,3);return;}
    int slot=-1;
    for(int i=0;i<PHOTO_FOLDERS;i++) {
        if(!strcmp(label,photo_catalog.folders[i]))return;
        if(slot<0 && !*photo_catalog.folders[i])slot=i;
    }
    if(slot<0)return;
    snprintf(photo_catalog.folders[slot],sizeof(photo_catalog.folders[slot]),"%s",label);
    if(!photo_catalog_save()){photo_catalog.folders[slot][0]=0;return;}
    folder=slot+1;
    page=0;
    load();
}
static void assign_album(int album) {
    if(album<1 || album>PHOTO_FOLDERS || !*ids[selected])return;
    if(!media_api) {
        char data[24];
        snprintf(data,sizeof(data),"%s %d",ids[selected],album);
        request("assign",data,2);
        return;
    }
    uint64_t id=strtoull(ids[selected],NULL,16);
    PhotoMembership *member=photo_membership(id,1);
    if(!member)return;
    PhotoMembership previous=*member;
    member->id=id;
    member->folders^=1u<<(album-1);
    if(!member->folders)member->id=0;
    if(!photo_catalog_save())*member=previous;
    else if(album==folder && !(member->folders & (1u<<(folder-1)))) {
        view=GALLERY;
        lumen_back=0;
    }
    load();
}
static void apply_setting(int *value,int next) {
    if(!media_api) {
        const char *operation=value==&photo_catalog.seconds ? "duration" :
                              value==&photo_catalog.fill ? "fill" : "landscape";
        char data[16];
        snprintf(data,sizeof(data),"%d",next);
        request(operation,data,2);
        return;
    }
    if(*value==next)return;
    int previous=*value;
    *value=next;
    if(!photo_catalog_save())*value=previous;
    load();
}
static void open_gallery(void) {
    view=GALLERY;fullscreen=slideshow=photo_fill=confirm=lumen_back=0;load();
}
static void menu(int assigning) {
    const char *labels[17];char choices[17][80];
    int n=0,chosen=0;
    if(!assigning){labels[n]=word("Alle Fotos","All photos","Toutes les photos");menu_ids[n++]=0;}
    for(int i=1;i<=16;i++)if(*photo_catalog.folders[i-1]) {
        if(i==folder)chosen=n;
        snprintf(choices[n],sizeof(choices[n]),"%s%s",assigning && (memberships[selected]&(1<<(i-1))) ? "✓ " : "",photo_catalog.folders[i-1]);
        labels[n]=choices[n];menu_ids[n++]=i;
    }
    if(n)lumen_select(labels,n,assigning ? -1 : chosen,assigning ? 2 : 1);
}
static void show_photo(int i,int show) {
    if(i<0 || i>=16 || !*ids[i])return;
    view=PHOTO;selected=i;photo_fill=0;photo_controls=1;
    slideshow=show;lumen_back=1;
}
static void advance(int delta) {
    if(count<1)return;
    int index=page*16+selected+delta;
    if(slideshow)index=(index+count)%count;
    if(index<0 || index>=count)return;
    selected=index%16;
    if(index/16!=page){page=index/16;ids[selected][0]=0;load();}
}
static void draw(void) {
    if(lumen_back)lumen_set_back_title(confirm ? word("Foto","Photo","Photo") :
        folder>0 && folder<=16 && *photo_catalog.folders[folder-1] ? photo_catalog.folders[folder-1] :
        word("Alle Fotos","All photos","Toutes les photos"));
    fullscreen=view==PHOTO && (slideshow || (photo_fill && !photo_controls));
    lumen_fullscreen=fullscreen;
    if(view==PHOTO) {
        if(*ids[selected])lumen_photo(0,fullscreen ? 0 : 56,600,fullscreen ? 800 : 680,ids[selected],
            slideshow ? fill : photo_fill,slideshow ? rotation : 0,fullscreen);
        if(slideshow)lumen_schedule(seconds*1000);
        if(!fullscreen) {
            const int icon_ids[]={IC_PREV,IC_ROTATE_PHOTO,IC_FOLDER,IC_TRASH,IC_FULLSCREEN,IC_NEXT};
            const int left[]={28,148,216,278,398,528};
            const char *actions[]={"previous","rotate","move","delete","fullscreen","next"};
            if(!confirm)for(int i=0;i<6;i++)lumen_icon_action(actions[i],left[i],748,icon_ids[i]);
        }
    } else {
        ui_paint_heading(word("Fotos","Photos","Photos"),3);
        lumen_icon_action("new-album",408,74,IC_FOLDER_PLUS);lumen_icon_action("transfer",468,74,IC_CONNECT);
        lumen_icon_action("settings",528,74,view==SETTINGS ? IC_CLOSE : IC_SETTINGS);
        if(view==SETTINGS) {
            char duration[16];snprintf(duration,sizeof(duration),"%d s",seconds);
            lumen_select_action("duration",203,word("Dauer pro Foto","Duration per photo","Durée par photo"),duration);
            lumen_select_action("fit",271,word("Bildformat","Image fit","Ajustement"),fill ? word("Ausfüllen","Fill","Remplir") : word("Einpassen","Fit","Ajuster"));
            lumen_select_action("orientation",339,word("Bildausrichtung","Orientation","Orientation"),rotation ? word("Querformat","Landscape","Paysage") : word("Hochformat","Portrait","Portrait"));
        } else {
            lumen_button_action("albums",28,133,328,44,folder ? photo_catalog.folders[folder-1] : word("Alle Fotos","All photos","Toutes les photos"),0);
            if(count)lumen_button_action("slideshow",376,133,196,44,word("Diashow","Slideshow","Diaporama"),1);
            for(int i=0;i<16 && *ids[i];i++) {
                int x=19+i%4*142,y=187+i/4*139;
                lumen_photo(x,y,136,136,ids[i],1,0,0);
                lumen_index_action("photo",i,x,y,136,136);
            }
            if(!count)lumen_wrapped(30,215,540,130,word("Hier erscheinen deine Fotos.",
                "Your photos will appear here.","Vos photos apparaîtront ici."),PAINT_BODY,4);
            lumen_pager(746,page,(count+15)/16);
        }
    }
    if(confirm) {
        ui_paint_surface(24,275,552,220,16,255,100);
        ui_paint_text(35,295,530,85,word("Foto löschen?","Delete photo?","Supprimer la photo ?"),PAINT_HEADING);
        lumen_button_action("cancel-delete",38,412,250,52,word("Abbrechen","Cancel","Annuler"),0);
        lumen_button_action("confirm-delete",312,412,250,52,word("Löschen","Delete","Supprimer"),1);
    }
}
static int input(const Input *in) {
    static const int durations[]={5,10,15,20,30,60,120};
    if(in->kind==INPUT_OPEN && lumen_number("api")!=0)media_api=lumen_number("surface_api");
    if(in->kind==INPUT_OPEN || in->kind==INPUT_RESUME || in->kind==INPUT_REFRESH){
        load();
        if(media_api)request("list","",1);
        return 1;
    }
    if(in->kind==INPUT_BACK) {
        if(confirm)confirm=0;
        else if(view!=GALLERY)open_gallery();
        return 1;
    }
    if(in->kind==INPUT_PAGE && view==GALLERY){page=in->x;load();return 1;}
    if(in->kind==INPUT_TICK && slideshow){advance(1);return 1;}
    if(in->kind==INPUT_SWIPE && view==PHOTO && !slideshow){advance(in->dx<0 ? 1 : -1);return 1;}
    if(in->kind==INPUT_TEXT && in->x==1) {
        char value[64];if(lumen_string("text",value,sizeof(value)) && *value)create_album(value);
        return 1;
    }
    if(in->kind==INPUT_SELECT && in->y>=0) {
        int option=in->y;
        if(in->x==1 && option<17){folder=menu_ids[option];page=0;load();}
        if(in->x==2 && option<17){
            assign_album(menu_ids[option]);
        }
        if(in->x==3 && option<2){if(!option)menu(1);else request("lock",ids[selected],2);}
        if(in->x>=4 && in->x<=6) {
            if(in->x==4 && option<7)apply_setting(&photo_catalog.seconds,durations[option]);
            if(in->x==5 && option<2)apply_setting(&photo_catalog.fill,option);
            if(in->x==6 && option<2)apply_setting(&photo_catalog.landscape,option);
        }
        return 1;
    }
    if(in->kind==INPUT_SERVICE && !media_api) {
        if(in->x==1 && in->y) {
            int value=lumen_number("folder");
            folder=value>=0 && value<=PHOTO_FOLDERS ? value : 0;
            page=lumen_number("page");
            count=lumen_number("count");
            fill=lumen_number("fill");
            rotation=lumen_number("landscape");
            seconds=lumen_number("duration");
            if(seconds<5 || seconds>120)seconds=10;
            for(int i=1;i<=PHOTO_FOLDERS;i++) {
                char key[24];snprintf(key,sizeof(key),"folder%d",i);
                lumen_string(key,photo_catalog.folders[i-1],sizeof(photo_catalog.folders[i-1]));
            }
            for(int i=0;i<16;i++) {
                char key[24];snprintf(key,sizeof(key),"id%d",i);lumen_string(key,ids[i],sizeof(ids[i]));
                snprintf(key,sizeof(key),"albums%d",i);memberships[i]=lumen_number(key);
            }
        } else if(in->x==3 && in->y) {
            int value=lumen_number("folder");
            folder=value>=0 && value<=PHOTO_FOLDERS ? value : 0;
            page=0;
            load();
        } else if(in->x==2)load();
        return 1;
    }
    if(in->kind==INPUT_SERVICE) {
        if(in->x==1 && in->y) {
            char list[512*17+1];
            if(wire_bounded_string("ids",list,sizeof(list))) {
                media_count=0;
                char *save;
                for(char *key=strtok_r(list," ",&save);key && media_count<512;key=strtok_r(NULL," ",&save))
                    if(strlen(key)==16 && strspn(key,"0123456789abcdef")==16)
                        memcpy(media_ids[media_count++],key,17);
                load();
            }
        } else if(in->x==2 && in->y)request("list","",1);
        return 1;
    }
    if(view==PHOTO && fullscreen && in->kind==INPUT_TAP) {
        if(slideshow)open_gallery();
        else {photo_fill=0;photo_controls=1;}
        return 1;
    }
    char id[64];
    if(view==GALLERY && lumen_action(in,id,"long_pressed")) {
        int index=lumen_action_index(id,"photo",16);
        if(index>=0 && *ids[index]) {
            selected=index;
            const char *choices[]={word("Ordner","Album","Album"),
                word("Als Sperrbild verwenden","Use as lock screen","Utiliser en veille")};
            lumen_select(choices,2,-1,3);
        }
        return 1;
    }
    if(!lumen_action(in,id,"clicked"))return 0;
    if(confirm) {
        if(!strcmp(id,"confirm-delete")){request("delete",ids[selected],2);view=GALLERY;lumen_back=0;}
        if(!strcmp(id,"confirm-delete") || !strcmp(id,"cancel-delete"))confirm=0;
        return 1;
    }
    if(view==PHOTO) {
        if(!strcmp(id,"previous"))advance(-1);
        else if(!strcmp(id,"next"))advance(1);
        else if(!strcmp(id,"fullscreen")){photo_fill=1;photo_controls=0;}
        else if(!strcmp(id,"delete"))confirm=1;
        else if(!strcmp(id,"move"))menu(1);
        else if(!strcmp(id,"rotate"))request("rotate",ids[selected],2);
        return 1;
    }
    if(!strcmp(id,"settings")){view=view==SETTINGS ? GALLERY : SETTINGS;lumen_back=view!=GALLERY;}
    else if(!strcmp(id,"transfer"))lumen_open_provider("file-transfer");
    else if(!strcmp(id,"new-album"))lumen_request("input",word("Neuer Ordner","New album","Nouvel album"),"",1);
    else if(view==SETTINGS) {
        if(!strcmp(id,"duration")){
            const char *choices[]={"5 s","10 s","15 s","20 s","30 s","60 s","120 s"};
            int current=1;for(int i=0;i<7;i++)if(durations[i]==seconds)current=i;
            lumen_select(choices,7,current,4);
        } else if(!strcmp(id,"fit")) {
            const char *choices[]={word("Einpassen","Fit","Ajuster"),word("Ausfüllen","Fill","Remplir")};
            lumen_select(choices,2,fill,5);
        } else if(!strcmp(id,"orientation")) {
            const char *choices[]={word("Hochformat","Portrait","Portrait"),word("Querformat","Landscape","Paysage")};
            lumen_select(choices,2,rotation,6);
        }
    } else if(view==GALLERY) {
        if(!strcmp(id,"albums"))menu(0);
        else if(!strcmp(id,"slideshow") && count)show_photo(0,1);
        else {
            int index=lumen_action_index(id,"photo",16);
            if(index>=0 && *ids[index])show_photo(index,0);
        }
    }
    return 1;
}
int main(void){lumen_run(draw,input,NULL);return 0;}
