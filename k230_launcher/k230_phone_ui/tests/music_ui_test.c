#define _POSIX_C_SOURCE 200809L
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "../src/ui_online_music.c"
static om_view mock;
static ms_config mock_config={.url="https://music.example.com",.user="fixture",.password="fixture"};
static om_action submitted;
static int mock_cover_available;
static int test_w=568,test_h=1232,volume_value=30,seek_value=-1,play_count,pause_count,stop_count;
int app_display_logical_width(void){return test_w;}
int app_display_logical_height(void){return test_h;}
int app_display_rotation_degrees(void){return test_w>test_h?270:0;}
void app_request_fast_refresh(void){}
int app_edge_back_enabled(void){return 1;}
void ui_haptic_bind_touch(lv_obj_t *p){(void)p;}
int ui_prefs_get(const char *k,char *v,size_t n,const char *d){(void)k;snprintf(v,n,"%s",d);return 0;}
int ui_prefs_set(const char *k,const char *v){(void)k;(void)v;return 0;}
void om_init(void){}
void om_get_view(om_view *v){*v=mock;}
void om_get_config(ms_config *c){*c=mock_config;}
int om_submit(om_action a,const char *v,int n,const ms_config *c){(void)v;(void)n;(void)c;submitted=a;if(a==OM_COVER){mock.cover_revision++;mock.cover_busy=1;return 1;}mock.busy=1;mock.action=a;return 1;}
void om_play_album(const ms_result *r,int i){play_count++;mock.current=r->items[i];mock.index=i;mock.queue_count=r->count;mock.state=OM_PLAYING;mock.duration=mock.current.duration;}
void om_set_mode(om_repeat_mode m){mock.mode=m;}
void om_get_queue(ms_result *r){*r=mock.result;}
void om_select(int i){om_play_album(&mock.result,i);}
void om_toggle(void){pause_count++;mock.state=mock.state==OM_PAUSED?OM_PLAYING:OM_PAUSED;}
void om_next(int i){mock.index+=i;}
void om_seek(int i){seek_value=i;}
void om_stop(void){}
int om_active(void){return mock.queue_count>0;}
int om_copy_cached_cover(const char *id,void *p){(void)id;(void)p;return 0;}
int om_copy_cover(void *p,unsigned r){(void)r;if(mock_cover_available)memset(p,127,OM_COVER_BYTES);return mock_cover_available;}
void ms_erase(void *p,size_t n){memset(p,0,n);}
const char *ms_error_text(ms_error e){return e==MS_AUTH?"Login failed":"Connected";}
void ui_audio_stop_for_exclusive_app(const char *s){(void)s;stop_count++;}
int ui_audio_get_volume_max(void){return 45;}
int ui_audio_get_volume_value(void){return volume_value;}
void ui_audio_set_volume_value(int v,int f){(void)f;volume_value=v;}
static ui_input_dialog_config_t input_config;
void ui_input_dialog_open(const ui_input_dialog_config_t *c){input_config=*c;}
void ui_input_dialog_close_active(void){}
static lv_obj_t *find(lv_obj_t *o,const char *name){if(lv_obj_check_type(o,&lv_label_class)&&!strcmp(lv_label_get_text(o),name))return o;for(unsigned i=0;i<lv_obj_get_child_count(o);i++){lv_obj_t *v=find(lv_obj_get_child(o,i),name);if(v)return v;}return NULL;}
static void click(const char *s){lv_obj_t *l=find(root,s);assert(l);lv_obj_send_event(lv_obj_get_parent(l),LV_EVENT_CLICKED,NULL);}
static void flush(lv_display_t *d,const lv_area_t *a,unsigned char *p){(void)a;(void)p;lv_display_flush_ready(d);}
static void cover_done(int available){mock_cover_available=available;mock.cover_busy=0;mock.cover_revision++;tick(NULL);}
static void fill_album(void){mock.busy=0;mock.error=MS_OK;mock.action=OM_ALBUM;memset(&mock.result,0,sizeof(mock.result));mock.result.count=2;strcpy(mock.result.parent.title,"Album");for(int i=0;i<2;i++){ms_item *it=&mock.result.items[i];snprintf(it->id,sizeof(it->id),"song-%d",i);strcpy(it->title,i?"Second song":"First song");strcpy(it->artist,"Artist");strcpy(it->album,"Album");it->duration=90;it->kind=MS_SONG;}}
int main(void){lv_init();ui_theme_init();ui_fonts_init();lv_display_t *d=lv_display_create(568,1232);static unsigned char buf[568*80*4];lv_display_set_buffers(d,buf,NULL,sizeof(buf),LV_DISPLAY_RENDER_MODE_PARTIAL);lv_display_set_flush_cb(d,flush);lv_obj_t *screen=lv_screen_active();
 mock.configured=1;ui_online_music_create(screen);mock.busy=0;mock.action=OM_LIBRARY;state=mock;render();assert(find(root,"曲库为空。添加音乐后重试。"));
 mock.result.count=1;strcpy(mock.result.items[0].title,"Fast response album");mock.content_revision++;tick(NULL);assert(find(root,"Fast response album"));
 mock.result.count=3;
 for(int i=0;i<3;i++){ms_item *it=&mock.result.items[i];it->kind=MS_ALBUM;snprintf(it->id,MS_ID,"album-%d",i);snprintf(it->title,MS_TEXT,"Album %d",i);snprintf(it->cover,MS_ID,"cover-%d",i);}
 mock.result.items[1].cover[0]=0;mock.content_revision++;tick(NULL);assert(thumbnail_count==3&&thumbnail_pending==0&&submitted==OM_COVER);
 cover_done(1);assert(thumbnails[0].pixels&&!lv_obj_has_flag(thumbnails[0].image,LV_OBJ_FLAG_HIDDEN));assert(!thumbnails[1].pixels&&!thumbnails[1].attempted);
 assert(thumbnail_pending==2);cover_done(0);assert(!thumbnails[2].pixels&&thumbnails[2].attempted&&!lv_obj_has_flag(thumbnails[2].placeholder,LV_OBJ_FLAG_HIDDEN));
 tick(NULL);assert(thumbnail_pending==-1); /* Failed art does not retry each tick. */
 page=ARTIST;state=mock;render();tick(NULL);assert(thumbnail_count==3&&thumbnail_pending==0);cover_done(1);assert(thumbnails[0].pixels);
 page=SERVER;render();assert(thumbnail_count==0&&thumbnail_pending==-1);click("fixture");assert(!input_config.password_mode&&!strcmp(input_config.submit_text,"OK"));click("••••••••");assert(input_config.password_mode&&!input_config.password_no_reveal);assert(!strcmp(input_config.submit_text,"OK"));input_done("fixture-new",(void *)2);assert(!find(root,"fixture-new"));click("测试连接");assert(submitted==OM_TEST);
 mock.busy=0;mock.error=MS_AUTH;tick(NULL);assert(find(root,"Login failed"));
 fill_album();page=ALBUM;state=mock;detail=mock.result;render();click("播放专辑");assert(page==PLAYER&&play_count==1&&stop_count==1);tick(NULL);click(LV_SYMBOL_PAUSE);tick(NULL);assert(mock.state==OM_PAUSED&&pause_count==1);
 strcpy(mock.current.cover,"fixture-cover");mock_cover_available=1;tick(NULL);cover_done(1);assert(!lv_obj_has_flag(cover_image,LV_OBJ_FLAG_HIDDEN));
 strcpy(mock.current.id,"song-without-cover");mock.current.cover[0]=0;tick(NULL);assert(lv_obj_has_flag(cover_image,LV_OBJ_FLAG_HIDDEN));
 lv_slider_set_value(seek_slider,35,LV_ANIM_OFF);lv_obj_send_event(seek_slider,LV_EVENT_PRESSED,NULL);lv_obj_send_event(seek_slider,LV_EVENT_RELEASED,NULL);assert(seek_value==35);
 for(int theme=0;theme<UI_THEME_BUILTIN_COUNT;theme++)for(int landscape=0;landscape<2;landscape++){
  test_w=landscape?1232:568;test_h=landscape?568:1232;lv_display_set_resolution(d,test_w,test_h);ui_theme_apply(theme);ui_online_music_cleanup();lv_obj_clean(screen);ui_online_music_create(screen);
  mock.busy=mock.cover_busy=0;mock.action=OM_LIBRARY;strcpy(mock.result.items[0].cover,"grid-art");mock.result.items[1].cover[0]=0;
  page=LIBRARY;state=mock;render();tick(NULL);cover_done(1);assert(thumbnails[0].pixels&&!thumbnails[1].pixels);assert(lv_obj_has_flag(thumbnails[1].image,LV_OBJ_FLAG_HIDDEN));
  page=PLAYER;state=mock;render();lv_obj_update_layout(root);
  lv_obj_t *frame=lv_obj_get_parent(cover_image);if(!landscape)assert(abs((lv_obj_get_x(frame)+lv_obj_get_width(frame)/2)-(test_w-64)/2)<=1);
  assert(!find(root,"正在播放"));assert(mock.state==OM_PAUSED&&mock.index==0);assert(cover_placeholder&&seek_slider);
  int d=landscape?98:113;
  assert(lv_obj_get_width(transport_prev)==d&&lv_obj_get_height(transport_prev)==d);
  assert(lv_obj_get_width(transport_next)==d&&lv_obj_get_height(transport_next)==d);
  assert(lv_obj_get_style_radius(transport_prev,0)==LV_RADIUS_CIRCLE);
  for(int i=0;i<3;i++)assert(lv_obj_get_width(tools[i])==lv_obj_get_height(tools[i])&&lv_obj_get_style_radius(tools[i],0)==LV_RADIUS_CIRCLE);
  for(int i=0;i<3;i++){lv_obj_send_event(mode_button,LV_EVENT_CLICKED,NULL);assert(state.mode==mock.mode);}
  lv_obj_send_event(tools[2],LV_EVENT_CLICKED,NULL);assert(playback_panel==2&&find(root,"曲目信息"));click("关闭");
  lv_obj_send_event(tools[1],LV_EVENT_CLICKED,NULL);assert(playback_panel==1&&find(root,"Second song"));click("Second song");tick(NULL);assert(mock.index==1);om_select(0);mock.state=OM_PAUSED;tick(NULL);
  lv_obj_update_layout(root);assert(lv_obj_get_y(transport_prev)+d<lv_obj_get_height(body));assert(lv_obj_get_height(seek_slider)>=8);
  if(landscape){frame=lv_obj_get_parent(cover_image);assert(lv_obj_get_width(frame)>=320&&lv_obj_get_width(frame)<=440);assert(lv_obj_get_y(transport_prev)+d<lv_obj_get_y(seek_slider));assert(lv_obj_get_y(tools[0])>lv_obj_get_y(seek_slider));}
 }
 assert(ui_online_music_handle_back()&&page==LIBRARY);assert(!ui_online_music_handle_back());
 ui_online_music_cleanup();assert(!root&&!timer);for(size_t i=0;i<sizeof(draft);i++)assert(((unsigned char *)&draft)[i]==0);
 puts("Music UI: server masking/error, album queue, pause, seek, mini-player, 11 themes x 2 directions, centered portrait cover, no player title, edge-back and cleanup PASS");return 0;}
