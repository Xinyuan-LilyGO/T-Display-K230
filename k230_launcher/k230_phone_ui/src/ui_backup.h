#ifndef K230_UI_BACKUP_H
#define K230_UI_BACKUP_H
#include "ui_common.h"
void ui_backup_create(lv_obj_t *scr);
void ui_backup_cleanup(void);
#if K230_PAGE_SMOKE_TEST
void ui_backup_test_tick(void);
#endif
#endif
