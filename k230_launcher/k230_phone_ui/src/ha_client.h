#ifndef K230_HA_CLIENT_H
#define K230_HA_CLIENT_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define HA_CLIENT_API_VERSION 1
#define HA_CLIENT_URL_MAX 512
#define HA_CLIENT_TOKEN_MAX 2048
#define HA_CLIENT_ENTITY_ID_MAX 256
#define HA_CLIENT_NAME_MAX 256
#define HA_CLIENT_STATE_MAX 128
#define HA_CLIENT_MAX_ENTITIES 1024
#define HA_CLIENT_MAX_SELECTED 64
#define HA_CLIENT_MAX_REQUESTS 64

typedef uint64_t ha_client_request_id_t; /* 0 = submission rejected; see error output. */
typedef enum {
    HA_CLIENT_OK = 0, HA_CLIENT_ERROR_INVALID_ARGUMENT, HA_CLIENT_ERROR_NOT_INITIALIZED,
    HA_CLIENT_ERROR_BUSY, HA_CLIENT_ERROR_NO_MEMORY, HA_CLIENT_ERROR_NOT_CONFIGURED,
    HA_CLIENT_ERROR_TOKEN_REQUIRED, HA_CLIENT_ERROR_NETWORK, HA_CLIENT_ERROR_TIMEOUT,
    HA_CLIENT_ERROR_TLS, HA_CLIENT_ERROR_AUTH, HA_CLIENT_ERROR_HTTP,
    HA_CLIENT_ERROR_REDIRECT, HA_CLIENT_ERROR_JSON, HA_CLIENT_ERROR_STORAGE,
    HA_CLIENT_ERROR_NOT_FOUND, HA_CLIENT_ERROR_UNAVAILABLE, HA_CLIENT_ERROR_UNSUPPORTED,
    HA_CLIENT_ERROR_CONFIG_CHANGED, HA_CLIENT_ERROR_CANCELLED, HA_CLIENT_ERROR_LIMIT
} ha_client_error_t;
typedef enum {
    HA_CLIENT_CONNECTION_UNCONFIGURED = 0, HA_CLIENT_CONNECTION_CONNECTING,
    HA_CLIENT_CONNECTION_CONNECTED, HA_CLIENT_CONNECTION_OFFLINE,
    HA_CLIENT_CONNECTION_AUTH_FAILED, HA_CLIENT_CONNECTION_ERROR
} ha_client_connection_t;
typedef enum {
    HA_CLIENT_REQUEST_PENDING = 0, HA_CLIENT_REQUEST_RUNNING, HA_CLIENT_REQUEST_DONE
} ha_client_request_state_t;
typedef enum {
    HA_CLIENT_ACTION_TEST = 0, HA_CLIENT_ACTION_SAVE_CONFIG, HA_CLIENT_ACTION_REFRESH,
    HA_CLIENT_ACTION_POWER, HA_CLIENT_ACTION_BRIGHTNESS,
    HA_CLIENT_ACTION_COVER_POSITION, HA_CLIENT_ACTION_TEMPERATURE
} ha_client_action_t;
enum {
    HA_CLIENT_CAP_POWER = 1u << 0, HA_CLIENT_CAP_BRIGHTNESS = 1u << 1,
    HA_CLIENT_CAP_COVER_POSITION = 1u << 2, HA_CLIENT_CAP_TEMPERATURE = 1u << 3
};
/* A missing/null/invalid numeric HA attribute has present=false; zero is valid. */
typedef struct { bool present; double value; } ha_client_number_t;
typedef struct {
    char entity_id[HA_CLIENT_ENTITY_ID_MAX];
    char name[HA_CLIENT_NAME_MAX];
    char state[HA_CLIENT_STATE_MAX];
    bool available; /* false for unknown/unavailable */
    uint32_t capabilities;
    bool power_known;
    bool power_on;
    ha_client_number_t brightness; /* native HA scale 0..255 */
    ha_client_number_t cover_position; /* 0..100 */
    ha_client_number_t target_temperature;
    ha_client_number_t min_temperature;
    ha_client_number_t max_temperature;
    ha_client_number_t temperature_step;
    char temperature_unit[16]; /* empty = absent; typically °C / °F */
} ha_client_entity_t;
typedef struct {
    char base_url[HA_CLIENT_URL_MAX];
    bool token_configured; /* The token is never returned by any public API. */
} ha_client_config_t;
typedef struct {
    ha_client_connection_t connection;
    ha_client_error_t error;
    int http_status;
    uint64_t version; /* monotonic process-wide change counter, including status */
    uint64_t config_generation;
    uint64_t last_success_unix_ms;
    bool stale; /* no data, failed refresh, or older than two refresh intervals */
    size_t entity_count;
    ha_client_entity_t *entities;
} ha_client_snapshot_t;
typedef struct {
    size_t count;
    char entity_ids[HA_CLIENT_MAX_SELECTED][HA_CLIENT_ENTITY_ID_MAX];
} ha_client_selected_entities_t;
typedef struct {
    ha_client_request_id_t id;
    ha_client_action_t action;
    ha_client_request_state_t state;
    ha_client_error_t error;
    int http_status;
    uint64_t snapshot_version;
} ha_client_request_result_t;
typedef struct {
    const char *config_path; /* NULL: /root/.config/k230_phone_ui/home_assistant.json */
    unsigned refresh_interval_seconds; /* 0: 15; allowed 1..3600 */
    unsigned timeout_seconds; /* 0: 10; allowed 1..120 */
} ha_client_options_t;

/* One process-wide client, thread safe. Call init before other APIs. No LVGL calls.
 * init may return STORAGE for an unreadable/corrupt file; client still starts so
 * a new save can repair it. shutdown joins worker (bounded by HTTP timeout),
 * cancels queued work, and clears secrets. Do not race init/shutdown with APIs. */
ha_client_error_t ha_client_init(const ha_client_options_t *options);
void ha_client_shutdown(void);
ha_client_error_t ha_client_get_config(ha_client_config_t *out);
/* Input strings are copied before return. Empty token retains the stored token
 * only for the same normalized URL; changing URL requires a new token.
 * test does not persist or change the live configuration/snapshot.
 * save verifies /api/config + /api/states before atomic persistence and switch;
 * failure leaves the previous configuration intact. No redirect is followed. */
ha_client_request_id_t ha_client_test_connection(const char *base_url, const char *token,
                                                ha_client_error_t *error);
ha_client_request_id_t ha_client_save_config(const char *base_url, const char *token,
                                            ha_client_error_t *error);
ha_client_request_id_t ha_client_refresh(ha_client_error_t *error);
/* get_snapshot copies metadata and allocates a private entity array. Caller owns
 * it until release_snapshot; it remains valid across refresh/config changes.
 * Pass a fresh/previously released output; release exactly once after success. */
ha_client_error_t ha_client_get_snapshot(ha_client_snapshot_t *out);
void ha_client_release_snapshot(ha_client_snapshot_t *snapshot);
/* Accepted requests hold one of 64 slots until release_request after DONE.
 * Poll get_request_result on LVGL thread; polling does not consume the result.
 * No automatic expiry or eviction. BUSY means release completed requests/retry.
 * IDs are unique for process lifetime; shutdown invalidates all results.
 * Control DONE/OK guarantees a successful subsequent /api/states readback;
 * entities may still be transitioning. Readback failure reports an error even
 * if the service was accepted. The core retries background synchronization. */
ha_client_error_t ha_client_get_request_result(ha_client_request_id_t id,
                                              ha_client_request_result_t *out);
ha_client_error_t ha_client_release_request(ha_client_request_id_t id);
ha_client_request_id_t ha_client_set_entity_power(const char *entity_id, bool on,
                                                ha_client_error_t *error);
ha_client_request_id_t ha_client_set_light_brightness(const char *entity_id, unsigned brightness,
                                                    ha_client_error_t *error);
ha_client_request_id_t ha_client_set_cover_position(const char *entity_id, unsigned position,
                                                  ha_client_error_t *error);
ha_client_request_id_t ha_client_set_climate_temperature(const char *entity_id, double temperature,
                                                       ha_client_error_t *error);
/* Synchronous small local-file transaction; ordered, unique IDs, max 64.
 * Selection clears when changing server URL; UI owns card presentation. */
ha_client_error_t ha_client_get_selected_entities(ha_client_selected_entities_t *out);
ha_client_error_t ha_client_set_selected_entities(const ha_client_selected_entities_t *selection);
const char *ha_client_error_string(ha_client_error_t error); /* static safe text */

#ifdef __cplusplus
}
#endif
#endif
