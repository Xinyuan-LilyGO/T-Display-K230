#ifndef UI_THEME_H
#define UI_THEME_H
#include <lvgl/lvgl.h>
#ifdef __cplusplus
extern "C" {
#endif
#define UI_THEME_CHRISTMAS 5
#define UI_THEME_IPHONE_GLASS 6
#define UI_THEME_LIQUID_GLASS 7
#define UI_THEME_MARIO 8
#define UI_THEME_EVA 9
#define UI_THEME_MINECRAFT 10
#define UI_THEME_BUILTIN_COUNT 11
#define UI_THEME_CUSTOM 11
#define UI_THEME_COUNT 12
/* Home Assistant roles use the approved panel palette and tracked live updates. */
#define UI_THEME_HA_BG      0x0B1015
#define UI_THEME_HA_BAR     0x0C1116
#define UI_THEME_HA_BAR_INK 0xC1CDDA
#define UI_THEME_HA_SURFACE 0x151C23
#define UI_THEME_HA_EDGE    0x26313B
#define UI_THEME_HA_INK     0xF1F4F7
#define UI_THEME_HA_MUTED   0x99A3AE
#define UI_THEME_HA_ACCENT  0x26C180
#define UI_THEME_HA_ON      0x203C33
#define UI_THEME_HA_DANGER  0xEE4C59
void ui_theme_init(void);
int ui_theme_index(const char *id);
const char *ui_theme_id(int index);
const char *ui_theme_name(int index);
int ui_theme_current(void);
/* LVGL-thread-only synchronous rendering scope. No theme apply, style walk,
 * hook, or preference write. Nesting restores the caller's rendering scope. */
int ui_theme_render_begin(int index);
void ui_theme_render_end(int previous);
/* Register before theme draw callbacks; confines their palette to this object. */
void ui_theme_set_render_scope(lv_obj_t *obj, int index);
/* Independently load the custom palette used by rendering scopes. */
void ui_theme_render_load_custom(void);
/* Call from the LVGL thread. Returns 0 when the theme was applied; the
 * caller is responsible for persisting the theme id afterwards. */
int ui_theme_apply(int index);
int ui_theme_reload_custom(void);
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
void ui_theme_set_bg_opa(lv_obj_t *, lv_opa_t, lv_style_selector_t);
void ui_theme_set_text_opa(lv_obj_t *, lv_opa_t, lv_style_selector_t);
void ui_theme_set_text_font(lv_obj_t *, const lv_font_t *,
                            lv_style_selector_t);
int ui_theme_scrollbars_visible(void);
int ui_theme_status_icon_enabled(const char *id);
uint32_t ui_theme_semantic_color(int index);
int ui_theme_font_size_delta(void);
const char *ui_theme_font_path(const char *role);
int ui_theme_opacity_for_role(const char *role, int value);
void ui_theme_set_scrollbar_mode(lv_obj_t *, lv_scrollbar_mode_t);
void ui_theme_set_opacity_role(lv_obj_t *, const char *role);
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
#define lv_obj_set_style_bg_opa ui_theme_set_bg_opa
#define lv_obj_set_style_text_opa ui_theme_set_text_opa
#define lv_obj_set_style_text_font ui_theme_set_text_font
#define lv_obj_set_scrollbar_mode ui_theme_set_scrollbar_mode
#endif
#endif
