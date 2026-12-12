#ifndef K230_PHONE_UI_WEATHER_H
#define K230_PHONE_UI_WEATHER_H

#include "ui_common.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Weather requests are queued to a worker and never run on the LVGL thread. */
void ui_weather_init(void);
void ui_weather_poll(void);
void ui_weather_apply_theme(void);
void ui_weather_request(int force);
lv_obj_t *ui_weather_icon_create(lv_obj_t *parent, int width);
void ui_weather_bind_summary(lv_obj_t *icon, lv_obj_t *temperature, lv_obj_t *city);
void ui_weather_create(lv_obj_t *scr);
const char *ui_weather_city(void);

#ifdef __cplusplus
}
#endif

#endif
