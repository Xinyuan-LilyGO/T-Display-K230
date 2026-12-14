#define _POSIX_C_SOURCE 200809L
#include <assert.h>
#include <stdatomic.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#define ui_path_exists shade_test_path_exists
#include "../src/ui_status_shade.c"
#undef ui_path_exists
#include "ui_retro_theme.h"
#include "ui_christmas.h"
#include "ui_layout_v4.h"
/* Production shade/model/theme/fonts; only the device managers and the
 * surrounding main.c status bar are fixture adapters. No device is contacted. */
static int test_w=1232,test_h=568,test_rotation=270,backlight=128;
static _Atomic int volume=31;
static page_id_t navigated=PAGE_HOME;
static int test_power_blocked;
int ui_power_manager_touch_blocked(void){return test_power_blocked;}
static lv_obj_t *status_bar;
static int status_preview_theme = -1;
static lv_indev_data_t pointer_data;
int app_display_logical_width(void){return test_w;}
int app_display_logical_height(void){return test_h;}
int app_display_rotation_degrees(void){return test_rotation;}
void app_set_display_rotation_degrees(int d){test_rotation=d;}
int app_get_backlight_state(int *v,int *m){*v=backlight;*m=255;return 0;}
void app_set_backlight_value(int p){backlight=(p*255+99)/100;}
void app_nav_to_page(page_id_t p){navigated=p;}
void app_request_fast_refresh(void){}
int app_edge_back_enabled(void){return 1;}
void app_nav_back(void){}
void ui_haptic_play_touch(void){}
#ifndef UI_PICKER_PREFS_REAL
int ui_prefs_get(const char *k,char *out,size_t n,const char *fallback){(void)k;snprintf(out,n,"%s",fallback);return 0;}
int ui_prefs_set(const char *k,const char *v){(void)k;(void)v;return 0;}
#endif
int shade_test_path_exists(const char *path){(void)path;return 1;}
int ui_wifi_quick_state(int *busy){*busy=0;return 1;}
int ui_wifi_quick_set(int v){return v>=0?0:-1;}
int ui_ble_quick_present(void){return 0;}
int ui_ble_quick_state(void){return 0;}
int ui_ble_quick_set(int v){(void)v;return 0;}
int k230_nrf9151_uart_present(void){return 1;}
int k230_nrf9151_lte_enabled(void){return 1;}
int k230_nrf9151_set_lte_enabled(int v){(void)v;return 0;}
int k230_nrf9151_gnss_owner_active(const char *o){(void)o;return 0;}
int k230_nrf9151_start_gnss_monitor_for(const char *o){(void)o;return 0;}
int k230_nrf9151_stop_gnss_monitor_for(const char *o){(void)o;return 0;}
int k230_nrf9151_read_status(k230_nrf9151_status_t *s,int age){(void)age;memset(s,0,sizeof(*s));s->lte_registered=1;s->lte_signal_valid=1;s->lte_signal_level=3;s->gnss_running=1;return 0;}
int ui_audio_get_volume_value(void){return atomic_load(&volume);}
int ui_audio_get_volume_max(void){return 63;}
int ui_audio_quick_set_volume(int v){atomic_store(&volume,v);return 0;}
void ui_audio_quick_sync_volume(int v){atomic_store(&volume,v);}
void app_set_status_bar_shade_overlay(int active)
{
    if(!active){if(status_bar)lv_obj_delete(status_bar);status_bar=NULL;return;}
    if(status_bar)lv_obj_delete(status_bar);
    int saved_theme=ui_theme_render_begin(status_preview_theme);
    status_bar=lv_obj_create(lv_layer_top());lv_obj_set_pos(status_bar,0,0);lv_obj_set_size(status_bar,test_w,54);
    lv_obj_set_style_pad_all(status_bar,0,0);lv_obj_set_style_border_width(status_bar,0,0);
    lv_obj_set_style_bg_color(status_bar,lv_color_hex(0x0B0D10),0);
    lv_obj_set_style_bg_opa(status_bar,LV_OPA_COVER,0);lv_obj_set_style_radius(status_bar,0,0);
    lv_obj_clear_flag(status_bar,LV_OBJ_FLAG_CLICKABLE|LV_OBJ_FLAG_SCROLLABLE);
    ui_theme_set_render_scope(status_bar,status_preview_theme);
    ui_iphone_glass_wallpaper(status_bar);ui_retro_theme_status(status_bar);ui_christmas_status(status_bar);
    char clock[24];shade_format_time(clock,sizeof(clock));
    lv_obj_t *label=ui_label(status_bar,clock,&lv_font_montserrat_20,0xF2F5F8);lv_obj_center(label);ui_shade_skin_text(label,ui_shade_skin_featured()?ui_shade_skin_ink(0):ui_theme_current()==UI_THEME_MINECRAFT?0xE8EDD7:0xFFF2C9);
    label=ui_label(status_bar,LV_SYMBOL_VOLUME_MAX "   " LV_SYMBOL_GPS "   " LV_SYMBOL_WIFI "   " LV_SYMBOL_BLUETOOTH "   " LV_SYMBOL_BATTERY_FULL "  95%",&lv_font_montserrat_18,0x25C281);
    lv_obj_align(label,LV_ALIGN_RIGHT_MID,-28,0);ui_shade_skin_text(label,ui_shade_skin_featured()?ui_shade_skin_accent(1):ui_theme_current()==UI_THEME_MINECRAFT?0xBEDC92:0xFFD363);
    ui_theme_render_end(saved_theme);
}
void app_preview_status_bar_theme(int index)
{
    if(index==status_preview_theme)return;
    status_preview_theme=index;
    if(index==UI_THEME_CUSTOM)ui_theme_render_load_custom();
    if(status_bar)app_set_status_bar_shade_overlay(1);
}
static void theme_changed(int theme)
{(void)theme;ui_retro_theme_apply();ui_status_shade_theme_changed();}
static void flush(lv_display_t *d,const lv_area_t *a,unsigned char *p){(void)a;(void)p;lv_display_flush_ready(d);}
static void pointer_read(lv_indev_t *i,lv_indev_data_t *d){(void)i;*d=pointer_data;}
static void tick(unsigned ms)
{
    for(unsigned i=0;i<ms;i+=10){lv_tick_inc(10);lv_timer_handler();ui_status_shade_poll();}
}
static void settle(void)
{
    /* Let the real asynchronous shade worker consume fixture writes. */
    for(int i=0;i<25;i++){struct timespec t={0,1000000};nanosleep(&t,NULL);tick(10);}
}
static void pointer(int x,int y,int pressed)
{
    pointer_data.point=(lv_point_t){x,y};pointer_data.state=pressed?LV_INDEV_STATE_PRESSED:LV_INDEV_STATE_RELEASED;tick(40);
}
static void tap_obj(lv_obj_t *o)
{
    lv_area_t a;lv_obj_get_coords(o,&a);int x=(a.x1+a.x2)/2,y=(a.y1+a.y2)/2;
    pointer(x,y,1);pointer(x,y,0);settle();
}
static void tap_slider(lv_obj_t *o,int percent)
{
    lv_area_t a;lv_obj_get_coords(o,&a);int x=(a.x1+a.x2)/2,y=a.y2-(lv_area_get_height(&a)-1)*percent/100;
    pointer(x,y,1);pointer(x,y,0);settle();
}
static void open_shade(int kind)
{
    if(shade_sheet)ui_status_shade_force_close();
    int x=kind==SHADE_KIND_CONTROLS?test_w-80:80;
    ui_status_shade_raw_touch(1,x,10);
    for(int y=50;y<300;y+=40){ui_status_shade_raw_touch(1,x,y);ui_status_shade_poll();}
    ui_status_shade_raw_touch(0,x,290);ui_status_shade_poll();tick(500);
    assert(shade_sheet && lv_obj_get_y(shade_sheet)==0 && shade_open_kind==kind);
}
static void screenshot(const char *path)
{
    lv_obj_update_layout(lv_layer_top());
    lv_draw_buf_t *b=lv_snapshot_take(lv_layer_top(),LV_COLOR_FORMAT_RGB888);assert(b);
    FILE *f=fopen(path,"wb");assert(f);fprintf(f,"P6\n%u %u\n255\n",b->header.w,b->header.h);
    for(unsigned y=0;y<b->header.h;y++)for(unsigned x=0;x<b->header.w;x++) {
        unsigned char *p=b->data+y*b->header.stride+x*3;unsigned char rgb[]={p[2],p[1],p[0]};fwrite(rgb,3,1,f);
    }
    fclose(f);lv_draw_buf_destroy(b);
}
static lv_obj_t *named(lv_obj_t *o,const char *name)
{
    if(lv_obj_check_type(o,&lv_label_class)&&!strcmp(lv_label_get_text(o),name))return o;
    for(unsigned i=0;i<lv_obj_get_child_count(o);i++){lv_obj_t *r=named(lv_obj_get_child(o,i),name);if(r)return r;}
    return NULL;
}
static void assert_bounds(lv_obj_t *o)
{
    lv_area_t a;lv_obj_get_coords(o,&a);
    assert(a.x1>=0&&a.y1>=54&&a.x2<test_w&&a.y2<test_h);
}
static void fixture_notifications(void)
{
    ui_notification_clear();
    ui_status_shade_note_screenshot(1,"screenshots/screenshot_20261213_103207.png");
    ui_status_shade_note_screenshot(1,"screenshots/screenshot_20261213_103250.png");
}
static void notification_flow(const char *prefix)
{
    char path[160];fixture_notifications();open_shade(SHADE_KIND_NOTIFICATIONS);
    assert(lv_obj_get_child_count(notif_list)==2);assert(ui_notification_unread()==2);
    assert(named(shade_sheet,ui_tr("Notification center")) || named(shade_sheet,ui_tr("Notifications")));
    snprintf(path,sizeof(path),"%s-notifications.ppm",prefix);screenshot(path);
    if(ui_shade_skin_featured()) {
        assert(notif_art&&!lv_obj_has_flag(notif_art,LV_OBJ_FLAG_CLICKABLE));
        assert(!lv_obj_has_flag(notif_art,LV_OBJ_FLAG_HIDDEN));
        ui_notification_clear();
        char long_text[UI_NOTIFICATION_TEXT_MAX];
        memset(long_text,'W',sizeof(long_text)-1);long_text[sizeof(long_text)-1]=0;
        ui_notification_post("Meshtastic",long_text);tick(1100);lv_obj_update_layout(notif_list);
        lv_obj_t *row=lv_obj_get_child(notif_list,0),*body=lv_obj_get_child(row,3),*hint=lv_obj_get_child(row,4);
        assert(!strcmp(lv_label_get_text(body),long_text));
        assert(lv_obj_get_height(row)>148);
        assert(lv_obj_get_y(body)+lv_obj_get_height(body)<=lv_obj_get_y(hint));
        snprintf(path,sizeof(path),"%s-long.ppm",prefix);screenshot(path);
        fixture_notifications();tick(1100);
    }
    tap_obj(lv_obj_get_child(notif_list,0));assert(navigated==PAGE_GALLERY&&!shade_sheet);assert(ui_notification_unread()==0);
    for(int i=0;i<UI_NOTIFICATION_CAPACITY+3;i++)ui_notification_post("Meshtastic","Long message / 消息 / メッセージ: scrolling keeps the complete notification model and screenshot destination intact.");
    open_shade(SHADE_KIND_NOTIFICATIONS);assert(lv_obj_get_child_count(notif_list)==UI_NOTIFICATION_CAPACITY);
    if(notif_art)assert(lv_obj_has_flag(notif_art,LV_OBJ_FLAG_HIDDEN));
    lv_area_t a;lv_obj_get_coords(notif_list,&a);int x=(a.x1+a.x2)/2;
    pointer(x,a.y2-40,1);for(int y=a.y2-60;y>a.y1+50;y-=30)pointer(x,y,1);pointer(x,a.y1+50,0);tick(300);
    assert(lv_obj_get_scroll_y(notif_list)>0);
    snprintf(path,sizeof(path),"%s-scroll.ppm",prefix);screenshot(path);
    lv_obj_t *clear=named(shade_sheet,ui_tr(test_w>test_h?"Clear notifications":"Clear"));assert(clear);
    tap_obj(lv_obj_get_parent(clear));assert(ui_notification_unread()==0);
    ui_notification_t remaining[UI_NOTIFICATION_CAPACITY];
    assert(ui_notification_snapshot(remaining,UI_NOTIFICATION_CAPACITY,NULL)==0);assert(lv_obj_get_child_count(notif_list)==2);
    assert(named(notif_list,ui_tr("No new notifications")));
    snprintf(path,sizeof(path),"%s-empty.ppm",prefix);screenshot(path);
    ui_status_shade_force_close();
}
static void controls_flow(const char *prefix)
{
    char path[160];backlight=128;atomic_store(&volume,31);shade_muted=0;open_shade(SHADE_KIND_CONTROLS);
    assert(lv_slider_get_value(brightness_slider)==50);assert(lv_slider_get_value(volume_slider)==49);
    assert_bounds(brightness_slider);assert_bounds(volume_slider);
    for(int i=0;i<SHADE_TOGGLE_COUNT;i++)assert_bounds(toggle_card[i]);
    assert(named(shade_sheet,ui_tr("Brightness")));assert(named(shade_sheet,ui_tr("Media volume")));
    snprintf(path,sizeof(path),"%s-controls.ppm",prefix);screenshot(path);
    tap_slider(brightness_slider,0);assert(lv_slider_get_value(brightness_slider)==8&&backlight>=20&&backlight<=23);
    tap_slider(volume_slider,0);assert(atomic_load(&volume)==0&&lv_slider_get_value(volume_slider)==0);
    snprintf(path,sizeof(path),"%s-min.ppm",prefix);screenshot(path);
    tap_slider(brightness_slider,100);tap_slider(volume_slider,100);
    assert(backlight==255&&atomic_load(&volume)==63);assert(lv_slider_get_value(brightness_slider)==100&&lv_slider_get_value(volume_slider)==100);
    snprintf(path,sizeof(path),"%s-max.ppm",prefix);screenshot(path);
    lv_area_t a;lv_obj_get_coords(brightness_slider,&a);int x=(a.x1+a.x2)/2;
    pointer(x,a.y2-1,1);for(int y=a.y2-1;y>a.y1;y-=12)pointer(x,y,1);pointer(x,a.y1,0);settle();
    assert(backlight>=247&&lv_slider_get_value(brightness_slider)>=97);
    lv_obj_get_coords(volume_slider,&a);x=(a.x1+a.x2)/2;
    pointer(x,a.y2-1,1);for(int y=a.y2-1;y>a.y1;y-=12)pointer(x,y,1);pointer(x,a.y1,0);settle();
    assert(atomic_load(&volume)>=60);
    tap_slider(brightness_slider,50);tap_slider(volume_slider,50);
    assert(backlight>=130&&backlight<=145&&atomic_load(&volume)>=29&&atomic_load(&volume)<=33);
    int saved=atomic_load(&volume);tap_obj(toggle_card[SHADE_TOGGLE_MUTE]);assert(shade_muted&&atomic_load(&volume)==0);
    assert(lv_slider_get_value(volume_slider)==0);snprintf(path,sizeof(path),"%s-muted.ppm",prefix);screenshot(path);
    tap_obj(toggle_card[SHADE_TOGGLE_MUTE]);assert(!shade_muted&&atomic_load(&volume)==saved);
    int b=backlight,v=atomic_load(&volume),theme=ui_theme_current();
    /* Exercise draft selection, commit/home, then reopen controls. */
    lv_obj_t *skin=named(shade_sheet,ui_tr("Skin"));assert(skin);tap_obj(lv_obj_get_parent(skin));assert(skin_overlay_open);
    int other=theme==UI_THEME_MARIO?UI_THEME_MINECRAFT:UI_THEME_MARIO;
    lv_obj_t *entry=lv_obj_get_child(lv_obj_get_child(skin_overlay,3),other);lv_obj_scroll_to_view(entry,LV_ANIM_OFF);tick(50);
    tap_obj(entry);assert(ui_theme_current()==theme&&ui_skin_picker_draft()==other);
    lv_obj_t *done=named(skin_overlay,ui_tr("Done"));assert(done);tap_obj(lv_obj_get_parent(done));tick(100);
    assert(!skin_overlay_open&&!shade_sheet&&navigated==PAGE_HOME&&ui_theme_current()==other&&backlight==b&&atomic_load(&volume)==v);
    open_shade(SHADE_KIND_CONTROLS);
    assert(lv_slider_get_value(brightness_slider)==b*100/255&&lv_slider_get_value(volume_slider)==v*100/63);
    ui_theme_apply(theme);ui_status_shade_theme_changed();tick(100);
    assert(backlight==b&&atomic_load(&volume)==v);
    snprintf(path,sizeof(path),"%s-switched.ppm",prefix);screenshot(path);
    ui_status_shade_force_close();
}
int main(void)
{
    lv_init();lv_display_t *display=lv_display_create(test_w,test_h);static unsigned char fb[1232*64*4];
    lv_display_set_color_format(display,LV_COLOR_FORMAT_XRGB8888);lv_display_set_buffers(display,fb,NULL,sizeof(fb),LV_DISPLAY_RENDER_MODE_PARTIAL);lv_display_set_flush_cb(display,flush);
    lv_indev_t *indev=lv_indev_create();lv_indev_set_type(indev,LV_INDEV_TYPE_POINTER);lv_indev_set_read_cb(indev,pointer_read);
    ui_theme_init();ui_i18n_init();ui_fonts_init();ui_status_shade_init();ui_theme_set_global_style_hook(theme_changed);
    const char *languages[]={"zh","en","ja"};
    for(int orientation=0;orientation<2;orientation++) {
        test_w=orientation?568:1232;test_h=orientation?1232:568;test_rotation=orientation?0:270;
        lv_display_set_resolution(display,test_w,test_h);
        for(int t=0;t<4;t++)for(int lang=0;lang<3;lang++) {
            const int themes[]={UI_THEME_MARIO,UI_THEME_MINECRAFT,UI_THEME_EVA,UI_THEME_CHRISTMAS};
            const char *names[]={"mario","minecraft","eva","christmas"};
            int theme=themes[t];ui_theme_apply(theme);ui_i18n_set_language(languages[lang]);
            char prefix[100];snprintf(prefix,sizeof(prefix),"%s-%s-%s",names[t],orientation?"portrait":"landscape",languages[lang]);
            notification_flow(prefix);controls_flow(prefix);printf("PASS %s: notifications/click/scroll/clear/empty; tap/drag/min/mid/max/mute/picker\n",prefix);
        }
    }
    for(int orientation=0;orientation<2;orientation++) {
        test_w=orientation?568:1232; test_h=orientation?1232:568;
        lv_display_set_resolution(display,test_w,test_h);
        for(int theme=0;theme<UI_THEME_COUNT;theme++) {
            ui_theme_apply(theme);
            lv_obj_t *body=v4_body(lv_screen_active()), *left, *right;
            v4_pair(body,40,300,&left,&right); lv_obj_update_layout(body);
            assert(lv_obj_get_width(left)>0 && lv_obj_get_width(right)>0);
            assert(lv_obj_get_x(left)>=0 && lv_obj_get_x(right)>=0);
            assert(lv_obj_get_x(right)+lv_obj_get_width(right)<=test_w);
            if(orientation) assert(lv_obj_get_y(right)>=lv_obj_get_y(left)+lv_obj_get_height(left)+16);
            else {
                assert(lv_obj_get_y(left)==lv_obj_get_y(right));
                assert(lv_obj_get_x(right)>=lv_obj_get_x(left)+lv_obj_get_width(left)+16);
                assert(lv_obj_get_height(right)<=ui_body_height(144));
            }
            lv_obj_delete(body);
        }
    }
    puts("PASS v4 settings cards: all 12 themes, landscape and portrait bounds/columns/scroll");
    ui_status_shade_shutdown();settle();lv_indev_delete(indev);puts("PASS all 24 shade configurations; production notification model and asynchronous manager boundary");return 0;
}
