#ifndef K230_PHONE_UI_WIFI_H
#define K230_PHONE_UI_WIFI_H

#include "ui_common.h"

#ifdef __cplusplus
extern "C" {
#endif

int ui_wifi_quick_set(int enabled);
int ui_wifi_quick_state(int *busy);
void ui_wifi_create(lv_obj_t *scr);
void ui_wifi_cleanup(void);
void ui_wifi_autoconnect_start(void);
#if K230_PAGE_SMOKE_TEST
void ui_wifi_test_action(int action);
#endif

#ifdef __cplusplus
}
#endif

#endif
