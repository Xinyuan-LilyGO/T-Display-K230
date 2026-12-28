#include "ui_network_proxy.h"
#include "ui_theme.h"
#include "ui_i18n.h"
#include "ui_hardware.h"
#include "ui_prefs.h"
#include <errno.h>
#include <fcntl.h>
#include <stdbool.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#ifndef EMSCRIPTEN_KEEPALIVE
#define EMSCRIPTEN_KEEPALIVE
#endif

typedef struct {
    lv_obj_t *root, *summary, *details, *chart, *protocol, *address, *port, *username, *password;
    lv_obj_t *status, *apply, *test, *reset, *keyboard, *proxy_mark, *toggle, *down_rate, *up_rate, *peak_rate, *chart_axis, *scale, *ylabels[5], *xlabels[4];
    lv_timer_t *timer;
    bool enabled, saved, dirty, edge_tracking, edge_cancel_click;
    bool physical_keyboard;
    int edge_start_x, edge_start_y;
    char protocol_value[12], address_value[96], port_value[8], username_value[64], password_value[64];
    char saved_protocol[12], saved_address[96], saved_port[8], saved_username[64], saved_password[64];
    unsigned tick, sample_count;
    float down_samples[60], up_samples[60];
    float down_peak, up_peak;
} proxy_state_t;
static proxy_state_t proxy;
static bool persisted_valid;
static bool persisted_enabled = true;
static char persisted_protocol[12]="HTTP", persisted_address[96]="proxy.example", persisted_port[8]="8080", persisted_username[64], persisted_password[64];

#define PROXY_PREF_VALID "network.proxy.valid"
#define PROXY_PREF_ENABLED "network.proxy.enabled"
#define PROXY_PREF_PROTOCOL "network.proxy.protocol"
#define PROXY_PREF_ADDRESS "network.proxy.address"
#define PROXY_PREF_PORT "network.proxy.port"
#define PROXY_SECRET_FILE UI_PREFS_DIR "/network_proxy.secret"

/* Credentials are kept in a private, atomically replaced file.  The file is
 * hex encoded so a value cannot add a setting line, and this module never logs
 * either credential. */
static void proxy_hex_encode(const char *src, char *dst, size_t dst_len)
{
    static const char hex[] = "0123456789abcdef";
    size_t i, n = src ? strlen(src) : 0;

    if(!dst || dst_len == 0) return;
    if(n > (dst_len - 1U) / 2U) n = (dst_len - 1U) / 2U;
    for(i = 0; i < n; ++i) {
        unsigned char c = (unsigned char)src[i];
        dst[i * 2U] = hex[c >> 4];
        dst[i * 2U + 1U] = hex[c & 0x0fU];
    }
    dst[n * 2U] = '\0';
}

static int proxy_hex_value(char c)
{
    if(c >= '0' && c <= '9') return c - '0';
    if(c >= 'a' && c <= 'f') return c - 'a' + 10;
    if(c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

static void proxy_hex_decode(const char *src, char *dst, size_t dst_len)
{
    size_t i, n;

    if(!dst || dst_len == 0) return;
    dst[0] = '\0';
    if(!src) return;
    n = strlen(src) / 2U;
    if(n >= dst_len) n = dst_len - 1U;
    for(i = 0; i < n; ++i) {
        int hi = proxy_hex_value(src[i * 2U]);
        int lo = proxy_hex_value(src[i * 2U + 1U]);
        if(hi < 0 || lo < 0) {
            dst[0] = '\0';
            return;
        }
        dst[i] = (char)((hi << 4) | lo);
    }
    dst[n] = '\0';
}

static int proxy_secret_load(char *username, size_t username_len,
                             char *password, size_t password_len)
{
    FILE *fp;
    char line[192], user_hex[132] = "", pass_hex[132] = "";
    int have_user = 0, have_pass = 0;

    if(!username || !password || username_len == 0 || password_len == 0) {
        return -1;
    }
    fp = fopen(PROXY_SECRET_FILE, "r");
    if(!fp) return -1;
    while(fgets(line, sizeof(line), fp)) {
        line[strcspn(line, "\r\n")] = '\0';
        if(strncmp(line, "username=", 9) == 0) {
            snprintf(user_hex, sizeof(user_hex), "%s", line + 9);
            have_user = 1;
        } else if(strncmp(line, "password=", 9) == 0) {
            snprintf(pass_hex, sizeof(pass_hex), "%s", line + 9);
            have_pass = 1;
        }
    }
    fclose(fp);
    if(!have_user || !have_pass) return -1;
    proxy_hex_decode(user_hex, username, username_len);
    proxy_hex_decode(pass_hex, password, password_len);
    return 0;
}

static int proxy_secret_save(const char *username, const char *password)
{
    char user_hex[132], pass_hex[132], temp[sizeof(PROXY_SECRET_FILE) + 24];
    int fd;
    FILE *fp;

    (void)mkdir("/root/.config", 0755);
    (void)mkdir(UI_PREFS_DIR, 0700);
    (void)chmod(UI_PREFS_DIR, 0700);
    proxy_hex_encode(username, user_hex, sizeof(user_hex));
    proxy_hex_encode(password, pass_hex, sizeof(pass_hex));
    snprintf(temp, sizeof(temp), "%s.tmp.%ld", PROXY_SECRET_FILE,
             (long)getpid());
    fd = open(temp, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC | O_NOFOLLOW,
              0600);
    if(fd < 0) return -1;
    (void)fchmod(fd, 0600);
    fp = fdopen(fd, "w");
    if(!fp) {
        close(fd);
        unlink(temp);
        return -1;
    }
    fprintf(fp, "username=%s\npassword=%s\n", user_hex, pass_hex);
    if(fflush(fp) != 0 || fsync(fd) != 0 || fclose(fp) != 0) {
        unlink(temp);
        return -1;
    }
    if(rename(temp, PROXY_SECRET_FILE) != 0) {
        unlink(temp);
        return -1;
    }
    (void)chmod(PROXY_SECRET_FILE, 0600);
    return 0;
}

static void proxy_load_persisted(void)
{
    char value[128], username[64] = "", password[64] = "";
    int valid;

    snprintf(persisted_protocol, sizeof(persisted_protocol), "HTTP");
    snprintf(persisted_address, sizeof(persisted_address), "proxy.example");
    snprintf(persisted_port, sizeof(persisted_port), "8080");
    persisted_username[0] = persisted_password[0] = '\0';
    ui_prefs_get(PROXY_PREF_PROTOCOL, persisted_protocol,
                 sizeof(persisted_protocol), persisted_protocol);
    ui_prefs_get(PROXY_PREF_ADDRESS, persisted_address,
                 sizeof(persisted_address), persisted_address);
    ui_prefs_get(PROXY_PREF_PORT, persisted_port,
                 sizeof(persisted_port), persisted_port);
    ui_prefs_get(PROXY_PREF_ENABLED, value, sizeof(value), "1");
    persisted_enabled = atoi(value) != 0;
    ui_prefs_get(PROXY_PREF_VALID, value, sizeof(value), "0");
    valid = atoi(value) != 0 && proxy_secret_load(username, sizeof(username),
                                                   password, sizeof(password)) == 0;
    if(valid) {
        snprintf(persisted_username, sizeof(persisted_username), "%s", username);
        snprintf(persisted_password, sizeof(persisted_password), "%s", password);
    }
    persisted_valid = valid != 0;
}

static int proxy_save_persisted(void)
{
    char enabled[4], valid[4];

    if(proxy.saved && proxy_secret_save(proxy.username_value,
                                        proxy.password_value) != 0) {
        return -1;
    }
    snprintf(enabled, sizeof(enabled), "%d", proxy.enabled ? 1 : 0);
    snprintf(valid, sizeof(valid), "%d", proxy.saved ? 1 : 0);
    ui_prefs_set(PROXY_PREF_ENABLED, enabled);
    ui_prefs_set(PROXY_PREF_VALID, valid);
    if(proxy.saved) {
        ui_prefs_set(PROXY_PREF_PROTOCOL, proxy.protocol_value);
        ui_prefs_set(PROXY_PREF_ADDRESS, proxy.address_value);
        ui_prefs_set(PROXY_PREF_PORT, proxy.port_value);
    }
    return 0;
}

static void proxy_bubble(lv_obj_t *obj) { if(obj) lv_obj_add_flag(obj, LV_OBJ_FLAG_EVENT_BUBBLE); }
static lv_obj_t *proxy_label(lv_obj_t *parent,const char *text,int size,uint32_t color)
{
    const lv_font_t *font=size<=16?&lv_font_montserrat_16:&lv_font_montserrat_18;
    lv_obj_t *o=ui_label(parent,text,font,color); proxy_bubble(o); return o;
}
static void proxy_set_status(const char *text,uint32_t color)
{
    if(!proxy.status) return;
    lv_label_set_text(proxy.status,text?text:""); lv_obj_set_style_text_color(proxy.status,lv_color_hex(color),0);
}
static void proxy_mark_update(void)
{
    /* The marker is owned by the shared status bar.  Refreshing here keeps it
     * correct when the page is left immediately after Save or Disable. */
    app_refresh_status_bar();
}
static void proxy_field_style(lv_obj_t *obj, bool accent)
{
    if(!obj) return;
    lv_obj_set_style_bg_color(obj,ui_theme_map_color(UI_THEME_HA_BG,0),0);
    lv_obj_set_style_bg_opa(obj,LV_OPA_COVER,0);
    lv_obj_set_style_border_color(obj,ui_theme_map_color(accent?UI_THEME_HA_ACCENT:UI_THEME_HA_EDGE,1),0);
    lv_obj_set_style_border_width(obj,1,0);
    lv_obj_set_style_radius(obj,8,0);
    lv_obj_set_style_text_color(obj,ui_theme_map_color(UI_THEME_HA_INK,1),0);
    /* Keep a stable 44 px control box and center the one-line caption.  The
     * extra vertical padding also leaves a touch target larger than the glyph. */
    lv_obj_set_style_pad_left(obj,12,0); lv_obj_set_style_pad_right(obj,12,0);
    lv_obj_set_style_pad_top(obj,8,0); lv_obj_set_style_pad_bottom(obj,8,0);
}
static void proxy_style_dropdown_popup(lv_obj_t *dropdown)
{
    lv_obj_t *list;
    const lv_font_t *font;
    int row_height = 52;
    int font_height;
    int line_space;
    int row_pad;

    if(!dropdown) return;
    list = lv_dropdown_get_list(dropdown);
    if(!list) return;
    /* The native list gets a scrollbar for long option strings.  Three short
     * protocols fit in the popup, so the bar only steals touch width and can
     * make the caption appear to move when the popup opens. */
    lv_obj_set_scrollbar_mode(list, LV_SCROLLBAR_MODE_OFF);
    lv_obj_set_scroll_dir(list, LV_DIR_VER);
    lv_obj_set_style_width(list, lv_obj_get_width(dropdown), 0);
    lv_obj_set_style_max_width(list, lv_obj_get_width(dropdown), 0);
    lv_obj_set_style_max_height(list, ui_screen_height() / 2, 0);
    font = ui_font_for_text("Protocol", &lv_font_montserrat_16);
    font_height = lv_font_get_line_height(font);
    line_space = row_height - font_height;
    row_pad = line_space / 2;
    lv_obj_set_style_pad_top(list, row_pad, 0);
    lv_obj_set_style_pad_bottom(list, row_pad, 0);
    lv_obj_set_style_pad_left(list, 12, 0);
    lv_obj_set_style_pad_right(list, 12, 0);
    lv_obj_set_style_pad_row(list, 0, 0);
    lv_obj_set_style_text_line_space(list, line_space, 0);
    lv_obj_set_style_text_font(list, font, 0);
    lv_obj_set_style_bg_color(list, ui_theme_map_color(UI_THEME_HA_SURFACE, 0), 0);
    lv_obj_set_style_text_color(list, ui_theme_map_color(UI_THEME_HA_INK, 1), 0);
    lv_obj_set_style_bg_color(list, ui_theme_map_color(UI_THEME_HA_ACCENT, 0), LV_PART_SELECTED | LV_STATE_CHECKED);
    lv_obj_set_style_text_color(list, ui_theme_map_color(UI_THEME_HA_BG, 0), LV_PART_SELECTED | LV_STATE_CHECKED);

    /* The native dropdown uses one label with newline-separated options.
     * Center each glyph in a 52 px hit row by splitting the remaining row
     * height between the line spacing and popup padding. */
    lv_obj_set_style_text_line_space(list, line_space,
                                     LV_PART_SELECTED | LV_STATE_CHECKED);
}
static void proxy_dropdown_event(lv_event_t *e)
{
    proxy_style_dropdown_popup(lv_event_get_target(e));
}
static void proxy_switch_style(void)
{
    if(!proxy.toggle) return;
    lv_obj_set_style_radius(proxy.toggle,18,0);
    lv_obj_set_style_border_width(proxy.toggle,1,0);
    lv_obj_set_style_pad_all(proxy.toggle,3,0);
    lv_obj_set_style_bg_opa(proxy.toggle,LV_OPA_COVER,0);
    lv_obj_set_style_bg_color(proxy.toggle,proxy.enabled ? ui_theme_map_color(UI_THEME_HA_ACCENT,0) : ui_theme_map_color(UI_THEME_HA_BG,0),0);
    lv_obj_set_style_border_color(proxy.toggle,proxy.enabled ? ui_theme_map_color(UI_THEME_HA_ACCENT,1) : ui_theme_map_color(UI_THEME_HA_EDGE,1),0);
    lv_obj_t *label=lv_obj_get_child(proxy.toggle,0);
    if(label) lv_obj_set_style_text_color(label,proxy.enabled ? ui_theme_map_color(UI_THEME_HA_BG,0) : ui_theme_map_color(UI_THEME_HA_MUTED,1),0);
    if(proxy.enabled) lv_obj_add_state(proxy.toggle,LV_STATE_CHECKED);
    else lv_obj_clear_state(proxy.toggle,LV_STATE_CHECKED);
}
static void proxy_card_style(lv_obj_t *obj)
{
    lv_obj_set_style_bg_color(obj,ui_theme_map_color(UI_THEME_HA_SURFACE,0),0);
    lv_obj_set_style_bg_opa(obj,LV_OPA_COVER,0);
    lv_obj_set_style_border_color(obj,ui_theme_map_color(UI_THEME_HA_EDGE,1),0);
    lv_obj_set_style_border_width(obj,1,0);
    lv_obj_set_style_radius(obj,14,0);
}
static void proxy_set_text(lv_obj_t *obj,const char *value)
{
    if(obj) lv_textarea_set_text(obj,value?value:"");
}
static void proxy_load_fields(void)
{
    proxy_set_text(proxy.address,proxy.address_value); proxy_set_text(proxy.port,proxy.port_value);
    proxy_set_text(proxy.username,proxy.username_value); proxy_set_text(proxy.password,proxy.password_value);
    if(proxy.protocol) lv_dropdown_set_selected(proxy.protocol,strcmp(proxy.protocol_value,"HTTPS")==0?1:strcmp(proxy.protocol_value,"SOCKS5")==0?2:0);
}
static void proxy_read_fields(void)
{
    if(proxy.address) snprintf(proxy.address_value,sizeof(proxy.address_value),"%s",lv_textarea_get_text(proxy.address));
    if(proxy.port) snprintf(proxy.port_value,sizeof(proxy.port_value),"%s",lv_textarea_get_text(proxy.port));
    if(proxy.username) snprintf(proxy.username_value,sizeof(proxy.username_value),"%s",lv_textarea_get_text(proxy.username));
    if(proxy.password) snprintf(proxy.password_value,sizeof(proxy.password_value),"%s",lv_textarea_get_text(proxy.password));
    if(proxy.protocol) { uint16_t n=lv_dropdown_get_selected(proxy.protocol); snprintf(proxy.protocol_value,sizeof(proxy.protocol_value),"%s",n==1?"HTTPS":n==2?"SOCKS5":"HTTP"); }
}
static bool proxy_valid(void)
{
    char *end=NULL; long p=strtol(proxy.port_value,&end,10);
    if(!proxy.address_value[0] || !end || *end || p<1 || p>65535) return false;
    if((proxy.username_value[0] != '\0') != (proxy.password_value[0] != '\0')) return false;
    return true;
}

int ui_network_proxy_status_enabled(void)
{
    char enabled[8], valid[8];

    ui_prefs_get(PROXY_PREF_ENABLED, enabled, sizeof(enabled), "0");
    ui_prefs_get(PROXY_PREF_VALID, valid, sizeof(valid), "0");
    return atoi(enabled) != 0 && atoi(valid) != 0;
}
static void proxy_refresh(void)
{
    if(proxy.enabled) { lv_obj_clear_flag(proxy.details,LV_OBJ_FLAG_HIDDEN); lv_obj_clear_flag(proxy.chart,LV_OBJ_FLAG_HIDDEN); }
    else { lv_obj_add_flag(proxy.details,LV_OBJ_FLAG_HIDDEN); lv_obj_add_flag(proxy.chart,LV_OBJ_FLAG_HIDDEN); }
    if(proxy.toggle) lv_label_set_text(lv_obj_get_child(proxy.toggle,0),ui_tr(proxy.enabled?"ON":"OFF"));
    if(proxy.status) { if(!proxy.enabled) proxy_set_status(ui_tr("Direct connection · proxy disabled"),UI_THEME_HA_MUTED); else if(proxy.saved && !proxy.dirty) proxy_set_status(ui_tr("Applied · all launcher traffic"),UI_THEME_HA_ACCENT); else proxy_set_status(ui_tr("Ready · local simulation"),UI_THEME_HA_MUTED); }
    proxy_switch_style();
    proxy_mark_update();
}
static void proxy_text_event(lv_event_t *e)
{
    lv_obj_t *obj=lv_event_get_target(e); if(!proxy.keyboard||!obj) return;
    proxy.physical_keyboard = ui_hardware_tca8418_detected() != 0;
    lv_keyboard_set_textarea(proxy.keyboard,obj);
    if(proxy.physical_keyboard) lv_obj_add_flag(proxy.keyboard,LV_OBJ_FLAG_HIDDEN);
    else lv_obj_clear_flag(proxy.keyboard,LV_OBJ_FLAG_HIDDEN);
    proxy.dirty=true;
    proxy_set_status(ui_tr("Unsaved draft"),0xF1C778);
}
static void proxy_keyboard_event(lv_event_t *e)
{
    lv_event_code_t code=lv_event_get_code(e);
    if(code==LV_EVENT_READY || code==LV_EVENT_CANCEL) lv_obj_add_flag(proxy.keyboard,LV_OBJ_FLAG_HIDDEN);
}

static const float proxy_down_history[60]={0.42f,0.55f,0.48f,0.62f,0.71f,0.58f,0.66f,0.74f,0.69f,0.81f,0.77f,0.92f,1.05f,0.88f,0.73f,0.68f,0.82f,1.10f,1.34f,1.02f,0.94f,1.26f,2.10f,3.70f,2.85f,1.90f,1.46f,1.21f,1.08f,0.96f,0.82f,0.74f,0.69f,0.63f,0.71f,0.88f,1.12f,1.26f,1.18f,1.04f,0.91f,0.84f,0.78f,0.73f,0.81f,0.96f,1.14f,1.02f,0.89f,0.77f,0.68f,0.61f,0.56f,0.64f,0.76f,0.92f,1.08f,0.97f,0.79f,0.66f};
static const float proxy_up_history[60]={0.24f,0.31f,0.28f,0.36f,0.42f,0.39f,0.33f,0.29f,0.35f,0.44f,0.52f,0.47f,0.41f,0.38f,0.45f,0.57f,0.64f,0.59f,0.51f,0.46f,0.55f,0.68f,0.73f,0.61f,0.49f,0.43f,0.39f,0.46f,0.58f,0.82f,1.18f,0.91f,0.66f,0.53f,0.47f,0.41f,0.37f,0.34f,0.39f,0.48f,0.56f,0.63f,0.58f,0.49f,0.43f,0.37f,0.32f,0.29f,0.35f,0.46f,0.54f,0.49f,0.42f,0.38f,0.44f,0.57f,0.69f,0.62f,0.51f,0.40f};
static float proxy_sample_down(unsigned i){ float wobble=((float)((i*17u)%23u)-11.0f)*0.006f; float slow=(float)((i*7u)%97u)/97.0f; return proxy_down_history[i%60]+wobble+slow*0.12f; }
static float proxy_sample_up(unsigned i){ float wobble=((float)((i*29u)%19u)-9.0f)*0.005f; float slow=(float)((i*11u)%89u)/89.0f; return proxy_up_history[i%60]+wobble+slow*0.09f; }
static void proxy_seed_samples(void)
{
    proxy.sample_count = 60; proxy.down_peak = proxy.up_peak = 0;
    for(unsigned i=0;i<60;++i) { proxy.down_samples[i]=proxy_sample_down(i); proxy.up_samples[i]=proxy_sample_up(i); if(proxy.down_samples[i]>proxy.down_peak) proxy.down_peak=proxy.down_samples[i]; if(proxy.up_samples[i]>proxy.up_peak) proxy.up_peak=proxy.up_samples[i]; }
}
static void proxy_append_sample(void)
{
    for(unsigned i=1;i<60;++i) { proxy.down_samples[i-1]=proxy.down_samples[i]; proxy.up_samples[i-1]=proxy.up_samples[i]; }
    unsigned phase = proxy.tick; proxy.down_samples[59]=proxy_sample_down(phase); proxy.up_samples[59]=proxy_sample_up(phase);
    proxy.down_peak=proxy.up_peak=0;
    for(unsigned i=0;i<60;++i) { if(proxy.down_samples[i]>proxy.down_peak) proxy.down_peak=proxy.down_samples[i]; if(proxy.up_samples[i]>proxy.up_peak) proxy.up_peak=proxy.up_samples[i]; }
}
static void proxy_chart_draw(lv_event_t *e)
{
    lv_obj_t *obj=lv_event_get_target(e); lv_layer_t *layer=lv_event_get_layer(e); lv_area_t a; lv_obj_get_coords(obj,&a);
    lv_draw_line_dsc_t line; lv_draw_line_dsc_init(&line); line.round_start=line.round_end=1;
    int w=lv_area_get_width(&a), h=lv_area_get_height(&a);
    int left=46, right=18, top=64, bottom=96;
    int plot_w=w-left-right, plot_h=h-top-bottom; if(plot_w<20) plot_w=20; if(plot_h<20) plot_h=20;
    line.color=ui_theme_map_color(UI_THEME_HA_EDGE,2); line.width=1; line.dash_width=0; line.dash_gap=0;
    for(int g=0;g<=4;++g) { int gy=a.y1+top+(plot_h*g)/4; lv_point_precise_t p1={a.x1+left,gy},p2={a.x2-right,gy}; line.p1=p1;line.p2=p2;lv_draw_line(layer,&line); }
    for(int g=0;g<=3;++g) { int gx=a.x1+left+(plot_w*g)/3; lv_point_precise_t p1={gx,a.y1+top},p2={gx,a.y1+top+plot_h}; line.p1=p1;line.p2=p2;lv_draw_line(layer,&line); }
    line.width=3; line.color=ui_theme_map_color(UI_THEME_HA_ACCENT,1);
    int prevx=a.x1+left, prevy=a.y1+top+plot_h-(int)(proxy.down_samples[0]/14.0f*plot_h);
    for(unsigned i=1;i<60;++i) { int x=a.x1+left+(plot_w*(int)i)/59, y=a.y1+top+plot_h-(int)(proxy.down_samples[i]/14.0f*plot_h); lv_point_precise_t p1={prevx,prevy},p2={x,y}; line.p1=p1;line.p2=p2;lv_draw_line(layer,&line);prevx=x;prevy=y; }
    line.color=ui_theme_map_color(UI_THEME_HA_ACCENT,1); line.dash_width=8; line.dash_gap=6; prevx=a.x1+left; prevy=a.y1+top+plot_h-(int)(proxy.up_samples[0]/14.0f*plot_h);
    for(unsigned i=1;i<60;++i) { int x=a.x1+left+(plot_w*(int)i)/59, y=a.y1+top+plot_h-(int)(proxy.up_samples[i]/14.0f*plot_h); lv_point_precise_t p1={prevx,prevy},p2={x,y}; line.p1=p1;line.p2=p2;lv_draw_line(layer,&line);prevx=x;prevy=y; }
}
static void proxy_update_metrics(void)
{
    float down=proxy.down_samples[59], up=proxy.up_samples[59];
    if(proxy.down_rate) { char b[64]; snprintf(b,sizeof(b),ui_tr("Download %.1f Mb/s  · solid"),down); lv_label_set_text(proxy.down_rate,b); }
    if(proxy.up_rate) { char b[64]; snprintf(b,sizeof(b),ui_tr("Upload %.1f Mb/s  · dashed"),up); lv_label_set_text(proxy.up_rate,b); }
    if(proxy.peak_rate) { char b[96]; snprintf(b,sizeof(b),ui_tr("Peak D %.1f / U %.1f Mb/s"),proxy.down_peak,proxy.up_peak); lv_label_set_text(proxy.peak_rate,b); }
}
static void proxy_tick(lv_timer_t *t) { (void)t; ++proxy.tick; proxy_append_sample(); if(proxy.chart) lv_obj_invalidate(proxy.chart); proxy_update_metrics(); }
static void proxy_action(lv_event_t *e)
{
    int action=(int)(intptr_t)lv_event_get_user_data(e);
    if(proxy.keyboard) lv_obj_add_flag(proxy.keyboard,LV_OBJ_FLAG_HIDDEN);
    if(action==1) {
        proxy.enabled=!proxy.enabled;
        proxy.dirty=false;
        persisted_enabled=proxy.enabled;
        if(proxy_save_persisted() != 0) {
            proxy_set_status(ui_tr("Secure settings unavailable"),0xFF8391);
        }
        proxy_set_status(proxy.enabled?ui_tr("Unsaved configuration"):"",0xAAB6C4);
        proxy_refresh();
        return;
    }
    if(action==2) {
        proxy_read_fields();
        if(!proxy_valid()) {
            proxy_set_status(ui_tr("Check address, port and username/password"),0xFF8391);
            return;
        }
        proxy.saved=true;
        proxy.dirty=false;
        persisted_valid=true;
        persisted_enabled=proxy.enabled;
        snprintf(persisted_protocol,sizeof(persisted_protocol),"%s",proxy.protocol_value);
        snprintf(persisted_address,sizeof(persisted_address),"%s",proxy.address_value);
        snprintf(persisted_port,sizeof(persisted_port),"%s",proxy.port_value);
        snprintf(persisted_username,sizeof(persisted_username),"%s",proxy.username_value);
        snprintf(persisted_password,sizeof(persisted_password),"%s",proxy.password_value);
        snprintf(proxy.saved_protocol,sizeof(proxy.saved_protocol),"%s",proxy.protocol_value);
        snprintf(proxy.saved_address,sizeof(proxy.saved_address),"%s",proxy.address_value);
        snprintf(proxy.saved_port,sizeof(proxy.saved_port),"%s",proxy.port_value);
        snprintf(proxy.saved_username,sizeof(proxy.saved_username),"%s",proxy.username_value);
        snprintf(proxy.saved_password,sizeof(proxy.saved_password),"%s",proxy.password_value);
        if(proxy_save_persisted() != 0) {
            proxy_set_status(ui_tr("Secure settings unavailable"),0xFF8391);
            return;
        }
        proxy_set_status(ui_tr("Simulated proxy applied · all device traffic"),0x86E9BA);
        proxy_mark_update();
        return;
    }
    if(action==3) { proxy_read_fields(); proxy_set_status(proxy_valid()?ui_tr("Connection test succeeded locally"):ui_tr("Connection test timed out locally"),proxy_valid()?0x86E9BA:0xFF8391); return; }
    if(action==4) { snprintf(proxy.protocol_value,sizeof(proxy.protocol_value),"HTTP");snprintf(proxy.address_value,sizeof(proxy.address_value),"proxy.example");snprintf(proxy.port_value,sizeof(proxy.port_value),"8080");proxy.username_value[0]=proxy.password_value[0]=0;proxy_load_fields();proxy.dirty=true;proxy_set_status(ui_tr("Defaults restored · unsaved"),0xF1C778); return; }
}
static void proxy_edge(lv_event_t *e)
{
    lv_indev_t *indev=lv_indev_active(); if(!indev) return; lv_point_t p;lv_indev_get_point(indev,&p);lv_event_code_t code=lv_event_get_code(e);
    if(code==LV_EVENT_PRESSED){proxy.edge_cancel_click=false;proxy.edge_tracking=(p.x<=56||p.x>=ui_screen_width()-56);proxy.edge_start_x=p.x;proxy.edge_start_y=p.y;}
    else if((code==LV_EVENT_RELEASED||code==LV_EVENT_PRESS_LOST)&&proxy.edge_tracking){int dx=p.x-proxy.edge_start_x,dy=p.y-proxy.edge_start_y;if(abs(dx)>96&&abs(dx)>abs(dy)*12/10){proxy.edge_cancel_click=true;app_nav_back();}proxy.edge_tracking=false;}
}
void ui_network_proxy_cleanup(void){if(proxy.timer)lv_timer_delete(proxy.timer); if(proxy.proxy_mark) lv_obj_delete(proxy.proxy_mark); proxy=(proxy_state_t){0};}
void ui_network_proxy_create(lv_obj_t *parent)
{
    int width=ui_screen_width(), height=ui_screen_height(), top=ui_status_bar_height();
    bool land=width>height;
    int x=ui_page_panel_x(), w=ui_page_panel_width();
    int content_h=height-top, margin=land?18:12, gap=18;
    /* Landscape deliberately gives the settings rail and traffic chart equal
     * weight.  A short landscape viewport scrolls vertically while retaining
     * the two columns, so every form action remains reachable on phones. */
    int rail_w=land?(w-gap)/2:w;
    int graph_w=land?w-rail_w-gap:w;
    int graph_x=land?x+rail_w+gap:x;
    int short_land=land && content_h < 500;
    int compact_land=land && (w-gap)/2 < 300;
    int graph_y=margin, graph_h=land?(short_land?320:content_h-margin*2):440;
    int rail_y=land?margin:graph_y+graph_h+gap;
    int rail_h=land?(short_land?(compact_land?540:470):content_h-margin*2):660;

    proxy=(proxy_state_t){0};
    proxy.root=parent;
    proxy_load_persisted();
    proxy.enabled=persisted_enabled;
    snprintf(proxy.protocol_value,sizeof(proxy.protocol_value),"%s",persisted_valid?persisted_protocol:"HTTPS");
    snprintf(proxy.address_value,sizeof(proxy.address_value),"%s",persisted_valid?persisted_address:"proxy.example");
    snprintf(proxy.port_value,sizeof(proxy.port_value),"%s",persisted_valid?persisted_port:"8080");
    snprintf(proxy.username_value,sizeof(proxy.username_value),"%s",persisted_valid?persisted_username:"");
    snprintf(proxy.password_value,sizeof(proxy.password_value),"%s",persisted_valid?persisted_password:"");
    proxy.saved=persisted_valid;
    proxy.physical_keyboard=ui_hardware_tca8418_detected() != 0;

    proxy.root=lv_obj_create(parent);
    lv_obj_remove_style_all(proxy.root);
    lv_obj_set_pos(proxy.root,0,top);
    lv_obj_set_size(proxy.root,width,content_h);
    lv_obj_set_scroll_dir(proxy.root,land && !short_land?LV_DIR_NONE:LV_DIR_VER);
    lv_obj_set_scrollbar_mode(proxy.root, LV_SCROLLBAR_MODE_OFF);
    lv_obj_add_flag(proxy.root,LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(proxy.root,proxy_edge,LV_EVENT_PRESSED,NULL);
    lv_obj_add_event_cb(proxy.root,proxy_edge,LV_EVENT_RELEASED,NULL);
    lv_obj_add_event_cb(proxy.root,proxy_edge,LV_EVENT_PRESS_LOST,NULL);
    proxy_bubble(proxy.root);

    /* The graph is created first so portrait layouts read as graph then rail. */
    proxy.chart=lv_obj_create(proxy.root);
    lv_obj_remove_style_all(proxy.chart); proxy_card_style(proxy.chart);
    lv_obj_set_pos(proxy.chart,graph_x,graph_y); lv_obj_set_size(proxy.chart,graph_w,graph_h);
    lv_obj_add_event_cb(proxy.chart,proxy_chart_draw,LV_EVENT_DRAW_MAIN,NULL); proxy_bubble(proxy.chart);
    lv_obj_t *chart_title=proxy_label(proxy.chart,ui_tr("Traffic history"),18,UI_THEME_HA_INK);
    lv_obj_set_pos(chart_title,16,12);
    lv_obj_t *chart_subtitle=proxy_label(proxy.chart,ui_tr("60-second rolling window · demo samples"),13,UI_THEME_HA_MUTED);
    lv_obj_set_pos(chart_subtitle,16,36);
    int plot_top=64, plot_bottom=96, plot_h=graph_h-plot_top-plot_bottom;
    if(plot_h<100) plot_h=100;
    for(int i=0;i<5;++i) {
        char tick[16]; snprintf(tick,sizeof(tick),"%d",14-(14*i/4));
        proxy.ylabels[i]=proxy_label(proxy.chart,tick,12,UI_THEME_HA_MUTED);
        lv_obj_set_pos(proxy.ylabels[i],8,plot_top+(plot_h*i)/4-7);
    }
    const char *times[]={"−60 s","−40 s","−20 s",ui_tr("now")};
    for(int i=0;i<4;++i) {
        proxy.xlabels[i]=proxy_label(proxy.chart,times[i],12,UI_THEME_HA_MUTED);
        lv_obj_set_pos(proxy.xlabels[i],46+(graph_w-64)*i/3-(i==3?24:0),graph_h-82);
    }
    proxy.down_rate=proxy_label(proxy.chart,ui_tr("Download 0.0 Mb/s  · solid"),14,UI_THEME_HA_ACCENT);
    lv_obj_set_pos(proxy.down_rate,16,graph_h-56);
    proxy.up_rate=proxy_label(proxy.chart,ui_tr("Upload 0.0 Mb/s  · dashed"),14,UI_THEME_HA_ACCENT);
    lv_obj_set_pos(proxy.up_rate,16,graph_h-30);
    proxy.peak_rate=proxy_label(proxy.chart,ui_tr("Peak D 0.0 / U 0.0 Mb/s"),13,UI_THEME_HA_MUTED);
    lv_obj_set_pos(proxy.peak_rate,graph_w-220,graph_h-30);

    /* A single connection rail contains state, fields and local actions. */
    proxy.summary=lv_obj_create(proxy.root);
    lv_obj_remove_style_all(proxy.summary); proxy_card_style(proxy.summary);
    lv_obj_set_pos(proxy.summary,x,rail_y); lv_obj_set_size(proxy.summary,rail_w,rail_h); proxy_bubble(proxy.summary);
    lv_obj_t *eyebrow=proxy_label(proxy.summary,ui_tr("Connection scope"),12,UI_THEME_HA_MUTED);
    lv_obj_set_pos(eyebrow,18,14);
    lv_obj_t *title=proxy_label(proxy.summary,ui_tr("Network proxy"),20,UI_THEME_HA_INK);
    lv_obj_set_pos(title,18,34);
    lv_obj_t *scope=proxy_label(proxy.summary,ui_tr("All launcher traffic · local simulation"),13,UI_THEME_HA_MUTED);
    lv_obj_set_pos(scope,18,62);
    proxy.toggle=ui_command_button(proxy.summary,rail_w-96,16,78,ui_tr("ON"),UI_THEME_HA_INK);
    lv_obj_set_size(proxy.toggle,78,44);
    lv_obj_add_flag(proxy.toggle,LV_OBJ_FLAG_CHECKABLE);
    lv_obj_add_event_cb(proxy.toggle,proxy_action,LV_EVENT_CLICKED,(void *)(intptr_t)1); proxy_bubble(proxy.toggle);

    int inner_w=rail_w-24;
    proxy.details=lv_obj_create(proxy.summary);
    lv_obj_remove_style_all(proxy.details);
    lv_obj_set_pos(proxy.details,12,92); lv_obj_set_size(proxy.details,inner_w,rail_h-132);
    proxy_bubble(proxy.details);
    proxy_label(proxy.details,ui_tr("Connection settings"),16,UI_THEME_HA_INK);
    lv_obj_t *proto_label=proxy_label(proxy.details,ui_tr("Protocol"),12,UI_THEME_HA_MUTED);
    lv_obj_t *port_label=proxy_label(proxy.details,ui_tr("Port"),12,UI_THEME_HA_MUTED);
    lv_obj_t *address_label=proxy_label(proxy.details,ui_tr("Proxy address"),12,UI_THEME_HA_MUTED);
    lv_obj_t *user_label=proxy_label(proxy.details,ui_tr("Username"),12,UI_THEME_HA_MUTED);
    lv_obj_t *pass_label=proxy_label(proxy.details,ui_tr("Password"),12,UI_THEME_HA_MUTED);
    (void)proto_label; (void)port_label; (void)address_label; (void)user_label; (void)pass_label;
    int colw=(inner_w-12)/2;
    if(land) {
        lv_obj_set_pos(proto_label,0,20); lv_obj_set_pos(port_label,colw+12,20);
        lv_obj_set_pos(address_label,0,88); lv_obj_set_pos(user_label,0,156); lv_obj_set_pos(pass_label,colw+12,156);
    } else {
        lv_obj_set_pos(proto_label,0,20); lv_obj_set_pos(address_label,0,88); lv_obj_set_pos(port_label,0,156);
        lv_obj_set_pos(user_label,0,224); lv_obj_set_pos(pass_label,0,292);
    }
    proxy.protocol=lv_dropdown_create(proxy.details);
    lv_dropdown_set_options(proxy.protocol,"HTTP\nHTTPS\nSOCKS5"); proxy_field_style(proxy.protocol,true);
    lv_obj_set_pos(proxy.protocol,0,land?44:44); lv_obj_set_size(proxy.protocol,land?colw:inner_w,44); proxy_bubble(proxy.protocol);
    lv_obj_add_event_cb(proxy.protocol,proxy_dropdown_event,LV_EVENT_CLICKED,NULL);
    lv_obj_add_event_cb(proxy.protocol,proxy_dropdown_event,LV_EVENT_READY,NULL);
    lv_obj_add_event_cb(proxy.protocol,proxy_dropdown_event,LV_EVENT_VALUE_CHANGED,NULL);
    proxy.address=lv_textarea_create(proxy.details); proxy.port=lv_textarea_create(proxy.details);
    proxy.username=lv_textarea_create(proxy.details); proxy.password=lv_textarea_create(proxy.details);
    lv_obj_t *fields[]={proxy.address,proxy.port,proxy.username,proxy.password};
    const char *ph[]={ui_tr("Proxy address"),ui_tr("Port 1-65535"),ui_tr("Optional username"),ui_tr("Password (masked)")};
    int fx[]={0,land?colw+12:0,0,land?colw+12:0};
    int fy[]={land?112:112,land?44:180,land?180:248,land?180:316};
    int fw[]={land?inner_w:inner_w,land?colw:inner_w,land?colw:inner_w,land?colw:inner_w};
    for(int i=0;i<4;++i) {
        lv_textarea_set_one_line(fields[i],true); lv_textarea_set_placeholder_text(fields[i],ph[i]);
        lv_obj_set_pos(fields[i],fx[i],fy[i]); lv_obj_set_size(fields[i],fw[i],44);
        lv_obj_add_event_cb(fields[i],proxy_text_event,LV_EVENT_CLICKED,NULL);
        lv_obj_add_event_cb(fields[i],proxy_text_event,LV_EVENT_FOCUSED,NULL);
        if(i==3) lv_textarea_set_password_mode(fields[i],true);
        proxy_field_style(fields[i],false); proxy_bubble(fields[i]);
    }
    proxy_load_fields();
    proxy_style_dropdown_popup(proxy.protocol);
    int by=land?238:382;
    int bw=land ? (compact_land ? (inner_w-12)/2 : (inner_w-24)/3) : (inner_w-12)/2;
    proxy.test=ui_command_button(proxy.details,0,by,bw,ui_tr("Test"),UI_THEME_HA_INK);
    proxy.apply=ui_command_button(proxy.details,land?bw+12:bw+12,by,bw,land?ui_tr("Save"):ui_tr("Save configuration"),UI_THEME_HA_ACCENT);
    proxy.reset=ui_command_button(proxy.details,land?(compact_land?0:2*(bw+12)):0,
                                  land?(compact_land?by+68:by):by+68,bw,
                                  ui_tr("Reset fields"),UI_THEME_HA_INK);
    lv_obj_set_size(proxy.test,bw,54); lv_obj_set_size(proxy.apply,bw,54); lv_obj_set_size(proxy.reset,bw,54);
    lv_obj_add_event_cb(proxy.test,proxy_action,LV_EVENT_CLICKED,(void *)(intptr_t)3);
    lv_obj_add_event_cb(proxy.apply,proxy_action,LV_EVENT_CLICKED,(void *)(intptr_t)2);
    lv_obj_add_event_cb(proxy.reset,proxy_action,LV_EVENT_CLICKED,(void *)(intptr_t)4);
    proxy_bubble(proxy.test); proxy_bubble(proxy.apply); proxy_bubble(proxy.reset);
    proxy.status=proxy_label(proxy.summary,ui_tr("Ready · local simulation"),14,UI_THEME_HA_MUTED);
    lv_obj_set_pos(proxy.status,18,rail_h-30);

    proxy.keyboard=lv_keyboard_create(proxy.root);
    lv_obj_set_size(proxy.keyboard,w,land?150:220); lv_obj_align(proxy.keyboard,LV_ALIGN_BOTTOM_MID,0,0);
    lv_obj_add_flag(proxy.keyboard,LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_event_cb(proxy.keyboard,proxy_keyboard_event,LV_EVENT_READY,NULL);
    lv_obj_add_event_cb(proxy.keyboard,proxy_keyboard_event,LV_EVENT_CANCEL,NULL); proxy_bubble(proxy.keyboard);
    proxy_seed_samples(); proxy_update_metrics(); proxy_refresh(); proxy.timer=lv_timer_create(proxy_tick,1000,NULL);
}

EMSCRIPTEN_KEEPALIVE int network_proxy_observe(int field,int index){
    if(field==0) return proxy.enabled ? 1 : 0;
    if(field==1) return proxy.saved ? 1 : 0;
    if(field==2) return proxy.dirty ? 1 : 0;
    if(field==3) return proxy_valid() ? 1 : 0;
    if(field==4) return (int)proxy.tick;
    if(field==5) return 0;
    if(field==6 && index>=0 && index<60)
        return (int)lroundf(proxy.down_samples[index]*100.0f);
    if(field==7 && index>=0 && index<60)
        return (int)lroundf(proxy.up_samples[index]*100.0f);
    if(field==8) return (int)lroundf(proxy.down_peak*100.0f);
    if(field==9) return (int)lroundf(proxy.up_peak*100.0f);
    return -1;
}
