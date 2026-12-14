#ifndef UI_HOME_ASSISTANT_H
#define UI_HOME_ASSISTANT_H
#include "ui_common.h"
void ui_home_assistant_create(lv_obj_t *scr);
void ui_home_assistant_cleanup(void);
void ui_home_assistant_show_server(void);
int ui_home_assistant_handle_back(void);
#endif
