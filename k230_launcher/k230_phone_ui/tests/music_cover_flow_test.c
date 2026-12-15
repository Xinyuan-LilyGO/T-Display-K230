/* Real Subsonic HTTP + ffmpeg + LVGL, with deterministic worker/UI scheduling.
 * Trace records contain counters and timings only, never account or cover IDs. */
#define _GNU_SOURCE
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <time.h>
#include <stdint.h>
#include <lvgl/src/misc/cache/instance/lv_image_cache.h>
#include <lvgl/src/misc/lv_iter.h>
#include <lvgl/src/draw/lv_image_decoder_private.h>
static uint16_t framebuffer[1232*568];
static unsigned hits,misses,transfers,decodes,evictions,flushes,ready_events,object_creates,object_destroys,draws;
static unsigned lvgl_cache_entries(void) {
    if(!lv_image_cache_is_enabled()) return 0;
    lv_iter_t *iter=lv_image_cache_iter_create();
    if(!iter) return 0;
    size_t size=lv_cache_entry_get_size(sizeof(lv_image_cache_data_t));
    void *entry=calloc(1,size);unsigned count=0;
    if(entry) while(lv_iter_next(iter,entry)==LV_RESULT_OK) count++;
    free(entry);lv_iter_destroy(iter);return count;
}
static void cover_event(const char *event) {
    struct timespec t;clock_gettime(CLOCK_MONOTONIC,&t);
    printf("{\"event\":\"%s\",\"wall_us\":%llu}\n",event,(unsigned long long)t.tv_sec*1000000+t.tv_nsec/1000);
    if(!strcmp(event,"hit"))hits++;
    if(!strcmp(event,"miss"))misses++;
    if(!strcmp(event,"transfer"))transfers++;
    if(!strcmp(event,"decode"))decodes++;
    if(!strcmp(event,"evict"))evictions++;
    if(!strcmp(event,"ready"))ready_events++;
    if(!strcmp(event,"object_create"))object_creates++;
    if(!strcmp(event,"object_destroy"))object_destroys++;
    if(!strcmp(event,"lvgl_draw"))draws++;
}
#define OM_COVER_TRACE(event) cover_event(event)
static int fixture_app_cache_enabled(void){const char *s=getenv("K230_COVER_SCHEME");return !s||(!strcmp(s,"app64")||!strcmp(s,"default"));}
#define OM_COVER_APP_CACHE_ENABLED() fixture_app_cache_enabled()
#define OM_RUNTIME_DIR "/tmp/k230-cover-flow-test"
#define OM_CONFIG_PATH OM_RUNTIME_DIR "/unused-config"
#ifndef COVER_BACKEND_SOURCE
#define COVER_BACKEND_SOURCE "../src/ui_online_music_backend.c"
#endif
#ifndef COVER_UI_SOURCE
#define COVER_UI_SOURCE "../src/ui_online_music.c"
#endif
#include COVER_BACKEND_SOURCE
#include COVER_UI_SOURCE
int app_display_logical_width(void){return 1232;}
int app_display_logical_height(void){return 568;}
int app_display_rotation_degrees(void){return 270;}
void app_request_fast_refresh(void){}
int app_edge_back_enabled(void){return 1;}
void ui_haptic_bind_touch(lv_obj_t *p){(void)p;}
int ui_prefs_get(const char *k,char *v,size_t n,const char *d){(void)k;snprintf(v,n,"%s",d);return 0;}
int ui_prefs_set(const char *k,const char *v){(void)k;(void)v;return 0;}
void ui_audio_stop_for_exclusive_app(const char *s){(void)s;}
int ui_audio_get_volume_max(void){return 45;}
int ui_audio_get_volume_value(void){return 30;}
void ui_audio_set_volume_value(int v,int f){(void)v;(void)f;}
void ui_input_dialog_open(const ui_input_dialog_config_t *c){(void)c;}
void ui_input_dialog_close_active(void){}
static void no_threads(void){}
static void flush(lv_display_t *d,const lv_area_t *a,unsigned char *p){
    struct timespec t;clock_gettime(CLOCK_MONOTONIC,&t);
    const uint16_t *src=(const uint16_t *)p;
    for(int y=a->y1;y<=a->y2;y++){
        memcpy(framebuffer+y*1232+a->x1,src,(a->x2-a->x1+1)*2);src+=a->x2-a->x1+1;
    }
    flushes++;
    printf("{\"event\":\"flush\",\"wall_us\":%llu,\"x1\":%d,\"y1\":%d,\"x2\":%d,\"y2\":%d}\n",
        (unsigned long long)t.tv_sec*1000000+t.tv_nsec/1000,a->x1,a->y1,a->x2,a->y2);
    fflush(stdout);lv_display_flush_ready(d);
}
static void drain(void){if(queued){request r=pending;queued=0;ms_erase(&pending,sizeof(pending));perform(&r);ms_erase(&r,sizeof(r));}}
static void step(void){lv_tick_inc(200);drain();tick(NULL);lv_refr_now(NULL);}
static int ready(void){int n=0;for(int i=0;i<thumbnail_count;i++)n+=thumbnails[i].pixels!=NULL;return n;}
static void sample(const char *phase){
    struct timespec t;clock_gettime(CLOCK_MONOTONIC,&t);
    printf("{\"phase\":\"%s\",\"wall_us\":%llu,\"ui_ms\":%u,\"ready\":%d,\"ready_events\":%u,\"objects\":%u,\"object_destroys\":%u,\"draws\":%u,\"hit\":%u,\"miss\":%u,\"transfer\":%u,\"decode\":%u,\"evict\":%u,\"flush\":%u,\"lvgl_image_cache_enabled\":%d,\"lvgl_image_cache_entries\":%u}\n",
        phase,(unsigned long long)t.tv_sec*1000000+t.tv_nsec/1000,lv_tick_get(),ready(),ready_events,object_creates,object_destroys,draws,hits,misses,transfers,decodes,evictions,flushes,lv_image_cache_is_enabled(),lvgl_cache_entries());fflush(stdout);
}
static void first_row(const char *phase){
    sample(phase);for(int i=0;i<20&&ready()<4;i++){step();sample(phase);}assert(ready()>=4);
    assert(memcmp(thumbnails[0].pixels,thumbnails[1].pixels,THUMB_SIZE*THUMB_SIZE*2));
    for(int i=0;i<4;i++){
        assert(!lv_obj_has_flag(thumbnails[i].image,LV_OBJ_FLAG_HIDDEN));
        lv_area_t a;lv_obj_get_coords(thumbnails[i].image,&a);
        int x=(a.x1+a.x2)/2,y=(a.y1+a.y2)/2;
        assert(x>=0&&x<1232&&y>=0&&y<568);
        assert(framebuffer[y*1232+x]==thumbnails[i].pixels[THUMB_SIZE*THUMB_SIZE/2]);
    }
}
int main(int argc,char **argv){assert(argc==3);const char *scheme=getenv("K230_COVER_SCHEME");if(!scheme)scheme="app64";int page_reuse=!strcmp(scheme,"page-reuse");int lvgl_only=!strcmp(scheme,"lvgl-only");mkdir(OM_RUNTIME_DIR,0700);curl_global_init(CURL_GLOBAL_DEFAULT);
    pthread_once(&once,no_threads);initialized=1;snprintf(config.url,sizeof(config.url),"%s",argv[1]);strcpy(config.user,"fixture");strcpy(config.password,"fixture");view.configured=1;view.index=-1;
    lv_init();
    if(getenv("K230_LVGL_IMAGE_CACHE_PROBE")||lvgl_only)lv_image_cache_resize(OM_COVER_BYTES*4,true);
    printf("{\"event\":\"scheme\",\"name\":\"%s\",\"app_cache_count\":%d,\"app_cache_enabled\":%d,\"page_reuse\":%d}\n",scheme,COVER_CACHE_COUNT,fixture_app_cache_enabled(),page_reuse);
    printf("{\"event\":\"lvgl_image_cache_state\",\"enabled\":%d,\"entries\":%u}\n",lv_image_cache_is_enabled(),lvgl_cache_entries());
    ui_theme_init();ui_fonts_init();lv_display_t *d=lv_display_create(1232,568);lv_display_set_color_format(d,LV_COLOR_FORMAT_RGB565);static unsigned char buf[1232*80*4];lv_display_set_buffers(d,buf,NULL,sizeof(buf),LV_DISPLAY_RENDER_MODE_PARTIAL);lv_display_set_flush_cb(d,flush);lv_obj_t *screen=lv_screen_active();
    ui_online_music_create(screen);first_row("cold");
    int count=atoi(argv[2]);
    if(count>4){
        for(int i=4;i<count;i+=4){lv_obj_update_layout(body);lv_obj_t *tile=lv_obj_get_parent(lv_obj_get_parent(thumbnails[i].image));lv_obj_scroll_to_y(body,lv_obj_get_y(tile),LV_ANIM_OFF);for(int n=0;n<20&&ready()<i+4&&ready()<count;n++)step();}
        sample("scrolled");assert(ready()==count);
    }
    unsigned before=transfers;
    if(page_reuse){
        sample("warm_begin");
        lv_obj_scroll_to_y(body,0,LV_ANIM_OFF);lv_obj_invalidate(body);lv_refr_now(NULL);
        first_row("warm");sample("warm_done");sample("warm_refresh_done");
    } else {
        ui_online_music_cleanup();lv_obj_clean(screen);sample("warm_begin");ui_online_music_create(screen);lv_refr_now(NULL);first_row("warm");sample("warm_done");
    }
#ifdef COVER_EXPECT_FIXED
    unsigned expected_warm_transfer = page_reuse ? 0 : (lvgl_only ? 4 : (count>64?4:0));
    assert(transfers==before+expected_warm_transfer);assert(ready()>=4);
    for(int i=0;i<3;i++){step();assert(ready()>=4);}
    assert(transfers==before+expected_warm_transfer);sample("warm_refresh_done");
#else
    (void)before;
#endif
    /* Same textual config with different unused trailing bytes has one identity. */
    ms_config same=config;same.user[sizeof(same.user)-1]='x';
    unsigned previous=transfers;assert(decode_cover(&same,"cover-0",generation));
#ifdef COVER_EXPECT_FIXED
    unsigned expected_same_transfer = lvgl_only || page_reuse ? 1 : 0;
    assert(transfers==previous+expected_same_transfer);
#else
    (void)previous;
#endif
    /* Account identity is based on URL, user and password, including lookup on
     * the UI thread; changing any one must never expose the cached pixels. */
#ifdef COVER_EXPECT_FIXED
    ms_config saved=config;
    strcpy(config.user,"other");assert(!om_copy_cached_cover("cover-0",cover_pixels));
    config=saved;strcpy(config.url,"http://127.0.0.1:9");assert(!om_copy_cached_cover("cover-0",cover_pixels));
    config=saved;strcpy(config.password,"other");assert(!om_copy_cached_cover("cover-0",cover_pixels));config=saved;
    if(fixture_app_cache_enabled())assert(om_copy_cached_cover("cover-0",cover_pixels));
#endif
    /* Isolation, failure and cancellation must never publish the old image. */
    ms_config other=config;strcpy(other.password,"different");assert(!decode_cover(&other,"cover-0",generation));
    assert(!decode_cover(&config,"invalid",generation));
    request failed={.action=OM_COVER,.config=config,.generation=++generation};strcpy(failed.value,"invalid");view.cover_busy=1;perform(&failed);assert(!view.cover_busy&&!cover_valid);
    unsigned revision=view.cover_revision;
#ifdef COVER_EXPECT_FIXED
    assert(!decode_cover(&config,"cover-0",generation-1));
#else
    assert(decode_cover(&config,"cover-0",generation-1));
#endif
    assert(view.cover_revision==revision);
    sample("regression_done");ui_online_music_cleanup();lv_obj_clean(screen);
#ifdef COVER_EXPECT_FIXED
    request save={.action=OM_SAVE,.config=config,.generation=++generation};
    perform(&save);assert(view.error==MS_OK);assert(!om_copy_cached_cover("cover-0",cover_pixels));
    unlink(OM_CONFIG_PATH);
    for(int i=0;i<COVER_CACHE_COUNT;i++)assert(!cover_cache[i].data);
#endif
    return 0;
}
