#ifndef UI_SKIN_PICKER_H
#define UI_SKIN_PICKER_H
#include <lvgl/lvgl.h>
/* Picker owns only its draft and preview buffers. Parent deletion discards it.
 * The callback runs after a successful Done commit; caller closes its shade. */
lv_obj_t *ui_skin_picker_open(lv_obj_t *parent, int width, int height,
                               void (*committed)(void));
int ui_skin_picker_active(void);
int ui_skin_picker_draft(void);
void ui_skin_picker_close(void);
#endif
