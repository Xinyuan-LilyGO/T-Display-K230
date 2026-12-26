#include "ui_online_music.h"
#include "ui_online_music_backend.h"
#include "ui_audio.h"
#include "ui_input.h"
#include "ui_music_assets.h"
#include "ui_i18n.h"
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include <lvgl/src/misc/cache/instance/lv_image_cache.h>
#if K230_PAGE_SMOKE_TEST
#include <sys/stat.h>
#include <unistd.h>
#endif

enum {LIBRARY,SERVER,SEARCH,ALBUM,PLAYER,ARTIST};
static lv_obj_t *root,*body,*mini_title,*mini_play,*play_label,*time_label,*state_label,*seek_slider,*cover_image,*cover_placeholder;
static lv_timer_t *timer;
static int created,page,dragging,offset,search_offset,rendered_busy,last_theme=-1;
#if K230_PAGE_SMOKE_TEST
static int test_cover_fault;
#endif
static om_action rendered_action;
static om_view state;
static ms_config draft;
static ms_result detail;
static char query[MS_TEXT],cover_id[MS_ID],autoplay_id[MS_ID],selected_id[MS_ID];
static uint8_t cover_pixels[OM_COVER_BYTES];
static unsigned cover_revision, rendered_content_revision;
static int playback_panel;
static lv_obj_t *volume_label;
static lv_obj_t *mode_button, *transport_prev, *transport_next, *tools[3];
static lv_obj_t *playback_title_clip, *playback_title_label;
static lv_obj_t *playback_meta_clip, *playback_meta_label;
static const char *mode_names[]={"Sequence","List loop","Single loop"};
static lv_image_dsc_t cover_dsc;
#define THUMB_SIZE 160
/* Each decoded tile owns its pixels until the LVGL tree is deleted. Only
 * visible album tiles start requests; the existing worker serializes curl/ffmpeg. */
typedef struct {lv_obj_t *image,*placeholder;lv_image_dsc_t dsc;uint16_t *pixels;int attempted,drawn;} album_thumb;
static album_thumb thumbnails[MS_MAX_ITEMS];
static int thumbnail_count,thumbnail_pending=-1;
static unsigned thumbnail_revision;
#if K230_PAGE_SMOKE_TEST
#define UI_COVER_TRACE(event) om_cover_test_trace(event,-1)
#elif defined(OM_COVER_TRACE)
#define UI_COVER_TRACE(event) OM_COVER_TRACE(event)
#endif
static void clear_thumbnails(void){
    for(int i=0;i<thumbnail_count;i++){
#if K230_PAGE_SMOKE_TEST || defined(OM_COVER_TRACE)
        UI_COVER_TRACE("object_destroy");
#endif
        lv_image_cache_drop(&thumbnails[i].dsc);free(thumbnails[i].pixels);
    }
    memset(thumbnails,0,sizeof(thumbnails));thumbnail_count=0;thumbnail_pending=-1;
}
#if K230_PAGE_SMOKE_TEST
static void thumbnail_drawn(lv_event_t *e){
    int i=(int)(intptr_t)lv_event_get_user_data(e);
    if(i>=0&&i<thumbnail_count&&!thumbnails[i].drawn){
        thumbnails[i].drawn=1;om_cover_test_trace("lvgl_draw",i);
    }
}
#elif defined(OM_COVER_TRACE)
static void thumbnail_drawn(lv_event_t *e){
    album_thumb *t=(album_thumb *)lv_event_get_user_data(e);
    if(t&&!t->drawn){t->drawn=1;UI_COVER_TRACE("lvgl_draw");}
}
#endif
static int thumbnail_bind(album_thumb *t){
    t->pixels=malloc(THUMB_SIZE*THUMB_SIZE*2);
    if(!t->pixels)return 0;
    for(int y=0;y<THUMB_SIZE;y++)for(int x=0;x<THUMB_SIZE;x++)
        memcpy(&t->pixels[y*THUMB_SIZE+x],cover_pixels+((y*OM_COVER_SIZE/THUMB_SIZE)*OM_COVER_SIZE+x*OM_COVER_SIZE/THUMB_SIZE)*2,2);
    t->dsc.header.magic=LV_IMAGE_HEADER_MAGIC;t->dsc.header.cf=LV_COLOR_FORMAT_RGB565;
    t->dsc.header.w=THUMB_SIZE;t->dsc.header.h=THUMB_SIZE;t->dsc.header.stride=THUMB_SIZE*2;
    t->dsc.data_size=THUMB_SIZE*THUMB_SIZE*2;t->dsc.data=(const uint8_t *)t->pixels;
    lv_image_set_src(t->image,&t->dsc);lv_obj_remove_flag(t->image,LV_OBJ_FLAG_HIDDEN);lv_obj_add_flag(t->placeholder,LV_OBJ_FLAG_HIDDEN);
#if K230_PAGE_SMOKE_TEST || defined(OM_COVER_TRACE)
    UI_COVER_TRACE("ready");
#endif
#if K230_PAGE_SMOKE_TEST
    om_cover_test_trace("thumbnail_bind",(int)(t-thumbnails));
#endif
    return 1;
}
static void thumbnail_tick(int allow_requests){
    if(page!=LIBRARY&&page!=ARTIST)return;
    if(thumbnail_pending>=0&&!state.cover_busy&&state.cover_revision!=thumbnail_revision){
        album_thumb *t=&thumbnails[thumbnail_pending];
        if(om_copy_cover(cover_pixels,state.cover_revision))thumbnail_bind(t);
        thumbnail_pending=-1;
    }
    lv_obj_update_layout(body);
    for(int i=0;i<thumbnail_count;i++){
        album_thumb *t=&thumbnails[i];const ms_item *it=&state.result.items[i];
        if(t->attempted||!it->cover[0]||!lv_obj_is_visible(lv_obj_get_parent(t->image)))continue;
        /* Restore all visible hits in this frame, including during a library
         * metadata refresh. A hit never enters the serialized 200 ms loop. */
        if(om_copy_cached_cover(it->cover,cover_pixels)){
            t->attempted=1;thumbnail_bind(t);continue;
        }
        if(!allow_requests||state.busy||state.cover_busy||thumbnail_pending>=0)continue;
        if(om_submit(OM_COVER,it->cover,0,NULL)){t->attempted=1;thumbnail_pending=i;thumbnail_revision=state.cover_revision;}
    }
}

static void render(void);
static const uint32_t BG=0x101418, PANEL=0x1B222C, EDGE=0x303B48, INK=0xF2F5F8, MUTED=0x9AA4AF, ACCENT=0x25C281;
static lv_obj_t *text(lv_obj_t *p,const char *s,int x,int y,int w,int size,uint32_t color){
    const lv_font_t *f=size>=30?&lv_font_montserrat_32:size>=24?&lv_font_montserrat_24:&lv_font_montserrat_18;
    lv_obj_t *o=ui_label(p,ui_tr(s),f,color);lv_obj_set_pos(o,x,y);lv_obj_set_width(o,w);lv_label_set_long_mode(o,LV_LABEL_LONG_DOT);return o;
}
static lv_obj_t *single_line_label(lv_obj_t *p,const char *s,int x,int y,int w,int size,uint32_t color){
    const lv_font_t *f=size>=30?&lv_font_montserrat_32:size>=24?&lv_font_montserrat_24:&lv_font_montserrat_18;
    lv_point_t text_size;
    lv_text_get_size(&text_size,s,f,0,0,LV_COORD_MAX,LV_TEXT_FLAG_EXPAND);
    int line_h=lv_font_get_line_height(f)+2;
    lv_obj_t *clip=lv_obj_create(p);
    lv_obj_remove_style_all(clip);
    lv_obj_set_pos(clip,x,y);
    lv_obj_set_size(clip,w,line_h);
    lv_obj_clear_flag(clip,LV_OBJ_FLAG_SCROLLABLE|LV_OBJ_FLAG_OVERFLOW_VISIBLE);
    ui_make_click_forwarder(clip);
    lv_obj_t *label=ui_label(clip,s,f,color);
    lv_label_set_long_mode(label,text_size.x>w?LV_LABEL_LONG_SCROLL:LV_LABEL_LONG_CLIP);
    lv_obj_set_pos(label,0,0);
    lv_obj_set_size(label,w,line_h);
    ui_make_click_forwarder(label);
    return label;
}
static int square(void){int t=ui_theme_current();return t==UI_THEME_MARIO||t==UI_THEME_MINECRAFT||t==UI_THEME_EVA;}
static lv_obj_t *panel(lv_obj_t *p,int x,int y,int w,int h){lv_obj_t *o=ui_panel(p,x,y,w,h);lv_obj_set_style_pad_all(o,0,0);lv_obj_set_style_bg_color(o,lv_color_hex(PANEL),0);lv_obj_set_style_border_color(o,lv_color_hex(EDGE),0);lv_obj_set_style_radius(o,square()?3:20,0);lv_obj_clear_flag(o,LV_OBJ_FLAG_SCROLLABLE);return o;}
static lv_obj_t *button(lv_obj_t *p,const char *s,int x,int y,int w,lv_event_cb_t cb,intptr_t data,int primary){
    lv_obj_t *o=lv_button_create(p);lv_obj_set_pos(o,x,y);lv_obj_set_size(o,w,56);lv_obj_set_style_radius(o,square()?3:16,0);lv_obj_set_style_bg_color(o,lv_color_hex(primary?ACCENT:0x242C36),0);
    lv_obj_set_style_border_width(o,square()?2:1,0);lv_obj_set_style_border_color(o,lv_color_hex(EDGE),0);
    lv_obj_t *l=ui_label(o,ui_tr(s),&lv_font_montserrat_18,primary?0x101418:INK);lv_obj_center(l);ui_make_click_forwarder(l);
    if(cb) lv_obj_add_event_cb(o,cb,LV_EVENT_CLICKED,(void *)data);
    return o;
}
/* The approved preview is 352 px portrait / 780 px landscape. Native
 * controls retain those ratios at 568 / 1232, with independent hit regions. */
static lv_obj_t *round_button(lv_obj_t *p,const char *label,int x,int y,int diameter,lv_event_cb_t cb,intptr_t data,int primary){
    lv_obj_t *o=button(p,label,x,y,diameter,cb,data,primary);
    lv_obj_set_height(o,diameter);lv_obj_set_style_radius(o,LV_RADIUS_CIRCLE,0);
    lv_obj_set_style_pad_all(o,0,0);
    lv_obj_set_style_text_font(lv_obj_get_child(o,0),diameter>110?&lv_font_montserrat_48:&lv_font_montserrat_32,0);
    if(square())lv_obj_set_style_border_width(o,3,0);
    return o;
}
static void playback_tools(lv_event_t *e){int action=(int)(intptr_t)lv_event_get_user_data(e);
    if(action==0){om_set_mode((state.mode+1)%3);om_get_view(&state);}else playback_panel=action;
    render();
}
static void close_playback(lv_event_t *e){(void)e;playback_panel=0;render();}
static void queue_pick(lv_event_t *e){int index=(int)(intptr_t)lv_event_get_user_data(e);om_select(index);playback_panel=0;render();}
static void icon_line(lv_layer_t *layer,int x,int y,int scale,int x1,int y1,int x2,int y2,lv_color_t color){
    lv_draw_line_dsc_t d;lv_draw_line_dsc_init(&d);d.color=color;d.width=2*scale;d.round_start=d.round_end=1;
    d.p1.x=x+x1*scale;d.p1.y=y+y1*scale;d.p2.x=x+x2*scale;d.p2.y=y+y2*scale;lv_draw_line(layer,&d);
}
static void tool_icon(lv_event_t *e){
    int kind=(int)(intptr_t)lv_event_get_user_data(e);lv_obj_t *o=lv_event_get_target(e);lv_area_t a;lv_obj_get_coords(o,&a);
    lv_layer_t *l=lv_event_get_layer(e);int scale=2,x=(a.x1+a.x2)/2-24,y=(a.y1+a.y2)/2-24;lv_color_t c=ui_theme_color(INK);
#define L(a,b,d,f) icon_line(l,x,y,scale,a,b,d,f,c)
    if(kind==2){lv_draw_arc_dsc_t arc;lv_draw_arc_dsc_init(&arc);arc.center.x=x+24;arc.center.y=y+24;arc.radius=19;arc.start_angle=0;arc.end_angle=360;arc.width=3;arc.color=c;lv_draw_arc(l,&arc);L(12,11,12,17);L(12,7,12,8);}
    else if(kind==1){L(3,5,20,5);L(3,10,20,10);L(3,15,12,15);L(3,20,12,20);L(17,15,21,18);L(21,18,17,21);L(17,21,17,15);}
    else if(state.mode==OM_ORDER){L(3,6,14,6);L(3,12,10,12);L(3,18,8,18);L(14,12,21,12);L(18,9,21,12);L(21,12,18,15);}
    else {L(4,11,4,6);L(4,6,21,6);L(17,2,21,6);L(21,6,17,10);L(20,13,20,18);L(20,18,3,18);L(7,14,3,18);L(3,18,7,22);
        if(state.mode==OM_REPEAT_ONE){L(11,11,12,10);L(12,10,12,15);}}
#undef L
}
static void eva_play_shape(lv_event_t *e){
    lv_area_t a;lv_obj_get_coords(lv_event_get_target(e),&a);lv_layer_t *l=lv_event_get_layer(e);
    lv_draw_triangle_dsc_t t;lv_draw_triangle_dsc_init(&t);t.color=ui_theme_color(0xFFA45C);
    t.p[0]=(lv_point_precise_t){a.x1+3,a.y1+3};t.p[1]=(lv_point_precise_t){a.x1+32,a.y1+3};t.p[2]=(lv_point_precise_t){a.x1+3,a.y1+32};lv_draw_triangle(l,&t);
    t.color=ui_theme_color(BG);t.p[0]=(lv_point_precise_t){a.x2-15,a.y1};t.p[1]=(lv_point_precise_t){a.x2,a.y1};t.p[2]=(lv_point_precise_t){a.x2,a.y1+15};lv_draw_triangle(l,&t);
    t.p[0]=(lv_point_precise_t){a.x1,a.y2-15};t.p[1]=(lv_point_precise_t){a.x1,a.y2};t.p[2]=(lv_point_precise_t){a.x1+15,a.y2};lv_draw_triangle(l,&t);
}
static void tool_row(lv_obj_t *p,int center,int y,int landscape){
    int d=71,gap=landscape?4:8;
    for(int i=0;i<3;i++){
        int action=landscape?2-i:i;
        tools[action]=round_button(p,"",center-(3*d+2*gap)/2+i*(d+gap),y,d,playback_tools,action,0);
        lv_obj_add_event_cb(tools[action],tool_icon,LV_EVENT_DRAW_MAIN,(void *)(intptr_t)action);
        if(action==0)mode_button=tools[0];
    }
}
static void playback_overlay(int w,int h){
    if(!playback_panel)return;
    lv_obj_t *shade=lv_obj_create(root);lv_obj_remove_style_all(shade);lv_obj_set_size(shade,w,h);lv_obj_set_style_bg_color(shade,lv_color_hex(0x000000),0);lv_obj_set_style_bg_opa(shade,LV_OPA_70,0);lv_obj_add_flag(shade,LV_OBJ_FLAG_CLICKABLE);
    int pw=w>h?650:w-48,ph=h>720?720:h-32;
    lv_obj_t *box=panel(shade,(w-pw)/2,(h-ph)/2,pw,ph);
    text(box,playback_panel==1?"Current queue":"Track information",24,20,pw-48,30,INK);
    button(box,"Close",pw-126,12,102,close_playback,0,0);
    lv_obj_t *list=lv_obj_create(box);lv_obj_remove_style_all(list);lv_obj_set_pos(list,24,88);lv_obj_set_size(list,pw-48,ph-108);lv_obj_set_scroll_dir(list,LV_DIR_VER);
    if(playback_panel==1){
        ms_result *queue=malloc(sizeof(*queue));if(!queue)return;om_get_queue(queue);
        for(int i=0;i<queue->count;i++){
            ms_item *it=&queue->items[i];lv_obj_t *b=panel(list,0,i*94,pw-48,84);lv_obj_add_flag(b,LV_OBJ_FLAG_CLICKABLE);lv_obj_add_event_cb(b,queue_pick,LV_EVENT_CLICKED,(void *)(intptr_t)i);
            if(i==state.index)lv_obj_set_style_border_color(b,lv_color_hex(ACCENT),0);
            char n[32];snprintf(n,sizeof(n),i==state.index?LV_SYMBOL_AUDIO:"%02d",i+1);text(b,n,10,24,46,24,ACCENT);
            int name_w=pw-194;
            char meta[MS_TEXT*2+8];snprintf(meta,sizeof(meta),"%s · %s",it->artist,it->album);
            single_line_label(b,it->title,64,10,name_w,24,INK);
            single_line_label(b,meta,64,45,name_w,18,MUTED);
            char duration[32];snprintf(duration,sizeof(duration),"%d:%02d",it->duration/60,it->duration%60);text(b,duration,pw-122,28,70,18,MUTED);
        }free(queue);
    }else{
        const char *labels[]={"Track title","Artist","Album"};const char *values[]={state.current.title,state.current.artist,state.current.album};int y=0;
        for(int i=0;i<3;i++){
            text(list,labels[i],0,y,pw-48,18,MUTED);y+=34;
            lv_obj_t *v=text(list,values[i],0,y,pw-48,i?24:30,INK);lv_label_set_long_mode(v,LV_LABEL_LONG_WRAP);lv_obj_update_layout(v);y+=lv_obj_get_height(v)+32;
        }
        char duration[64];snprintf(duration,sizeof(duration),"%s  %d:%02d",ui_tr("Duration"),state.duration/60,state.duration%60);text(list,duration,0,y,pw-48,24,INK);
        text(list,mode_names[state.mode],0,y+52,pw-48,18,ACCENT);
    }
}
static void nav(lv_event_t *e){int target=(int)(intptr_t)lv_event_get_user_data(e);page=target;playback_panel=0;
    if(target==LIBRARY){offset=0;om_submit(OM_LIBRARY,NULL,0,NULL);}else if(target==SERVER)om_get_config(&draft);
    render();
}
static void retry(lv_event_t *e){(void)e;if(page==SERVER)om_submit(OM_TEST,NULL,0,&draft);else if(page==ALBUM)om_submit(OM_ALBUM,selected_id,0,NULL);else if(page==ARTIST)om_submit(OM_ARTIST,selected_id,0,NULL);else if(page==SEARCH)om_submit(OM_SEARCH,query,search_offset,NULL);else om_submit(OM_LIBRARY,NULL,offset,NULL);}
static void play(lv_event_t *e){(void)e;om_toggle();}
static void skip(lv_event_t *e){om_next((int)(intptr_t)lv_event_get_user_data(e));}
static void now(lv_event_t *e){(void)e;playback_panel=0;page=PLAYER;cover_id[0]=0;render();}
static void volume(lv_event_t *e){lv_obj_t *o=lv_event_get_target(e);ui_audio_set_volume_value((int)lv_slider_get_value(o),lv_event_get_code(e)==LV_EVENT_RELEASED);if(volume_label)lv_label_set_text_fmt(volume_label,"%d%%",ui_audio_get_volume_value()*100/ui_audio_get_volume_max());}
static void seek(lv_event_t *e){if(lv_event_get_code(e)==LV_EVENT_PRESSED)dragging=1;else if(lv_event_get_code(e)==LV_EVENT_RELEASED){dragging=0;om_seek(lv_slider_get_value(lv_event_get_target(e)));}}
static void play_detail(int i){if(detail.full){return;}ui_audio_stop_for_exclusive_app("Online Music");om_play_album(&detail,i);page=PLAYER;cover_id[0]=0;render();}
static void all(lv_event_t *e){(void)e;if(detail.count)play_detail(0);}
static void row(lv_event_t *e){int i=(int)(intptr_t)lv_event_get_user_data(e);if(state.busy)return;
    if(page==ALBUM){if(i>=0&&i<detail.count)play_detail(i);return;}
    if(i<0||i>=state.result.count) return;
    ms_item *v=&state.result.items[i];
    if(v->kind==MS_ARTIST){page=ARTIST;snprintf(selected_id,sizeof(selected_id),"%s",v->id);om_submit(OM_ARTIST,v->id,0,NULL);}
    else {page=ALBUM;if(v->kind==MS_SONG){snprintf(autoplay_id,sizeof(autoplay_id),"%s",v->id);snprintf(selected_id,sizeof(selected_id),"%s",v->album_id);if(!selected_id[0]){ms_result *q=calloc(1,sizeof(*q));if(q){q->items[0]=*v;q->count=1;detail=*q;free(q);play_detail(0);}return;}}
        else {autoplay_id[0]=0;snprintf(selected_id,sizeof(selected_id),"%s",v->id);}om_submit(OM_ALBUM,selected_id,0,NULL);}
    cover_id[0]=0;render();
}
static void paginate(lv_event_t *e){int delta=(int)(intptr_t)lv_event_get_user_data(e);if(page==SEARCH){search_offset+=delta;if(search_offset<0)search_offset=0;om_submit(OM_SEARCH,query,search_offset,NULL);}else{offset+=delta;if(offset<0)offset=0;om_submit(OM_LIBRARY,NULL,offset,NULL);}}
static void input_done(const char *value,void *data){int field=(int)(intptr_t)data;
    if(field==0){snprintf(draft.url,sizeof(draft.url),"%s",value);size_t n=strlen(draft.url);while(n&&draft.url[n-1]=='/')draft.url[--n]=0;}
    else if(field==1)snprintf(draft.user,sizeof(draft.user),"%s",value);
    else if(field==2)snprintf(draft.password,sizeof(draft.password),"%s",value);
    else {snprintf(query,sizeof(query),"%s",value);search_offset=0;if(query[0])om_submit(OM_SEARCH,query,0,NULL);}
    render();
}
static void input(lv_event_t *e){int field=(int)(intptr_t)lv_event_get_user_data(e);ui_input_dialog_config_t c={0};
    c.title=field==0?ui_tr("Server address"):field==1?ui_tr("Username"):field==2?ui_tr("Password"):ui_tr("Search songs, albums, artists");
    c.placeholder=field==0?"https://music.example.com":"";
    c.initial_text=field==0?draft.url:field==1?draft.user:field==2?draft.password:query;
    c.submit_text=ui_tr("OK");c.password_mode=field==2;c.password_no_reveal=0;c.max_length=field==0?sizeof(draft.url)-1:field==1?sizeof(draft.user)-1:field==2?sizeof(draft.password)-1:sizeof(query)-1;
    c.submit_cb=input_done;c.user_data=(void *)(intptr_t)field;ui_input_dialog_open(&c);
}
static void test_save(lv_event_t *e){om_submit((om_action)(intptr_t)lv_event_get_user_data(e),NULL,0,&draft);}
static void character(lv_obj_t *p,int x,int y,int w,int h){const lv_image_dsc_t *art=ui_music_character(ui_theme_current());if(!art)return;
    lv_obj_t *image=lv_image_create(p);lv_image_set_src(image,art);int scale=w*256/art->header.w;if(scale>h*256/art->header.h)scale=h*256/art->header.h;
    lv_image_set_scale(image,scale);lv_obj_set_pos(image,x+(w-art->header.w)/2,y+(h-art->header.h)/2);lv_obj_clear_flag(image,LV_OBJ_FLAG_CLICKABLE);
}
static void cover(lv_obj_t *p,int x,int y,int size){lv_obj_t *frame=panel(p,x,y,size,size);lv_obj_set_style_bg_color(frame,lv_color_hex(0x202F3B),0);
    cover_placeholder=ui_label(frame,LV_SYMBOL_AUDIO,&lv_font_montserrat_48,ACCENT);lv_obj_center(cover_placeholder);
    cover_image=lv_image_create(frame);lv_obj_center(cover_image);lv_obj_add_flag(cover_image,LV_OBJ_FLAG_HIDDEN);
    lv_image_set_scale(cover_image,size*256/OM_COVER_SIZE);
    cover_revision=(unsigned)-1;
}
static void slider_style(lv_obj_t *o){lv_obj_set_style_bg_color(o,lv_color_hex(0x657482),LV_PART_MAIN);lv_obj_set_style_bg_opa(o,LV_OPA_COVER,LV_PART_MAIN);lv_obj_set_style_bg_color(o,lv_color_hex(ACCENT),LV_PART_INDICATOR);lv_obj_set_style_bg_opa(o,LV_OPA_COVER,LV_PART_INDICATOR);lv_obj_set_style_bg_color(o,lv_color_hex(0xF2F5F8),LV_PART_KNOB);lv_obj_set_style_radius(o,square()?0:20,LV_PART_MAIN);lv_obj_set_style_radius(o,square()?0:20,LV_PART_INDICATOR);lv_obj_set_style_radius(o,square()?0:20,LV_PART_KNOB);lv_obj_set_ext_click_area(o,20);}
static const char *play_state(void){switch(state.state){case OM_BUFFERING:return "Buffering...";case OM_PLAYING:return "Playing";case OM_PAUSED:return "Paused";case OM_FAILED:return "Connection lost. Tap play to retry";case OM_ENDED:return "Album finished";default:return "Ready";}}
static void update(void){
    if(mini_title)lv_label_set_text(mini_title,state.current.title[0]?state.current.title:ui_tr("Choose an album to play"));
    const char *symbol=state.state==OM_PLAYING||state.state==OM_BUFFERING?LV_SYMBOL_PAUSE:LV_SYMBOL_PLAY;
    if(mini_play)lv_label_set_text(lv_obj_get_child(mini_play,0),symbol);
    if(play_label)lv_label_set_text(lv_obj_get_child(play_label,0),symbol);
    if(state_label)lv_label_set_text(state_label,ui_tr(play_state()));
    if(seek_slider){lv_slider_set_range(seek_slider,0,state.duration>0?state.duration:1);if(!dragging)lv_slider_set_value(seek_slider,state.elapsed,LV_ANIM_OFF);if(state.duration>0)lv_obj_remove_state(seek_slider,LV_STATE_DISABLED);else lv_obj_add_state(seek_slider,LV_STATE_DISABLED);}
    if(time_label){char b[96];snprintf(b,sizeof(b),"%d:%02d / %d:%02d",state.elapsed/60,state.elapsed%60,state.duration/60,state.duration%60);lv_label_set_text(time_label,b);}
    if(cover_image&&cover_revision!=state.cover_revision){cover_revision=state.cover_revision;
        if(cover_id[0]&&om_copy_cover(cover_pixels,cover_revision)){memset(&cover_dsc,0,sizeof(cover_dsc));cover_dsc.header.magic=LV_IMAGE_HEADER_MAGIC;cover_dsc.header.cf=LV_COLOR_FORMAT_RGB565;cover_dsc.header.w=OM_COVER_SIZE;cover_dsc.header.h=OM_COVER_SIZE;cover_dsc.header.stride=OM_COVER_SIZE*2;cover_dsc.data_size=sizeof(cover_pixels);cover_dsc.data=cover_pixels;lv_image_set_src(cover_image,&cover_dsc);lv_obj_remove_flag(cover_image,LV_OBJ_FLAG_HIDDEN);lv_obj_add_flag(cover_placeholder,LV_OBJ_FLAG_HIDDEN);}
        else {lv_obj_add_flag(cover_image,LV_OBJ_FLAG_HIDDEN);lv_obj_remove_flag(cover_placeholder,LV_OBJ_FLAG_HIDDEN);}}
}
static void render(void){if(!root)return;lv_obj_clean(root);clear_thumbnails();body=NULL;mini_title=mini_play=play_label=time_label=state_label=seek_slider=cover_image=cover_placeholder=NULL;playback_title_clip=playback_title_label=playback_meta_clip=playback_meta_label=NULL;dragging=0;
    int w=ui_screen_width(),h=ui_screen_height()-54,landscape=w>h;int margin=page==PLAYER&&landscape?24:32,content_w=w-2*margin;
    volume_label=mode_button=transport_prev=transport_next=NULL;memset(tools,0,sizeof(tools));
    rendered_content_revision=state.content_revision;
    rendered_busy=state.busy;rendered_action=state.action;last_theme=ui_theme_current();
    lv_obj_set_style_bg_color(root,lv_color_hex(BG),0);
    if(page!=PLAYER){text(root,page==SERVER?"Server settings":page==SEARCH?"Search music":page==ALBUM?"Album details":page==ARTIST?"Artist albums":"Music library",32,14,w-350,30,INK);
        button(root,LV_SYMBOL_HOME,w-296,6,76,nav,LIBRARY,0);button(root,LV_SYMBOL_LIST,w-208,6,76,nav,SEARCH,0);button(root,LV_SYMBOL_SETTINGS,w-120,6,88,nav,SERVER,0);}
    int top=page==PLAYER?0:78,mini_h=page==PLAYER?0:92;
    body=lv_obj_create(root);lv_obj_remove_style_all(body);lv_obj_set_pos(body,margin,top);lv_obj_set_size(body,content_w,h-top-mini_h-12);lv_obj_set_scroll_dir(body,LV_DIR_VER);lv_obj_set_scrollbar_mode(body,LV_SCROLLBAR_MODE_OFF);lv_obj_set_style_pad_bottom(body,20,0);
    if(page==SERVER){int x=landscape?content_w/2+24:0,fw=landscape?content_w-x:content_w;
        text(body,"Subsonic · gonic / Navidrome",0,6,content_w,24,INK);
        text(body,"Address",0,56,content_w,18,MUTED);button(body,draft.url[0]?draft.url:"Set server address",0,86,landscape?content_w/2-24:content_w,input,0,0);
        text(body,"Username",0,162,content_w,18,MUTED);button(body,draft.user[0]?draft.user:"Set username",0,192,landscape?content_w/2-24:content_w,input,1,0);
        text(body,"Password",x,landscape?56:268,fw,18,MUTED);button(body,draft.password[0]?"••••••••":"Set password",x,landscape?86:298,fw,input,2,0);
        button(body,"Test connection",x,landscape?166:384,fw/2-8,test_save,OM_TEST,0);button(body,"Save",x+fw/2+8,landscape?166:384,fw/2-8,test_save,OM_SAVE,1);
        text(body,state.busy?"Connecting...":ms_error_text(state.error),x,landscape?244:466,fw,18,state.error?0xEF4D5A:ACCENT);
        text(body,"Saved locally. Return to music library.",x,landscape?294:538,fw,18,MUTED);
    }else if(page==PLAYER){
        lv_obj_clear_flag(body,LV_OBJ_FLAG_SCROLLABLE);lv_obj_set_style_pad_bottom(body,0,0);
        int bh=h-24,special=ui_music_character(ui_theme_current())!=NULL;
        int size=landscape?ui_body_height(144)-48:(special?397:474);
        if(landscape){if(size>440)size=440;if(size<320)size=320;}
        int left=landscape?0:(content_w-size)/2;
        cover(body,left,landscape?20:16,size);
        int x=landscape?size+24:0,cw=landscape?content_w-x:content_w;
        int y=landscape?24:size+34;
        playback_title_label=single_line_label(body,state.current.title[0]?state.current.title:ui_tr("Choose an album to play"),x,y,cw,30,INK);
        playback_title_clip=lv_obj_get_parent(playback_title_label);
        char meta[MS_TEXT*2+8];snprintf(meta,sizeof(meta),"%s · %s",state.current.artist,state.current.album);
        playback_meta_label=single_line_label(body,meta,x,y+52,cw,24,MUTED);
        playback_meta_clip=lv_obj_get_parent(playback_meta_label);
        int bottom=bh-(special&&!landscape?104:0),available=bottom-(y+92);
        int gap=landscape?0:(available-339)/3;if(gap<12)gap=12;
        int sy=landscape?254:y+104;
        seek_slider=lv_slider_create(body);lv_obj_set_pos(seek_slider,x+10,sy);lv_obj_set_size(seek_slider,cw-20,10);slider_style(seek_slider);lv_obj_add_event_cb(seek_slider,seek,LV_EVENT_PRESSED,NULL);lv_obj_add_event_cb(seek_slider,seek,LV_EVENT_RELEASED,NULL);
        time_label=text(body,"",x,landscape?sy-30:sy+24,cw,18,MUTED);
        int d=landscape?98:113,main_d=landscape?123:142,cgap=landscape?22:28;
        int cy=landscape?104:sy+60+gap,tx=x+(cw-2*d-main_d-2*cgap)/2;
        transport_prev=round_button(body,LV_SYMBOL_PREV,tx,cy+(main_d-d)/2,d,skip,-1,0);
        play_label=round_button(body,LV_SYMBOL_PLAY,tx+d+cgap,cy,main_d,play,0,1);
        transport_next=round_button(body,LV_SYMBOL_NEXT,tx+d+cgap+main_d+cgap,cy+(main_d-d)/2,d,skip,1,0);
        /* In landscape the central Minecraft/EVA shape remains theme-specific. */
        if(landscape&&square())lv_obj_set_style_radius(play_label,ui_theme_current()==UI_THEME_MARIO?3:0,0);
        if(landscape&&ui_theme_current()==UI_THEME_EVA)lv_obj_add_event_cb(play_label,eva_play_shape,LV_EVENT_DRAW_MAIN,NULL);
        tool_row(body,x+cw/2,landscape?306:cy+main_d+gap,landscape);
        int vy=landscape?440:bottom-62;
        lv_obj_t *vol=lv_slider_create(body);lv_obj_set_pos(vol,x+62,vy+15);lv_obj_set_size(vol,cw-148,10);slider_style(vol);lv_slider_set_range(vol,0,ui_audio_get_volume_max());lv_slider_set_value(vol,ui_audio_get_volume_value(),LV_ANIM_OFF);lv_obj_add_event_cb(vol,volume,LV_EVENT_VALUE_CHANGED,NULL);lv_obj_add_event_cb(vol,volume,LV_EVENT_RELEASED,NULL);text(body,LV_SYMBOL_VOLUME_MAX,x,vy,48,24,MUTED);
        char vv[24];snprintf(vv,sizeof(vv),"%d%%",ui_audio_get_volume_value()*100/ui_audio_get_volume_max());volume_label=text(body,vv,x+cw-72,vy,72,18,MUTED);
        state_label=text(body,play_state(),x,landscape?480:bottom-22,cw,18,ACCENT);
        if(special&&!landscape)character(body,0,bottom+6,content_w,96);
    }else if(state.busy&&!(page==LIBRARY&&state.action==OM_LIBRARY&&
        state.result_action==OM_LIBRARY&&state.result_offset==offset&&state.result.count)){
        text(body,"Loading...",0,40,content_w,24,ACCENT);
    }else if(state.error!=MS_OK){text(body,ms_error_text(state.error),0,30,content_w,24,0xEF4D5A);button(body,"Retry",0,114,180,retry,0,1);
    }else {
        int y=0;
        if(page==SEARCH){button(body,query[0]?query:"Song / album / artist",0,0,content_w,input,3,0);y=80;}
        if(page==ALBUM){int size=landscape?260:280;cover(body,landscape?0:(content_w-size)/2,0,size);
            int dx=landscape?310:0,dy=landscape?0:306,dw=content_w-dx;
            text(body,detail.parent.title,dx,dy,dw,30,INK);text(body,detail.parent.artist,dx,dy+52,dw,24,MUTED);button(body,detail.full?"Album exceeds 200 songs":"Play album",dx,dy+102,dw,all,0,1);
            if(landscape) character(body,0,276,260,52);
            y=landscape?216:dy+192;
        }
        ms_result *r=page==ALBUM?&detail:&state.result;
        if(!r->count){text(body,page==SEARCH?"No search results":"Music library is empty. Add music and try again.",0,y+40,content_w,24,MUTED);y+=112;}
        else if(page==LIBRARY||page==ARTIST){int cols=landscape?4:2,gap=20,card=(content_w-gap*(cols-1))/cols;
            int rows=(r->count+cols-1)/cols,tile_h=card+92;
            if(landscape&&tile_h>h-top-mini_h-24)tile_h=h-top-mini_h-24;
            if(!landscape&&rows>0&&rows<=2){int fill=(h-top-mini_h-48)/rows-20;if(fill>tile_h)tile_h=fill;}
            for(int i=0;i<r->count;i++){int x=(i%cols)*(card+gap),ay=y+(i/cols)*(tile_h+20);lv_obj_t *tile=panel(body,x,ay,card,tile_h);lv_obj_add_flag(tile,LV_OBJ_FLAG_CLICKABLE);lv_obj_add_event_cb(tile,row,LV_EVENT_CLICKED,(void *)(intptr_t)i);
                int size=card-28;if(size>tile_h-124)size=tile_h-124;
                lv_obj_t *frame=panel(tile,(card-size)/2,10,size,size);lv_obj_clear_flag(frame,LV_OBJ_FLAG_CLICKABLE);
                album_thumb *t=&thumbnails[i];t->placeholder=text(frame,LV_SYMBOL_AUDIO,0,(size-30)/2,size,30,ACCENT);lv_obj_set_style_text_align(t->placeholder,LV_TEXT_ALIGN_CENTER,0);
                t->image=lv_image_create(frame);
#if K230_PAGE_SMOKE_TEST || defined(OM_COVER_TRACE)
                UI_COVER_TRACE("object_create");
#endif
                lv_obj_center(t->image);lv_obj_add_flag(t->image,LV_OBJ_FLAG_HIDDEN);lv_obj_clear_flag(t->image,LV_OBJ_FLAG_CLICKABLE);lv_image_set_scale(t->image,size*256/THUMB_SIZE);
#if K230_PAGE_SMOKE_TEST
                lv_obj_add_event_cb(t->image,thumbnail_drawn,LV_EVENT_DRAW_POST,(void *)(intptr_t)i);
#elif defined(OM_COVER_TRACE)
                lv_obj_add_event_cb(t->image,thumbnail_drawn,LV_EVENT_DRAW_POST,t);
#endif
                thumbnail_count=i+1;
                single_line_label(tile,r->items[i].title,14,tile_h-104,card-28,24,INK);
                single_line_label(tile,r->items[i].artist,14,tile_h-58,card-28,18,MUTED);}
            y+=rows*(tile_h+20);
        }else {int x=page==ALBUM&&landscape?310:0,rw=content_w-x;
            int row_h=86;if(page==ALBUM&&!landscape&&r->count>0){int fill=(h-top-mini_h-y-32)/r->count-12;if(fill>row_h)row_h=fill;}
            for(int i=0;i<r->count;i++){ms_item *it=&r->items[i];lv_obj_t *b=panel(body,x,y,rw,row_h);lv_obj_add_flag(b,LV_OBJ_FLAG_CLICKABLE);lv_obj_add_event_cb(b,row,LV_EVENT_CLICKED,(void *)(intptr_t)i);
                const char *kind=it->kind==MS_SONG?LV_SYMBOL_AUDIO:it->kind==MS_ARTIST?LV_SYMBOL_DIRECTORY:LV_SYMBOL_IMAGE;text(b,kind,14,24,36,24,ACCENT);single_line_label(b,it->title,62,12,rw-78,24,INK);single_line_label(b,it->artist[0]?it->artist:it->kind==MS_ARTIST?"Artist":"Album",62,49,rw-78,18,MUTED);y+=row_h+12;}
        }
        if(page==LIBRARY||page==SEARCH){button(body,"Previous page",0,y+12,160,paginate,-60,0);button(body,"Next page",180,y+12,160,paginate,60,0);y+=96;}
        if(page==LIBRARY||page==SEARCH||page==ALBUM) character(body,content_w-230,y+12,220,110);
    }
    if(mini_h){lv_obj_t *m=panel(root,24,h-88,w-48,76);lv_obj_add_flag(m,LV_OBJ_FLAG_CLICKABLE);lv_obj_add_event_cb(m,now,LV_EVENT_CLICKED,NULL);mini_title=single_line_label(m,"",16,14,w-200,24,INK);text(m,"Open player",16,46,w-200,18,MUTED);mini_play=button(m,LV_SYMBOL_PLAY,w-144,9,80,play,0,1);}
    playback_overlay(w,h);update();app_request_fast_refresh();
}
static void tick(lv_timer_t *t){(void)t;if(!root)return;ms_item previous=state.current;om_get_view(&state);
    #if K230_PAGE_SMOKE_TEST
    if(page==LIBRARY&&state.result.count&&test_cover_fault){
        if(test_cover_fault==1)state.result.items[0].cover[0]=0;
        else snprintf(state.result.items[0].cover,MS_ID,"k230-missing-cover-fixture");
    }
#endif
    int redraw=state.content_revision!=rendered_content_revision||state.busy!=rendered_busy||state.action!=rendered_action||strcmp(previous.id,state.current.id)||last_theme!=ui_theme_current();
    if(!state.busy&&state.error==MS_OK&&state.action==OM_ALBUM&&page==ALBUM){detail=state.result;if(autoplay_id[0]){for(int i=0;i<detail.count;i++)if(!strcmp(detail.items[i].id,autoplay_id)){autoplay_id[0]=0;play_detail(i);return;}autoplay_id[0]=0;}}
    if(!state.busy&&state.action==OM_SAVE&&state.error==MS_OK&&page==SERVER){ms_erase(&draft,sizeof(draft));page=LIBRARY;om_submit(OM_LIBRARY,NULL,0,NULL);redraw=1;}
    if(strcmp(previous.id,state.current.id)) cover_id[0]=0;
    if(redraw)render();else update();
    thumbnail_tick(1);
    const char *id=page==PLAYER?state.current.cover:page==ALBUM?detail.parent.cover:"";
    if(!state.busy&&id[0]&&strcmp(id,cover_id)){snprintf(cover_id,sizeof(cover_id),"%s",id);om_submit(OM_COVER,id,0,NULL);}
}
void ui_online_music_create(lv_obj_t *scr){
#if K230_PAGE_SMOKE_TEST
    om_cover_test_trace("ui_create",page);
#endif
    om_init();om_get_view(&state);om_get_config(&draft);root=lv_obj_create(scr);lv_obj_remove_style_all(root);lv_obj_set_pos(root,0,54);lv_obj_set_size(root,ui_screen_width(),ui_screen_height()-54);lv_obj_clear_flag(root,LV_OBJ_FLAG_SCROLLABLE);lv_obj_set_style_bg_opa(root,LV_OPA_COVER,0);
    if(!state.configured)page=SERVER;else if(!created && state.queue_count)page=PLAYER;created=1;cover_id[0]=0;
    if(page==LIBRARY&&!state.busy)om_submit(OM_LIBRARY,NULL,offset,NULL);
    render();timer=lv_timer_create(tick,200,NULL);
}
void ui_online_music_cleanup(void){
#if K230_PAGE_SMOKE_TEST
    if(root)om_cover_test_trace("ui_cleanup",page);
#endif
    ui_input_dialog_close_active();if(timer){lv_timer_delete(timer);timer=NULL;}clear_thumbnails();root=body=NULL;volume_label=NULL;mini_title=mini_play=play_label=time_label=state_label=seek_slider=cover_image=cover_placeholder=NULL;playback_title_clip=playback_title_label=playback_meta_clip=playback_meta_label=NULL;ms_erase(&draft,sizeof(draft));}
int ui_online_music_handle_back(void){if(!root||page==LIBRARY)return 0;if(playback_panel){playback_panel=0;render();return 1;}page=LIBRARY;autoplay_id[0]=0;om_submit(OM_LIBRARY,NULL,offset,NULL);render();return 1;}

#if K230_PAGE_SMOKE_TEST
/* Fullswitch executable only. Commands contain navigation/control data;
 * credentials are loaded through the same private config as the application. */
static lv_obj_t *test_find(lv_obj_t *o,const char *s){
    if(lv_obj_check_type(o,&lv_label_class)&&!strcmp(lv_label_get_text(o),s))return o;
    for(unsigned i=0;i<lv_obj_get_child_count(o);i++){lv_obj_t *v=test_find(lv_obj_get_child(o,i),s);if(v)return v;}return NULL;
}
static void test_click(const char *s){lv_obj_t *l=root?test_find(root,s):NULL;if(l)lv_obj_send_event(lv_obj_get_parent(l),LV_EVENT_CLICKED,NULL);}
void ui_online_music_test_tick(void){
    if(!getenv("K230_MUSIC_UI_TEST")||!root)return;
    FILE *f=fopen("/tmp/k230-music-command","r");char command[64]={0},value[MS_TEXT]={0};int n=0;
    if(f){n=fscanf(f,"%63s %191[^\n]",command,value);fclose(f);remove("/tmp/k230-music-command");}
    if(n>0){
        if(!strcmp(command,"setup")){
            const char *path="/tmp/k230-music-private-setup";struct stat st;ms_config private_config={0};
            if(!lstat(path,&st)&&S_ISREG(st.st_mode)&&st.st_uid==geteuid()&&!(st.st_mode&077)&&st.st_size==sizeof(private_config)){
                FILE *secret=fopen(path,"rb");int ok=secret&&fread(&private_config,1,sizeof(private_config),secret)==sizeof(private_config);if(secret)fclose(secret);unlink(path);
                if(ok){page=SERVER;input_done(private_config.url,(void *)0);input_done(private_config.user,(void *)1);input_done(private_config.password,(void *)2);}
            }ms_erase(&private_config,sizeof(private_config));
        }
        else if(!strcmp(command,"library")){test_cover_fault=0;if(page==PLAYER)ui_online_music_handle_back();test_click(LV_SYMBOL_HOME);}
        else if(!strcmp(command,"missing")&&page==LIBRARY&&state.result.count){test_cover_fault=1;state.result.items[0].cover[0]=0;render();}
        else if(!strcmp(command,"invalidcover")&&page==LIBRARY&&state.result.count){test_cover_fault=2;snprintf(state.result.items[0].cover,MS_ID,"k230-missing-cover-fixture");render();}
        else if(!strcmp(command,"server")){if(page==PLAYER)ui_online_music_handle_back();test_click(LV_SYMBOL_SETTINGS);}
        else if(!strcmp(command,"edit")){
            int field=atoi(value);
            if(page==SERVER&&field>=0&&field<=2)for(unsigned i=0;i<lv_obj_get_child_count(body);i++){
                lv_obj_t *b=lv_obj_get_child(body,i);
                for(unsigned j=0;j<lv_obj_get_event_count(b);j++){lv_event_dsc_t *d=lv_obj_get_event_dsc(b,j);
                    if(d&&lv_event_dsc_get_cb(d)==input&&(int)(intptr_t)lv_event_dsc_get_user_data(d)==field){lv_obj_send_event(b,LV_EVENT_CLICKED,NULL);return;}
                }
            }
        }
        else if(!strcmp(command,"test"))test_click("Test connection");
        else if(!strcmp(command,"save"))test_click("Save");
        else if(!strcmp(command,"search")){page=SEARCH;input_done(value,(void *)3);}
        else if(!strcmp(command,"row")){int i=atoi(value);ms_result *r=page==ALBUM?&detail:&state.result;if(i>=0&&i<r->count)test_click(r->items[i].title);}
        else if(!strcmp(command,"player")){page=PLAYER;cover_id[0]=0;render();}
        else if(!strcmp(command,"play"))test_click(state.state==OM_PLAYING||state.state==OM_BUFFERING?LV_SYMBOL_PAUSE:LV_SYMBOL_PLAY);
        else if(!strcmp(command,"next"))test_click(LV_SYMBOL_NEXT);
        else if(!strcmp(command,"prev"))test_click(LV_SYMBOL_PREV);
        else if(!strcmp(command,"seek")&&seek_slider){lv_slider_set_value(seek_slider,atoi(value),LV_ANIM_OFF);lv_obj_send_event(seek_slider,LV_EVENT_PRESSED,NULL);lv_obj_send_event(seek_slider,LV_EVENT_RELEASED,NULL);}
        else if(!strcmp(command,"back"))ui_online_music_handle_back();
        else if(!strcmp(command,"mode")){om_set_mode(atoi(value));om_get_view(&state);render();}
        else if(!strcmp(command,"queue")){playback_panel=1;render();}
        else if(!strcmp(command,"info")){playback_panel=2;render();}
        else if(!strcmp(command,"select")){om_select(atoi(value));playback_panel=0;render();}
        else if(!strcmp(command,"close")){playback_panel=0;render();}
        else if(!strcmp(command,"stop"))om_stop();
    }
    int thumb_ready=0;for(int i=0;i<thumbnail_count;i++)thumb_ready+=thumbnails[i].pixels!=NULL;
    f=fopen("/tmp/k230-music-test-status","w");if(f){fprintf(f,"page=%d busy=%d action=%d error=%d state=%d queue=%d index=%d elapsed=%d duration=%d results=%d cover=%u retry=%d mode=%d thumbs=%d thumb_ready=%d thumb_busy=%d\n",page,state.busy,state.action,state.error,state.state,state.queue_count,state.index,state.elapsed,state.duration,state.result.count,state.cover_revision,state.retry_count,state.mode,thumbnail_count,thumb_ready,state.cover_busy);fclose(f);}
}
#endif
