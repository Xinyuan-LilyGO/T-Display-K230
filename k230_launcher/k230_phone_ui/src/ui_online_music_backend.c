#define _GNU_SOURCE
#include "ui_online_music_backend.h"
#include <curl/curl.h>
#include <openssl/sha.h>
#include <pthread.h>
#include <signal.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <sys/socket.h>
#include <fcntl.h>
#include <poll.h>
#include <errno.h>
#include <time.h>
#include <unistd.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef OM_CONFIG_PATH
#define OM_CONFIG_PATH "/root/.config/k230_phone_ui/online_music.bin"
#endif
#ifndef OM_RUNTIME_DIR
#define OM_RUNTIME_DIR "/tmp/k230-online-music"
#endif
#define OM_SESSION OM_RUNTIME_DIR "/session"
#define OM_STATUS OM_RUNTIME_DIR "/status"
#define OM_PROGRESS OM_RUNTIME_DIR "/progress"
#define OM_VOLUME "/root/.k230_phone_audio_volume"
#define OM_PCM "/root/app/k230_phone_ui/k230_pcm_volume"
/* Session and status contain no URL, account, password, salt or token. */
typedef struct {char magic[8];pid_t pid;unsigned long long start;int index,paused,mode,state,elapsed,pending,seek;ms_result queue;} session;
typedef struct {int state,elapsed;pid_t pid;unsigned long long decoded;} stream_status;
typedef struct {ms_config config;ms_item song;int seek;} stream_job;
typedef struct {om_action action;char value[MS_TEXT];int offset;ms_config config;unsigned generation;} request;
static pthread_mutex_t lock=PTHREAD_MUTEX_INITIALIZER;
static pthread_mutex_t playback_lock=PTHREAD_MUTEX_INITIALIZER,session_lock=PTHREAD_MUTEX_INITIALIZER;
static pthread_once_t once=PTHREAD_ONCE_INIT;
static pthread_t thread, playback_thread;
static ms_config config;
static om_view view;
static session playing;
static request pending;
static unsigned generation, play_generation;
static int session_dirty;
static pid_t retired[64];
static unsigned retired_count;
static int queued, play_pending, seek_pending, initialized, stop_requested;
static uint8_t pixels[OM_COVER_BYTES];
static int cover_valid;
/* One complete 60-album library page plus four recently opened covers.
 * Bounded to 12.5 MiB of decoded RGB565 data; process-local, never on disk. */
#ifndef COVER_CACHE_COUNT
#define COVER_CACHE_COUNT 64
#endif
#ifndef OM_COVER_TRACE
#if K230_PAGE_SMOKE_TEST
#define OM_COVER_TRACE(event) om_cover_test_trace(event,-1)
#else
#define OM_COVER_TRACE(event) ((void)0)
#endif
#ifndef OM_COVER_APP_CACHE_ENABLED
#define OM_COVER_APP_CACHE_ENABLED() 1
#endif
#endif
static struct {
    unsigned char account[SHA256_DIGEST_LENGTH];
    char id[MS_ID];
    uint8_t *data;
    unsigned long long used;
} cover_cache[COVER_CACHE_COUNT];
static unsigned long long cover_cache_clock;
static void cover_account(const ms_config *c,unsigned char *digest) {
    /* Ignore unused bytes after NULs, which may differ after editing a field. */
    ms_config canonical={0};
    snprintf(canonical.url,sizeof(canonical.url),"%s",c->url);
    snprintf(canonical.user,sizeof(canonical.user),"%s",c->user);
    snprintf(canonical.password,sizeof(canonical.password),"%s",c->password);
    SHA256((const unsigned char *)&canonical,sizeof(canonical),digest);
    ms_erase(&canonical,sizeof(canonical));
}
/* Caller holds lock; the UI gets a copy, never a pointer into an evictable slot. */
static int cached_cover(const unsigned char *account,const char *id,void *out) {
    if(!OM_COVER_APP_CACHE_ENABLED())return 0;
    for(int i=0;i<COVER_CACHE_COUNT;i++) {
        if(cover_cache[i].data&&!strcmp(cover_cache[i].id,id)&&
           !memcmp(cover_cache[i].account,account,SHA256_DIGEST_LENGTH)) {
            memcpy(out,cover_cache[i].data,OM_COVER_BYTES);
            cover_cache[i].used=++cover_cache_clock;OM_COVER_TRACE("hit");return 1;
        }
    }
    return 0;
}
static void clear_cover_cache(void) {
    for(int i=0;i<COVER_CACHE_COUNT;i++)free(cover_cache[i].data);
    memset(cover_cache,0,sizeof(cover_cache));cover_cache_clock=0;cover_valid=0;
}
static unsigned long long now_ms(void) {struct timespec t;clock_gettime(CLOCK_MONOTONIC,&t);return (unsigned long long)t.tv_sec*1000+t.tv_nsec/1000000;}
#if K230_PAGE_SMOKE_TEST
void om_cover_test_trace(const char *event,int value) {
    if(!getenv("K230_MUSIC_COVER_TRACE"))return;
    static pthread_mutex_t trace_lock=PTHREAD_MUTEX_INITIALIZER;
    pthread_mutex_lock(&trace_lock);
    FILE *f=fopen("/tmp/k230-music-cover-trace.jsonl","a");
    if(f){fprintf(f,"{\"pid\":%d,\"mono_ms\":%llu,\"event\":\"%s\",\"value\":%d}\n",(int)getpid(),now_ms(),event,value);fclose(f);}
    pthread_mutex_unlock(&trace_lock);
}
#endif
static int write_all(int fd,const void *p,size_t n) {const char *s=p;while(n){ssize_t k=write(fd,s,n);if(k<0&&errno==EINTR)continue;if(k<=0)return 0;s+=k;n-=k;}return 1;}
static int read_all(int fd,void *p,size_t n) {char *s=p;while(n){ssize_t k=read(fd,s,n);if(k<0&&errno==EINTR)continue;if(k<=0)return 0;s+=k;n-=k;}return 1;}
static int save_private(const char *path,const void *p,size_t n) {
    char tmp[640];snprintf(tmp,sizeof(tmp),"%s.XXXXXX",path);int fd=mkstemp(tmp);if(fd<0)return 0;
    int ok=fchmod(fd,0600)==0 && write_all(fd,p,n) && fsync(fd)==0; if(close(fd))ok=0;
    if(ok) ok=rename(tmp,path)==0;
    if(!ok) unlink(tmp);
    return ok;
}
static unsigned long long process_start(pid_t pid) {
    char path[64],buf[1024];snprintf(path,sizeof(path),"/proc/%d/stat",(int)pid);FILE *f=fopen(path,"r");if(!f)return 0;
    char *r=fgets(buf,sizeof(buf),f);fclose(f);if(!r)return 0;r=strrchr(buf,')');if(!r)return 0;r+=2;
    for(int field=3;field<22;field++){r=strchr(r,' ');if(!r)return 0;r++;}return strtoull(r,NULL,10);
}
static int alive(void) {return playing.pid>0 && playing.start && process_start(playing.pid)==playing.start;}
static void signal_player(int sig) {if(alive())kill(-playing.pid,sig);}
static void kill_player(void) {signal_player(SIGCONT);signal_player(SIGTERM);if(playing.pid>0 && retired_count<64)retired[retired_count++]=playing.pid;playing.pid=0;playing.start=0;}
static int load_private(const char *path,void *p,size_t n) {
    int fd=open(path,O_RDONLY|O_NOFOLLOW|O_CLOEXEC);if(fd<0)return 0;struct stat st;
    int ok=fstat(fd,&st)==0&&S_ISREG(st.st_mode)&&st.st_uid==geteuid()&&(st.st_mode&077)==0&&(size_t)st.st_size==n&&read_all(fd,p,n);close(fd);return ok;
}
static void save_session(void) {session s;pthread_mutex_lock(&session_lock);pthread_mutex_lock(&lock);playing.state=view.state;playing.elapsed=view.elapsed;playing.pending=play_pending;playing.seek=seek_pending;s=playing;pthread_mutex_unlock(&lock);save_private(OM_SESSION,&s,sizeof(s));pthread_mutex_unlock(&session_lock);}
static int cancelled(void *p) {unsigned n=*(unsigned *)p;pthread_mutex_lock(&lock);int yes=n!=generation;pthread_mutex_unlock(&lock);return yes;}
static void publish_current(void) {
    view.queue_count=playing.queue.count;view.index=playing.index;view.mode=playing.mode;
    if(playing.index>=0&&playing.index<playing.queue.count){view.current=playing.queue.items[playing.index];view.duration=view.current.duration;}
}
static void start_track(int seek) {
    stream_job job;int channel[2];pid_t pid;unsigned epoch;int pause_after;
    pthread_mutex_lock(&lock);kill_player();
    if(playing.index<0||playing.index>=playing.queue.count){pthread_mutex_unlock(&lock);return;}
    pause_after=seek>0&&view.state==OM_PAUSED;
    epoch=play_generation;memset(&job,0,sizeof(job));job.config=config;job.song=playing.queue.items[playing.index];job.seek=seek;
    view.state=OM_BUFFERING;view.elapsed=seek;view.error=MS_OK;playing.paused=0;publish_current();view.revision++;
    pthread_mutex_unlock(&lock);
    unlink(OM_STATUS);unlink(OM_PROGRESS);
    /* SOCK_CLOEXEC prevents future fork/exec children from keeping this secret channel. */
    if(socketpair(AF_UNIX,SOCK_STREAM|SOCK_CLOEXEC,0,channel))goto failed;
    pid=fork();
    if(pid==0){setpgid(0,0);dup2(channel[1],STDIN_FILENO);close(channel[0]);close(channel[1]);for(int fd=3;fd<1024;fd++)close(fd);execl("/proc/self/exe","k230_phone_ui","--online-music-stream",(char *)NULL);_exit(127);}
    close(channel[1]);if(pid<0){close(channel[0]);goto failed;}
    setpgid(pid,pid);
    int sent=write_all(channel[0],&job,sizeof(job));close(channel[0]);ms_erase(&job,sizeof(job));
    pthread_mutex_lock(&lock);if(epoch!=play_generation){kill(-pid,SIGTERM);if(retired_count<64)retired[retired_count++]=pid;pthread_mutex_unlock(&lock);return;}playing.pid=pid;playing.start=process_start(pid);playing.paused=pause_after;if(pause_after){signal_player(SIGSTOP);view.state=OM_PAUSED;}if(!sent)view.state=OM_FAILED;pthread_mutex_unlock(&lock);save_session();return;
failed:
    ms_erase(&job,sizeof(job));pthread_mutex_lock(&lock);view.state=OM_FAILED;view.error=MS_NETWORK;view.revision++;pthread_mutex_unlock(&lock);
}
static int decode_cover(const ms_config *c,const char *id,unsigned gen) {
    unsigned char account[SHA256_DIGEST_LENGTH];cover_account(c,account);
    pthread_mutex_lock(&lock);
    if(gen!=generation){pthread_mutex_unlock(&lock);return 0;}
    if(cached_cover(account,id,pixels)) {
        cover_valid=1;view.cover_revision++;view.revision++;
        pthread_mutex_unlock(&lock);return 1;
    }
    pthread_mutex_unlock(&lock);OM_COVER_TRACE("miss");
    char encoded[MS_ID*3],params[MS_ID*3+32];if(!ms_encode(id,encoded,sizeof(encoded)))return 0;
    snprintf(params,sizeof(params),"id=%s&size=%d",encoded,OM_COVER_SIZE);
    /* Fixed local paths and no network arguments reach ffmpeg or its logs. */
    char path[]=OM_RUNTIME_DIR "/cover-source.XXXXXX";int fd=mkstemp(path);if(fd<0)return 0;
    FILE *f=fdopen(fd,"wb");if(!f){close(fd);unlink(path);return 0;}
    /* Cover files are limited by the same bounded transfer collector below. */
    extern size_t om_cover_write(char *,size_t,size_t,void *);
    OM_COVER_TRACE("transfer");ms_error e=ms_transfer(c,"getCoverArt",params,om_cover_write,f,cancelled,&gen,15);OM_COVER_TRACE("transfer_done");long bytes=ftell(f);fclose(f);
    if(e!=MS_OK||bytes<=0||bytes>4*1024*1024){unlink(path);return 0;}
    char output[]=OM_RUNTIME_DIR "/cover-raw.XXXXXX";int out=mkstemp(output);if(out<0){unlink(path);return 0;}close(out);
    OM_COVER_TRACE("decode");pid_t child=fork();if(child==0){int null=open("/dev/null",O_WRONLY);dup2(null,2);close(null);execl("/usr/bin/ffmpeg","ffmpeg","-y","-nostdin","-hide_banner","-loglevel","error","-i",path,"-vf","scale=320:320","-frames:v","1","-f","rawvideo","-pix_fmt","rgb565le",output,(char *)NULL);_exit(127);}
    int status=0;if(child>0)while(waitpid(child,&status,0)<0&&errno==EINTR){}
    uint8_t *copy=malloc(OM_COVER_BYTES);int ok=child>0&&WIFEXITED(status)&&WEXITSTATUS(status)==0&&copy;
    if(ok){int in=open(output,O_RDONLY);ok=in>=0&&read_all(in,copy,OM_COVER_BYTES);if(in>=0)close(in);}
    OM_COVER_TRACE("decode_done");unlink(path);unlink(output);
    pthread_mutex_lock(&lock);
    if(gen==generation){
        cover_valid=ok;
        if(ok){
            memcpy(pixels,copy,OM_COVER_BYTES);
        }
        if(ok&&OM_COVER_APP_CACHE_ENABLED()){
            int slot=0;
            for(int i=0;i<COVER_CACHE_COUNT;i++) {
                if(!cover_cache[i].data){slot=i;break;}
                if(cover_cache[i].used<cover_cache[slot].used)slot=i;
            }
            if(cover_cache[slot].data)OM_COVER_TRACE("evict");
            free(cover_cache[slot].data);cover_cache[slot].data=copy;copy=NULL;
            memcpy(cover_cache[slot].account,account,sizeof(account));
            snprintf(cover_cache[slot].id,MS_ID,"%s",id);
            cover_cache[slot].used=++cover_cache_clock;
        }
        view.cover_revision++;view.revision++;
    }
    pthread_mutex_unlock(&lock);free(copy);return ok;
}
size_t om_cover_write(char *p,size_t s,size_t n,void *data) {FILE *f=data;if(s&&n>4*1024*1024/s)return 0;size_t k=s*n;long pos=ftell(f);if(pos<0||(size_t)pos+k>4*1024*1024)return 0;return fwrite(p,1,k,f);}
static void perform(request *r) {
    if(r->action==OM_COVER){
        int ok=decode_cover(&r->config,r->value,r->generation);
        /* Every failure, including HTTP/empty body/tempfile errors, completes
         * the request so list thumbnails retain their placeholder and advance. */
        pthread_mutex_lock(&lock);
        if(r->generation==generation){cover_valid=ok;view.cover_busy=0;view.cover_revision++;view.revision++;}
        pthread_mutex_unlock(&lock);return;
    }
    ms_result *result=calloc(1,sizeof(*result));if(!result)return;
    char value[MS_TEXT*3],params[MS_TEXT*3+160];const char *method="ping";
    ms_error e=MS_OK;
    if(!ms_encode(r->value,value,sizeof(value)))e=MS_CONFIG;
    params[0]=0;
    switch(r->action){
    case OM_LIBRARY:method="getAlbumList2";snprintf(params,sizeof(params),"type=alphabeticalByName&size=60&offset=%d",r->offset);break;
    case OM_SEARCH:method="search3";snprintf(params,sizeof(params),"query=%s&songCount=60&albumCount=60&artistCount=60&songOffset=%d&albumOffset=%d&artistOffset=%d",value,r->offset,r->offset,r->offset);break;
    case OM_ALBUM:method="getAlbum";snprintf(params,sizeof(params),"id=%s",value);break;
    case OM_ARTIST:method="getArtist";snprintf(params,sizeof(params),"id=%s",value);break;
    default:break;
    }
    if(e==MS_OK)e=ms_request(&r->config,method,params,result,cancelled,&r->generation);
    if(e==MS_OK&&r->action==OM_SAVE) {
        if(!save_private(OM_CONFIG_PATH,&r->config,sizeof(r->config)))e=MS_STORAGE;
        else {pthread_mutex_lock(&lock);kill_player();play_generation++;play_pending=0;clear_cover_cache();config=r->config;memset(&playing,0,sizeof(playing));memcpy(playing.magic,"OMv2",5);view.configured=1;view.state=OM_IDLE;view.queue_count=0;memset(&view.current,0,sizeof(view.current));pthread_mutex_unlock(&lock);unlink(OM_SESSION);}
    }
    pthread_mutex_lock(&lock);
    if(r->generation==generation){view.busy=0;view.error=e;view.action=r->action;view.offset=r->offset;view.content_revision++;if(e==MS_OK&&r->action<=OM_ARTIST){view.result=*result;view.result_action=r->action;view.result_offset=r->offset;}else if(e!=MS_OK)memset(&view.result,0,sizeof(view.result));view.revision++;}
    pthread_mutex_unlock(&lock);free(result);
}
static void monitor(void) {
    stream_status status={0};int have=load_private(OM_STATUS,&status,sizeof(status));int advance=0,retry=0;
    pthread_mutex_lock(&lock);
    if(playing.pid>0 && !play_pending && !stop_requested) {
        have=have && status.pid==playing.pid;
        int exit_code;waitpid(playing.pid,&exit_code,WNOHANG);
        if(have&&status.elapsed>=0&&view.elapsed!=status.elapsed){view.elapsed=status.elapsed;view.revision++;}
        om_play_state state=view.state;
        if(playing.paused)state=OM_PAUSED;
        else if(have&&(status.state==OM_FAILED||status.state==OM_ENDED))state=status.state;
        else if(have&&status.decoded>0)state=OM_PLAYING;
        else if(!alive())state=OM_FAILED;
        if(state!=view.state){view.state=state;view.revision++;}
        if(state==OM_ENDED){
            playing.pid=0;playing.start=0;
            if(playing.mode==OM_REPEAT_ONE)advance=1;
            else if(playing.index+1<playing.queue.count){playing.index++;advance=1;}
            else if(playing.mode==OM_REPEAT_ALL){playing.index=0;advance=1;}
            if(advance){view.retry_count=0;play_pending=1;seek_pending=0;}
            else {view.elapsed=view.duration;session_dirty=1;}
        }
        if(state==OM_FAILED){playing.pid=0;playing.start=0;view.error=MS_NETWORK;view.revision++;if(view.retry_count<2){view.retry_count++;retry=1;}}
    }
    int pos=view.elapsed;pthread_mutex_unlock(&lock);
    if(retry){struct timespec delay={1,0};nanosleep(&delay,NULL);pthread_mutex_lock(&lock);int cancelled_retry=stop_requested||play_pending;pthread_mutex_unlock(&lock);if(!cancelled_retry)start_track(pos);}
}
static void *run(void *unused) {
    (void)unused;
    for(;;){request r;int has_job=0;
        pthread_mutex_lock(&lock);
        if(queued){r=pending;ms_erase(&pending,sizeof(pending));queued=0;has_job=1;}
        pthread_mutex_unlock(&lock);
        if(has_job){perform(&r);ms_erase(&r,sizeof(r));}
        struct timespec delay={0,100000000};nanosleep(&delay,NULL);
    }return NULL;
}
static void *playback_run(void *unused) {
    (void)unused;
    for(;;){int play=0,seek=0,dirty=0;
        pthread_mutex_lock(&playback_lock);pthread_mutex_lock(&lock);
        if(stop_requested){kill_player();stop_requested=0;unlink(OM_SESSION);}
        for(unsigned i=0;i<retired_count;){int status;pid_t reaped=waitpid(retired[i],&status,WNOHANG);if(reaped==retired[i]||(reaped<0&&errno==ECHILD))retired[i]=retired[--retired_count];else i++;}
        if(session_dirty){dirty=1;session_dirty=0;}
        if(play_pending){play=1;seek=seek_pending;play_pending=0;}
        pthread_mutex_unlock(&lock);
        if(dirty)save_session();
        if(play)start_track(seek);
        monitor();pthread_mutex_unlock(&playback_lock);struct timespec delay={0,100000000};nanosleep(&delay,NULL);
    }return NULL;
}
static void initialize(void) {
    /* Parent config directory normally exists; create only our private leaf. */
    mkdir("/root/.config",0700);mkdir("/root/.config/k230_phone_ui",0700);mkdir(OM_RUNTIME_DIR,0700);
    struct stat st;if(lstat(OM_RUNTIME_DIR,&st)||!S_ISDIR(st.st_mode)||st.st_uid!=geteuid()||(st.st_mode&077))return;
    signal(SIGPIPE,SIG_IGN);
    curl_global_init(CURL_GLOBAL_DEFAULT);
    if(!load_private(OM_CONFIG_PATH,&config,sizeof(config))||!ms_config_valid(&config))ms_erase(&config,sizeof(config));
    view.configured=ms_config_valid(&config);view.index=-1;
    if(load_private(OM_SESSION,&playing,sizeof(playing))&&!memcmp(playing.magic,"OMv2",5)&&playing.queue.count>0&&playing.queue.count<=MS_MAX_ITEMS&&playing.index>=0&&playing.index<playing.queue.count&&playing.mode>=OM_ORDER&&playing.mode<=OM_REPEAT_ONE){
        /* Session metadata is local-only but still validate terminators before rendering. */
        int valid=1;for(int i=0;i<playing.queue.count;i++){ms_item *it=&playing.queue.items[i];if(!memchr(it->title,0,MS_TEXT)||!memchr(it->artist,0,MS_TEXT)||!memchr(it->album,0,MS_TEXT)||!memchr(it->id,0,MS_ID)||!memchr(it->cover,0,MS_ID))valid=0;}
        if(valid){
            publish_current();view.elapsed=playing.elapsed;
            play_pending=playing.pending;seek_pending=playing.seek;
            view.state=playing.pid>0?(playing.paused?OM_PAUSED:OM_BUFFERING):(playing.state==OM_ENDED?OM_ENDED:OM_PAUSED);
            /* A helper may finish while Launcher exec is in progress. Keep its
             * PID and consume the matching terminal status in monitor(). */
        }else memset(&playing,0,sizeof(playing));
    }else memset(&playing,0,sizeof(playing));
    memcpy(playing.magic,"OMv2",5);initialized=pthread_create(&thread,NULL,run,NULL)==0;if(initialized){pthread_detach(thread);if(pthread_create(&playback_thread,NULL,playback_run,NULL)==0)pthread_detach(playback_thread);else initialized=0;}
}
void om_init(void){pthread_once(&once,initialize);}
/* Rotation exec is the only synchronous session flush. Serialize with
 * spawning/terminal advancement so the new process adopts a complete state. */
void om_prepare_exec(void){if(initialized){pthread_mutex_lock(&playback_lock);if(stop_requested)unlink(OM_SESSION);else save_session();}}
void om_cancel_exec(void){if(initialized)pthread_mutex_unlock(&playback_lock);}
void om_get_view(om_view *v){om_init();pthread_mutex_lock(&lock);*v=view;pthread_mutex_unlock(&lock);}
void om_get_config(ms_config *c){om_init();pthread_mutex_lock(&lock);*c=config;pthread_mutex_unlock(&lock);}
int om_submit(om_action a,const char *v,int offset,const ms_config *c){
    om_init();if(!initialized)return 0;
    pthread_mutex_lock(&lock);generation++;ms_erase(&pending,sizeof(pending));pending.action=a;pending.offset=offset<0?0:offset;pending.generation=generation;pending.config=c?*c:config;
    snprintf(pending.value,sizeof(pending.value),"%s",v?v:"");queued=1;
    view.cover_busy=a==OM_COVER;
    if(a==OM_COVER){cover_valid=0;view.cover_revision++;}
    if(a!=OM_COVER){view.busy=1;view.action=a;view.error=MS_OK;view.revision++;}
    pthread_mutex_unlock(&lock);return 1;
}
void om_play_album(const ms_result *r,int index){om_init();if(!r||index<0||index>=r->count||r->full)return;pthread_mutex_lock(&lock);play_generation++;playing.queue=*r;playing.index=index;play_pending=1;seek_pending=0;view.retry_count=0;stop_requested=0;pthread_mutex_unlock(&lock);}
void om_stop(void){if(!initialized)return;pthread_mutex_lock(&lock);play_generation++;signal_player(SIGCONT);signal_player(SIGTERM);stop_requested=1;play_pending=0;view.state=OM_IDLE;view.revision++;pthread_mutex_unlock(&lock);}
int om_active(void){if(!initialized)return 0;pthread_mutex_lock(&lock);int a=playing.pid>0||play_pending;pthread_mutex_unlock(&lock);return a;}
void om_toggle(void){om_init();pthread_mutex_lock(&lock);if(playing.pid>0){playing.paused=!playing.paused;signal_player(playing.paused?SIGSTOP:SIGCONT);view.state=playing.paused?OM_PAUSED:OM_PLAYING;view.revision++;session_dirty=1;}else if(playing.queue.count){play_pending=1;seek_pending=0;view.retry_count=0;stop_requested=0;}pthread_mutex_unlock(&lock);}
void om_set_mode(om_repeat_mode mode){om_init();if(mode<OM_ORDER||mode>OM_REPEAT_ONE)return;pthread_mutex_lock(&lock);playing.mode=mode;view.mode=mode;view.revision++;session_dirty=1;pthread_mutex_unlock(&lock);}
void om_get_queue(ms_result *r){om_init();pthread_mutex_lock(&lock);*r=playing.queue;pthread_mutex_unlock(&lock);}
void om_select(int index){om_init();pthread_mutex_lock(&lock);if(index>=0&&index<playing.queue.count){play_generation++;playing.index=index;play_pending=1;seek_pending=0;view.retry_count=0;stop_requested=0;}pthread_mutex_unlock(&lock);}
void om_next(int delta){om_init();pthread_mutex_lock(&lock);int i=playing.index+delta;if(i>=0&&i<playing.queue.count){play_generation++;playing.index=i;play_pending=1;seek_pending=0;view.retry_count=0;stop_requested=0;}pthread_mutex_unlock(&lock);}
void om_seek(int s){om_init();pthread_mutex_lock(&lock);if(s>=0&&s<view.duration){play_generation++;seek_pending=s;play_pending=1;view.retry_count=0;stop_requested=0;}pthread_mutex_unlock(&lock);}
int om_copy_cached_cover(const char *id,void *p) {
    unsigned char account[SHA256_DIGEST_LENGTH];
    pthread_mutex_lock(&lock);cover_account(&config,account);
    int ok=id&&id[0]&&cached_cover(account,id,p);
    pthread_mutex_unlock(&lock);return ok;
}
int om_copy_cover(void *p,unsigned revision){pthread_mutex_lock(&lock);int ok=cover_valid&&revision==view.cover_revision;if(ok)memcpy(p,pixels,OM_COVER_BYTES);pthread_mutex_unlock(&lock);return ok;}

/* This process owns the real network/decoder/output pipeline across UI exec.
 * Only fixed local arguments reach sh/ffmpeg/aplay; authenticated URLs stay in curl memory. */
typedef struct {int input,progress,seek;char line[256];int used;stream_status status;unsigned long long last;} pump;
static void worker_progress(pump *p) {
    char c;while(read(p->progress,&c,1)==1){if(c=='\n'){p->line[p->used]=0;if(!strncmp(p->line,"out_time_us=",12)){unsigned long long n=strtoull(p->line+12,NULL,10);p->status.decoded=n;}
        p->used=0;}else if(p->used<(int)sizeof(p->line)-1)p->line[p->used++]=c;}
    p->status.elapsed=p->seek+(int)(p->status.decoded/1000000);
    unsigned long long now=now_ms();if(now-p->last>=250){p->last=now;save_private(OM_STATUS,&p->status,sizeof(p->status));}
}
static size_t stream_write(char *data,size_t size,size_t n,void *arg) {
    pump *p=arg;size_t len=size*n,done=0;unsigned long long deadline=now_ms()+30000;
    while(done<len){worker_progress(p);ssize_t k=write(p->input,data+done,len-done);if(k>0){done+=k;deadline=now_ms()+30000;}else if(k<0&&(errno==EAGAIN||errno==EINTR)){if(now_ms()>deadline)return 0;struct pollfd fd={p->input,POLLOUT,0};poll(&fd,1,100);}else return 0;}
    return len;
}
int om_stream_worker(void) {
    stream_job job;signal(SIGPIPE,SIG_IGN);if(!read_all(0,&job,sizeof(job))||!ms_config_valid(&job.config)||!memchr(job.song.id,0,MS_ID))return 2;
    int input[2],progress_pipe[2];if(pipe2(input,O_CLOEXEC)||pipe2(progress_pipe,O_CLOEXEC))return 2;
    pid_t child=fork();if(child==0){dup2(input[0],0);dup2(progress_pipe[1],3);fcntl(3,F_SETFD,0);int null=open("/dev/null",O_WRONLY);dup2(null,2);if(null!=3)close(null);
        /* fork descriptors may alias 3, so close only unused descriptors above 3. */
        for(int fd=4;fd<1024;fd++)close(fd);
        char command[1024];
        snprintf(command,sizeof(command),
            "ffmpeg -nostdin -hide_banner -loglevel quiet -progress pipe:3 -i pipe:0 -ss %d -vn -f s16le -acodec pcm_s16le -ac 2 -ar 48000 - | " OM_PCM " " OM_VOLUME " | aplay -q -D default -t raw -f S16_LE -c 2 -r 48000 -B 50000 -F 10000 -",job.seek);
        execl("/bin/sh","sh","-c",command,(char *)NULL);_exit(127);}
    close(input[0]);close(progress_pipe[1]);if(child<0)return 2;
    fcntl(input[1],F_SETFL,O_NONBLOCK);fcntl(progress_pipe[0],F_SETFL,O_NONBLOCK);
    pump p={.input=input[1],.progress=progress_pipe[0],.seek=job.seek};p.status.pid=getpid();p.status.state=OM_BUFFERING;p.status.elapsed=job.seek;
    char encoded[MS_ID*3],params[MS_ID*3+96];ms_encode(job.song.id,encoded,sizeof(encoded));
    snprintf(params,sizeof(params),"id=%s&format=raw",encoded);
    curl_global_init(CURL_GLOBAL_DEFAULT);
    /* Progress is decoded output time, never wall time during network stalls. */
    ms_error e=ms_transfer(&job.config,"stream",params,stream_write,&p,NULL,NULL,0);ms_erase(&job.config,sizeof(job.config));close(p.input);
    int status=0;unsigned long long limit=now_ms()+30000+(unsigned long long)(job.song.duration>0?job.song.duration:600)*1000;
    while(waitpid(child,&status,WNOHANG)==0){worker_progress(&p);p.status.elapsed=job.seek+(int)(p.status.decoded/1000000);if(p.status.decoded)p.status.state=OM_PLAYING;if(now_ms()>limit){kill(child,SIGTERM);e=MS_NETWORK;break;}struct timespec d={0,100000000};nanosleep(&d,NULL);}
    worker_progress(&p);close(p.progress);p.status.elapsed=job.seek+(int)(p.status.decoded/1000000);
    int complete=job.song.duration<=0||p.status.elapsed+3>=job.song.duration;
    p.status.state=e==MS_OK&&p.status.decoded>0&&WIFEXITED(status)&&WEXITSTATUS(status)==0&&complete?OM_ENDED:OM_FAILED;
    save_private(OM_STATUS,&p.status,sizeof(p.status));ms_erase(&job,sizeof(job));return p.status.state==OM_ENDED?0:1;
}
