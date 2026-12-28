#ifndef K230_UI_NETWORK_PROXY_H
#define K230_UI_NETWORK_PROXY_H
#include "ui_common.h"
#define PAGE_SIM_NETWORK_PROXY PAGE_NETWORK_PROXY
void ui_network_proxy_create(lv_obj_t *parent);
void ui_network_proxy_cleanup(void);
int ui_network_proxy_status_enabled(void);
int network_proxy_observe(int field, int index);
#endif
