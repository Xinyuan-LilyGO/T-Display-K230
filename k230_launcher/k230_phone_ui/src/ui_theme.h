#ifndef UI_THEME_H
#define UI_THEME_H
#include <lvgl/lvgl.h>
#ifdef __cplusplus
extern "C" {
#endif
#define UI_THEME_COUNT 5
void ui_theme_init(void);
int ui_theme_index(const char *id);
const char *ui_theme_id(int index);
const char *ui_theme_name(int index);
int ui_theme_current(void);
/* Call from the LVGL thread. Returns 0 when the theme was applied; the
 * caller is responsible for persisting the theme id afterwards. */
int ui_theme_apply(int index);
/* Map a canonical launcher color to the current theme. Unknown colors are
 * passed through unchanged. */
lv_color_t ui_theme_color(uint32_t canonical);
/* Same mapping for an arbitrary theme index (used by previews/pickers). */
lv_color_t ui_theme_color_for_index(int theme_index, uint32_t canonical);
/* Full current-theme mapping (exact table plus luminance heuristic).
 * property: 0 = surface, 1 = text, 2 = border/outline. For shared styles
 * that cannot be tracked per object. */
lv_color_t ui_theme_map_color(uint32_t canonical, int property);
/* Global-shared-style hook: invoked after every theme apply so files that
 * color objects through lv_style_t (instead of lv_obj_set_style_*) can
 * refresh their shared styles. */
void ui_theme_set_global_style_hook(void (*hook)(int theme_index));
void ui_theme_set_bg(lv_obj_t *, lv_color_t, lv_style_selector_t);
/* Set a background color that must stay as-is in every theme (semantic
 * overlays such as dimming scrims). */
void ui_theme_set_bg_fixed(lv_obj_t *, lv_color_t, lv_style_selector_t);
void ui_theme_set_text(lv_obj_t *, lv_color_t, lv_style_selector_t);
void ui_theme_set_border(lv_obj_t *, lv_color_t, lv_style_selector_t);
void ui_theme_set_outline(lv_obj_t *, lv_color_t, lv_style_selector_t);
#ifdef __cplusplus
}
#endif
/* Track canonical UI colors as styles are written. Image/canvas pixels and
 * semantic colors are never transformed. Entries die with their LVGL object. */
#ifndef UI_THEME_IMPLEMENTATION
#define lv_obj_set_style_bg_color ui_theme_set_bg
#define lv_obj_set_style_text_color ui_theme_set_text
#define lv_obj_set_style_border_color ui_theme_set_border
#define lv_obj_set_style_outline_color ui_theme_set_outline
#endif
#endif
