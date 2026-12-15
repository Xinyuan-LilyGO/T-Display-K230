#define _POSIX_C_SOURCE 200809L
#include "ha_client.h"
#include "ui_prefs.h"
#include <cjson/cJSON.h>
#include <curl/curl.h>
#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <math.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#define HA_DEFAULT_PATH "/root/app-data/home_assistant.json"
#define HA_LEGACY_PATH UI_PREFS_DIR "/home_assistant.json"
#define HA_RESPONSE_MAX (16U * 1024U * 1024U)

typedef struct {
    char url[HA_CLIENT_URL_MAX];
    char token[HA_CLIENT_TOKEN_MAX];
} credentials_t;
typedef struct {
    bool occupied;
    ha_client_request_result_t result;
    uint64_t generation;
    credentials_t candidate;
    char entity_id[HA_CLIENT_ENTITY_ID_MAX];
    double value;
} request_t;
static struct {
    pthread_mutex_t lock;
    pthread_cond_t wake;
    pthread_t worker;
    bool initialized, stopping;
    credentials_t credentials;
    char path[4096];
    unsigned interval, timeout;
    ha_client_selected_entities_t selected;
    ha_client_snapshot_t snapshot;
    uint64_t success_monotonic_ms;
    request_t requests[HA_CLIENT_MAX_REQUESTS];
} client = {.lock = PTHREAD_MUTEX_INITIALIZER, .wake = PTHREAD_COND_INITIALIZER};
static uint64_t next_id = 1, version_counter, generation_counter;
static struct stat config_stamp;
static void remember_config_stamp(void){if(stat(client.path,&config_stamp))memset(&config_stamp,0,sizeof(config_stamp));}
static void wipe(void *p, size_t size)
{
    volatile unsigned char *bytes = p;
    while(size--) *bytes++ = 0;
}
static uint64_t milliseconds(clockid_t clock)
{
    struct timespec ts;
    clock_gettime(clock, &ts);
    return (uint64_t)ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
}
static void copy_text(char *out, size_t size, const char *in)
{
    snprintf(out, size, "%s", in ? in : "");
}
static const cJSON *field(const cJSON *object, const char *key)
{
    return cJSON_GetObjectItemCaseSensitive(object, key);
}
static const char *string_field(const cJSON *object, const char *key)
{
    const cJSON *item = field(object, key);
    return cJSON_IsString(item) ? item->valuestring : NULL;
}
static ha_client_number_t number_field(const cJSON *object, const char *key)
{
    const cJSON *item = field(object, key);
    ha_client_number_t number = {false, 0};
    if(cJSON_IsNumber(item) && isfinite(item->valuedouble)) {
        number.present = true;
        number.value = item->valuedouble;
    }
    return number;
}
static bool valid_entity_id(const char *id)
{
    if(!id || !id[0] || strlen(id) >= HA_CLIENT_ENTITY_ID_MAX) return false;
    const char *dot = strchr(id, '.');
    if(!dot || dot == id || !dot[1]) return false;
    for(const char *p = id; *p; ++p)
        if(*p != '.' && !(*p >= 'a' && *p <= 'z') && !isdigit((unsigned char)*p) && *p != '_')
            return false;
    return strchr(dot + 1, '.') == NULL;
}
static bool domain_is(const char *id, const char *domain)
{
    size_t len = strlen(domain);
    return !strncmp(id, domain, len) && id[len] == '.';
}
/* Origin/path only: disallow userinfo, query/fragment and encoded delimiters.
 * A reverse proxy subpath is supported. Normalize trailing slashes. */
static ha_client_error_t normalize_url(const char *input, char *out)
{
    if(!input || strlen(input) >= HA_CLIENT_URL_MAX) return HA_CLIENT_ERROR_INVALID_ARGUMENT;
    size_t prefix = !strncmp(input, "https://", 8) ? 8 : !strncmp(input, "http://", 7) ? 7 : 0;
    if(!prefix || !input[prefix]) return HA_CLIENT_ERROR_INVALID_ARGUMENT;
    for(const unsigned char *p = (const unsigned char *)input; *p; ++p)
        if(*p <= 32 || *p >= 127 || strchr("@?#\\%", *p)) return HA_CLIENT_ERROR_INVALID_ARGUMENT;
    const char *slash = strchr(input + prefix, '/');
    size_t host_len = slash ? (size_t)(slash - input - prefix) : strlen(input + prefix);
    if(!host_len) return HA_CLIENT_ERROR_INVALID_ARGUMENT;
    copy_text(out, HA_CLIENT_URL_MAX, input);
    size_t len = strlen(out);
    while(len > prefix && out[len - 1] == '/') out[--len] = 0;
    return HA_CLIENT_OK;
}
static bool valid_token(const char *token)
{
    if(!token || strlen(token) >= HA_CLIENT_TOKEN_MAX) return false;
    for(const unsigned char *p = (const unsigned char *)token; *p; ++p)
        if(*p <= 32 || *p >= 127) return false;
    return true;
}
static bool valid_selection(const ha_client_selected_entities_t *selection)
{
    if(!selection || selection->count > HA_CLIENT_MAX_SELECTED) return false;
    for(size_t i = 0; i < selection->count; ++i) {
        if(!memchr(selection->entity_ids[i], 0, HA_CLIENT_ENTITY_ID_MAX) ||
           !valid_entity_id(selection->entity_ids[i])) return false;
        for(size_t j = 0; j < i; ++j)
            if(!strcmp(selection->entity_ids[i], selection->entity_ids[j])) return false;
    }
    return true;
}
static cJSON *parse_json(const char *data, size_t size)
{
    const char *end = NULL;
    cJSON *root = cJSON_ParseWithLengthOpts(data, size + 1, &end, 1);
    if(root && end != data + size) { cJSON_Delete(root); return NULL; }
    return root;
}
/* Same directory + rename convention as ui_prefs, separate 0600 secret file.
 * Shared settings.conf is deliberately not used for a bearer secret. */
static ha_client_error_t persist(const credentials_t *credentials,
                                  const ha_client_selected_entities_t *selected)
{
    cJSON *root = cJSON_CreateObject(), *array = cJSON_CreateArray();
    if(!root || !array) { cJSON_Delete(root); cJSON_Delete(array); return HA_CLIENT_ERROR_NO_MEMORY; }
    if(!cJSON_AddItemToObject(root, "selected_entities", array)) {
        cJSON_Delete(root); cJSON_Delete(array); return HA_CLIENT_ERROR_NO_MEMORY;
    }
    bool ok = cJSON_AddStringToObject(root, "base_url", credentials->url) &&
              cJSON_AddStringToObject(root, "token", credentials->token);
    for(size_t i = 0; ok && i < selected->count; ++i) {
        cJSON *id = cJSON_CreateString(selected->entity_ids[i]);
        ok = id && cJSON_AddItemToArray(array, id);
        if(!ok) cJSON_Delete(id);
    }
    char *text = ok ? cJSON_PrintUnformatted(root) : NULL;
    /* Erase cJSON's token copy before freeing. */
    cJSON *secret = cJSON_GetObjectItemCaseSensitive(root, "token");
    if(secret && secret->valuestring) wipe(secret->valuestring, strlen(secret->valuestring));
    cJSON_Delete(root);
    if(!text) return HA_CLIENT_ERROR_NO_MEMORY;
    ha_client_error_t error = HA_CLIENT_ERROR_STORAGE;
    char temporary[sizeof(client.path) + 16];
    snprintf(temporary, sizeof(temporary), "%s.XXXXXX", client.path);
    if(!strcmp(client.path, HA_DEFAULT_PATH)) {
        if(mkdir("/root/app-data",0700) && errno!=EEXIST) goto cleanup;
    }
    int fd = mkstemp(temporary);
    if(fd < 0) goto cleanup;
    size_t length = strlen(text), offset = 0;
    if(fchmod(fd, 0600)) goto close_file;
    while(offset < length) {
        ssize_t written = write(fd, text + offset, length - offset);
        if(written < 0 && errno == EINTR) continue;
        if(written <= 0) goto close_file;
        offset += (size_t)written;
    }
    if(fsync(fd)) goto close_file;
    if(close(fd)) { fd = -1; goto close_file; }
    fd = -1;
    if(rename(temporary, client.path)) goto close_file;
    remember_config_stamp();
    error = HA_CLIENT_OK;
close_file:
    if(fd >= 0) close(fd);
    if(error != HA_CLIENT_OK) unlink(temporary);
cleanup:
    wipe(text, strlen(text)); cJSON_free(text);
    return error;
}
static ha_client_error_t load_config(void)
{
    int fd=open(client.path,O_RDONLY|O_NOFOLLOW|O_CLOEXEC);
    FILE *file = fd<0 ? NULL : fdopen(fd,"rb");
    if(fd>=0&&!file)close(fd);
    if(!file) return errno == ENOENT ? HA_CLIENT_OK : HA_CLIENT_ERROR_STORAGE;
    char data[32768];
    size_t size = fread(data, 1, sizeof(data) - 1, file);
    bool bad = ferror(file) || !feof(file);
    fclose(file); data[size] = 0;
    cJSON *root = bad ? NULL : parse_json(data, size);
    credentials_t credentials = {0};
    ha_client_selected_entities_t selected = {0};
    const char *url = string_field(root, "base_url"), *token = string_field(root, "token");
    const cJSON *array = field(root, "selected_entities");
    bool ok = cJSON_IsObject(root) && url && token && valid_token(token) &&
              cJSON_IsArray(array) && cJSON_GetArraySize(array) <= HA_CLIENT_MAX_SELECTED;
    if(ok && url[0]) ok = normalize_url(url, credentials.url) == HA_CLIENT_OK && token[0];
    if(ok && !url[0] && token[0]) ok = false;
    if(ok) {
        copy_text(credentials.token, sizeof(credentials.token), token);
        const cJSON *id;
        cJSON_ArrayForEach(id, array) {
            if(!cJSON_IsString(id) || !valid_entity_id(id->valuestring)) { ok = false; break; }
            copy_text(selected.entity_ids[selected.count++], HA_CLIENT_ENTITY_ID_MAX, id->valuestring);
        }
        ok = ok && valid_selection(&selected);
    }
    if(ok) { client.credentials = credentials; client.selected = selected; }
    cJSON *secret = cJSON_GetObjectItemCaseSensitive(root, "token");
    if(secret && secret->valuestring) wipe(secret->valuestring, strlen(secret->valuestring));
    wipe(data, sizeof(data)); wipe(&credentials, sizeof(credentials)); cJSON_Delete(root);
    return ok ? HA_CLIENT_OK : HA_CLIENT_ERROR_STORAGE;
}
typedef struct { char *data; size_t size; ha_client_error_t error; } response_t;
static size_t receive_data(void *data, size_t size, size_t count, void *context)
{
    response_t *response = context;
    if(size && count > HA_RESPONSE_MAX / size) { response->error = HA_CLIENT_ERROR_LIMIT; return 0; }
    size_t bytes = size * count;
    if(bytes > HA_RESPONSE_MAX - response->size) { response->error = HA_CLIENT_ERROR_LIMIT; return 0; }
    char *buffer = realloc(response->data, response->size + bytes + 1);
    if(!buffer) { response->error = HA_CLIENT_ERROR_NO_MEMORY; return 0; }
    response->data = buffer;
    memcpy(buffer + response->size, data, bytes);
    response->size += bytes; buffer[response->size] = 0;
    return bytes;
}
static int transfer_progress(void *unused, curl_off_t total_in, curl_off_t current_in,
                             curl_off_t total_out, curl_off_t current_out)
{
    (void)unused; (void)total_in; (void)current_in; (void)total_out; (void)current_out;
    pthread_mutex_lock(&client.lock);
    bool stopping = client.stopping;
    pthread_mutex_unlock(&client.lock);
    return stopping ? 1 : 0;
}
static ha_client_error_t http_json(const credentials_t *credentials, const char *path,
                                    const char *body, cJSON **out, int *status)
{
    *status = 0;
    if(out) *out = NULL;
    CURL *curl = curl_easy_init();
    if(!curl) return HA_CLIENT_ERROR_NO_MEMORY;
    char url[HA_CLIENT_URL_MAX + 128], authorization[HA_CLIENT_TOKEN_MAX + 32];
    snprintf(url, sizeof(url), "%s%s", credentials->url, path);
    snprintf(authorization, sizeof(authorization), "Authorization: Bearer %s", credentials->token);
    struct curl_slist *headers = curl_slist_append(NULL, authorization);
    wipe(authorization, sizeof(authorization));
    if(!headers) { curl_easy_cleanup(curl); return HA_CLIENT_ERROR_NO_MEMORY; }
    struct curl_slist *next = curl_slist_append(headers, "Content-Type: application/json");
    if(!next) { wipe(headers->data, strlen(headers->data)); curl_slist_free_all(headers); curl_easy_cleanup(curl); return HA_CLIENT_ERROR_NO_MEMORY; }
    headers = next;
    response_t response = {0};
    curl_easy_setopt(curl, CURLOPT_URL, url);
    curl_easy_setopt(curl, CURLOPT_HTTPHEADER, headers);
    curl_easy_setopt(curl, CURLOPT_PROTOCOLS_STR, "http,https");
    curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 0L);
    curl_easy_setopt(curl, CURLOPT_SSL_VERIFYPEER, 1L);
    curl_easy_setopt(curl, CURLOPT_SSL_VERIFYHOST, 2L);
    curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L);
    curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT, (long)client.timeout);
    curl_easy_setopt(curl, CURLOPT_TIMEOUT, (long)client.timeout);
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, receive_data);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, &response);
    curl_easy_setopt(curl, CURLOPT_USERAGENT, "K230-HomeAssistant/1");
    curl_easy_setopt(curl, CURLOPT_NOPROGRESS, 0L);
    curl_easy_setopt(curl, CURLOPT_XFERINFOFUNCTION, transfer_progress);
    if(body) curl_easy_setopt(curl, CURLOPT_POSTFIELDS, body);
    CURLcode result = curl_easy_perform(curl);
    long code = 0;
    curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &code);
    *status = (int)code;
    ha_client_error_t error = HA_CLIENT_OK;
    if(response.error) error = response.error;
    else if(result == CURLE_ABORTED_BY_CALLBACK) error = HA_CLIENT_ERROR_CANCELLED;
    else if(result == CURLE_OPERATION_TIMEDOUT) error = HA_CLIENT_ERROR_TIMEOUT;
    else if(result == CURLE_PEER_FAILED_VERIFICATION || result == CURLE_SSL_CONNECT_ERROR ||
            result == CURLE_SSL_CACERT_BADFILE || result == CURLE_SSL_CERTPROBLEM) error = HA_CLIENT_ERROR_TLS;
    else if(result != CURLE_OK) error = HA_CLIENT_ERROR_NETWORK;
    else if(code == 401 || code == 403) error = HA_CLIENT_ERROR_AUTH;
    else if(code >= 300 && code < 400) error = HA_CLIENT_ERROR_REDIRECT;
    else if(code < 200 || code >= 300) error = code == 404 ? HA_CLIENT_ERROR_NOT_FOUND : HA_CLIENT_ERROR_HTTP;
    if(error == HA_CLIENT_OK && out) {
        *out = response.data ? parse_json(response.data, response.size) : NULL;
        if(!*out) error = HA_CLIENT_ERROR_JSON;
    }
    free(response.data);
    curl_easy_cleanup(curl);
    wipe(headers->data, strlen(headers->data)); curl_slist_free_all(headers);
    return error;
}
static bool dimmable(const cJSON *attributes)
{
    const cJSON *modes = field(attributes, "supported_color_modes"), *mode;
    if(cJSON_IsArray(modes)) {
        cJSON_ArrayForEach(mode, modes) {
            if(!cJSON_IsString(mode)) continue;
            const char *s = mode->valuestring;
            if(!strcmp(s,"brightness") || !strcmp(s,"color_temp") || !strcmp(s,"hs") ||
               !strcmp(s,"xy") || !strcmp(s,"rgb") || !strcmp(s,"rgbw") || !strcmp(s,"rgbww")) return true;
        }
        return false;
    }
    ha_client_number_t features = number_field(attributes, "supported_features");
    return features.present && features.value >= 0 && features.value <= UINT32_MAX && ((uint32_t)features.value & 1);
}
static ha_client_error_t fetch_snapshot(const credentials_t *credentials,
                                       ha_client_snapshot_t *snapshot, int *status)
{
    cJSON *config = NULL, *states = NULL;
    ha_client_error_t error = http_json(credentials, "/api/config", NULL, &config, status);
    if(error) return error;
    if(!cJSON_IsObject(config)) { cJSON_Delete(config); return HA_CLIENT_ERROR_JSON; }
    char unit[16];
    copy_text(unit, sizeof(unit), string_field(field(config, "unit_system"), "temperature"));
    cJSON_Delete(config);
    error = http_json(credentials, "/api/states", NULL, &states, status);
    if(error) return error;
    if(!cJSON_IsArray(states)) { cJSON_Delete(states); return HA_CLIENT_ERROR_JSON; }
    size_t count = (size_t)cJSON_GetArraySize(states);
    if(count > HA_CLIENT_MAX_ENTITIES) { cJSON_Delete(states); return HA_CLIENT_ERROR_LIMIT; }
    ha_client_entity_t *entities = count ? calloc(count, sizeof(*entities)) : NULL;
    if(count && !entities) { cJSON_Delete(states); return HA_CLIENT_ERROR_NO_MEMORY; }
    const cJSON *state;
    size_t index = 0;
    cJSON_ArrayForEach(state, states) {
        const char *id = string_field(state, "entity_id"), *value = string_field(state, "state");
        const cJSON *attrs = field(state, "attributes");
        if(!valid_entity_id(id) || !value || !cJSON_IsObject(attrs)) { error = HA_CLIENT_ERROR_JSON; break; }
        ha_client_entity_t *entity = &entities[index++];
        copy_text(entity->entity_id, sizeof(entity->entity_id), id);
        copy_text(entity->state, sizeof(entity->state), value);
        const char *name = string_field(attrs, "friendly_name");
        copy_text(entity->name, sizeof(entity->name), name ? name : id);
        entity->available = strcmp(value, "unavailable") && strcmp(value, "unknown");
        ha_client_number_t feature = number_field(attrs, "supported_features");
        uint32_t features = feature.present && feature.value >= 0 && feature.value <= UINT32_MAX ? (uint32_t)feature.value : 0;
        if(domain_is(id, "light") || domain_is(id, "switch")) {
            entity->capabilities |= HA_CLIENT_CAP_POWER;
            entity->power_known = !strcmp(value, "on") || !strcmp(value, "off");
            entity->power_on = !strcmp(value, "on");
        }
        if(domain_is(id, "light")) {
            if(dimmable(attrs)) entity->capabilities |= HA_CLIENT_CAP_BRIGHTNESS;
            entity->brightness = number_field(attrs, "brightness");
            if(entity->brightness.value < 0 || entity->brightness.value > 255) entity->brightness.present = false;
        }
        if(domain_is(id, "cover")) {
            if(features & 4) entity->capabilities |= HA_CLIENT_CAP_COVER_POSITION;
            entity->cover_position = number_field(attrs, "current_position");
            if(entity->cover_position.value < 0 || entity->cover_position.value > 100) entity->cover_position.present = false;
        }
        if(domain_is(id, "climate")) {
            if(features & 1) entity->capabilities |= HA_CLIENT_CAP_TEMPERATURE;
            entity->target_temperature = number_field(attrs, "temperature");
            entity->min_temperature = number_field(attrs, "min_temp");
            entity->max_temperature = number_field(attrs, "max_temp");
            entity->temperature_step = number_field(attrs, "target_temp_step");
            if(entity->temperature_step.present && entity->temperature_step.value <= 0) entity->temperature_step.present = false;
            const char *entity_unit = string_field(attrs, "temperature_unit");
            copy_text(entity->temperature_unit, sizeof(entity->temperature_unit), entity_unit ? entity_unit : unit);
        }
    }
    cJSON_Delete(states);
    if(error) { free(entities); return error; }
    memset(snapshot, 0, sizeof(*snapshot));
    snapshot->entities = entities; snapshot->entity_count = count;
    snapshot->last_success_unix_ms = milliseconds(CLOCK_REALTIME);
    snapshot->connection = HA_CLIENT_CONNECTION_CONNECTED;
    snapshot->http_status = *status;
    return HA_CLIENT_OK;
}
/* Called only with client.lock held. */
static void publish(ha_client_snapshot_t *snapshot)
{
    free(client.snapshot.entities);
    client.snapshot = *snapshot;
    client.snapshot.config_generation = generation_counter;
    client.snapshot.version = ++version_counter;
    client.success_monotonic_ms = milliseconds(CLOCK_MONOTONIC);
    snapshot->entities = NULL;
}
static void publish_error(ha_client_error_t error, int status)
{
    client.snapshot.error = error; client.snapshot.http_status = status;
    client.snapshot.stale = true;
    client.snapshot.connection = error == HA_CLIENT_ERROR_NOT_CONFIGURED ? HA_CLIENT_CONNECTION_UNCONFIGURED :
        error == HA_CLIENT_ERROR_AUTH ? HA_CLIENT_CONNECTION_AUTH_FAILED :
        (error == HA_CLIENT_ERROR_NETWORK || error == HA_CLIENT_ERROR_TIMEOUT) ? HA_CLIENT_CONNECTION_OFFLINE : HA_CLIENT_CONNECTION_ERROR;
    client.snapshot.version = ++version_counter;
}
static ha_client_error_t service_control(const request_t *request, const credentials_t *credentials, int *status)
{
    ha_client_entity_t entity = {0};
    bool found = false;
    pthread_mutex_lock(&client.lock);
    for(size_t i = 0; i < client.snapshot.entity_count; ++i) {
        if(!strcmp(client.snapshot.entities[i].entity_id, request->entity_id)) {
            entity = client.snapshot.entities[i]; found = true; break;
        }
    }
    pthread_mutex_unlock(&client.lock);
    if(!found) return HA_CLIENT_ERROR_NOT_FOUND;
    if(!entity.available) return HA_CLIENT_ERROR_UNAVAILABLE;
    const char *path = NULL, *key = NULL;
    uint32_t capability = 0;
    switch(request->result.action) {
    case HA_CLIENT_ACTION_POWER:
        capability = HA_CLIENT_CAP_POWER;
        if(domain_is(entity.entity_id, "light")) path = request->value ? "/api/services/light/turn_on" : "/api/services/light/turn_off";
        else if(domain_is(entity.entity_id, "switch")) path = request->value ? "/api/services/switch/turn_on" : "/api/services/switch/turn_off";
        break;
    case HA_CLIENT_ACTION_BRIGHTNESS:
        capability = HA_CLIENT_CAP_BRIGHTNESS; path = "/api/services/light/turn_on"; key = "brightness"; break;
    case HA_CLIENT_ACTION_COVER_POSITION:
        capability = HA_CLIENT_CAP_COVER_POSITION; path = "/api/services/cover/set_cover_position"; key = "position"; break;
    case HA_CLIENT_ACTION_TEMPERATURE:
        capability = HA_CLIENT_CAP_TEMPERATURE; path = "/api/services/climate/set_temperature"; key = "temperature";
        if((entity.min_temperature.present && request->value < entity.min_temperature.value) ||
           (entity.max_temperature.present && request->value > entity.max_temperature.value)) return HA_CLIENT_ERROR_INVALID_ARGUMENT;
        break;
    default: return HA_CLIENT_ERROR_INVALID_ARGUMENT;
    }
    if(!path || !(entity.capabilities & capability)) return HA_CLIENT_ERROR_UNSUPPORTED;
    cJSON *body = cJSON_CreateObject();
    if(!body) return HA_CLIENT_ERROR_NO_MEMORY;
    bool ok = cJSON_AddStringToObject(body, "entity_id", entity.entity_id) != NULL;
    if(key) ok = ok && cJSON_AddNumberToObject(body, key, request->value);
    char *text = ok ? cJSON_PrintUnformatted(body) : NULL;
    cJSON_Delete(body);
    if(!text) return HA_CLIENT_ERROR_NO_MEMORY;
    ha_client_error_t error = http_json(credentials, path, text, NULL, status);
    cJSON_free(text);
    return error;
}
static void *worker_main(void *unused)
{
    (void)unused;
    uint64_t next_refresh = 0;
    pthread_mutex_lock(&client.lock);
    while(!client.stopping) {
        struct stat stamp;
        if(!stat(client.path,&stamp) && S_ISREG(stamp.st_mode) &&
           (stamp.st_ino!=config_stamp.st_ino || stamp.st_size!=config_stamp.st_size ||
            stamp.st_mtim.tv_sec!=config_stamp.st_mtim.tv_sec || stamp.st_mtim.tv_nsec!=config_stamp.st_mtim.tv_nsec)) {
            /* Invalid/incomplete MTP writes keep the last working credentials.
             * Retry after the next write; no secret or parser input is logged. */
            config_stamp=stamp;
            if(load_config()==HA_CLIENT_OK) {
                chmod(client.path,0600);
                memset(&client.snapshot,0,sizeof(client.snapshot));
                client.snapshot.config_generation=++generation_counter;
                client.snapshot.version=++version_counter;client.snapshot.stale=true;
                client.snapshot.connection=HA_CLIENT_CONNECTION_CONNECTING;next_refresh=0;
            }
        }
        request_t *slot = NULL;
        for(size_t i = 0; i < HA_CLIENT_MAX_REQUESTS; ++i) {
            request_t *candidate = &client.requests[i];
            if(candidate->occupied && candidate->result.state == HA_CLIENT_REQUEST_PENDING &&
               (!slot || candidate->result.id < slot->result.id)) slot = candidate;
        }
        uint64_t now = milliseconds(CLOCK_MONOTONIC);
        if(!slot && (!client.credentials.url[0] || now < next_refresh)) {
            struct timespec deadline;
            clock_gettime(CLOCK_REALTIME, &deadline); deadline.tv_sec += 1;
            pthread_cond_timedwait(&client.wake, &client.lock, &deadline);
            continue;
        }
        request_t request = {0};
        if(slot) { slot->result.state = HA_CLIENT_REQUEST_RUNNING; request = *slot; wipe(&slot->candidate, sizeof(slot->candidate)); }
        else { request.result.action = HA_CLIENT_ACTION_REFRESH; request.generation = generation_counter; }
        credentials_t credentials = client.credentials;
        bool candidate = request.result.action == HA_CLIENT_ACTION_TEST || request.result.action == HA_CLIENT_ACTION_SAVE_CONFIG;
        if(candidate) credentials = request.candidate;
        ha_client_error_t error = HA_CLIENT_OK;
        if(request.generation != generation_counter) error = HA_CLIENT_ERROR_CONFIG_CHANGED;
        else if(!credentials.url[0] || !credentials.token[0]) error = HA_CLIENT_ERROR_NOT_CONFIGURED;
        if(!candidate && !error && !client.snapshot.entity_count) {
            client.snapshot.connection = HA_CLIENT_CONNECTION_CONNECTING;
            client.snapshot.version = ++version_counter;
        }
        pthread_mutex_unlock(&client.lock);
        int status = 0;
        ha_client_snapshot_t snapshot = {0};
        bool control = request.result.action >= HA_CLIENT_ACTION_POWER;
        if(!error && control) error = service_control(&request, &credentials, &status);
        bool service_ok = !error;
        if(!error) error = fetch_snapshot(&credentials, &snapshot, &status);
        pthread_mutex_lock(&client.lock);
        if(client.stopping) error = HA_CLIENT_ERROR_CANCELLED;
        if(!error && request.result.action == HA_CLIENT_ACTION_SAVE_CONFIG) {
            bool changed_server = strcmp(credentials.url, client.credentials.url) != 0;
            ha_client_selected_entities_t empty = {0};
            error = persist(&credentials, changed_server ? &empty : &client.selected);
            if(!error) {
                wipe(&client.credentials, sizeof(client.credentials)); client.credentials = credentials;
                if(changed_server) client.selected = empty;
                ++generation_counter;
                publish(&snapshot);
            }
        }
        else if(!candidate && !error) publish(&snapshot);
        else if(!candidate && error && error != HA_CLIENT_ERROR_CONFIG_CHANGED &&
                error != HA_CLIENT_ERROR_CANCELLED && (!control || service_ok || error == HA_CLIENT_ERROR_AUTH ||
                 error == HA_CLIENT_ERROR_NETWORK || error == HA_CLIENT_ERROR_TIMEOUT || error == HA_CLIENT_ERROR_TLS)) publish_error(error, status);
        if(slot) {
            slot->result.state = HA_CLIENT_REQUEST_DONE; slot->result.error = error;
            slot->result.http_status = status; slot->result.snapshot_version = client.snapshot.version;
        }
        if(!candidate || request.result.action == HA_CLIENT_ACTION_SAVE_CONFIG)
            next_refresh = milliseconds(CLOCK_MONOTONIC) + (uint64_t)client.interval * 1000;
        free(snapshot.entities); wipe(&credentials, sizeof(credentials)); wipe(&request, sizeof(request));
    }
    pthread_mutex_unlock(&client.lock);
    return NULL;
}
ha_client_error_t ha_client_init(const ha_client_options_t *options)
{
    if(client.initialized) return HA_CLIENT_OK;
    unsigned interval = options && options->refresh_interval_seconds ? options->refresh_interval_seconds : 15;
    unsigned timeout = options && options->timeout_seconds ? options->timeout_seconds : 10;
    const char *path = options && options->config_path ? options->config_path : HA_DEFAULT_PATH;
    if(interval > 3600 || timeout > 120 || !path[0] || strlen(path) >= sizeof(client.path)) return HA_CLIENT_ERROR_INVALID_ARGUMENT;
    if(curl_global_init(CURL_GLOBAL_DEFAULT) != CURLE_OK) return HA_CLIENT_ERROR_NETWORK;
    pthread_mutex_lock(&client.lock);
    copy_text(client.path, sizeof(client.path), path);
    client.interval = interval; client.timeout = timeout; client.stopping = false;
    ha_client_error_t error;
    if(!strcmp(path,HA_DEFAULT_PATH) && access(path,F_OK) && !access(HA_LEGACY_PATH,F_OK)) {
        copy_text(client.path,sizeof(client.path),HA_LEGACY_PATH);error=load_config();
        copy_text(client.path,sizeof(client.path),path);
        if(!error)error=persist(&client.credentials,&client.selected);
    } else error=load_config();
    remember_config_stamp();
    client.snapshot.config_generation = ++generation_counter;
    client.snapshot.version = ++version_counter;
    client.snapshot.stale = true;
    client.snapshot.connection = client.credentials.url[0] ? HA_CLIENT_CONNECTION_CONNECTING : HA_CLIENT_CONNECTION_UNCONFIGURED;
    client.snapshot.error = error;
    client.initialized = true;
    if(pthread_create(&client.worker, NULL, worker_main, NULL)) {
        client.initialized = false; wipe(&client.credentials, sizeof(client.credentials));
        pthread_mutex_unlock(&client.lock); return HA_CLIENT_ERROR_NO_MEMORY;
    }
    pthread_mutex_unlock(&client.lock);
    return error;
}
void ha_client_shutdown(void)
{
    if(!client.initialized) return;
    pthread_mutex_lock(&client.lock); client.stopping = true; pthread_cond_signal(&client.wake); pthread_mutex_unlock(&client.lock);
    pthread_join(client.worker, NULL);
    pthread_mutex_lock(&client.lock);
    wipe(&client.credentials, sizeof(client.credentials)); wipe(client.requests, sizeof(client.requests));
    memset(&client.selected, 0, sizeof(client.selected));
    free(client.snapshot.entities); memset(&client.snapshot, 0, sizeof(client.snapshot));
    client.initialized = false; client.success_monotonic_ms = 0;
    pthread_mutex_unlock(&client.lock);
    /* libcurl global lifetime is process-wide; other launcher clients may use it. */
}
ha_client_error_t ha_client_get_config(ha_client_config_t *out)
{
    if(!out) return HA_CLIENT_ERROR_INVALID_ARGUMENT;
    pthread_mutex_lock(&client.lock);
    if(!client.initialized) { pthread_mutex_unlock(&client.lock); return HA_CLIENT_ERROR_NOT_INITIALIZED; }
    copy_text(out->base_url, sizeof(out->base_url), client.credentials.url);
    out->token_configured = client.credentials.token[0] != 0;
    pthread_mutex_unlock(&client.lock); return HA_CLIENT_OK;
}
static ha_client_request_id_t submit(ha_client_action_t action, const char *url, const char *token,
                                     const char *entity_id, double value, ha_client_error_t *out_error)
{
    ha_client_error_t error = HA_CLIENT_OK;
    request_t request = {0};
    request.result.action = action; request.value = value;
    bool candidate = action == HA_CLIENT_ACTION_TEST || action == HA_CLIENT_ACTION_SAVE_CONFIG;
    if(candidate) {
        error = normalize_url(url, request.candidate.url);
        if(!valid_token(token)) error = HA_CLIENT_ERROR_INVALID_ARGUMENT;
        if(!error) copy_text(request.candidate.token, sizeof(request.candidate.token), token);
    } else if(action >= HA_CLIENT_ACTION_POWER) {
        if(!valid_entity_id(entity_id) || !isfinite(value) ||
           (action == HA_CLIENT_ACTION_BRIGHTNESS && (value < 0 || value > 255)) ||
           (action == HA_CLIENT_ACTION_COVER_POSITION && (value < 0 || value > 100))) error = HA_CLIENT_ERROR_INVALID_ARGUMENT;
        if(!error) copy_text(request.entity_id, sizeof(request.entity_id), entity_id);
    }
    ha_client_request_id_t id = 0;
    pthread_mutex_lock(&client.lock);
    if(!error && !client.initialized) error = HA_CLIENT_ERROR_NOT_INITIALIZED;
    if(!error && candidate && !request.candidate.token[0]) {
        if(strcmp(request.candidate.url, client.credentials.url) || !client.credentials.token[0]) error = HA_CLIENT_ERROR_TOKEN_REQUIRED;
        else copy_text(request.candidate.token, sizeof(request.candidate.token), client.credentials.token);
    }
    if(!error && !candidate && !client.credentials.url[0]) error = HA_CLIENT_ERROR_NOT_CONFIGURED;
    if(!error) {
        error = HA_CLIENT_ERROR_BUSY;
        for(size_t i = 0; i < HA_CLIENT_MAX_REQUESTS; ++i) if(!client.requests[i].occupied) {
            request.occupied = true; request.generation = generation_counter;
            request.result.id = id = next_id++;
            request.result.state = HA_CLIENT_REQUEST_PENDING;
            client.requests[i] = request; error = HA_CLIENT_OK; pthread_cond_signal(&client.wake); break;
        }
    }
    pthread_mutex_unlock(&client.lock); wipe(&request, sizeof(request));
    if(out_error) *out_error = error;
    return id;
}
ha_client_request_id_t ha_client_test_connection(const char *url, const char *token, ha_client_error_t *error)
{ return submit(HA_CLIENT_ACTION_TEST, url, token, NULL, 0, error); }
ha_client_request_id_t ha_client_save_config(const char *url, const char *token, ha_client_error_t *error)
{ return submit(HA_CLIENT_ACTION_SAVE_CONFIG, url, token, NULL, 0, error); }
ha_client_request_id_t ha_client_refresh(ha_client_error_t *error)
{ return submit(HA_CLIENT_ACTION_REFRESH, NULL, NULL, NULL, 0, error); }
ha_client_request_id_t ha_client_set_entity_power(const char *id, bool on, ha_client_error_t *error)
{ return submit(HA_CLIENT_ACTION_POWER, NULL, NULL, id, on, error); }
ha_client_request_id_t ha_client_set_light_brightness(const char *id, unsigned brightness, ha_client_error_t *error)
{ return submit(HA_CLIENT_ACTION_BRIGHTNESS, NULL, NULL, id, brightness, error); }
ha_client_request_id_t ha_client_set_cover_position(const char *id, unsigned position, ha_client_error_t *error)
{ return submit(HA_CLIENT_ACTION_COVER_POSITION, NULL, NULL, id, position, error); }
ha_client_request_id_t ha_client_set_climate_temperature(const char *id, double temperature, ha_client_error_t *error)
{ return submit(HA_CLIENT_ACTION_TEMPERATURE, NULL, NULL, id, temperature, error); }
ha_client_error_t ha_client_get_snapshot(ha_client_snapshot_t *out)
{
    if(!out) return HA_CLIENT_ERROR_INVALID_ARGUMENT;
    pthread_mutex_lock(&client.lock);
    if(!client.initialized) { pthread_mutex_unlock(&client.lock); return HA_CLIENT_ERROR_NOT_INITIALIZED; }
    if(!client.snapshot.stale && (!client.success_monotonic_ms ||
       milliseconds(CLOCK_MONOTONIC) - client.success_monotonic_ms > (uint64_t)client.interval * 2000)) {
        client.snapshot.stale = true;
        client.snapshot.version = ++version_counter;
    }
    ha_client_snapshot_t snapshot = client.snapshot;
    snapshot.entities = NULL;
    if(snapshot.entity_count) {
        snapshot.entities = malloc(snapshot.entity_count * sizeof(*snapshot.entities));
        if(!snapshot.entities) { pthread_mutex_unlock(&client.lock); return HA_CLIENT_ERROR_NO_MEMORY; }
        memcpy(snapshot.entities, client.snapshot.entities, snapshot.entity_count * sizeof(*snapshot.entities));
    }
    *out = snapshot;
    pthread_mutex_unlock(&client.lock); return HA_CLIENT_OK;
}
void ha_client_release_snapshot(ha_client_snapshot_t *snapshot)
{ if(snapshot) { free(snapshot->entities); memset(snapshot, 0, sizeof(*snapshot)); } }
ha_client_error_t ha_client_get_request_result(ha_client_request_id_t id, ha_client_request_result_t *out)
{
    if(!out || !id) return HA_CLIENT_ERROR_INVALID_ARGUMENT;
    ha_client_error_t error = HA_CLIENT_ERROR_NOT_FOUND;
    pthread_mutex_lock(&client.lock);
    if(!client.initialized) error = HA_CLIENT_ERROR_NOT_INITIALIZED;
    else for(size_t i = 0; i < HA_CLIENT_MAX_REQUESTS; ++i) if(client.requests[i].occupied && client.requests[i].result.id == id) {
        *out = client.requests[i].result; error = HA_CLIENT_OK; break;
    }
    pthread_mutex_unlock(&client.lock); return error;
}
ha_client_error_t ha_client_release_request(ha_client_request_id_t id)
{
    ha_client_error_t error = HA_CLIENT_ERROR_NOT_FOUND;
    pthread_mutex_lock(&client.lock);
    if(!client.initialized) error = HA_CLIENT_ERROR_NOT_INITIALIZED;
    else for(size_t i = 0; i < HA_CLIENT_MAX_REQUESTS; ++i) if(client.requests[i].occupied && client.requests[i].result.id == id) {
        error = client.requests[i].result.state == HA_CLIENT_REQUEST_DONE ? HA_CLIENT_OK : HA_CLIENT_ERROR_BUSY;
        if(!error) wipe(&client.requests[i], sizeof(client.requests[i]));
        break;
    }
    pthread_mutex_unlock(&client.lock); return error;
}
ha_client_error_t ha_client_get_selected_entities(ha_client_selected_entities_t *out)
{
    if(!out) return HA_CLIENT_ERROR_INVALID_ARGUMENT;
    pthread_mutex_lock(&client.lock);
    ha_client_error_t error = client.initialized ? HA_CLIENT_OK : HA_CLIENT_ERROR_NOT_INITIALIZED;
    if(!error) *out = client.selected;
    pthread_mutex_unlock(&client.lock); return error;
}
ha_client_error_t ha_client_set_selected_entities(const ha_client_selected_entities_t *selection)
{
    if(!valid_selection(selection)) return HA_CLIENT_ERROR_INVALID_ARGUMENT;
    pthread_mutex_lock(&client.lock);
    ha_client_error_t error = !client.initialized ? HA_CLIENT_ERROR_NOT_INITIALIZED : persist(&client.credentials, selection);
    if(!error) client.selected = *selection;
    pthread_mutex_unlock(&client.lock); return error;
}
const char *ha_client_error_string(ha_client_error_t error)
{
    static const char *const messages[] = {
        "OK", "Invalid argument", "Client not initialized", "Request slots full or request still running",
        "Out of memory", "Home Assistant not configured", "Enter token for this server", "Network unavailable",
        "Network timeout", "TLS certificate verification or handshake failed", "Authentication failed",
        "HTTP request failed", "Redirect refused", "Invalid server response", "Configuration storage failed",
        "Entity or request not found", "Entity unavailable", "Action unsupported", "Configuration changed",
        "Request cancelled", "Response limit exceeded"
    };
    return (unsigned)error < sizeof(messages) / sizeof(messages[0]) ? messages[error] : "Unknown error";
}
