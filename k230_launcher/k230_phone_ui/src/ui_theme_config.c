#include "ui_theme_config.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define UI_THEME_CONFIG_FILE_LIMIT 8192U

void ui_theme_config_defaults(ui_theme_config_t *config)
{
    if(!config) {
        return;
    }
    memset(config, 0, sizeof(*config));
    config->background = 0xFFF2F7;
    config->surface = 0xFFFBFD;
    config->panel = 0xFFFBFD;
    config->border = 0xE1C1D2;
    config->text = 0x4D2B40;
    config->muted = 0x865E73;
    config->accent = 0xB63E78;
    config->button = 0xF6D7E6;
    config->button_pressed = 0xD998B7;
    config->control = 0xF3E4EC;
    config->control_active = 0xB63E78;
    config->success = 0x25C281;
    config->warning = 0xF5A524;
    config->danger = 0xEF4D5A;
    config->semantic[0] = 0xC34D82;
    config->semantic[1] = 0x9857A1;
    config->semantic[2] = 0xB63E78;
    config->semantic[3] = 0x865E73;
    config->semantic[4] = 0x9857A1;
    config->semantic[5] = 0xB66A32;
    config->page_opa = 100;
    config->panel_opa = 100;
    config->control_opa = 100;
    for(int i = 0; i < 6; i++) {
        config->status_icon[i] = 1;
    }
}

static void skip_space(const char **cursor)
{
    while(**cursor == ' ' || **cursor == '\t' || **cursor == '\r' ||
          **cursor == '\n') {
        (*cursor)++;
    }
}

static int skip_string(const char **cursor)
{
    const char *p = *cursor;

    if(*p != '"') {
        return -1;
    }
    p++;
    while(*p && *p != '"') {
        if((unsigned char)*p < 0x20) {
            return -1;
        }
        if(*p == '\\') {
            p++;
            if(!*p || (*p != '"' && *p != '\\' && *p != '/' &&
                       *p != 'b' && *p != 'f' && *p != 'n' && *p != 'r' &&
                       *p != 't' && *p != 'u')) {
                return -1;
            }
        }
        p++;
    }
    if(*p != '"') {
        return -1;
    }
    *cursor = p + 1;
    return 0;
}

static int document_valid(const char *json)
{
    const char *p = json;
    int members = 0;

    skip_space(&p);
    if(*p++ != '{') {
        return 0;
    }
    skip_space(&p);
    if(*p == '}') {
        p++;
        skip_space(&p);
        return *p == '\0';
    }
    for(;;) {
        char *end;

        if(skip_string(&p) != 0) {
            return 0;
        }
        skip_space(&p);
        if(*p++ != ':') {
            return 0;
        }
        skip_space(&p);
        if(*p == '"') {
            if(skip_string(&p) != 0) {
                return 0;
            }
        } else if(strncmp(p, "true", 4) == 0) {
            p += 4;
        } else if(strncmp(p, "false", 5) == 0) {
            p += 5;
        } else if(strncmp(p, "null", 4) == 0) {
            p += 4;
        } else {
            if(*p != '-' && (*p < '0' || *p > '9')) {
                return 0;
            }
            strtol(p, &end, 10);
            if(end == p) {
                return 0;
            }
            p = end;
        }
        members++;
        skip_space(&p);
        if(*p == '}') {
            p++;
            skip_space(&p);
            return members > 0 && *p == '\0';
        }
        if(*p++ != ',') {
            return 0;
        }
        skip_space(&p);
    }
}

static const char *after_key(const char *json, const char *key)
{
    char needle[64];
    const char *p;

    if(!json || !key || snprintf(needle, sizeof(needle), "\"%s\"", key)
           >= (int)sizeof(needle)) {
        return NULL;
    }
    p = strstr(json, needle);
    if(!p) {
        return NULL;
    }
    p += strlen(needle);
    while(*p && (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n' ||
                 *p == ':')) {
        p++;
    }
    return p;
}

static int read_string(const char *json, const char *key,
                       char *out, size_t out_len)
{
    const char *p = after_key(json, key);
    size_t length = 0;

    if(!p || *p != '"' || out_len == 0) {
        return -1;
    }
    p++;
    while(*p && *p != '"') {
        if(*p == '\\' && p[1]) {
            p++;
        }
        if(length + 1 < out_len) {
            out[length++] = *p;
        }
        p++;
    }
    if(*p != '"') {
        return -1;
    }
    out[length] = '\0';
    return 0;
}

static int read_integer(const char *json, const char *key, int *out)
{
    const char *p = after_key(json, key);
    char *end;
    long value;

    if(!p || !out) {
        return -1;
    }
    value = strtol(p, &end, 10);
    if(end == p) {
        return -1;
    }
    *out = (int)value;
    return 0;
}

static int read_boolean(const char *json, const char *key, int *out)
{
    const char *p = after_key(json, key);

    if(!p || !out) {
        return -1;
    }
    if(strncmp(p, "true", 4) == 0) {
        *out = 1;
        return 0;
    }
    if(strncmp(p, "false", 5) == 0) {
        *out = 0;
        return 0;
    }
    return -1;
}

static int read_color(const char *json, const char *key, uint32_t *out)
{
    char value[16];
    const char *digits;
    char *end;
    unsigned long color;

    if(read_string(json, key, value, sizeof(value)) != 0) {
        return -1;
    }
    digits = value[0] == '#' ? value + 1 : value;
    color = strtoul(digits, &end, 16);
    if(end == digits || *end != '\0' || color > 0xFFFFFFUL ||
       strlen(digits) != 6) {
        return -1;
    }
    *out = (uint32_t)color;
    return 0;
}

int ui_theme_config_load(const char *path, ui_theme_config_t *config)
{
    char json[UI_THEME_CONFIG_FILE_LIMIT];
    FILE *fp;
    size_t size;
    int extra;
    static const char *const color_keys[] = {
        "background", "surface", "panel", "border", "text", "muted",
        "accent", "button", "button_pressed", "control", "control_active",
    };
    static const char *const additional_keys[] = {
        "success", "warning", "danger",
    };
    uint32_t *additional_colors[3];
    uint32_t *colors[11];

    if(!config) {
        return -1;
    }
    ui_theme_config_defaults(config);
    if(!path || !path[0]) {
        return -1;
    }
    fp = fopen(path, "rb");
    if(!fp) {
        return -1;
    }
    size = fread(json, 1, sizeof(json) - 1, fp);
    extra = fgetc(fp);
    fclose(fp);
    json[size] = '\0';
    if(extra != EOF || !document_valid(json)) {
        return -1;
    }

    colors[0] = &config->background;
    colors[1] = &config->surface;
    colors[2] = &config->panel;
    colors[3] = &config->border;
    colors[4] = &config->text;
    colors[5] = &config->muted;
    colors[6] = &config->accent;
    colors[7] = &config->button;
    colors[8] = &config->button_pressed;
    colors[9] = &config->control;
    colors[10] = &config->control_active;
    for(size_t i = 0; i < sizeof(colors) / sizeof(colors[0]); i++) {
        read_color(json, color_keys[i], colors[i]);
    }
    additional_colors[0] = &config->success;
    additional_colors[1] = &config->warning;
    additional_colors[2] = &config->danger;
    for(size_t i = 0; i < 3; i++) {
        read_color(json, additional_keys[i], additional_colors[i]);
    }
    for(int i = 0; i < 6; i++) {
        char key[32];

        snprintf(key, sizeof(key), "semantic_%d", i);
        read_color(json, key, &config->semantic[i]);
    }
    read_integer(json, "page_opacity", &config->page_opa);
    read_integer(json, "panel_opacity", &config->panel_opa);
    read_integer(json, "control_opacity", &config->control_opa);
    if(read_integer(json, "font_delta", &config->font_delta) == 0) {
        if(config->font_delta < -3) config->font_delta = -3;
        if(config->font_delta > 3) config->font_delta = 3;
    }
    read_string(json, "font_path", config->font_path,
                sizeof(config->font_path));
    read_boolean(json, "status_volume", &config->status_icon[0]);
    read_boolean(json, "status_gnss", &config->status_icon[1]);
    read_boolean(json, "status_lte", &config->status_icon[2]);
    read_boolean(json, "status_wifi", &config->status_icon[3]);
    read_boolean(json, "status_bluetooth", &config->status_icon[4]);
    read_boolean(json, "status_battery", &config->status_icon[5]);

    if(config->page_opa < 0) config->page_opa = 0;
    if(config->page_opa > 100) config->page_opa = 100;
    if(config->panel_opa < 0) config->panel_opa = 0;
    if(config->panel_opa > 100) config->panel_opa = 100;
    if(config->control_opa < 0) config->control_opa = 0;
    if(config->control_opa > 100) config->control_opa = 100;
    return 0;
}
