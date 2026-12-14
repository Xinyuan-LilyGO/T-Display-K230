#include "ui_layout_v4.h"
#include "ui_weather.h"

#include "ui_i18n.h"
#include "ui_input.h"
#include "ui_prefs.h"
#include "ui_theme.h"

#include <ctype.h>
#include <errno.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define WEATHER_CITY_KEY "weather.city"
#define WEATHER_TEMP_KEY "weather.temperature"
#define WEATHER_ICON_KEY "weather.icon"
#define WEATHER_UPDATED_KEY "weather.updated"
#define WEATHER_MIN_REFRESH_US (5ULL * 60ULL * 1000000ULL)
#ifndef WEATHER_IMAGE_DIR
#define WEATHER_IMAGE_DIR "/root/app/k230_phone_ui/icons/weather/"
#endif

static pthread_mutex_t weather_lock = PTHREAD_MUTEX_INITIALIZER;
static char weather_city_value[96];
static char weather_temperature[24] = "--";
static char weather_icon[32] = "unknown";
static const char *weather_status = "No city selected";
static int weather_dirty;
static int weather_city_pending;
static int weather_loaded;
static int weather_busy;
static uint64_t weather_last_request_us;
static lv_obj_t *weather_summary_icon;
static lv_obj_t *weather_summary_temperature;
static lv_obj_t *weather_summary_city;
static lv_obj_t *weather_page_city;
static lv_obj_t *weather_page_status;
static lv_obj_t *weather_page_icon;
static lv_obj_t *weather_page_temperature;
static lv_obj_t *weather_page_description;

typedef struct {
    const char *image;
    const char *description;
} weather_condition_t;

static weather_condition_t weather_condition(const char *value)
{
    int code = atoi(value);

    if(code == 100 || code == 1 || strstr(value, "sun") || strstr(value, "clear"))
        return (weather_condition_t){"clear", "Sunny"};
    if(code == 150)
        return (weather_condition_t){"clear-night", "Sunny"};
    if(code == 104 || strstr(value, "overcast"))
        return (weather_condition_t){"overcast", "Cloudy"};
    if(code >= 151 && code <= 153)
        return (weather_condition_t){"partly-cloudy-night", "Cloudy"};
    if(code == 102 || code == 103)
        return (weather_condition_t){"partly-cloudy", "Cloudy"};
    if(code == 101 || code == 2 || strstr(value, "cloud"))
        return (weather_condition_t){"cloudy", "Cloudy"};
    if(code == 302 || code == 303 || code == 304 || code == 5 ||
       strstr(value, "thunder") || strstr(value, "storm"))
        return (weather_condition_t){"thunderstorm", "Thunderstorm"};
    if((code >= 404 && code <= 406) || code == 456 || strstr(value, "sleet"))
        return (weather_condition_t){"sleet", "Snow"};
    if((code >= 400 && code < 500) || code == 4 || strstr(value, "snow"))
        return (weather_condition_t){"snow", "Snow"};
    if((code >= 300 && code < 400) || code == 3 ||
       strstr(value, "rain") || strstr(value, "drizzle"))
        return (weather_condition_t){"rain", "Rain"};
    if(code == 502 || (code >= 503 && code <= 508) || strstr(value, "haze"))
        return (weather_condition_t){"haze", "Fog"};
    if(code == 500 || code == 501 || (code >= 509 && code <= 515) ||
       code == 6 || strstr(value, "fog"))
        return (weather_condition_t){"fog", "Fog"};
    return (weather_condition_t){"unknown", "Weather unavailable"};
}

static void weather_set_image(lv_obj_t *image, const char *condition)
{
    char path[128];
    const char *current = lv_image_get_src(image);

    int width = lv_obj_get_style_width(image, LV_PART_MAIN);
    /* Only these canvases are packaged. The portrait summary requests 80px,
     * so load the 112px original and scale it instead of opening a missing
     * 80px path (which LVGL renders as its white error placeholder). */
    int size = width <= 26 ? 26 : width <= 56 ? 56 : width <= 112 ? 112 : 384;
    if(width <= 112) lv_image_set_scale(image, width * LV_SCALE_NONE / size);
    snprintf(path, sizeof(path), WEATHER_IMAGE_DIR "weather-icons/%d/%s.png",
             size, condition);
    if(!current || strcmp(current, path) != 0) {
        lv_image_set_src(image, path);
    }
    lv_obj_set_style_image_recolor(image, ui_theme_color(ui_theme_current() == UI_THEME_CHRISTMAS ? 0xF5A524 :
        ui_theme_current() == UI_THEME_MINECRAFT ? 0x4D6C82 :
        ui_theme_current() == UI_THEME_MARIO ? 0x2C85B1 :
        ui_theme_current() == UI_THEME_EVA ? 0xC0CCD9 : 0x25C281), 0);
    lv_obj_set_style_image_recolor_opa(image, LV_OPA_COVER, 0);
}

static int json_value(const char *json, const char *key, char *out, size_t out_len)
{
    char needle[64];
    const char *p;
    size_t n = 0;

    if(!json || !key || !out || out_len < 2) return -1;
    snprintf(needle, sizeof(needle), "\"%s\"", key);
    p = strstr(json, needle);
    if(!p) return -1;
    p = strchr(p + strlen(needle), ':');
    if(!p) return -1;
    p++;
    while(*p && isspace((unsigned char)*p)) p++;
    if(*p == '"') {
        p++;
        while(p[n] && p[n] != '"' && n + 1 < out_len) n++;
    } else {
        while(p[n] && p[n] != ',' && p[n] != '}' && !isspace((unsigned char)p[n]) && n + 1 < out_len) n++;
    }
    memcpy(out, p, n);
    out[n] = '\0';
    return n ? 0 : -1;
}

static int shell_quote_arg(char *out, size_t out_len, const char *value)
{
    size_t used = 0;

    if(!out || out_len < 3 || !value) return -1;
    out[used++] = '\'';
    while(*value) {
        if(*value == '\'') {
            if(used + 4 >= out_len) return -1;
            memcpy(out + used, "'\\''", 4);
            used += 4;
        } else {
            if(used + 1 >= out_len) return -1;
            out[used++] = *value;
        }
        value++;
    }
    if(used + 2 > out_len) return -1;
    out[used++] = '\'';
    out[used] = '\0';
    return 0;
}

static void weather_object_deleted(lv_event_t *event)
{
    lv_obj_t **slot = lv_event_get_user_data(event);

    if(*slot == lv_event_get_target_obj(event)) {
        *slot = NULL;
    }
}

static void weather_watch_object(lv_obj_t **slot)
{
    lv_obj_add_event_cb(*slot, weather_object_deleted, LV_EVENT_DELETE, slot);
}

static void weather_render(void)
{
    char city[sizeof(weather_city_value)];
    char temperature[sizeof(weather_temperature)];
    char icon[sizeof(weather_icon)];
    const char *status;
    int busy;

    pthread_mutex_lock(&weather_lock);
    snprintf(city, sizeof(city), "%s", weather_city_value);
    snprintf(temperature, sizeof(temperature), "%s", weather_temperature);
    snprintf(icon, sizeof(icon), "%s", weather_icon);
    status = weather_status;
    weather_dirty = 0;
    busy = weather_busy;
    pthread_mutex_unlock(&weather_lock);

    const char *image = weather_condition(icon).image;
    if(weather_summary_icon) {
        weather_set_image(weather_summary_icon, image);
    }
    if(weather_summary_temperature && lv_obj_is_valid(weather_summary_temperature))
        lv_label_set_text(weather_summary_temperature, temperature[0] ? temperature : "--");
    if(weather_summary_city) {
        lv_label_set_text(weather_summary_city, city);
        ui_theme_set_text_font(weather_summary_city,
                               ui_is_landscape() ? &lv_font_montserrat_20 :
                                                   &lv_font_montserrat_16, 0);
    }
    if(weather_page_city && lv_obj_is_valid(weather_page_city))
        lv_label_set_text(weather_page_city, city[0] ? city : ui_tr("No city selected"));
    if(weather_page_icon) {
        weather_set_image(weather_page_icon, image);
    }
    if(weather_page_temperature && lv_obj_is_valid(weather_page_temperature))
        lv_label_set_text(weather_page_temperature, temperature[0] ? temperature : "--");
    if(weather_page_description) lv_label_set_text(weather_page_description, ui_tr(weather_condition(icon).description));
    if(weather_page_status && lv_obj_is_valid(weather_page_status)) {
        lv_label_set_text(weather_page_status,
                          busy ? ui_tr("Refreshing...") : ui_tr(status));
    }
}

void ui_weather_poll(void)
{
    int dirty;
    int request_city;

    /* LVGL objects and its timer list belong to the UI thread. */
    pthread_mutex_lock(&weather_lock);
    dirty = weather_dirty;
    request_city = weather_city_pending && !weather_busy;
    if(request_city) {
        weather_city_pending = 0;
    }
    pthread_mutex_unlock(&weather_lock);
    if(request_city) {
        ui_weather_request(1);
    }
    if(dirty || request_city) {
        weather_render();
    }
}

static void *weather_worker(void *arg)
{
    char city[sizeof(weather_city_value)];
    char lang[8];
    char city_arg[sizeof(weather_city_value) * 4 + 3];
    char command[512];
    char json[4096];
    char line[512];
    char temperature[sizeof(weather_temperature)] = "--";
    char icon[sizeof(weather_icon)] = "unknown";
    FILE *fp;
    int ok = 0;
    const char *failure = "Offline or weather service unavailable; cached data kept";

    pthread_mutex_lock(&weather_lock);
    snprintf(city, sizeof(city), "%s", weather_city_value);
    pthread_mutex_unlock(&weather_lock);

    if(!city[0]) {
        failure = "Choose a city in Weather Settings";
        goto finish;
    }
    snprintf(lang, sizeof(lang), "%s", (intptr_t)arg ? "zh" : "en");
    if(shell_quote_arg(city_arg, sizeof(city_arg), city) != 0) {
        goto finish;
    }
    snprintf(command, sizeof(command),
             "curl -fsS --connect-timeout 5 --max-time 8 -G "
             "--data-urlencode city=%s --data-urlencode lang='%s' "
             "https://uapis.cn/api/v1/misc/weather 2>/dev/null", city_arg, lang);
    fp = popen(command, "r");
    if(fp) {
        size_t used = 0;
        while(used + 1 < sizeof(json) && fgets(line, sizeof(line), fp)) {
            size_t len = strlen(line);
            if(len > sizeof(json) - used - 1) len = sizeof(json) - used - 1;
            memcpy(json + used, line, len);
            used += len;
        }
        json[used] = '\0';
        ok = pclose(fp) == 0 && json_value(json, "temperature", temperature, sizeof(temperature)) == 0;
        (void)json_value(json, "weather_icon", icon, sizeof(icon));
        if(!ok) (void)json_value(json, "temp", temperature, sizeof(temperature));
        ok = ok || (temperature[0] && strcmp(temperature, "--") != 0);
    }

finish:
    pthread_mutex_lock(&weather_lock);
    if(!weather_city_pending && strcmp(city, weather_city_value) == 0) {
        if(ok) {
            snprintf(weather_temperature, sizeof(weather_temperature), "%s%s", temperature,
                     strstr(temperature, "°") ? "" : "°");
            snprintf(weather_icon, sizeof(weather_icon), "%s", icon);
            weather_status = weather_condition(icon).description;
            ui_prefs_set(WEATHER_TEMP_KEY, weather_temperature);
            ui_prefs_set(WEATHER_ICON_KEY, weather_icon);
            ui_prefs_set(WEATHER_UPDATED_KEY, "1");
        } else {
            weather_status = failure;
        }
    }
    weather_busy = 0;
    weather_dirty = 1;
    pthread_mutex_unlock(&weather_lock);
    return NULL;
}

void ui_weather_init(void)
{
    if(weather_loaded) return;
    pthread_mutex_lock(&weather_lock);
    ui_prefs_get(WEATHER_CITY_KEY, weather_city_value, sizeof(weather_city_value), "");
    ui_prefs_get(WEATHER_TEMP_KEY, weather_temperature, sizeof(weather_temperature), "--");
    ui_prefs_get(WEATHER_ICON_KEY, weather_icon, sizeof(weather_icon), "unknown");
    weather_status = weather_city_value[0] ? "Cached weather" : "No city selected";
    weather_loaded = 1;
    pthread_mutex_unlock(&weather_lock);
}

void ui_weather_request(int force)
{
    pthread_t thread;
    uint64_t now = ui_monotonic_us();
    int start = 0;
    ui_weather_init();
    pthread_mutex_lock(&weather_lock);
    if(!weather_busy && (force || !weather_last_request_us || now - weather_last_request_us >= WEATHER_MIN_REFRESH_US)) {
        weather_busy = 1;
        weather_dirty = 1;
        weather_last_request_us = now;
        start = 1;
    }
    pthread_mutex_unlock(&weather_lock);
    if(start && pthread_create(&thread, NULL, weather_worker,
                               (void *)(intptr_t)ui_i18n_is_chinese()) == 0)
        pthread_detach(thread);
    else if(start) {
        pthread_mutex_lock(&weather_lock);
        weather_busy = 0;
        weather_status = "Offline or weather service unavailable; cached data kept";
        weather_dirty = 1;
        pthread_mutex_unlock(&weather_lock);
    }
}

lv_obj_t *ui_weather_icon_create(lv_obj_t *parent, int width)
{
    lv_obj_t *icon = lv_image_create(parent);

    lv_image_set_inner_align(icon, width > 112 ? LV_IMAGE_ALIGN_STRETCH : LV_IMAGE_ALIGN_CENTER);
    lv_obj_set_size(icon, width, width);
    return icon;
}

void ui_weather_apply_theme(void)
{
    weather_render();
}

void ui_weather_bind_summary(lv_obj_t *icon, lv_obj_t *temperature, lv_obj_t *city)
{
    ui_weather_init();
    weather_summary_icon = icon;
    weather_summary_temperature = temperature;
    weather_summary_city = city;
    weather_watch_object(&weather_summary_icon);
    weather_watch_object(&weather_summary_temperature);
    weather_watch_object(&weather_summary_city);
    weather_render();
    ui_weather_request(0);
}

static void weather_city_submit(const char *value, void *user_data)
{
    (void)user_data;
    if(!value || !value[0]) return;
    pthread_mutex_lock(&weather_lock);
    snprintf(weather_city_value, sizeof(weather_city_value), "%s", value);
    weather_status = "City saved; refreshing";
    weather_city_pending = 1;
    weather_dirty = 1;
    pthread_mutex_unlock(&weather_lock);
    ui_prefs_set(WEATHER_CITY_KEY, value);
}

static void weather_city_event(lv_event_t *event)
{
    ui_input_dialog_config_t config = {0};
    (void)event;
    config.title = ui_tr("Choose city");
    config.placeholder = ui_tr("City name or adcode");
    config.initial_text = ui_weather_city();
    config.max_length = sizeof(weather_city_value) - 1;
    config.submit_cb = weather_city_submit;
    config.submit_text = ui_tr("Save");
    config.cancel_text = ui_tr("Cancel");
    ui_input_dialog_open(&config);
}

static void weather_refresh_event(lv_event_t *event)
{
    (void)event;
    ui_weather_request(1);
}

void ui_weather_create(lv_obj_t *scr)
{
    lv_obj_t *body, *weather, *controls, *button;
    ui_weather_init(); ui_create_header(scr, "Weather Settings"); body = v4_body(scr);
    v4_pair(body, 50, 540, &weather, &controls);
    int w = lv_obj_get_width(weather) - 42, portrait = !ui_is_landscape();
    weather_page_city = v4_text(weather, "", 0, &lv_font_montserrat_32, 0xF2F5F8);
    lv_obj_set_style_text_align(weather_page_city, portrait ? LV_TEXT_ALIGN_CENTER : LV_TEXT_ALIGN_LEFT, 0);
    int size = portrait ? 280 : 184;
    weather_page_icon = ui_weather_icon_create(weather, size);
    lv_obj_set_pos(weather_page_icon, portrait ? (w-size)/2 : 0, 70);
    weather_page_temperature = v4_text(weather, "", portrait ? 364 : 112, portrait ? &lv_font_montserrat_32 : &lv_font_montserrat_48, 0x25C281);
    if(!portrait) { lv_obj_set_pos(weather_page_temperature, 208, 112); lv_obj_set_width(weather_page_temperature, w-208); }
    else lv_obj_set_style_text_align(weather_page_temperature, LV_TEXT_ALIGN_CENTER, 0);
    weather_page_description = v4_text(weather, "", portrait ? 420 : 280, &lv_font_montserrat_22, 0x3DA5FF);
    if(portrait) lv_obj_set_style_text_align(weather_page_description, LV_TEXT_ALIGN_CENTER, 0);
    v4_text(controls, "City and refresh", 0, &lv_font_montserrat_24, 0xF2F5F8);
    int bw = lv_obj_get_width(controls)-42;
    button = ui_command_button(controls, 0, 66, bw, "Choose city", 0x25C281);
    lv_obj_add_event_cb(button, weather_city_event, LV_EVENT_CLICKED, NULL);
    button = ui_command_button(controls, 0, 140, bw, "Refresh", 0x3DA5FF);
    lv_obj_add_event_cb(button, weather_refresh_event, LV_EVENT_CLICKED, NULL);
    weather_page_status = v4_text(controls, "", 224, &lv_font_montserrat_16, 0x9AA4AF);
    weather_watch_object(&weather_page_city); weather_watch_object(&weather_page_icon);
    weather_watch_object(&weather_page_temperature); weather_watch_object(&weather_page_status);
    weather_watch_object(&weather_page_description);
    weather_render(); ui_weather_request(0);
}

const char *ui_weather_city(void)
{
    ui_weather_init();
    return weather_city_value;
}
