/* Full desktop samples are immutable and never pass through theme tracking.
 * Opening/selecting does not mutate the live theme, configuration, or prefs. */
#define UI_THEME_IMPLEMENTATION
#include "ui_skin_picker.h"
#include <lvgl/src/misc/cache/instance/lv_image_cache.h>
#include "ui_theme.h"
#include "ui_theme_config.h"
#include "ui_common.h"
#include "ui_i18n.h"
#include "ui_prefs.h"
#include "ui_haptic.h"
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <stdint.h>
#include <limits.h>

#define PREVIEW_W 352
#define PREVIEW_H 163
#define BLUR_W 308
#define BLUR_H 142
#include "ui_skin_preview_data.inc"

static struct {
    lv_obj_t *root, *grid, *background, *done, *done_label, *mark[UI_THEME_COUNT], *card[UI_THEME_COUNT];
    lv_image_dsc_t preview[UI_THEME_COUNT], blur[UI_THEME_COUNT];
    int draft, press_x, press_y, dragged, committing;
    uint32_t custom_accent;
    void (*committed)(void);
} picker;

static uint16_t rgb565(uint32_t c)
{return ((c>>8)&0xf800)|((c>>5)&0x7e0)|((c>>3)&0x1f);}
static uint32_t rgb888(uint16_t c)
{return ((uint32_t)((c>>11)*255/31)<<16)|((uint32_t)(((c>>5)&63)*255/63)<<8)|((c&31)*255/31);}
static int channel(uint32_t c,int s){return (c>>s)&255;}
static int unpack(lv_image_dsc_t *d,int w,int h,int bytes,const unsigned char *src)
{
    uint8_t *data=malloc(w*h*bytes);if(!data)return -1;
    int n=0;
    while(n<w*h) {
        unsigned token=*src++,count=(token&127)+1;
        if(n+(int)count>w*h){free(data);return -1;}
        if(token&128){while(count--){memcpy(data+n*bytes,src,bytes);n++;}src+=bytes;}
        else {memcpy(data+n*bytes,src,count*bytes);src+=count*bytes;n+=count;}
    }
    memset(d,0,sizeof(*d));d->header.magic=LV_IMAGE_HEADER_MAGIC;
    d->header.cf=bytes==2?LV_COLOR_FORMAT_RGB565:LV_COLOR_FORMAT_RGB888;
    d->header.w=w;d->header.h=h;d->header.stride=w*bytes;
    d->data_size=w*h*bytes;d->data=data;return 0;
}
static void buffers_free(void)
{
    for(int i=0;i<UI_THEME_COUNT;i++) {
        lv_image_cache_drop(&picker.preview[i]);lv_image_cache_drop(&picker.blur[i]);
        free((void *)picker.preview[i].data);free((void *)picker.blur[i].data);
    }
}
static void deleted(lv_event_t *e)
{
    if(lv_event_get_target(e)!=picker.root)return;
    app_preview_status_bar_theme(-1);
    buffers_free();memset(&picker,0,sizeof(picker));
}
/* Runtime custom thumbnail: recolor the approved default desktop using the
 * same independently loaded JSON palette as ui_theme. Never reload/apply the
 * live custom theme while drafting. Missing/invalid JSON retains sample art. */
static void custom_preview(void)
{
    ui_theme_config_t config, defaults;
    const char *path=getenv("K230_THEME_JSON");
    if(!path||!path[0])path="/root/app/k230_phone_ui/themes/custom.json";
    picker.custom_accent=0xf2b6de;
    if(ui_theme_config_load(path,&config)!=0)return;
    ui_theme_config_defaults(&defaults);picker.custom_accent=config.accent;
    const uint32_t from[]={defaults.background,defaults.surface,defaults.panel,defaults.border,
        defaults.text,defaults.muted,defaults.accent,defaults.button,defaults.control,
        defaults.semantic[0],defaults.semantic[1],defaults.semantic[5]};
    const uint32_t to[]={config.background,config.surface,config.panel,config.border,
        config.text,config.muted,config.accent,config.button,config.control,
        config.semantic[0],config.semantic[1],config.semantic[5]};
    uint16_t *data=(uint16_t *)picker.preview[UI_THEME_CUSTOM].data;
    for(int y=0;y<PREVIEW_H;y++)for(int x=0;x<PREVIEW_W;x++) {
        uint32_t c=rgb888(data[y*PREVIEW_W+x]);int best=0,distance=INT_MAX;
        for(unsigned j=0;j<sizeof(from)/sizeof(*from);j++) {
            int dr=channel(c,16)-channel(from[j],16),dg=channel(c,8)-channel(from[j],8),db=channel(c,0)-channel(from[j],0);
            int dist=dr*dr+dg*dg+db*db;if(dist<distance){distance=dist;best=j;}
        }
        /* Keep source glyph antialiasing by carrying the palette residual. */
        uint32_t mapped=0;
        for(int s=0;s<=16;s+=8){int v=channel(to[best],s)+channel(c,s)-channel(from[best],s);if(v<0)v=0;if(v>255)v=255;mapped|=(uint32_t)v<<s;}
        if(y>=16&&y<156) {
            int opa=x<96?config.panel_opa:config.control_opa;
            uint32_t mixed=0;for(int s=0;s<=16;s+=8)mixed|=(uint32_t)((channel(mapped,s)*opa+channel(config.background,s)*(100-opa))/100)<<s;
            mapped=mixed;
        }
        /* The representative default has black gutters; honor page background. */
        if((x>=95&&x<100)||y>=157)mapped=config.background;
        data[y*PREVIEW_W+x]=rgb565(mapped);
    }
    /* Status icon visibility in the representative shared status row. */
    const int positions[]={276,289,302,313,323,335};
    for(int i=0;i<6;i++)if(!config.status_icon[i])
        for(int y=1;y<14;y++)for(int x=positions[i]-3;x<positions[i]+4&&x<PREVIEW_W;x++)data[y*PREVIEW_W+x]=rgb565(config.background);
    /* Downsample and blur the updated custom desktop, then apply the same dim
     * tint as the bundled backgrounds. Only 342 KiB of transient scratch. */
    uint32_t a[BLUR_W*BLUR_H], b[BLUR_W*BLUR_H];
    for(int y=0;y<BLUR_H;y++)for(int x=0;x<BLUR_W;x++)a[y*BLUR_W+x]=rgb888(data[(y*PREVIEW_H/BLUR_H)*PREVIEW_W+x*PREVIEW_W/BLUR_W]);
    for(int pass=0;pass<3;pass++) {
        for(int y=0;y<BLUR_H;y++)for(int x=0;x<BLUR_W;x++) {
            unsigned rr=0,gg=0,bb=0,n=0;
            for(int dy=-3;dy<=3;dy++)for(int dx=-3;dx<=3;dx++){
                int xx=x+dx,yy=y+dy;if(xx<0||xx>=BLUR_W||yy<0||yy>=BLUR_H)continue;
                uint32_t c=a[yy*BLUR_W+xx];rr+=channel(c,16);gg+=channel(c,8);bb+=channel(c,0);n++;
            }b[y*BLUR_W+x]=(rr/n<<16)|(gg/n<<8)|(bb/n);
        }memcpy(a,b,sizeof(a));
    }
    uint8_t *blur=(uint8_t *)picker.blur[UI_THEME_CUSTOM].data;
    for(int i=0;i<BLUR_W*BLUR_H;i++) {
        blur[i*3]=(channel(a[i],0)*34+36*66)/100;
        blur[i*3+1]=(channel(a[i],8)*34+21*66)/100;
        blur[i*3+2]=(channel(a[i],16)*34+13*66)/100;
    }
}
static uint32_t accent(void)
{
    static const uint32_t colors[]={0x80dab6,0x8cc9fc,0xd8dbff,0xbde9d6,0xfac1de,0xeacf97,
        0x9cc7ff,0x81eddb,0xffd686,0xd7baff,0xc3e992};
    return picker.draft==UI_THEME_CUSTOM?picker.custom_accent:colors[picker.draft];
}
static void passive(lv_obj_t *o)
{lv_obj_clear_flag(o,LV_OBJ_FLAG_CLICKABLE|LV_OBJ_FLAG_SCROLLABLE);}
static lv_obj_t *label(lv_obj_t *p,const char *text,const lv_font_t *font,uint32_t color)
{
    lv_obj_t *o=lv_label_create(p);lv_label_set_text(o,ui_tr(text));
    lv_obj_set_style_text_font(o,ui_font_for_text(ui_tr(text),font),0);
    lv_obj_set_style_text_color(o,lv_color_hex(color),0);passive(o);return o;
}
static void refresh(void)
{
    app_preview_status_bar_theme(picker.draft);
    uint32_t c=accent();lv_image_set_src(picker.background,&picker.blur[picker.draft]);
    lv_obj_set_style_bg_color(picker.done,lv_color_hex(c),0);
    int luminance=(channel(c,16)*299+channel(c,8)*587+channel(c,0)*114)/1000;
    lv_obj_set_style_text_color(picker.done_label,lv_color_hex(luminance<150?0xf7f9fc:0x122030),0);
    for(int i=0;i<UI_THEME_COUNT;i++) {
        lv_obj_set_style_border_color(picker.card[i],lv_color_hex(i==picker.draft?c:0x657080),0);
        lv_obj_set_style_border_width(picker.card[i],i==picker.draft?2:1,0);
        lv_obj_set_style_text_color(picker.mark[i],lv_color_hex(c),0);
        if(i==picker.draft)lv_obj_clear_flag(picker.mark[i],LV_OBJ_FLAG_HIDDEN);
        else lv_obj_add_flag(picker.mark[i],LV_OBJ_FLAG_HIDDEN);
    }
}
static void card_event(lv_event_t *e)
{
    lv_event_code_t code=lv_event_get_code(e);lv_indev_t *indev=lv_indev_active();lv_point_t p={0};
    if(indev)lv_indev_get_point(indev,&p);
    if(code==LV_EVENT_PRESSED){picker.press_x=p.x;picker.press_y=p.y;picker.dragged=0;}
    if(code==LV_EVENT_PRESSING&&(abs(p.x-picker.press_x)>10||abs(p.y-picker.press_y)>10))picker.dragged=1;
    if(code==LV_EVENT_PRESS_LOST)picker.dragged=1;
    if(code!=LV_EVENT_SHORT_CLICKED||picker.dragged||picker.committing)return;
    ui_haptic_play_touch();picker.draft=(int)(intptr_t)lv_event_get_user_data(e);refresh();
}
static void done_event(lv_event_t *e)
{
    if(lv_event_get_code(e)!=LV_EVENT_SHORT_CLICKED||picker.committing)return;
    picker.committing=1;int previous=ui_theme_current(),draft=picker.draft;void (*committed)(void)=picker.committed;
    /* This is the only live theme/config/persistence boundary in the picker. */
    if(draft==UI_THEME_CUSTOM)ui_theme_reload_custom();
    if(ui_theme_apply(draft)!=0){picker.committing=0;return;}
    if(ui_prefs_set("ui.theme",ui_theme_id(draft))!=0){ui_theme_apply(previous);picker.committing=0;return;}
    ui_haptic_play_touch();lv_indev_t *indev=lv_indev_active();if(indev)lv_indev_wait_release(indev);
    ui_skin_picker_close();if(committed)committed();
}
int ui_skin_picker_active(void){return picker.root!=NULL;}
int ui_skin_picker_draft(void){return picker.root?picker.draft:-1;}
void ui_skin_picker_close(void){if(picker.root)lv_obj_delete(picker.root);}
lv_obj_t *ui_skin_picker_open(lv_obj_t *parent,int w,int h,void (*committed)(void))
{
    ui_skin_picker_close();memset(&picker,0,sizeof(picker));
    for(int i=0;i<UI_THEME_COUNT;i++)if(unpack(&picker.preview[i],PREVIEW_W,PREVIEW_H,2,skin_thumb_packed[i])||unpack(&picker.blur[i],BLUR_W,BLUR_H,3,skin_blur_packed[i])){buffers_free();memset(&picker,0,sizeof(picker));return NULL;}
    custom_preview();picker.draft=ui_theme_current();picker.committed=committed;
    int portrait=w<h;
    int cols=portrait?1:w>=900?4:w>=440?2:1;
    int margin=w>=900?46:20,gapx=w>=900?16:12,gapy=8;
    int cw=(w-margin*2-gapx*(cols-1))/cols;
    /* Reserve a real caption strip using the active fonts' line metrics.
     * Noto Japanese has taller ascent/descent than the Latin sample; a fixed
     * 22px allowance can put white glyphs on the thumbnail's white surface. */
    int footer_h=0;
    for(int i=0;i<UI_THEME_COUNT;i++) {
        const lv_font_t *font=ui_font_for_text(ui_tr(ui_theme_name(i)),&lv_font_montserrat_14);
        if(font->line_height>footer_h)footer_h=font->line_height;
    }
    const lv_font_t *mark_font=ui_font_for_text(ui_tr("Skin selected"),&lv_font_montserrat_12);
    if(mark_font->line_height>footer_h)footer_h=mark_font->line_height;
    footer_h+=4;
    int image_w=cw-38;if(image_w>(portrait?484:284))image_w=portrait?484:284;
    int image_h=image_w*PREVIEW_H/PREVIEW_W;
    int ch=image_h+footer_h+8,top=102,bottom=h-58;
    if(cols==4) {
        ch=(bottom-top-2-2*gapy)/3;
        int max_h=ch-footer_h-8;
        if(image_h>max_h){image_w=max_h*PREVIEW_W/PREVIEW_H;image_h=image_w*PREVIEW_H/PREVIEW_W;}
    }
    lv_obj_t *root=lv_obj_create(parent);picker.root=root;
    lv_obj_remove_style_all(root);lv_obj_set_size(root,w,h);lv_obj_set_style_bg_opa(root,LV_OPA_COVER,0);
    lv_obj_set_style_bg_color(root,lv_color_hex(0x101722),0);lv_obj_clear_flag(root,LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_event_cb(root,deleted,LV_EVENT_DELETE,NULL);
    lv_obj_t *bg=lv_image_create(root);picker.background=bg;passive(bg);
    lv_image_set_src(bg,&picker.blur[picker.draft]);lv_image_set_inner_align(bg,LV_IMAGE_ALIGN_STRETCH);
    lv_obj_set_size(bg,w,h);lv_obj_set_pos(bg,0,0);
    lv_obj_t *title=label(root,"Choose skin",&lv_font_montserrat_22,0xf2f5f8);lv_obj_set_pos(title,margin,64);
    lv_obj_t *count=label(root,"12 skins",&lv_font_montserrat_14,0xe1e9f2);lv_obj_align(count,LV_ALIGN_TOP_RIGHT,-margin,72);
    lv_obj_t *grid=lv_obj_create(root);picker.grid=grid;lv_obj_remove_style_all(grid);
    lv_obj_set_pos(grid,margin,top);lv_obj_set_size(grid,w-margin*2,bottom-top);
    lv_obj_set_scroll_dir(grid,LV_DIR_VER);lv_obj_set_scrollbar_mode(grid,LV_SCROLLBAR_MODE_AUTO);
    lv_obj_set_style_pad_bottom(grid,2,0);lv_obj_clear_flag(grid,LV_OBJ_FLAG_SCROLL_CHAIN_VER|LV_OBJ_FLAG_SCROLL_ELASTIC);
    for(int i=0;i<UI_THEME_COUNT;i++) {
        lv_obj_t *card=lv_obj_create(grid);picker.card[i]=card;lv_obj_remove_style_all(card);
        lv_obj_set_pos(card,(i%cols)*(cw+gapx),(i/cols)*(ch+gapy));lv_obj_set_size(card,cw,ch);
        lv_obj_set_style_bg_color(card,lv_color_hex(0x121d2b),0);lv_obj_set_style_bg_opa(card,LV_OPA_COVER,0);
        lv_obj_set_style_radius(card,12,0);lv_obj_set_style_border_side(card,LV_BORDER_SIDE_FULL,0);
        lv_obj_set_style_pad_all(card,0,0);lv_obj_clear_flag(card,LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_add_flag(card,LV_OBJ_FLAG_CLICKABLE);lv_obj_add_event_cb(card,card_event,LV_EVENT_ALL,(void *)(intptr_t)i);
        lv_obj_t *image=lv_image_create(card);passive(image);lv_image_set_src(image,&picker.preview[i]);
        lv_image_set_pivot(image,0,0);lv_image_set_scale(image,image_w*256/PREVIEW_W);
        lv_obj_set_pos(image,(cw-image_w)/2,4);
        lv_obj_t *caption=lv_obj_create(card);lv_obj_remove_style_all(caption);passive(caption);
        lv_obj_set_size(caption,cw-4,footer_h);lv_obj_set_pos(caption,2,ch-footer_h-2);
        lv_obj_t *name=label(caption,ui_theme_name(i),&lv_font_montserrat_14,0xf7f9fc);
        lv_obj_set_width(name,cw-82);lv_label_set_long_mode(name,LV_LABEL_LONG_DOT);
        lv_obj_align(name,LV_ALIGN_LEFT_MID,12,0);
        lv_obj_t *mark=label(caption,"Skin selected",&lv_font_montserrat_12,0xc3e992);picker.mark[i]=mark;
        lv_obj_align(mark,LV_ALIGN_RIGHT_MID,-12,0);
    }
    lv_obj_t *done=lv_obj_create(root);picker.done=done;lv_obj_remove_style_all(done);
    lv_obj_set_size(done,200,38);lv_obj_align(done,LV_ALIGN_BOTTOM_MID,0,-10);
    lv_obj_set_style_radius(done,9,0);lv_obj_set_style_bg_opa(done,LV_OPA_COVER,0);
    lv_obj_clear_flag(done,LV_OBJ_FLAG_SCROLLABLE);lv_obj_add_flag(done,LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(done,done_event,LV_EVENT_SHORT_CLICKED,NULL);
    lv_obj_t *done_label=label(done,"Done",&lv_font_montserrat_18,0x122030);picker.done_label=done_label;lv_obj_center(done_label);
    refresh();lv_obj_update_layout(grid);lv_obj_scroll_to_view(picker.card[picker.draft],LV_ANIM_OFF);
    return root;
}
