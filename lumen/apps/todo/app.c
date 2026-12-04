#include "lumen_app.h"
#include <strings.h>

enum { LIMIT=256, LIST_LIMIT=24, DEFAULT_LISTS=3, TAB_COUNT=3, DONE=2, PINNED=4,
       ADD=1, EDIT, DELETE, DEADLINE, ADD_LIST, LIST_ACTIONS, RENAME_LIST, DELETE_LIST, CHOOSE_LIST };
typedef struct {char title[200];int state;int64_t created;} LegacyTask;
typedef struct {char title[200];int state;int64_t created,deadline;int timed;} Task;
/* Keep legacy Task shape and state files intact. All writers of the new format
   commit the list names, membership and tasks together in one atomic state. */
static struct {
    uint32_t version,list_count;
    char names[LIST_LIMIT][64];
    unsigned char membership[LIMIT];
    Task tasks[LIMIT];
} state;
#define tasks state.tasks
static int count,tab,tab_group,page,editing=-1;
static int list_actions[4],list_action_count,menu_tab=-1;
static int remembered_tab[(LIST_LIMIT+TAB_COUNT-1)/TAB_COUNT];
static int remembered_page[LIST_LIMIT];
static unsigned task_ids[LIMIT],next_task_id;
static unsigned char reset_snapshot[LIMIT];
static int undo_tab=-1;

static const char *word(const char *de,const char *en,const char *fr) {
    return lumen_language==1 ? en : lumen_language==2 ? fr : de;
}
static const char *list_name(int list) {
    if(list==0)return word("ToDo","ToDo","À faire");
    if(list==1)return word("Urlaub","Holiday","Vacances");
    if(list==2)return word("Einkauf","Shopping","Courses");
    return state.names[list];
}
static void load(void) {
    if(!app_state_load("lists-v3.bin",&state,sizeof(state)) ||
       state.version!=3 || state.list_count<DEFAULT_LISTS || state.list_count>LIST_LIMIT) {
        memset(&state,0,sizeof(state));
        state.version=3;state.list_count=DEFAULT_LISTS;
        if(!app_state_load("tasks-v2.bin",tasks,sizeof(tasks))) {
            static LegacyTask old[LIMIT];
            memset(tasks,0,sizeof(tasks));
            if(!app_state_load("tasks.bin",old,sizeof(old))) {
                static unsigned char legacy[8+sizeof(old)];
                memset(old,0,sizeof(old));
                if(lumen_legacy_state("tasks-1.bin",legacy,sizeof(legacy))) {
                    uint32_t header[2];memcpy(header,legacy,8);
                    if(header[0]==0x4c554d16 && header[1]==sizeof(old))memcpy(old,legacy+8,sizeof(old));
                }
            }
            for(int i=0;i<LIMIT;i++) {
                memcpy(tasks[i].title,old[i].title,sizeof(tasks[i].title));
                tasks[i].state=old[i].state;tasks[i].created=old[i].created;
            }
        }
    }
    for(unsigned i=DEFAULT_LISTS;i<state.list_count;i++)state.names[i][sizeof(state.names[i])-1]=0;
    for(int i=0;i<LIMIT;i++) {
        tasks[i].title[sizeof(tasks[i].title)-1]=0;
        if(*tasks[i].title) {
            tasks[i].state&=DONE|PINNED;
            state.membership[count]=state.membership[i]<state.list_count ? state.membership[i] : 0;
            tasks[count++]=tasks[i];
        }
    }
    memset(tasks+count,0,(LIMIT-count)*sizeof(*tasks));
    memset(state.membership+count,0,(size_t)(LIMIT-count));
    for(int i=0;i<count;i++)task_ids[i]=next_task_id++;
}
static void notify(const char *message) {lumen_request("notify","",message,0);}
static void save(void) {
    if(!app_state_save("lists-v3.bin",&state,sizeof(state)))
        notify(word("Speichern fehlgeschlagen.","Could not save.","Enregistrement impossible."));
}
static void show_list(int i) {
    if(i<0 || (unsigned)i>=state.list_count)return;
    if(i==tab)return;
    remembered_page[tab]=page;
    tab=i;tab_group=i/TAB_COUNT;
    remembered_tab[tab_group]=i%TAB_COUNT;
    page=remembered_page[tab];editing=-1;menu_tab=-1;
}
static void show_group(int group) {
    if(group<0 || group>=(int)(state.list_count+TAB_COUNT-1)/TAB_COUNT)return;
    int first=group*TAB_COUNT,target=first+remembered_tab[group];
    show_list((unsigned)target<state.list_count ? target : first);
}
static int local_count(int only_checked) {
    int total=0;
    for(int i=0;i<count;i++)if(state.membership[i]==tab && (!only_checked || (tasks[i].state&DONE)))total++;
    return total;
}
static void deadline_label(const Task *task,char *out,size_t capacity) {
    *out=0;
    if(!task->deadline)return;
    time_t date=(time_t)task->deadline;
    struct tm time;
    if(localtime_r(&date,&time))strftime(out,capacity,task->timed ? "%Y-%m-%d %H:%M" : "%Y-%m-%d",&time);
}
static int deadline_parse(const char *text,int64_t *deadline,int *timed) {
    if(!*text){*deadline=*timed=0;return 1;}
    size_t size=strlen(text);
    if(size!=10 && size!=16)return 0;
    int year,month,day,hour=23,minute=59,read=0;
    int fields=size==16 ? sscanf(text,"%4d-%2d-%2d %2d:%2d%n",&year,&month,&day,&hour,&minute,&read) :
                          sscanf(text,"%4d-%2d-%2d%n",&year,&month,&day,&read);
    if(fields!=(size==16 ? 5 : 3) || read!=(int)size || year<1970 || year>9999)return 0;
    struct tm value={.tm_year=year-1900,.tm_mon=month-1,.tm_mday=day,
                     .tm_hour=hour,.tm_min=minute,.tm_sec=size==10 ? 59 : 0,.tm_isdst=-1};
    time_t seconds=mktime(&value);
    if(seconds<0)return 0;
    char normalized[32];
    if(!strftime(normalized,sizeof(normalized),size==16 ? "%Y-%m-%d %H:%M" : "%Y-%m-%d",&value) ||
       strcmp(text,normalized))return 0;
    *deadline=(int64_t)seconds;*timed=size==16;
    return 1;
}
static int task_order(const void *a,const void *b) {
    int i=*(const int *)a,j=*(const int *)b;
    int checked_i=!!(tasks[i].state&DONE),checked_j=!!(tasks[j].state&DONE);
    if(checked_i!=checked_j)return checked_i-checked_j;
    int x=!!(tasks[i].state&PINNED),y=!!(tasks[j].state&PINNED);
    if(x!=y)return y-x;
    int64_t first=tasks[i].deadline,second=tasks[j].deadline;
    if((first!=0)!=(second!=0))return first ? -1 : 1;
    if(first!=second)return first<second ? -1 : 1;
    return i-j;
}
static void draw(void) {
    int start=tab_group*TAB_COUNT,n=(int)state.list_count-start;
    if(n>TAB_COUNT)n=TAB_COUNT;
    const char *labels[TAB_COUNT];
    for(int i=0;i<n;i++)labels[i]=list_name(start+i);
    int prev=start>0,next=(unsigned)(start+n)<state.list_count;
    if(prev)lumen_icon_action("previous-lists",28,74,IC_PREV);
    if(next)lumen_icon_action("next-lists",359,74,IC_NEXT);
    int tabs_x=prev ? 74 : 28,tabs_w=375-46*(prev+next);
    if(n>1)lumen_segments("lists",tabs_x,74,tabs_w,44,labels,n,tab-start);
    else lumen_button_action("choose-list",tabs_x,74,tabs_w,44,labels[0],1);
    lumen_icon_action("list-options",410,74,IC_MORE);
    lumen_icon_action("new-list",469,74,IC_FOLDER_PLUS);
    lumen_icon_action("add",528,74,IC_PLUS);
    /* Keep the complete active name readable even when its tab truncates it. */
    if(n>1 && tab>=DEFAULT_LISTS)
        lumen_text(28,118,544,19,list_name(tab),PAINT_SECONDARY,70,1);

    int rows=0,order[LIMIT],norder=0;
    lumen_flow_list(1,page);
    for(int i=0;i<count;i++)if(state.membership[i]==tab)order[norder++]=i;
    qsort(order,norder,sizeof(*order),task_order);
    time_t now=time(NULL);
    int review_deadlines=0,checked_total=0;
    for(int rank=0;rank<norder;rank++) {
        int i=order[rank],checked=!!(tasks[i].state&DONE);
        checked_total+=checked;
        char id[16],due[32];snprintf(id,sizeof(id),"%u",task_ids[i]);
        deadline_label(&tasks[i],due,sizeof(due));
        int warning=!checked && tasks[i].deadline && tasks[i].deadline<=(int64_t)now+86400;
        if(!checked && tasks[i].deadline>(int64_t)now+86400)review_deadlines=1;
        lumen_flow_row_detail(rows++,id,tasks[i].title,0,checked,tasks[i].state&PINNED,due,warning);
    }
    lumen_flow_end();
    if(review_deadlines)lumen_schedule(60000);
    if(rows) {
        char progress[80];
        snprintf(progress,sizeof(progress),word("%d / %d erledigt","%d / %d checked","%d / %d cochés"),checked_total,rows);
        lumen_text(28,744,165,44,progress,PAINT_SECONDARY,55,1);
        if(checked_total)
            lumen_button_action("uncheck-all",399,744,173,44,
                word("Häkchen löschen","Uncheck all","Tout décocher"),0);
        else if(undo_tab==tab)
            lumen_button_action("undo-reset",399,744,173,44,
                word("Rückgängig","Undo reset","Annuler"),0);
    } else {
        ui_paint_icon_button(278,278,IC_DONE);
        ui_paint_text(28,338,544,44,list_name(tab),PAINT_HEADING);
        const char *hint=tab==1 ? word("Was möchtest du einpacken?","What do you need to pack?","Qu’emportez-vous en vacances ?") :
            tab==2 ? word("Was brauchst du beim nächsten Einkauf?","What do you need to pick up?","De quoi avez-vous besoin ?") :
            word("Diese Liste ist leer.","This list is empty.","Cette liste est vide.");
        ui_paint_text(28,388,544,36,hint,PAINT_SECONDARY);
        lumen_button_action("first-item",178,449,244,48,word("Eintrag hinzufügen","Add an item","Ajouter un élément"),1);
    }
}
static void choose_list(const char *anchor) {
    const char *labels[LIST_LIMIT];
    for(unsigned i=0;i<state.list_count;i++)labels[i]=list_name((int)i);
    lumen_select_anchored(labels,(int)state.list_count,tab,CHOOSE_LIST,anchor);
}
static void list_menu(void) {
    const char *choices[4];int icons[4];
    list_action_count=0;menu_tab=tab;
    choices[list_action_count]=word("Alle Listen","All lists","Toutes les listes");
    icons[list_action_count]=IC_CONTENTS;list_actions[list_action_count++]=CHOOSE_LIST;
    if(tab>=DEFAULT_LISTS) {
        choices[list_action_count]=word("Liste umbenennen","Rename list","Renommer la liste");
        icons[list_action_count]=IC_EDIT;list_actions[list_action_count++]=RENAME_LIST;
        if(!local_count(0)) {
            choices[list_action_count]=word("Leere Liste löschen","Delete empty list","Supprimer la liste vide");
            icons[list_action_count]=IC_TRASH;list_actions[list_action_count++]=DELETE_LIST;
        }
    }
    lumen_select_menu(choices,icons,list_action_count,-1,LIST_ACTIONS,"list-options");
}
static void uncheck_list(void) {
    if(!local_count(1))return;
    memset(reset_snapshot,0,sizeof(reset_snapshot));
    for(int i=0;i<count;i++)if(state.membership[i]==tab && (tasks[i].state&DONE)) {
        reset_snapshot[i]=1;tasks[i].state&=~DONE;
    }
    undo_tab=tab;page=0;save();
}
static void undo_reset(void) {
    if(undo_tab!=tab)return;
    for(int i=0;i<count;i++)if(reset_snapshot[i] && state.membership[i]==tab)tasks[i].state|=DONE;
    undo_tab=-1;page=0;save();
}
static int list_name_valid(const char *name,int exclude) {
    int letters=0;
    for(const unsigned char *p=(const unsigned char *)name;*p;p++) {
        if(*p<32 || *p==127)return 0;
        if(*p>' ')letters++;
    }
    if(!letters || strlen(name)>=sizeof(state.names[0]))return 0;
    for(unsigned i=0;i<state.list_count;i++)
        if((int)i!=exclude && !strcasecmp(name,list_name((int)i)))return 0;
    return 1;
}
static int input(const Input *in) {
    if(in->kind==INPUT_PAGE){page=in->x;return 1;}
    if(in->kind==INPUT_COMPONENT) {
        char id[24],gesture[24],value[8];
        lumen_string("id",id,sizeof(id));lumen_string("gesture",gesture,sizeof(gesture));
        if(!strcmp(id,"lists") && !strcmp(gesture,"selected") &&
           lumen_string("text",value,sizeof(value))) {
            char *end;long i=strtol(value,&end,10);
            if(*value && !*end && i>=0 && i<TAB_COUNT)show_list(tab_group*TAB_COUNT+(int)i);
            return 1;
        }
        if(!strcmp(gesture,"clicked")) {
            if(!strcmp(id,"add") || !strcmp(id,"first-item")) {
                if(count<LIMIT)lumen_request("input",word("Neuer Eintrag","New item","Nouvel élément"),"",ADD);
                else notify(word("Eintragslimit erreicht.","Item limit reached.","Limite d’éléments atteinte."));
                return 1;
            }
            if(!strcmp(id,"new-list")) {
                if(state.list_count<LIST_LIMIT)lumen_request("input",word("Neue Liste","New list","Nouvelle liste"),"",ADD_LIST);
                else notify(word("Listenlimit erreicht.","List limit reached.","Limite de listes atteinte."));
                return 1;
            }
            if(!strcmp(id,"list-options")){list_menu();return 1;}
            if(!strcmp(id,"choose-list")){choose_list("choose-list");return 1;}
            if(!strcmp(id,"uncheck-all")){uncheck_list();return 1;}
            if(!strcmp(id,"undo-reset")){undo_reset();return 1;}
            if(!strcmp(id,"previous-lists")){show_group(tab_group-1);return 1;}
            if(!strcmp(id,"next-lists")){show_group(tab_group+1);return 1;}
        }
        char *end;unsigned long item=strtoul(id,&end,10);
        if(id[0]<'0' || id[0]>'9' || *end)return 0;
        int i=0;
        while(i<count && task_ids[i]!=item)i++;
        if(i==count || state.membership[i]!=tab)return 0;
        if(!strcmp(gesture,"toggled")) {
            if(undo_tab==tab)undo_tab=-1;
            tasks[i].state^=DONE;save();
        } else if(!strcmp(gesture,"pinned")) {
            tasks[i].state^=PINNED;page=0;save();
        } else if(!strcmp(gesture,"deadline")) {
            char due[32];deadline_label(&tasks[i],due,sizeof(due));editing=i;
            lumen_request("input",word("Frist: JJJJ-MM-TT [HH:MM]","Due: YYYY-MM-DD [HH:MM]",
                "Échéance : AAAA-MM-JJ [HH:MM]"),due,DEADLINE);
        } else if(!strcmp(gesture,"deleted")) {
            editing=i;
            const char *choices[]={word("Abbrechen","Cancel","Annuler"),word("Eintrag löschen","Delete item","Supprimer l’élément")};
            lumen_select(choices,2,-1,DELETE);
        } else if(!strcmp(gesture,"clicked")) {
            editing=i;
            lumen_request("input",word("Eintrag bearbeiten","Edit item","Modifier l’élément"),tasks[i].title,EDIT);
        }
        return 1;
    }
    if(in->kind==INPUT_SELECT && in->x==LIST_ACTIONS) {
        if(menu_tab!=tab || in->y<0 || in->y>=list_action_count)return 1;
        switch(list_actions[in->y]) {
        case CHOOSE_LIST:choose_list("list-options");break;
        case RENAME_LIST:
            if(tab>=DEFAULT_LISTS)lumen_request("input",word("Liste umbenennen","Rename list","Renommer la liste"),list_name(tab),RENAME_LIST);
            break;
        case DELETE_LIST:
            if(tab>=DEFAULT_LISTS && !local_count(0)) {
                memmove(state.names+tab,state.names+tab+1,(state.list_count-tab-1)*sizeof(state.names[0]));
                memset(state.names[--state.list_count],0,sizeof(state.names[0]));
                for(int i=0;i<count;i++)if(state.membership[i]>tab)state.membership[i]--;
                if(undo_tab==tab)undo_tab=-1;
                else if(undo_tab>tab)undo_tab--;
                /* Only the removed tab and subsequent tab positions change. */
                int removed=tab;
                show_list(tab-1);
                memmove(remembered_page+removed,remembered_page+removed+1,
                    (state.list_count-removed)*sizeof(remembered_page[0]));
                remembered_page[state.list_count]=0;
                for(int i=removed/TAB_COUNT;i<(LIST_LIMIT+TAB_COUNT-1)/TAB_COUNT;i++)remembered_tab[i]=0;
                remembered_tab[tab_group]=tab%TAB_COUNT;
                save();
            }
            break;
        }
        list_action_count=0;return 1;
    }
    if(in->kind==INPUT_SELECT && in->x==CHOOSE_LIST) {
        show_list(in->y);return 1;
    }
    if(in->kind==INPUT_SELECT && in->x==DELETE) {
        if(in->y==1 && editing>=0 && editing<count && state.membership[editing]==tab) {
            memmove(tasks+editing,tasks+editing+1,(count-editing-1)*sizeof(*tasks));
            memmove(task_ids+editing,task_ids+editing+1,(count-editing-1)*sizeof(*task_ids));
            memmove(reset_snapshot+editing,reset_snapshot+editing+1,(size_t)(count-editing-1));
            reset_snapshot[count-1]=0;
            memmove(state.membership+editing,state.membership+editing+1,(size_t)(count-editing-1));
            memset(tasks+--count,0,sizeof(*tasks));state.membership[count]=0;
            if(undo_tab==tab && !memchr(reset_snapshot,1,(size_t)count))undo_tab=-1;
            save();
        }
        editing=-1;return 1;
    }
    if(in->kind==INPUT_TEXT) {
        char title[200];
        if(!wire_bounded_string("text",title,sizeof(title)))return 0;
        if(in->x==ADD_LIST || in->x==RENAME_LIST) {
            int rename=in->x==RENAME_LIST;
            if((rename && tab<DEFAULT_LISTS) || (!rename && state.list_count>=LIST_LIMIT))return 1;
            if(!*title)return 1;
            if(!list_name_valid(title,rename ? tab : -1)) {
                notify(word("Wähle einen kurzen, eindeutigen Listennamen.","Choose a short, unique list name.",
                    "Choisissez un nom de liste court et unique."));
                return 1;
            }
            int target=rename ? tab : (int)state.list_count++;
            snprintf(state.names[target],sizeof(state.names[0]),"%s",title);
            show_list(target);save();return 1;
        }
        if(in->x==DEADLINE && editing>=0 && editing<count && state.membership[editing]==tab) {
            Task *task=&tasks[editing];editing=-1;
            if(deadline_parse(title,&task->deadline,&task->timed)){page=0;save();}
            else notify(word("Ungültige Frist. JJJJ-MM-TT [HH:MM] verwenden.",
                "Invalid deadline. Use YYYY-MM-DD [HH:MM].","Échéance invalide. Utilisez AAAA-MM-JJ [HH:MM]."));
            return 1;
        }
        if(!*title)return 0;
        if(in->x==ADD && count<LIMIT) {
            state.membership[count]=(unsigned char)tab;
            task_ids[count]=next_task_id++;
            reset_snapshot[count]=0;
            Task *task=&tasks[count++];
            *task=(Task){.created=time(NULL)};snprintf(task->title,sizeof(task->title),"%s",title);
            page=0;save();
        } else if(in->x==EDIT && editing>=0 && editing<count && state.membership[editing]==tab) {
            snprintf(tasks[editing].title,sizeof(tasks[editing].title),"%s",title);editing=-1;save();
        }
        return 1;
    }
    return 1;
}
int main(void){load();lumen_run(draw,input,NULL);return 0;}
