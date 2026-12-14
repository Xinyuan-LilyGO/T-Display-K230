#ifndef UI_SHADE_SKINS_H
#define UI_SHADE_SKINS_H
#include <lvgl/lvgl.h>
/* Four themed shades; native decorations never own input or model state. */
enum { UI_SHADE_CARD, UI_SHADE_BUTTON, UI_SHADE_TOGGLE, UI_SHADE_SLIDER_PANEL };
int ui_shade_skin_active(void);
int ui_shade_skin_featured(void);
uint32_t ui_shade_skin_ink(int muted);
uint32_t ui_shade_skin_accent(int active);
lv_obj_t *ui_shade_skin_art(lv_obj_t *sheet, int controls);
void ui_shade_skin_sheet(lv_obj_t *sheet, int controls);
void ui_shade_skin_surface(lv_obj_t *obj, int role);
void ui_shade_skin_text(lv_obj_t *obj, uint32_t color);
void ui_shade_skin_capsule(lv_event_t *event, int brightness, int percent);
#endif
