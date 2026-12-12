#ifndef UI_RETRO_THEME_H
#define UI_RETRO_THEME_H
#include <lvgl/lvgl.h>
/* Procedural reference-inspired art. All bindings are object-owned and
 * reversible during live theme changes; decorations never consume input. */
int ui_retro_theme_active(void);
void ui_retro_theme_state(lv_obj_t *obj);
void ui_retro_theme_apply(void);
void ui_retro_theme_wallpaper(lv_obj_t *obj);
void ui_retro_theme_status(lv_obj_t *obj);
void ui_retro_theme_dashboard(lv_obj_t *obj);
void ui_retro_theme_grid(lv_obj_t *obj);
void ui_retro_theme_icon(lv_obj_t *obj, int index, int settings);
uint32_t ui_retro_theme_ink(int index);
#endif
