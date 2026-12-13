/* Exercise production picker through the actual control-center touch entry.
 * The included fixture supplies hardware/status only; prefs below use the
 * production file implementation in an isolated container test HOME. */
#define UI_PICKER_PREFS_REAL
#define main shade_regression_main
#include "status_shade_test.c"
#undef main
#include <stdlib.h>
#include <sys/wait.h>
#include <unistd.h>
static lv_obj_t *picker_grid(void){return lv_obj_get_child(skin_overlay,3);}
static lv_obj_t *card(int i){return lv_obj_get_child(picker_grid(),i);}
static void open_picker(void)
{
    open_shade(SHADE_KIND_CONTROLS);
    lv_obj_t *skin=named(shade_sheet,ui_tr("Skin"));assert(skin);tap_obj(lv_obj_get_parent(skin));
    assert(skin_overlay_open&&ui_skin_picker_active());lv_obj_update_layout(skin_overlay);
}
static void choose(int i)
{
    lv_obj_scroll_to_view(card(i),LV_ANIM_OFF);tick(70);tap_obj(card(i));
    assert(ui_skin_picker_draft()==i&&status_preview_theme==i);
    if(i!=UI_THEME_CUSTOM) {
        lv_color_t expected=ui_theme_color_for_index(i,i==0?0x0B0F14:0x0B0D10);
        assert(lv_color_eq(lv_obj_get_style_bg_color(status_bar,0),expected));
    }
}
static void done(void){tap_obj(lv_obj_get_parent(named(skin_overlay,ui_tr("Done"))));}
static void pref_is(int theme)
{
    char id[40];assert(!ui_prefs_get("ui.theme",id,sizeof(id),"none"));assert(!strcmp(id,ui_theme_id(theme)));
}
static void visible(lv_obj_t *o)
{
    lv_area_t a,g;lv_obj_get_coords(o,&a);lv_obj_get_coords(picker_grid(),&g);
    if(!(a.x1>=g.x1&&a.x2<=g.x2&&a.y1>=g.y1&&a.y2<=g.y2))fprintf(stderr,"bounds card %d,%d-%d,%d grid %d,%d-%d,%d\n",a.x1,a.y1,a.x2,a.y2,g.x1,g.y1,g.x2,g.y2);
    assert(a.x1>=g.x1&&a.x2<=g.x2&&a.y1>=g.y1&&a.y2<=g.y2);
}
static unsigned hash_image(void)
{
    lv_obj_t *image=lv_obj_get_child(card(UI_THEME_CUSTOM),0);
    const lv_image_dsc_t *d=lv_image_get_src(image);unsigned h=2166136261u;
    for(unsigned i=0;i<d->data_size;i++)h=(h^d->data[i])*16777619u;
    return h;
}
int main(int argc,char **argv)
{
    if(argc>1&&!strcmp(argv[1],"--restore")){lv_init();ui_theme_init();assert(ui_theme_current()==UI_THEME_CUSTOM);puts("PASS new process restored persisted custom theme");return 0;}
    lv_init();lv_display_t *display=lv_display_create(test_w,test_h);static unsigned char fb[1232*64*4];
    lv_display_set_color_format(display,LV_COLOR_FORMAT_XRGB8888);lv_display_set_buffers(display,fb,NULL,sizeof(fb),LV_DISPLAY_RENDER_MODE_PARTIAL);lv_display_set_flush_cb(display,flush);
    lv_indev_t *indev=lv_indev_create();lv_indev_set_type(indev,LV_INDEV_TYPE_POINTER);lv_indev_set_read_cb(indev,pointer_read);
    ui_theme_init();ui_i18n_init();ui_fonts_init();ui_status_shade_init();ui_theme_set_global_style_hook(theme_changed);
    const char *languages[]={"zh","en","ja"};
    ui_prefs_set("ui.theme","minecraft");ui_theme_apply(UI_THEME_MINECRAFT);
    for(int lang=0;lang<3;lang++){
        ui_i18n_set_language(languages[lang]);open_picker();
        assert(lv_obj_get_child_count(picker_grid())==12);
        for(int i=0;i<12;i++) {
            visible(card(i));
            lv_obj_t *image=lv_obj_get_child(card(i),0),*name=named(card(i),ui_tr(ui_theme_name(i)));
            assert(name);lv_area_t ia,na,ca;lv_obj_get_coords(image,&ia);lv_obj_get_coords(name,&na);lv_obj_get_coords(card(i),&ca);
            const lv_image_dsc_t *source=lv_image_get_src(image);
            int image_bottom=ia.y1+(source->header.h*lv_image_get_scale_y(image)+255)/256;
            assert(na.y1>=image_bottom&&na.y2<ca.y2);
        }
        assert(named(skin_overlay,ui_tr("12 skins"))&&named(skin_overlay,ui_tr("Choose skin")));
        for(int i=0;i<12;i++){
            choose(i);assert(ui_theme_current()==UI_THEME_MINECRAFT);pref_is(UI_THEME_MINECRAFT);
            char path[100];snprintf(path,sizeof(path),"picker-%s-%s.ppm",languages[lang],ui_theme_id(i));screenshot(path);assert(ui_theme_current()==UI_THEME_MINECRAFT);pref_is(UI_THEME_MINECRAFT);
        }
        assert(ui_status_shade_handle_back());assert(!ui_skin_picker_active()&&status_preview_theme==-1);pref_is(UI_THEME_MINECRAFT);
    }
    puts("PASS 36 localized status-bar and picker preselection views; 12 visible cards; live theme and real prefs unchanged; back discards draft");
    ui_i18n_set_language("zh");open_picker();choose(2);test_power_blocked=1;tick(40);test_power_blocked=0;
    assert(!ui_skin_picker_active()&&status_preview_theme==-1);pref_is(UI_THEME_MINECRAFT);assert(ui_theme_current()==UI_THEME_MINECRAFT);
    open_picker();assert(ui_skin_picker_draft()==UI_THEME_MINECRAFT);choose(2);done();
    assert(!shade_sheet&&!ui_skin_picker_active()&&status_preview_theme==-1&&navigated==PAGE_HOME&&ui_theme_current()==2);pref_is(2);
    puts("PASS power-blocked poll discards; reopen selects committed skin; Done applies, persists and returns home");
    /* Portrait and short landscape: touch scrolling must not select a card,
     * and auto-positioning must expose the complete final row and its footer. */
    for(int mode=0;mode<2;mode++){
        test_w=mode?740:568;test_h=mode?400:1232;test_rotation=mode?270:0;lv_display_set_resolution(display,test_w,test_h);
        ui_prefs_set("ui.theme","obsidian");ui_theme_apply(0);open_picker();
        lv_area_t a;lv_obj_get_coords(picker_grid(),&a);int x=a.x1+70;
        pointer(x,a.y2-25,1);for(int y=a.y2-45;y>a.y1+20;y-=18)pointer(x,y,1);pointer(x,a.y1+20,0);tick(200);
        assert(lv_obj_get_scroll_y(picker_grid())>0);assert(ui_skin_picker_draft()==0);pref_is(0);
        choose(UI_THEME_CUSTOM);visible(card(UI_THEME_CUSTOM));
        screenshot(mode?"picker-small-landscape-last-row.ppm":"picker-portrait-last-row.ppm");done();pref_is(UI_THEME_CUSTOM);
        open_picker();visible(card(UI_THEME_CUSTOM));screenshot(mode?"picker-small-open-current.ppm":"picker-portrait-open-current.ppm");
        ui_status_shade_force_close();
    }
    puts("PASS portrait/short landscape: finger scroll without misselection, final row complete, Done accessible, open positions current");
    test_w=1232;test_h=568;test_rotation=270;lv_display_set_resolution(display,test_w,test_h);
    const char *config="/tmp/k230-skin-picker-custom.json";setenv("K230_THEME_JSON",config,1);unlink(config);
    open_picker();unsigned sample=hash_image();ui_status_shade_force_close();
    FILE *f=fopen(config,"w");assert(f);fputs("{\"background\":\"#123456\",\"surface\":\"#102030\",\"panel\":\"#234567\",\"accent\":\"#f5bd34\",\"text\":\"#fff4d0\"}",f);fclose(f);
    lv_color_t committed_accent=ui_theme_color(0x25C281);
    open_picker();unsigned first=hash_image();assert(first!=sample);choose(UI_THEME_CUSTOM);
    assert(lv_color_eq(ui_theme_color(0x25C281),committed_accent));
    int saved_render=ui_theme_render_begin(UI_THEME_CUSTOM);
    assert(lv_color_eq(ui_theme_color(0x25C281),lv_color_hex(0xf5bd34)));
    ui_theme_render_end(saved_render);
    screenshot("picker-custom-config-first.ppm");
    assert(lv_color_eq(ui_theme_color(0x25C281),committed_accent));
    ui_status_shade_force_close();
    f=fopen(config,"w");assert(f);fputs("{\"background\":\"#f5ead3\",\"panel\":\"#fff1e0\",\"accent\":\"#357b62\",\"text\":\"#253d32\",\"status_wifi\":false}",f);fclose(f);
    open_picker();assert(hash_image()!=first);choose(UI_THEME_CUSTOM);screenshot("picker-custom-config-changed.ppm");done();pref_is(UI_THEME_CUSTOM);
    pid_t pid=fork();assert(pid>=0);if(!pid){execl(argv[0],argv[0],"--restore",NULL);_exit(9);}int status;waitpid(pid,&status,0);assert(WIFEXITED(status)&&WEXITSTATUS(status)==0);
    puts("PASS custom sample fallback, config color/visibility changes regenerate preview, fresh process restart restores committed theme");
    ui_status_shade_shutdown();settle();lv_indev_delete(indev);return 0;
}
