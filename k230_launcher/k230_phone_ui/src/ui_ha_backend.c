#define _POSIX_C_SOURCE 200809L
#include "ui_ha_backend.h"
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#ifndef UI_HA_METADATA_PATH
#define UI_HA_METADATA_PATH "/root/.config/k230_phone_ui/home_assistant_cards.bin"
#endif

typedef struct {
    ui_ha_action_t action;
    char url[HA_CLIENT_URL_MAX], token[HA_CLIENT_TOKEN_MAX];
    char entity_id[HA_CLIENT_ENTITY_ID_MAX];
    double value;
    ui_ha_cards_t cards;
} ha_job_t;
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_t worker;
static int started, queued, stopping;
static ha_job_t job;
static ui_ha_view_t view;

static void erase(void *p, size_t n)
{
    volatile unsigned char *s = p;
    while(n--) *s++ = 0;
}

const char *ui_ha_error_text(ha_client_error_t error)
{
    switch(error) {
    case HA_CLIENT_OK: return "Completed";
    case HA_CLIENT_ERROR_INVALID_ARGUMENT: return "Check the server URL and input values";
    case HA_CLIENT_ERROR_NOT_INITIALIZED: return "Home Assistant service is not available";
    case HA_CLIENT_ERROR_BUSY: return "Another request is running. Try again shortly";
    case HA_CLIENT_ERROR_NOT_CONFIGURED: return "Configure your Home Assistant server";
    case HA_CLIENT_ERROR_TOKEN_REQUIRED: return "A new server requires an access token";
    case HA_CLIENT_ERROR_NETWORK: return "Cannot reach server. Check network and URL";
    case HA_CLIENT_ERROR_TIMEOUT: return "Connection timed out. Try again";
    case HA_CLIENT_ERROR_TLS: return "TLS certificate verification failed";
    case HA_CLIENT_ERROR_AUTH: return "Access denied. Replace the access token";
    case HA_CLIENT_ERROR_HTTP: return "Server returned an HTTP error";
    case HA_CLIENT_ERROR_REDIRECT: return "Use the server URL directly without redirects";
    case HA_CLIENT_ERROR_JSON: return "Server returned an invalid response";
    case HA_CLIENT_ERROR_STORAGE: return "Could not save settings. Check storage";
    case HA_CLIENT_ERROR_NOT_FOUND: return "Entity no longer exists on the server";
    case HA_CLIENT_ERROR_UNAVAILABLE: return "Entity is unavailable";
    case HA_CLIENT_ERROR_UNSUPPORTED: return "This control is not supported";
    case HA_CLIENT_ERROR_CONFIG_CHANGED: return "Server changed. Refresh and try again";
    case HA_CLIENT_ERROR_CANCELLED: return "Request cancelled";
    case HA_CLIENT_ERROR_LIMIT: return "Panel limit reached";
    default: return "Home Assistant request failed";
    }
}

#if defined(K230_HA_ENABLED)
typedef struct {
    char magic[8];
    char server[HA_CLIENT_URL_MAX];
    ui_ha_cards_t cards;
} card_file_t;

static int valid_text(const char *s, size_t n)
{
    return memchr(s, 0, n) != NULL;
}

static void load_cards(ui_ha_cards_t *out, const char *url)
{
    ha_client_selected_entities_t selected;
    card_file_t *disk = calloc(1, sizeof(*disk));
    FILE *fp;
    memset(out, 0, sizeof(*out));
    if(ha_client_get_selected_entities(&selected) != HA_CLIENT_OK) goto done;
    fp = fopen(UI_HA_METADATA_PATH, "rb");
    if(fp) {
        if(!disk || fread(disk, sizeof(*disk), 1, fp) != 1 ||
           memcmp(disk->magic, "HAUIv1", 7) ||
           !valid_text(disk->server, sizeof(disk->server)) ||
           strcmp(disk->server, url) || disk->cards.count > HA_CLIENT_MAX_SELECTED) {
            if(disk) memset(disk, 0, sizeof(*disk));
        }
        fclose(fp);
    }
    for(size_t i = 0; i < selected.count && i < HA_CLIENT_MAX_SELECTED; i++) {
        ui_ha_card_t *card = &out->cards[out->count++];
        snprintf(card->entity_id, sizeof(card->entity_id), "%s", selected.entity_ids[i]);
        for(size_t j = 0; disk && j < disk->cards.count; j++) {
            ui_ha_card_t *saved = &disk->cards.cards[j];
            if(valid_text(saved->entity_id, sizeof(saved->entity_id)) &&
               valid_text(saved->label, sizeof(saved->label)) &&
               valid_text(saved->room, sizeof(saved->room)) &&
               !strcmp(card->entity_id, saved->entity_id)) {
                *card = *saved;
                break;
            }
        }
    }
done:
    free(disk);
}

static ha_client_error_t save_cards(const ui_ha_cards_t *cards, const char *url)
{
    char tmp[sizeof(UI_HA_METADATA_PATH) + 8];
    card_file_t *disk;
    ha_client_selected_entities_t selected, previous;
    ha_client_error_t error;
    FILE *fp;
    int ok;
    if(cards->count > HA_CLIENT_MAX_SELECTED) return HA_CLIENT_ERROR_LIMIT;
    memset(&selected, 0, sizeof(selected));
    selected.count = cards->count;
    for(size_t i = 0; i < cards->count; i++)
        snprintf(selected.entity_ids[i], HA_CLIENT_ENTITY_ID_MAX, "%s", cards->cards[i].entity_id);
    disk = calloc(1, sizeof(*disk));
    if(!disk) return HA_CLIENT_ERROR_NO_MEMORY;
    memcpy(disk->magic, "HAUIv1", 7);
    snprintf(disk->server, sizeof(disk->server), "%s", url);
    disk->cards = *cards;
    snprintf(tmp, sizeof(tmp), "%s.tmp", UI_HA_METADATA_PATH);
    /* Core init/save owns creation of the shared config directory. */
    fp = fopen(tmp, "wb");
    if(!fp) { free(disk); return HA_CLIENT_ERROR_STORAGE; }
    ok = fchmod(fileno(fp), S_IRUSR | S_IWUSR) == 0;
    if(fwrite(disk, sizeof(*disk), 1, fp) != 1 || fflush(fp) || fsync(fileno(fp))) ok = 0;
    if(fclose(fp)) ok = 0;
    free(disk);
    if(!ok) { unlink(tmp); return HA_CLIENT_ERROR_STORAGE; }
    error = ha_client_get_selected_entities(&previous);
    if(error == HA_CLIENT_OK) error = ha_client_set_selected_entities(&selected);
    if(error != HA_CLIENT_OK) { unlink(tmp); return error; }
    if(rename(tmp, UI_HA_METADATA_PATH)) {
        ha_client_set_selected_entities(&previous);
        unlink(tmp);
        return HA_CLIENT_ERROR_STORAGE;
    }
    return HA_CLIENT_OK;
}

static ha_client_request_id_t submit_core(const ha_job_t *task, ha_client_error_t *error)
{
    switch(task->action) {
    case UI_HA_TEST: return ha_client_test_connection(task->url, task->token, error);
    case UI_HA_SAVE: return ha_client_save_config(task->url, task->token, error);
    case UI_HA_REFRESH: return ha_client_refresh(error);
    case UI_HA_POWER: return ha_client_set_entity_power(task->entity_id, task->value != 0, error);
    case UI_HA_BRIGHTNESS: return ha_client_set_light_brightness(task->entity_id, (unsigned)task->value, error);
    case UI_HA_POSITION: return ha_client_set_cover_position(task->entity_id, (unsigned)task->value, error);
    case UI_HA_TEMPERATURE: return ha_client_set_climate_temperature(task->entity_id, task->value, error);
    default: *error = HA_CLIENT_ERROR_UNSUPPORTED; return 0;
    }
}
#endif

static void *run(void *unused)
{
    (void)unused;
#if defined(K230_HA_ENABLED)
    ha_client_error_t init_error = ha_client_init(NULL);
    ha_client_request_id_t request = 0;
    uint64_t snapshot_version = UINT64_MAX;
    ha_client_config_t config = {0};
    ui_ha_cards_t cards = {0};
    ha_client_get_config(&config);
    load_cards(&cards, config.base_url);
    pthread_mutex_lock(&lock);
    view.initialized = 1;
    view.config = config;
    view.cards = cards;
    view.result = init_error;
    view.revision++;
    pthread_mutex_unlock(&lock);
#endif
    for(;;) {
        ha_job_t task;
        int has_job;
        pthread_mutex_lock(&lock);
        if(stopping) { pthread_mutex_unlock(&lock); break; }
        has_job = queued;
        if(has_job) { task = job; erase(&job, sizeof(job)); queued = 0; }
        pthread_mutex_unlock(&lock);
#if defined(K230_HA_ENABLED)
        if(has_job) {
            ha_client_error_t error = HA_CLIENT_OK;
            if(task.action == UI_HA_CARDS) error = save_cards(&task.cards, config.base_url);
            else request = submit_core(&task, &error);
            if(task.action == UI_HA_CARDS || !request) {
                pthread_mutex_lock(&lock);
                if(error == HA_CLIENT_OK && task.action == UI_HA_CARDS) view.cards = task.cards;
                view.result = error;
                view.busy = 0;
                view.completed++;
                view.revision++;
                pthread_mutex_unlock(&lock);
            }
            erase(&task, sizeof(task));
        }
        if(request) {
            ha_client_request_result_t result;
            ha_client_error_t error = ha_client_get_request_result(request, &result);
            if(error != HA_CLIENT_OK || result.state == HA_CLIENT_REQUEST_DONE) {
                if(error == HA_CLIENT_OK) {
                    error = result.error;
                    ha_client_release_request(request);
                }
                request = 0;
                ha_client_get_config(&config);
                load_cards(&cards, config.base_url);
                pthread_mutex_lock(&lock);
                view.config = config;
                view.cards = cards;
                view.result = error;
                view.busy = 0;
                view.completed++;
                view.revision++;
                pthread_mutex_unlock(&lock);
            }
        }
        ha_client_snapshot_t snapshot = {0};
        if(ha_client_get_snapshot(&snapshot) == HA_CLIENT_OK) {
            if(snapshot.version != snapshot_version) {
                snapshot_version = snapshot.version;
                ha_client_get_config(&config);
                if(snapshot.config_generation != view.config_generation)load_cards(&cards,config.base_url);
                pthread_mutex_lock(&lock);
                view.config=config;view.cards=cards;
                view.connection = snapshot.connection;
                view.error = snapshot.error;
                view.stale = snapshot.stale;
                view.config_generation = snapshot.config_generation;
                view.entity_count = snapshot.entity_count < HA_CLIENT_MAX_ENTITIES ? snapshot.entity_count : HA_CLIENT_MAX_ENTITIES;
                if(view.entity_count) memcpy(view.entities, snapshot.entities, view.entity_count * sizeof(*snapshot.entities));
                view.revision++;
                pthread_mutex_unlock(&lock);
            }
            ha_client_release_snapshot(&snapshot);
        }
#else
        if(has_job) {
            erase(&task, sizeof(task));
            pthread_mutex_lock(&lock);
            view.result = HA_CLIENT_ERROR_NOT_INITIALIZED;
            view.busy = 0;
            view.completed++;
            view.revision++;
            pthread_mutex_unlock(&lock);
        }
#endif
        struct timespec delay = {0, 100000000};
        nanosleep(&delay, NULL);
    }
#if defined(K230_HA_ENABLED)
    ha_client_shutdown();
#endif
    return NULL;
}

void ui_ha_backend_start(void)
{
    pthread_mutex_lock(&lock);
    if(!started) {
        view.revision = 1;
        view.stale = 1;
#ifdef K230_HA_MOCK
        view.demo = 1;
#endif
        if(pthread_create(&worker, NULL, run, NULL) == 0) started = 1;
        else view.result = HA_CLIENT_ERROR_NO_MEMORY;
    }
    pthread_mutex_unlock(&lock);
}

int ui_ha_backend_read(uint64_t revision, ui_ha_view_t *out)
{
    int changed;
    pthread_mutex_lock(&lock);
    changed = revision != view.revision;
    if(changed) *out = view;
    pthread_mutex_unlock(&lock);
    return changed;
}

int ui_ha_backend_submit(ui_ha_action_t action, const char *url, const char *token,
                         const char *entity_id, double value, const ui_ha_cards_t *cards)
{
    int accepted = 0;
    pthread_mutex_lock(&lock);
    if(started && !view.busy) {
        memset(&job, 0, sizeof(job));
        job.action = action;
        snprintf(job.url, sizeof(job.url), "%s", url ? url : "");
        snprintf(job.token, sizeof(job.token), "%s", token ? token : "");
        snprintf(job.entity_id, sizeof(job.entity_id), "%s", entity_id ? entity_id : "");
        job.value = value;
        if(cards) job.cards = *cards;
        view.action = action;
        view.busy = queued = 1;
        view.revision++;
        accepted = 1;
    }
    pthread_mutex_unlock(&lock);
    return accepted;
}
#ifdef UI_HA_TESTING
void ui_ha_backend_stop(void)
{
    pthread_mutex_lock(&lock);
    stopping = 1;
    pthread_mutex_unlock(&lock);
    if(started) pthread_join(worker, NULL);
}
#endif
