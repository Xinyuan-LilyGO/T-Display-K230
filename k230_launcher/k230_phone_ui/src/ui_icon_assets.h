#ifndef K230_PHONE_UI_ICON_ASSETS_H
#define K230_PHONE_UI_ICON_ASSETS_H

#include <lvgl/lvgl.h>

#ifdef __cplusplus
extern "C" {
#endif

const lv_image_dsc_t *ui_icon_asset_for_name(const char *name);
const lv_image_dsc_t *ui_icon_asset_for_name_size(const char *name,
                                                  int size_px);
const lv_image_dsc_t *ui_icon_skin_asset(int theme_index);
const lv_image_dsc_t *ui_icon_skin_outline_asset(int theme_index);

#ifdef __cplusplus
}
#endif

#endif
