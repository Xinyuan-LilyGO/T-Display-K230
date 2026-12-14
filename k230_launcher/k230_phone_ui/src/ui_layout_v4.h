#ifndef UI_LAYOUT_V4_H
#define UI_LAYOUT_V4_H
#include "ui_common.h"
#include "ui_i18n.h"
/* Native settings cards share the existing theme, fonts and page lifecycle. */
static inline lv_obj_t *v4_body(lv_obj_t *scr)
{
    lv_obj_t *body = ui_page_body(scr, 144);
    lv_obj_set_scrollbar_mode(body, LV_SCROLLBAR_MODE_OFF);
    lv_obj_set_style_pad_bottom(body, 20, 0);
    lv_obj_set_style_bg_opa(body, LV_OPA_TRANSP, 0);
    lv_obj_update_layout(body);
    return body;
}
static inline int v4_width(void) { return ui_screen_width() - 48; }
static inline int v4_height(void) { return ui_body_height(144) - 28; }
static inline int v4_left_width(int percent)
{ return ui_is_landscape() ? (v4_width() - 16) * percent / 100 : v4_width(); }
static inline lv_obj_t *v4_card(lv_obj_t *body, int x, int y, int w, int h, const char *title)
{
    lv_obj_t *card = ui_panel(body, x, y, w, h);
    lv_obj_set_style_pad_all(card, 20, 0);
    lv_obj_add_flag(card, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_scroll_dir(card, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(card, LV_SCROLLBAR_MODE_OFF);
    lv_obj_set_style_pad_bottom(card, 20, 0);
    if(title) ui_label(card, title, &lv_font_montserrat_22, 0xF2F5F8);
    lv_obj_update_layout(card);
    return card;
}
static inline void v4_pair(lv_obj_t *body, int percent, int portrait_first_h,
                          lv_obj_t **first, lv_obj_t **second)
{
    int left = v4_left_width(percent);
    *first = v4_card(body, 24, 8, left, ui_is_landscape() ? v4_height() : portrait_first_h, NULL);
    *second = v4_card(body, ui_is_landscape() ? 40 + left : 24,
                     ui_is_landscape() ? 8 : portrait_first_h + 24,
                     ui_is_landscape() ? v4_width() - left - 16 : left,
                     ui_is_landscape() ? v4_height() : 540, NULL);
}
static inline lv_obj_t *v4_text(lv_obj_t *parent, const char *text, int y, const lv_font_t *font, uint32_t color)
{
    lv_obj_t *obj = ui_label(parent, text, font, color);
    lv_obj_set_pos(obj, 0, y);
    lv_obj_set_width(obj, lv_obj_get_width(parent) - 42);
    lv_label_set_long_mode(obj, LV_LABEL_LONG_WRAP);
    return obj;
}
/* Full values occupy a separate line so long build strings remain readable. */
static inline lv_obj_t *v4_value(lv_obj_t *parent, int y, const char *key, const char *value)
{
    v4_text(parent, key, y, &lv_font_montserrat_16, 0x9AA4AF);
    return v4_text(parent, value, y + 24, &lv_font_montserrat_20, 0xF2F5F8);
}
static inline void v4_slider(lv_obj_t *slider, int width)
{
    lv_obj_set_size(slider, width, 40);
    lv_obj_set_style_bg_color(slider, lv_color_hex(0x25303A), LV_PART_MAIN);
    lv_obj_set_style_bg_color(slider, lv_color_hex(0x25C281), LV_PART_INDICATOR);
    lv_obj_set_style_bg_color(slider, lv_color_hex(0xF2F5F8), LV_PART_KNOB);
    lv_obj_set_style_pad_all(slider, 0, LV_PART_KNOB);
    lv_obj_set_style_transform_width(slider, 0, LV_PART_KNOB);
    lv_obj_set_style_transform_height(slider, 0, LV_PART_KNOB);
    lv_obj_set_style_width(slider, 30, LV_PART_KNOB);
    lv_obj_set_style_height(slider, 30, LV_PART_KNOB);
}
#endif
