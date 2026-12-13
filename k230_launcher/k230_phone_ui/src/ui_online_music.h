#ifndef UI_ONLINE_MUSIC_H
#define UI_ONLINE_MUSIC_H
#include "ui_common.h"
void ui_online_music_create(lv_obj_t *);
void ui_online_music_cleanup(void);
int ui_online_music_handle_back(void);
#if K230_PAGE_SMOKE_TEST
void ui_online_music_test_tick(void);
#endif
#endif
