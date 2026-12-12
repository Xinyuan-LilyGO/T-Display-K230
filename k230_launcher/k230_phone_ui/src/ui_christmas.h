#ifndef UI_CHRISTMAS_H
#define UI_CHRISTMAS_H
#include <lvgl/lvgl.h>
#ifdef __cplusplus
extern "C" {
#endif
/* Decorations use LVGL primitives, allocate no images, and do not intercept input.
 * They are drawn only while Christmas is active, including after live switching. */
void ui_christmas_state(lv_obj_t *obj);
void ui_christmas_apply(void);
void ui_christmas_font(lv_obj_t *obj, const lv_font_t *normal, const lv_font_t *holiday);
void ui_christmas_radius(lv_obj_t *obj, int normal, int holiday);
void ui_christmas_grid(lv_obj_t *obj);
void ui_christmas_status(lv_obj_t *obj);
void ui_christmas_dashboard(lv_obj_t *obj);
void ui_christmas_section(lv_obj_t *obj, int y);
void ui_christmas_icon(lv_obj_t *obj, int semantic_index, int settings);
uint32_t ui_christmas_ink(int semantic_index);
#ifdef __cplusplus
}
#endif
#endif
