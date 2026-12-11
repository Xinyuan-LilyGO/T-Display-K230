#ifndef K230_PHONE_UI_THEME_CONFIG_H
#define K230_PHONE_UI_THEME_CONFIG_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define UI_THEME_CONFIG_FONT_PATH_MAX 256

typedef struct {
    uint32_t background;
    uint32_t surface;
    uint32_t panel;
    uint32_t border;
    uint32_t text;
    uint32_t muted;
    uint32_t accent;
    uint32_t button;
    uint32_t button_pressed;
    uint32_t control;
    uint32_t control_active;
    uint32_t success;
    uint32_t warning;
    uint32_t danger;
    uint32_t semantic[6];
    int page_opa;
    int panel_opa;
    int control_opa;
    int font_delta;
    int status_icon[6];
    char font_path[UI_THEME_CONFIG_FONT_PATH_MAX];
} ui_theme_config_t;

void ui_theme_config_defaults(ui_theme_config_t *config);
int ui_theme_config_load(const char *path, ui_theme_config_t *config);

#ifdef __cplusplus
}
#endif

#endif
