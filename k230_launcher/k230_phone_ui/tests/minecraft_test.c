#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "../src/ui_minecraft.c"
#undef lv_obj_set_style_text_font
static char saved_theme[24]="minecraft";
int ui_prefs_get(const char *key,char *out,size_t n,const char *fallback)
{snprintf(out,n,"%s",!strcmp(key,"ui.theme")?saved_theme:fallback);return 0;}
int ui_prefs_set(const char *key,const char *value)
{if(!strcmp(key,"ui.theme"))snprintf(saved_theme,sizeof(saved_theme),"%s",value);return 0;}
static void flush(lv_display_t *d,const lv_area_t *a,unsigned char *p)
{(void)a;(void)p;lv_display_flush_ready(d);}
static void tick(unsigned ms)
{for(unsigned i=0;i<ms;i+=10){lv_tick_inc(10);lv_timer_handler();}}
static unsigned snapshot(lv_obj_t *root,const char *name)
{
    lv_obj_update_layout(root);lv_draw_buf_t *b=lv_snapshot_take(root,LV_COLOR_FORMAT_RGB888);assert(b);
    FILE *f=fopen(name,"wb");assert(f);fprintf(f,"P6\n%u %u\n255\n",b->header.w,b->header.h);
    unsigned hash=2166136261u;
    for(unsigned y=0;y<b->header.h;y++)for(unsigned x=0;x<b->header.w;x++){
        unsigned char *p=b->data+y*b->header.stride+x*3;unsigned char rgb[]={p[2],p[1],p[0]};
        fwrite(rgb,3,1,f);for(int k=0;k<3;k++)hash=(hash^rgb[k])*16777619u;
    }
    fclose(f);lv_draw_buf_destroy(b);return hash;
}
static void weather_not_clipped(lv_obj_t *root,lv_obj_t *summary,lv_obj_t *weather)
{
    lv_obj_update_layout(root);
    lv_area_t s,w;lv_obj_get_coords(summary,&s);lv_obj_get_coords(weather,&w);
    assert(w.x1>=s.x1 && w.y1>=s.y1 && w.x2<=s.x2 && w.y2<=s.y2);
    /* Count rendered ink, not just object dimensions: the old -20 translation
     * clipped the top of this native 112 px image in the nested summary. */
    lv_draw_buf_t *b=lv_snapshot_take(root,LV_COLOR_FORMAT_RGB888);assert(b);
    unsigned ink=0;
    for(unsigned y=0;y<b->header.h;y++)for(unsigned x=0;x<b->header.w;x++) {
        unsigned char *p=b->data+y*b->header.stride+x*3;
        if(p[0]==0x82 && p[1]==0x6C && p[2]==0x4D)ink++;
    }
    lv_draw_buf_destroy(b);
    if(ink!=98*98)fprintf(stderr,"weather ink: %u, expected %u\n",ink,98*98);
    assert(ink==98*98);
}
int main(void)
{
    ui_minecraft_pose_t p,q;const int right=332;uint32_t cycle=ui_minecraft_cycle_ms(right);
    ui_minecraft_pose(0,right,&p);assert(p.steve.visible && p.pig.visible && p.creeper.visible && !p.ocelot.visible);
    for(unsigned t=0;t<4500;t+=10){
        ui_minecraft_pose(t,right,&p);assert(p.creeper.direction==-1 && !p.ocelot.visible);
        if(p.steve.visible)assert(p.steve.x<p.pig.x && p.pig.x<p.creeper.x);
    }
    ui_minecraft_pose(4000,right,&p);assert(!p.steve.visible && !p.pig.visible && p.creeper.visible);
    ui_minecraft_pose(4800,right,&p);assert(p.phase==1 && p.creeper.x==11 && p.creeper.direction==-1);
    ui_minecraft_pose(5300,right,&q);assert(q.creeper.direction==1 && q.creeper.x>p.creeper.x && !q.ocelot.visible);
    ui_minecraft_pose(5500,right,&p);assert(p.ocelot.visible && p.ocelot.x<0 && p.creeper.x>p.ocelot.x);
    for(unsigned t=5500;t<10000;t+=10){ui_minecraft_pose(t,right,&p);assert(p.ocelot.direction==1 && p.creeper.direction==1);}
    ui_minecraft_pose(10800,right,&p);assert(!p.creeper.visible && !p.ocelot.visible && !p.pig.visible && !p.steve.visible);
    ui_minecraft_pose(12000,right,&p);assert(p.steve.visible && p.steve.x>250 && !p.pig.visible && p.steve.direction==-1);
    ui_minecraft_pose(cycle-1,right,&p);ui_minecraft_pose(0,right,&q);
    assert(p.steve.x-q.steve.x<=1 && p.pig.x-q.pig.x<=1 && p.creeper.x-q.creeper.x<=1);
    for(unsigned t=0;t<cycle;t+=120){ui_minecraft_pose(t,right,&p);assert(p.steve.frame==(int)(t/120%4));}
    puts("PASS: left chase, full screen exit, lone creeper, turn, ocelot entry/chase/exit, right entry and continuous cycle");
    lv_init();lv_display_t *d=lv_display_create(1232,568);static unsigned char fb[1232*568*3];
    lv_display_set_color_format(d,LV_COLOR_FORMAT_RGB888);lv_display_set_buffers(d,fb,NULL,sizeof(fb),LV_DISPLAY_RENDER_MODE_FULL);lv_display_set_flush_cb(d,flush);
    ui_theme_init();ui_theme_set_global_style_hook((void (*)(int))NULL);
    lv_obj_t *root=lv_obj_create(lv_screen_active());lv_obj_set_size(root,1232,568);
    lv_obj_set_style_pad_all(root,0,0);lv_obj_set_style_border_width(root,0,0);
    lv_obj_clear_flag(root,LV_OBJ_FLAG_SCROLLABLE);lv_obj_set_style_bg_color(root,lv_color_hex(0x0B0F14),0);
    lv_obj_add_event_cb(root,ui_minecraft_wallpaper,LV_EVENT_DRAW_MAIN,NULL);
    lv_obj_t *dash=lv_obj_create(root);lv_obj_set_pos(dash,24,72);lv_obj_set_size(dash,308,472);
    lv_obj_set_style_pad_all(dash,0,0);lv_obj_clear_flag(dash,LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_event_cb(dash,ui_minecraft_dashboard,LV_EVENT_DRAW_MAIN,NULL);
    lv_obj_t *summary=lv_obj_create(dash);lv_obj_remove_style_all(summary);
    lv_obj_set_pos(summary,22,122);lv_obj_set_size(summary,264,342);
    lv_obj_clear_flag(summary,LV_OBJ_FLAG_SCROLLABLE);
    static uint32_t weather_pixels[112*112];
    for(int y=7;y<105;y++)for(int x=7;x<105;x++)weather_pixels[y*112+x]=0xFF4D6C82;
    static const lv_image_dsc_t weather_image={.header={.magic=LV_IMAGE_HEADER_MAGIC,
        .cf=LV_COLOR_FORMAT_ARGB8888,.w=112,.h=112,.stride=112*4},
        .data_size=sizeof(weather_pixels),.data=(const uint8_t *)weather_pixels};
    lv_obj_t *weather=lv_image_create(summary),*temp=lv_label_create(summary),*city=lv_label_create(summary);
    lv_image_set_src(weather,&weather_image);lv_obj_set_size(weather,112,112);
    lv_obj_align(weather,LV_ALIGN_TOP_MID,0,3);
    lv_label_set_text(temp,"21.6°");(lv_obj_set_style_text_font)(temp,&lv_font_montserrat_48,0);
    lv_obj_align(temp,LV_ALIGN_TOP_MID,0,108);
    lv_label_set_text(city,"shenzhen");(lv_obj_set_style_text_font)(city,&lv_font_montserrat_20,0);
    lv_obj_align(city,LV_ALIGN_TOP_MID,0,168);
    ui_minecraft_grid_label(temp);
    ui_minecraft_home_bind(root,dash,weather,temp,city);tick(100);
    snapshot(root,"minecraft-weather-unclipped.ppm");
    weather_not_clipped(root,summary,weather);
    assert(lv_obj_get_x(home.strip)==0 && lv_obj_get_width(home.strip)==332);
    assert(lv_obj_get_y(home.strip)==368 && lv_obj_get_height(home.strip)==66);
    unsigned hashes[4];
    for(int i=0;i<4;i++){char name[64];snprintf(name,sizeof(name),"minecraft-stride-%d.ppm",i);home.elapsed=i*120;hashes[i]=snapshot(root,name);}
    assert(hashes[0]!=hashes[1] && hashes[1]!=hashes[2] && hashes[2]!=hashes[3]);
    home.elapsed=7000;snapshot(root,"minecraft-ocelot.ppm");
    for(int i=0;i<40;i++){
        int theme=i%UI_THEME_COUNT;assert(ui_theme_apply(theme)==0);ui_minecraft_apply();unsigned before=home.elapsed;tick(120);
        assert(lv_obj_has_state(temp,LV_STATE_USER_4)==(theme==UI_THEME_MINECRAFT));
        assert(lv_obj_has_flag(home.strip,LV_OBJ_FLAG_HIDDEN)==(theme!=UI_THEME_MINECRAFT));
        assert((home.elapsed!=before)==(theme==UI_THEME_MINECRAFT));
        if(theme==UI_THEME_MINECRAFT)weather_not_clipped(root,summary,weather);
        else for(int j=0;j<3;j++)assert(lv_obj_get_style_translate_y(home.weather[j],0)==0);
    }
    assert(ui_theme_apply(UI_THEME_MINECRAFT)==0);ui_minecraft_apply();
    assert(ui_prefs_set("ui.theme",ui_theme_id(UI_THEME_MINECRAFT))==0);ui_theme_init();assert(ui_theme_current()==UI_THEME_MINECRAFT);
    for(int i=0;i<100;i++){
        ui_minecraft_home_leave();assert(!home.strip && !home.timer);tick(40);
        ui_minecraft_home_bind(root,dash,weather,temp,city);tick(40);assert(home.strip && home.timer);
        weather_not_clipped(root,summary,weather);
    }
    lv_obj_delete(root);assert(!home.strip && !home.timer && !labels);tick(200);
    puts("PASS: complete nested weather image, four distinct native stride frames, clipped band, 40 theme switches, theme restore, 100 home/app lifecycles and parent deletion");
    return 0;
}
