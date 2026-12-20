#ifndef K230_PHONE_UI_NRF9151_MTP_UPGRADE_H
#define K230_PHONE_UI_NRF9151_MTP_UPGRADE_H

#include <lvgl/lvgl.h>

#ifdef __cplusplus
extern "C" {
#endif

void ui_nrf9151_mtp_upgrade_create(lv_obj_t *scr);
void ui_nrf9151_mtp_upgrade_cleanup(void);
int ui_nrf9151_mtp_upgrade_is_running(void);
int ui_nrf9151_mtp_upgrade_input_locked(void);

#ifdef __cplusplus
}
#endif

#endif
