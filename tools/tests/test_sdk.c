#include <errno.h>
#include <sys/stat.h>
#include <unistd.h>
static int fixture_dir_sync_error,fixture_file_sync_error;
static int fixture_fsync(int fd) {
    struct stat status;
    if(!fstat(fd,&status)) {
        int failure=S_ISDIR(status.st_mode) ? fixture_dir_sync_error : fixture_file_sync_error;
        if(failure){errno=failure;return -1;}
    }
    return fsync(fd);
}
#define fsync fixture_fsync
#include "../sdk/lumen_app.h"
#undef fsync
#include "../sdk/lumen_http.h"
#include <assert.h>
#include <stdio.h>

static int check_entry(const char *name,int directory,void *context) {
    int *count=context;
    assert(!strcmp(name,"one.txt") && !directory);
    (*count)++;
    return 0;
}

static void check_http(const char *directory) {
    char curl[2048];
    snprintf(curl,sizeof(curl),"%s/curl",directory);
    FILE *fixture=fopen(curl,"w");
    assert(fixture);
    fputs("#!/bin/sh\n"
          "case \"$*\" in *fixture-bearer*) exit 2;; esac\n"
          "for argument do url=$argument; done\n"
          "case \"$url\" in\n"
          " */exact) printf %s 12345678;;\n"
          " */timeout) exit 28;;\n"
          " */dns) exit 6;;\n"
          " */tls) exit 60;;\n"
          " */server) exit 22;;\n"
          " */client) exit 127;;\n"
          " */errors) case \"$*\" in *--fail*) exit 22;; *--write-out*) exit 2;; *) printf %s 'error';; esac;;\n"
          " */redirect) exit 47;;\n"
          " */upgrade) printf %s https://fixture.invalid/upgrade;;\n"
          " */other-host) printf %s https://other.invalid/other-host;;\n"
          " */partial) printf %s partial; exit 18;;\n"
          " */large) printf %s 123456789;;\n"
          " */binary) printf 'A\\000Z';;\n"
          " */json) cfg=$(/bin/cat); case \"$cfg\" in *'Authorization: Bearer fixture-bearer'*) printf %s '{}' ;; *) exit 3;; esac;;\n"
          " *) exit 4;;\n"
          "esac\n",fixture);
    assert(!fclose(fixture) && !chmod(curl,0700));
    char *path=strdup(getenv("PATH"));
    assert(path && !setenv("PATH",directory,1));
    char text[9];
    assert(lumen_https_get("https://fixture.invalid/exact",text,sizeof(text)) && !strcmp(text,"12345678"));
    assert(!lumen_https_get("https://fixture.invalid/large",text,sizeof(text)) && !*text);
    assert(!lumen_https_get("https://fixture.invalid/binary",text,sizeof(text)) && !*text);
    assert(lumen_http_text_result((LumenHttpRequest){.url="https://fixture.invalid/timeout"},text,sizeof(text))==LUMEN_HTTP_TIMEOUT);
    assert(lumen_http_text_result((LumenHttpRequest){.url="https://fixture.invalid/dns"},text,sizeof(text))==LUMEN_HTTP_DNS);
    assert(lumen_http_text_result((LumenHttpRequest){.url="https://fixture.invalid/tls"},text,sizeof(text))==LUMEN_HTTP_TLS);
    assert(lumen_http_text_result((LumenHttpRequest){.url="https://fixture.invalid/server"},text,sizeof(text))==LUMEN_HTTP_SERVER);
    assert(lumen_http_text_result((LumenHttpRequest){.url="https://fixture.invalid/client"},text,sizeof(text))==LUMEN_HTTP_CLIENT);
    LumenHttpRequest api={.url="https://fixture.invalid/errors"};
    assert(lumen_http_text_result(api,text,sizeof(text))==LUMEN_HTTP_SERVER);
    api.accept_http_errors=1;
    assert(lumen_http_text_result(api,text,sizeof(text))==LUMEN_HTTP_OK && !strcmp(text,"error"));
    assert(lumen_http_text_result((LumenHttpRequest){.url="https://fixture.invalid/redirect",.redirects=1},text,sizeof(text))==LUMEN_HTTP_REDIRECT_LIMIT);
    assert(lumen_http_same_host_tls("http://fixture.invalid/upgrade"));
    assert(!lumen_http_same_host_tls("http://fixture.invalid/other-host"));
    FILE *partial=tmpfile();
    assert(partial && lumen_http_download_result((LumenHttpRequest){.url="https://fixture.invalid/partial"},
        fileno(partial),16)==LUMEN_HTTP_INTERRUPTED && fgetc(partial)==EOF);
    fclose(partial);
    assert(!lumen_http_bearer("http://fixture.invalid/json","fixture-bearer",NULL,text,sizeof(text),1));
    assert(!lumen_https_get("http://fixture.invalid/exact",text,sizeof(text)));
    LumenHttpRequest post={.url="https://fixture.invalid/json",.bearer="fixture-bearer",.json="{\"v\":1}"};
    assert(lumen_http_text(post,text,sizeof(text)) && !strcmp(text,"{}"));
    post.redirects=1;
    assert(!lumen_http_text(post,text,sizeof(text)));
    FILE *file=tmpfile();
    assert(file && lumen_http_download((LumenHttpRequest){.url="https://fixture.invalid/binary"},fileno(file),3));
    assert(fread(text,1,3,file)==3 && !memcmp(text,"A\0Z",3));
    size_t written=7;
    assert(lumen_http_bytes_result((LumenHttpRequest){.url="https://fixture.invalid/binary"},text,3,&written)==LUMEN_HTTP_OK);
    assert(written==3 && !memcmp(text,"A\0Z",3));
    assert(lumen_http_bytes_result((LumenHttpRequest){.url="https://fixture.invalid/large"},text,8,&written)==LUMEN_HTTP_TOO_LARGE && !written);
    assert(lumen_http_bytes_result((LumenHttpRequest){.url="https://fixture.invalid/partial"},text,8,&written)==LUMEN_HTTP_INTERRUPTED && !written);

    fclose(file);
    assert(!setenv("PATH",path,1));
    free(path);
    assert(lumen_url_encode("Ä &",text,sizeof(text))==0 && !*text);
    char encoded[32];
    assert(lumen_url_encode("Ä &",encoded,sizeof(encoded)) && !strcmp(encoded,"%C3%84%20%26"));
    puts("PASS SDK HTTP limits, binary pipes and files, URL encoding, and bearer isolation.");
}

static void check_registered_state(void) {
    int value=7;
    assert(lumen_state_register("state.bin",2,&value,sizeof(value))==0);
    assert(lumen_state_checkpoint() && !lumen_storage_exists("state.bin"));
    lumen_state_dirty();
    assert(lumen_state_checkpoint() && !lumen_storage_exists("state.bin"));
    value=9;
    lumen_state_dirty();
    lumen_state.due=lumen_state_now()-1;
    lumen_state_idle();
    assert(!lumen_state.dirty && lumen_storage_exists("state.bin"));
    lumen_state_release();
    value=0;
    assert(lumen_state_register("state.bin",3,&value,sizeof(value))==-1 && value==0);
    assert(lumen_state_register("state.bin",2,&value,sizeof(value))==1 && value==9);
    lumen_state_release();
    puts("PASS SDK versioned state, idle checkpoints and unchanged-write suppression.");
}

int main(int argc,char **argv) {
    assert(argc==2 && !setenv("LUMEN_APP_DATA",argv[1],1));
    assert(wire_read("{\"nested\":{\"event\":\"wrong\"}, \"event\" : \"text\", \"n\":42, \"value\":\"A\\uD83D\\uDE00\"}"));
    assert(lumen_is("text") && !lumen_is("wrong") && lumen_number("n")==42);
    char output[20];size_t size;
    assert(lumen_string("value",output,sizeof(output)) && !strcmp(output,"A😀"));
    assert(!wire_read("{\"event\":\"text\", \"x\":12x}"));
    assert(!wire_read("{\"text\":\"\\uD800\"}"));
    assert(lumen_storage_write("documents/notes/one.txt","hello",5));
    assert(lumen_storage_read("documents/notes/one.txt",output,sizeof(output),&size));
    assert(size==5 && !memcmp(output,"hello",5));
    assert(!lumen_storage_write("documents/../escape","x",1));
    char link[2048];snprintf(link,sizeof(link),"%s/link",argv[1]);
    assert(!symlink("/tmp",link));
    assert(!lumen_storage_write("link/outside","x",1));
    assert(!lumen_storage_read("link/outside",output,sizeof(output),&size));
    assert(lumen_storage_exists("documents/notes/one.txt"));
    assert(!lumen_storage_exists("link") && !lumen_storage_list("link",check_entry,&(int){0}));
    assert(lumen_storage_mkdir("documents/drafts/deep") && lumen_storage_mkdir("documents/drafts/deep"));
    assert(lumen_storage_exists("documents/drafts/deep"));
    assert(!lumen_storage_mkdir("documents/notes/one.txt"));
    assert(!lumen_storage_mkdir("link/new") && !lumen_storage_mkdir("documents/../escape"));
    int count=0;
    assert(lumen_storage_list("documents/notes",check_entry,&count) && count==1);
    assert(lumen_storage_delete("documents/notes/one.txt"));
    assert(!lumen_storage_exists("documents/notes/one.txt"));
    assert(lumen_storage_list("documents/notes",check_entry,&count) && count==1);
    fixture_dir_sync_error=EINVAL; /* USB user storage with no directory fsync */
    assert(lumen_storage_write("legacy-store/inbox/story.json","hello",5));
    assert(lumen_storage_read("legacy-store/inbox/story.json",output,sizeof(output),&size));
    assert(size==5 && !memcmp(output,"hello",5));
    assert(lumen_storage_mkdir("legacy-store/progress"));
    assert(lumen_storage_delete("legacy-store/inbox/story.json"));
    fixture_dir_sync_error=EIO;
    assert(!lumen_storage_write("legacy-store/new-dir/rejected.txt","x",1));
    fixture_dir_sync_error=0;
    fixture_file_sync_error=EIO;
    assert(!lumen_storage_write("legacy-store/file-error","x",1));
    assert(!lumen_storage_exists("legacy-store/file-error"));
    fixture_file_sync_error=0;
    puts("PASS user-store directory flush fallback; real directory and file I/O errors are not ignored.");
    check_http(argv[1]);
    check_registered_state();
    puts("PASS SDK JSON structure, Unicode, nested storage and traversal rejection.");
}
