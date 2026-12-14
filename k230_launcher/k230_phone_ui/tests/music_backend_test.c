/* Exercise the real process/session/queue code with a deterministic media
 * process. Network decoding is separately covered by the HTTP/board tests. */
#define OM_RUNTIME_DIR "/tmp/k230-music-backend-test"
#define OM_CONFIG_PATH OM_RUNTIME_DIR "/config"
#include "../src/ui_online_music_backend.c"
#include <assert.h>
static void delay_ms(int ms){struct timespec d={ms/1000,(ms%1000)*1000000};nanosleep(&d,NULL);}
static void ready(void){initialized=1;}
static void step(void){
    if(play_pending){int seek=seek_pending;play_pending=0;start_track(seek);}
    monitor();
}
static int media(void){stream_job job;assert(read_all(0,&job,sizeof(job)));stream_status s={.pid=getpid(),.state=OM_PLAYING,.elapsed=job.seek,.decoded=1000000};save_private(OM_STATUS,&s,sizeof(s));delay_ms(350);s.state=OM_ENDED;s.elapsed=job.song.duration;s.decoded=job.song.duration*1000000ULL;save_private(OM_STATUS,&s,sizeof(s));return 0;}
static void reset_queue(int mode,int index){
    memset(&view,0,sizeof(view));memset(&playing,0,sizeof(playing));memcpy(playing.magic,"OMv2",5);playing.mode=mode;playing.index=index;playing.queue.count=2;
    for(int i=0;i<2;i++){snprintf(playing.queue.items[i].id,MS_ID,"song-%d",i);snprintf(playing.queue.items[i].title,MS_TEXT,"Track %d",i);playing.queue.items[i].duration=2;}
    config=(ms_config){.url="http://127.0.0.1:9",.user="fixture",.password="fixture"};
    assert(save_private(OM_CONFIG_PATH,&config,sizeof(config)));play_pending=0;stop_requested=0;session_dirty=0;
}
int main(int argc,char **argv){
    if(argc>1&&!strcmp(argv[1],"--online-music-stream"))return media();
    if(argc>1&&!strcmp(argv[1],"--adopt")){
        om_view v;om_get_view(&v);assert(v.queue_count==2&&v.mode==OM_REPEAT_ALL&&v.index==(argc>2?0:1));
        /* Helper ended during exec: the new monitor must wrap exactly once. */
        for(int i=0;i<30;i++){om_get_view(&v);if(v.index==0&&v.state==OM_PLAYING){om_stop();return 0;}delay_ms(20);}assert(0);
    }
    mkdir(OM_RUNTIME_DIR,0700);pthread_once(&once,ready);
    reset_queue(OM_ORDER,0);
    assert(om_submit(OM_COVER,"cover/& +?",0,NULL)&&view.cover_busy);
    request cover_request=pending;perform(&cover_request);assert(!view.cover_busy&&!om_copy_cover(pixels,view.cover_revision));
    assert(om_submit(OM_COVER,"cover",0,NULL)&&view.cover_busy);cover_request=pending;
    assert(om_submit(OM_LIBRARY,NULL,0,NULL)&&!view.cover_busy);unsigned revision=view.cover_revision;perform(&cover_request);assert(view.cover_revision==revision);
    for(int mode=0;mode<3;mode++){
        reset_queue(mode,1);start_track(0);delay_ms(450);monitor();
        if(mode==OM_ORDER)assert(view.state==OM_ENDED&&view.elapsed==2&&!play_pending&&playing.index==1);
        else {assert(play_pending&&playing.index==(mode==OM_REPEAT_ALL?0:1));step();assert(view.state==OM_BUFFERING||view.state==OM_PLAYING);kill_player();}
    }
    reset_queue(OM_ORDER,0);start_track(0);delay_ms(450);monitor();assert(play_pending&&playing.index==1);step();kill_player();
    reset_queue(OM_REPEAT_ONE,0);om_select(1);step();assert(view.index==1&&view.mode==OM_REPEAT_ONE);om_toggle();assert(view.state==OM_PAUSED);save_session();session saved;assert(load_private(OM_SESSION,&saved,sizeof(saved))&&saved.paused&&saved.mode==OM_REPEAT_ONE&&saved.index==1);kill_player();
    reset_queue(OM_REPEAT_ALL,1);start_track(0);delay_ms(450);
    pid_t child=fork();if(!child){execl("/proc/self/exe","music_backend_test","--adopt",(char *)NULL);_exit(127);}int status;waitpid(child,&status,0);assert(WIFEXITED(status)&&WEXITSTATUS(status)==0);
    reset_queue(OM_REPEAT_ALL,1);start_track(0);delay_ms(450);monitor();assert(play_pending&&playing.index==0);
    om_prepare_exec();child=fork();if(!child){execl("/proc/self/exe","music_backend_test","--adopt","pending",(char *)NULL);_exit(127);}waitpid(child,&status,0);om_cancel_exec();assert(WIFEXITED(status)&&WEXITSTATUS(status)==0);
    unlink(OM_SESSION);unlink(OM_STATUS);unlink(OM_CONFIG_PATH);rmdir(OM_RUNTIME_DIR);
    puts("Backend: order stop/advance, repeat all, repeat one, queue select, pause/session, exec at natural end PASS");return 0;
}
