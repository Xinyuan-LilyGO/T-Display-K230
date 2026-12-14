/* Explicit development fixture. Never enabled by default or connected to HA. */
#define _POSIX_C_SOURCE 200809L
#include "ha_client.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static ha_client_config_t config;
static ha_client_selected_entities_t selected;
static ha_client_entity_t entities[8];
static size_t entity_count;
static uint64_t version = 1, generation;
static ha_client_connection_t connection;
static ha_client_error_t snapshot_error;
static int stale = 1;
#ifdef UI_HA_TESTING
static int force_offline, force_unavailable, force_reorder;
#endif
static struct {
    ha_client_request_result_t result;
    unsigned polls;
    char url[HA_CLIENT_URL_MAX];
    size_t entity;
    double value;
} pending;
static uint64_t next_id = 1;
static void seed(void)
{
    static const char *ids[] = {"light.living_main", "switch.living_socket", "sensor.living_temperature", "cover.living_curtain", "climate.bedroom", "light.bedside", "light.living_floor", "switch.desk"};
    static const char *names[] = {"客厅灯", "智能插座", "室内温度", "客厅窗帘", "卧室空调", "床头灯", "落地灯", "书桌插座"};
    memset(entities, 0, sizeof(entities));
    entity_count = 8;
    for(size_t i = 0; i < entity_count; i++) {
        ha_client_entity_t *e = &entities[i];
        snprintf(e->entity_id, sizeof(e->entity_id), "%s", ids[i]);
        snprintf(e->name, sizeof(e->name), "%s", names[i]);
        snprintf(e->state, sizeof(e->state), "%s", i == 2 ? "24 °C" : "off");
        e->available = true;
        if(i != 2 && i != 3) { e->capabilities |= HA_CLIENT_CAP_POWER; e->power_known = true; }
        if(i == 0 || i == 5 || i == 6) { e->capabilities |= HA_CLIENT_CAP_BRIGHTNESS; e->brightness = (ha_client_number_t){true, i ? 0 : 184}; }
        if(i == 3) { e->capabilities |= HA_CLIENT_CAP_COVER_POSITION; e->cover_position = (ha_client_number_t){true, 45}; }
        if(i == 4) {
            e->capabilities |= HA_CLIENT_CAP_TEMPERATURE;
            e->target_temperature = (ha_client_number_t){true, 26};
            e->min_temperature = (ha_client_number_t){true, 16};
            e->max_temperature = (ha_client_number_t){true, 30};
            e->temperature_step = (ha_client_number_t){true, .5};
            snprintf(e->temperature_unit, sizeof(e->temperature_unit), "°C");
        }
    }
}
ha_client_error_t ha_client_init(const ha_client_options_t *options) { (void)options; seed(); return HA_CLIENT_OK; }
void ha_client_shutdown(void) { memset(&config, 0, sizeof(config)); }
ha_client_error_t ha_client_get_config(ha_client_config_t *out) { *out = config; return HA_CLIENT_OK; }
static ha_client_request_id_t request(ha_client_action_t action, ha_client_error_t *error)
{
    *error = HA_CLIENT_OK;
    if(pending.result.id) { *error = HA_CLIENT_ERROR_BUSY; return 0; }
    memset(&pending, 0, sizeof(pending));
    pending.result.id = next_id++;
    pending.result.action = action;
    pending.polls = 3;
    return pending.result.id;
}
static ha_client_request_id_t configure(const char *url, const char *token, ha_client_action_t action, ha_client_error_t *error)
{
    if(!url || (strncmp(url, "http://", 7) && strncmp(url, "https://", 8))) { *error = HA_CLIENT_ERROR_INVALID_ARGUMENT; return 0; }
    if((!token || !*token) && (!config.token_configured || strcmp(url, config.base_url))) { *error = HA_CLIENT_ERROR_TOKEN_REQUIRED; return 0; }
    ha_client_request_id_t id = request(action, error);
    if(!id) return 0;
    snprintf(pending.url, sizeof(pending.url), "%s", url);
    if(strstr(url, "auth.invalid")) pending.result.error = HA_CLIENT_ERROR_AUTH;
    else if(strstr(url, "timeout.invalid")) pending.result.error = HA_CLIENT_ERROR_TIMEOUT;
    else if(strstr(url, "tls.invalid")) pending.result.error = HA_CLIENT_ERROR_TLS;
    else if(strstr(url, "offline.invalid")) pending.result.error = HA_CLIENT_ERROR_NETWORK;
    return id;
}
ha_client_request_id_t ha_client_test_connection(const char *u, const char *t, ha_client_error_t *e) { return configure(u, t, HA_CLIENT_ACTION_TEST, e); }
ha_client_request_id_t ha_client_save_config(const char *u, const char *t, ha_client_error_t *e) { return configure(u, t, HA_CLIENT_ACTION_SAVE_CONFIG, e); }
ha_client_request_id_t ha_client_refresh(ha_client_error_t *e) { return request(HA_CLIENT_ACTION_REFRESH, e); }
ha_client_error_t ha_client_get_snapshot(ha_client_snapshot_t *out)
{
#ifdef UI_HA_TESTING
    if(__atomic_exchange_n(&force_offline, 0, __ATOMIC_RELAXED)) { stale = 1; connection = HA_CLIENT_CONNECTION_OFFLINE; snapshot_error = HA_CLIENT_ERROR_NETWORK; version++; }
    if(__atomic_exchange_n(&force_unavailable, 0, __ATOMIC_RELAXED)) { for(size_t i = 0; i < entity_count; i++) if(!strcmp(entities[i].entity_id, "light.living_main")) entities[i].available = false; version++; }
    if(__atomic_exchange_n(&force_reorder, 0, __ATOMIC_RELAXED)) { ha_client_entity_t temp = entities[0]; entities[0] = entities[5]; entities[5] = temp; version++; }
#endif
    memset(out, 0, sizeof(*out));
    out->connection = connection; out->version = version; out->config_generation = generation;
    out->error = snapshot_error; out->stale = stale;
    out->entity_count = config.token_configured ? entity_count : 0;
    if(out->entity_count) {
        out->entities = malloc(out->entity_count * sizeof(*entities));
        if(!out->entities) return HA_CLIENT_ERROR_NO_MEMORY;
        memcpy(out->entities, entities, out->entity_count * sizeof(*entities));
    }
    return HA_CLIENT_OK;
}
void ha_client_release_snapshot(ha_client_snapshot_t *s) { free(s->entities); memset(s, 0, sizeof(*s)); }
ha_client_error_t ha_client_get_request_result(ha_client_request_id_t id, ha_client_request_result_t *out)
{
    if(id != pending.result.id) return HA_CLIENT_ERROR_NOT_FOUND;
    if(pending.polls && --pending.polls == 0) {
        if(pending.result.error == HA_CLIENT_OK) {
            ha_client_entity_t *e = &entities[pending.entity];
            switch(pending.result.action) {
            case HA_CLIENT_ACTION_SAVE_CONFIG:
                if(strcmp(config.base_url, pending.url)) { memset(&selected, 0, sizeof(selected)); generation++; }
                snprintf(config.base_url, sizeof(config.base_url), "%s", pending.url);
                config.token_configured = true;
                connection = HA_CLIENT_CONNECTION_CONNECTED; stale = 0; snapshot_error = HA_CLIENT_OK;
                if(strstr(pending.url, "empty.invalid")) entity_count = 0;
                break;
            case HA_CLIENT_ACTION_POWER: e->power_on = pending.value != 0; snprintf(e->state, sizeof(e->state), "%s", e->power_on ? "on" : "off"); break;
            case HA_CLIENT_ACTION_BRIGHTNESS: e->brightness.value = pending.value; break;
            case HA_CLIENT_ACTION_COVER_POSITION: e->cover_position.value = pending.value; break;
            case HA_CLIENT_ACTION_TEMPERATURE: e->target_temperature.value = pending.value; break;
            default: break;
            }
            version++;
        }
        pending.result.state = HA_CLIENT_REQUEST_DONE;
        pending.result.snapshot_version = version;
    }
    *out = pending.result;
    return HA_CLIENT_OK;
}
ha_client_error_t ha_client_release_request(ha_client_request_id_t id)
{
    if(pending.result.id != id) return HA_CLIENT_ERROR_NOT_FOUND;
    if(pending.result.state != HA_CLIENT_REQUEST_DONE) return HA_CLIENT_ERROR_BUSY;
    memset(&pending, 0, sizeof(pending)); return HA_CLIENT_OK;
}
static ha_client_request_id_t control(const char *id, double value, uint32_t cap, ha_client_action_t action, ha_client_error_t *error)
{
    if(stale) { *error = HA_CLIENT_ERROR_NETWORK; return 0; }
    for(size_t i = 0; i < entity_count; i++) if(!strcmp(entities[i].entity_id, id)) {
        if(!entities[i].available) { *error = HA_CLIENT_ERROR_UNAVAILABLE; return 0; }
        if(!(entities[i].capabilities & cap)) { *error = HA_CLIENT_ERROR_UNSUPPORTED; return 0; }
        ha_client_request_id_t r = request(action, error);
        if(r) { pending.entity = i; pending.value = value; }
        return r;
    }
    *error = HA_CLIENT_ERROR_NOT_FOUND; return 0;
}
ha_client_request_id_t ha_client_set_entity_power(const char *i, bool v, ha_client_error_t *e) { return control(i, v, HA_CLIENT_CAP_POWER, HA_CLIENT_ACTION_POWER, e); }
ha_client_request_id_t ha_client_set_light_brightness(const char *i, unsigned v, ha_client_error_t *e) { return control(i, v, HA_CLIENT_CAP_BRIGHTNESS, HA_CLIENT_ACTION_BRIGHTNESS, e); }
ha_client_request_id_t ha_client_set_cover_position(const char *i, unsigned v, ha_client_error_t *e) { return control(i, v, HA_CLIENT_CAP_COVER_POSITION, HA_CLIENT_ACTION_COVER_POSITION, e); }
ha_client_request_id_t ha_client_set_climate_temperature(const char *i, double v, ha_client_error_t *e) { return control(i, v, HA_CLIENT_CAP_TEMPERATURE, HA_CLIENT_ACTION_TEMPERATURE, e); }
ha_client_error_t ha_client_get_selected_entities(ha_client_selected_entities_t *out) { *out = selected; return HA_CLIENT_OK; }
ha_client_error_t ha_client_set_selected_entities(const ha_client_selected_entities_t *in) { selected = *in; return HA_CLIENT_OK; }
const char *ha_client_error_string(ha_client_error_t e) { (void)e; return "Demo error"; }
#ifdef UI_HA_TESTING
/* Only called by tests while the backend is idle. */
void ui_ha_mock_reorder(void) { __atomic_store_n(&force_reorder, 1, __ATOMIC_RELAXED); }
void ui_ha_mock_offline(void) { __atomic_store_n(&force_offline, 1, __ATOMIC_RELAXED); }
void ui_ha_mock_unavailable(void) { __atomic_store_n(&force_unavailable, 1, __ATOMIC_RELAXED); }
#endif
