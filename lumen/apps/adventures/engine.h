#ifndef LUMEN_INK_ENGINE
#define LUMEN_INK_ENGINE
#include "quickjs.h"
#include <time.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { INK_JSON_MAX=1024*1024, INK_STATE_MAX=384*1024, INK_TEXT_MAX=8192, INK_CHOICE_MAX=40, INK_LABEL_MAX=320 };
typedef struct {
    uint32_t version,source;
    int decisions,complete,more,count,page,picking;
    char title[128],art[129],text[INK_TEXT_MAX],choices[INK_CHOICE_MAX][INK_LABEL_MAX];
} InkScene;

static JSRuntime *ink_rt;
static JSContext *ink_ctx;
static int64_t ink_deadline;
enum { INK_OK, INK_ENGINE, INK_FORMAT, INK_STORY };
static int ink_failure;
static int64_t ink_now(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC,&t);
    return (int64_t)t.tv_sec*1000+t.tv_nsec/1000000;
}
static int ink_interrupt(JSRuntime *runtime,void *user) {
    (void)runtime;(void)user;
    return ink_now()>ink_deadline;
}
static void ink_close(void) {
    if(ink_ctx)JS_FreeContext(ink_ctx);
    if(ink_rt)JS_FreeRuntime(ink_rt);
    ink_ctx=NULL;ink_rt=NULL;
}
static JSValue ink_call(const char *method,int argc,JSValue *args) {
    JSValue global=JS_GetGlobalObject(ink_ctx),function=JS_GetPropertyStr(ink_ctx,global,method);
    ink_deadline=ink_now()+2000;
    JSValue answer=JS_Call(ink_ctx,function,JS_UNDEFINED,argc,args);
    JS_FreeValue(ink_ctx,function);
    JS_FreeValue(ink_ctx,global);
    return answer;
}
static int ink_eval(const char *source,size_t bytes,const char *name) {
    ink_deadline=ink_now()+2500;
    JSValue result=JS_Eval(ink_ctx,source,bytes,name,JS_EVAL_TYPE_GLOBAL);
    int ok=!JS_IsException(result);
    JS_FreeValue(ink_ctx,result);
    return ok;
}
static int ink_start(const char *story,size_t bytes,const char *state) {
    static const char bridge[]=
        "let story;\n"
        "function inkOpen(source,save){"
          "if(!source||typeof source.inkVersion!=='number'||!Array.isArray(source.root))throw Error('Not Ink');"
          "story=new inkjs.Story(source);"
          "story.allowExternalFunctionFallbacks=true;"
          "story.onError=function(message,kind){if(kind===2)throw Error(message);};"
          "if(save)story.state.LoadJson(save);"
          "return true;"
        "}\n"
        "function inkAdvance(choice){"
          "if(choice>=0)story.ChooseChoiceIndex(choice);"
          "let text='',art='',title='',steps=0;"
          "function tags(t){for(const tag of (t||[])){"
          "let m=/^(?:image|illustration)\\s*:\\s*(.+)$/i.exec(tag);if(m)art=m[1].trim();"
          "m=/^title\\s*:\\s*(.+)$/i.exec(tag);if(m)title=m[1].trim();}}"
          "if(story.state.currentTurnIndex<0)tags(story.globalTags);"
          "while(story.canContinue && text.length<1750 && steps++<96){const line=story.Continue();"
          " if(line.length>2000)throw Error('Ink line too long');text+=line;tags(story.currentTags);}"
          "const more=story.canContinue;"
          "const choices=more?[]:story.currentChoices.map(c=>c.text);"
          "function plain(s){return s.replace(/<br ?\\/?>/gi,'\\n').replace(/<\\/?(?:i|strong)>/gi,'');}"
          "return {text:plain(text),art,title,more,choices:choices.map(plain),complete:!more&&!choices.length};"
        "}\n"
        "function inkSave(){return story.state.ToJson();}";
    ink_close();
    ink_failure=INK_ENGINE;
    ink_rt=JS_NewRuntime();
    if(!ink_rt)return 0;
    JS_SetMemoryLimit(ink_rt,14*1024*1024);
    JS_SetMaxStackSize(ink_rt,192*1024);
    JS_SetInterruptHandler(ink_rt,ink_interrupt,NULL);
    ink_ctx=JS_NewContext(ink_rt);
    if(!ink_ctx){ink_close();return 0;}
    char *js=malloc(224*1024);
    size_t size=0;
    if(!js || !lumen_storage_read_at(getenv("LUMEN_APP_ASSETS"),"assets/ink.js",js,224*1024-1,&size)) {
        free(js);ink_close();return 0;
    }
    js[size]=0;
    int ok=ink_eval(js,size,"ink.js") && ink_eval(bridge,sizeof(bridge)-1,"lumen-ink");
    free(js);
    if(ok && bytes>=3 && !memcmp(story,"\xef\xbb\xbf",3)){story+=3;bytes-=3;}
    if(ok) {
        ink_deadline=ink_now()+2000;
        JSValue value=JS_ParseJSON(ink_ctx,story,bytes,"story.json");
        if(JS_IsException(value)){ink_failure=INK_FORMAT;ok=0;}
        else {
            ink_failure=INK_STORY;
            JSValue args[2]={value,JS_NewString(ink_ctx,state ? state : "")};
            JSValue reply=ink_call("inkOpen",2,args);
            ok=!JS_IsException(reply) && JS_ToBool(ink_ctx,reply)>0;
            JS_FreeValue(ink_ctx,reply);
            JS_FreeValue(ink_ctx,args[1]);
        }
        JS_FreeValue(ink_ctx,value);
    }
    if(!ok)ink_close();
    else ink_failure=INK_OK;
    return ok;
}
static int ink_copy(JSValue value,char *out,size_t cap,int truncate) {
    size_t length=0;
    const char *text=JS_ToCStringLen(ink_ctx,&length,value);
    if(!text)return 0;
    int ok=0;
    if(!memchr(text,0,length) && (length<cap || truncate)) {
        if(length>=cap) {
            length=cap-1;
            while(length && ((unsigned char)text[length]&0xc0)==0x80)length--;
        }
        memcpy(out,text,length);
        out[length]=0;
        ok=1;
    }
    JS_FreeCString(ink_ctx,text);
    return ok;
}
static int ink_property(JSValue object,const char *key,char *out,size_t cap,int truncate) {
    JSValue value=JS_GetPropertyStr(ink_ctx,object,key);
    int ok=JS_IsString(value) && ink_copy(value,out,cap,truncate);
    JS_FreeValue(ink_ctx,value);
    return ok;
}
static int ink_truth(JSValue object,const char *key) {
    JSValue value=JS_GetPropertyStr(ink_ctx,object,key);
    int truth=JS_ToBool(ink_ctx,value);
    JS_FreeValue(ink_ctx,value);
    return truth>0;
}
static int ink_advance(InkScene *scene,int choice) {
    JSValue arg=JS_NewInt32(ink_ctx,choice);
    JSValue record=ink_call("inkAdvance",1,&arg);
    char title[sizeof(scene->title)];
    int ok=!JS_IsException(record) && ink_property(record,"text",scene->text,sizeof(scene->text),0) &&
        ink_property(record,"art",scene->art,sizeof(scene->art),1) &&
        ink_property(record,"title",title,sizeof(title),1);
    if(ok) {
        if(*title)memcpy(scene->title,title,strlen(title)+1);
        JSValue choices=JS_GetPropertyStr(ink_ctx,record,"choices");
        JSValue length=JS_GetPropertyStr(ink_ctx,choices,"length");
        int32_t count=0;
        ok=!JS_ToInt32(ink_ctx,&count,length) && count>=0 && count<=INK_CHOICE_MAX;
        scene->count=ok ? count : 0;
        scene->complete=ink_truth(record,"complete");
        scene->more=ink_truth(record,"more");
        scene->page=0;scene->picking=0;
        if(choice>=0 && scene->decisions<1000000)scene->decisions++;
        for(int i=0;i<scene->count && ok;i++) {
            JSValue label=JS_GetPropertyUint32(ink_ctx,choices,(uint32_t)i);
            ok=JS_IsString(label) && ink_copy(label,scene->choices[i],sizeof(scene->choices[i]),1);
            JS_FreeValue(ink_ctx,label);
        }
        JS_FreeValue(ink_ctx,length);
        JS_FreeValue(ink_ctx,choices);
    }
    JS_FreeValue(ink_ctx,record);
    return ok;
}
static int ink_save(char *save,size_t cap) {
    JSValue value=ink_call("inkSave",0,NULL);
    int ok=JS_IsString(value) && ink_copy(value,save,cap,0);
    JS_FreeValue(ink_ctx,value);
    return ok;
}
#endif
