#ifndef UI_HA_BACKEND_H
#define UI_HA_BACKEND_H
/* UI-private boundary. ha_client.h is the reviewed core API, unchanged from
 * core commit 9a1e765. Only this backend knows how the client is scheduled. */
#include "ha_client.h"
#define UI_HA_LABEL_MAX 128
#define UI_HA_ROOM_MAX 64
typedef struct {
    char entity_id[HA_CLIENT_ENTITY_ID_MAX];
    char label[UI_HA_LABEL_MAX];
    char room[UI_HA_ROOM_MAX];
} ui_ha_card_t;
typedef struct {
    size_t count;
    ui_ha_card_t cards[HA_CLIENT_MAX_SELECTED];
} ui_ha_cards_t;
typedef enum {
    UI_HA_TEST, UI_HA_SAVE, UI_HA_REFRESH, UI_HA_POWER,
    UI_HA_BRIGHTNESS, UI_HA_POSITION, UI_HA_TEMPERATURE, UI_HA_CARDS
} ui_ha_action_t;
typedef struct {
    uint64_t revision;
    uint64_t completed;
    int initialized, busy, demo;
    ui_ha_action_t action;
    ha_client_error_t result;
    ha_client_config_t config;
    ha_client_connection_t connection;
    ha_client_error_t error;
    int stale;
    uint64_t config_generation;
    size_t entity_count;
    ha_client_entity_t entities[HA_CLIENT_MAX_ENTITIES];
    ui_ha_cards_t cards;
} ui_ha_view_t;
/* UI calls are bounded memory operations, no network or filesystem access.
 * Secrets are copied into one private job and erased as soon as submitted. */
void ui_ha_backend_start(void);
int ui_ha_backend_read(uint64_t revision, ui_ha_view_t *out);
int ui_ha_backend_submit(ui_ha_action_t action, const char *url,
                         const char *token, const char *entity_id, double value,
                         const ui_ha_cards_t *cards);
const char *ui_ha_error_text(ha_client_error_t error);
#ifdef UI_HA_TESTING
void ui_ha_backend_stop(void);
#endif
#endif
