#ifndef UI_IPHONE_GLASS_H
#define UI_IPHONE_GLASS_H
#include <lvgl/lvgl.h>
/* Object-owned, reversible styles; safe to bind before a theme is selected. */
void ui_iphone_glass_wallpaper(lv_obj_t *obj);
void ui_iphone_glass_grid(lv_obj_t *obj);
void ui_iphone_glass_surface(lv_obj_t *obj, int icon);
void ui_iphone_glass_state(lv_obj_t *obj);
void ui_iphone_glass_font(lv_obj_t *obj, const lv_font_t *font);
void ui_iphone_glass_apply(void);
#endif
