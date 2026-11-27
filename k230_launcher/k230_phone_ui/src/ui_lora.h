#ifndef K230_PHONE_UI_LORA_H
#define K230_PHONE_UI_LORA_H

#include "ui_common.h"

#ifdef __cplusplus
extern "C" {
#endif

void ui_lora_create(lv_obj_t *scr);
void ui_lora_cleanup(void);
int ui_lora_startup_probe(void);
int ui_lora_startup_probe_async(void);
int ui_lora_hardware_available(void);
int ui_lora_lr2021_available(void);
void ui_lora_confirm_hardware_available(const char *source);
void ui_adsb_create(lv_obj_t *scr);
void ui_adsb_cleanup(void);
void ui_lora_flrc_create(lv_obj_t *scr);
void ui_lora_flrc_cleanup(void);
void ui_lorawan_create(lv_obj_t *scr);
void ui_lorawan_cleanup(void);
int ui_lorawan_handle_back(void);
void ui_rf_explorer_create(lv_obj_t *scr);
void ui_rf_explorer_cleanup(void);

#ifdef __cplusplus
}
#endif

#endif
