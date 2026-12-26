#ifndef K230_UI_FILE_MANAGER_H
#define K230_UI_FILE_MANAGER_H
#include "ui_common.h"
#define PAGE_SIM_FILE_MANAGER ((page_id_t)(PAGE_ONLINE_MUSIC + 4))
void ui_file_manager_create(lv_obj_t *parent);
void ui_file_manager_cleanup(void);
int file_manager_observe(int field, int index);
#endif
