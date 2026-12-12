#include "ui_home_assistant.h"
#include "ui_ha_backend.h"
#include "ui_i18n.h"
#include "ui_input.h"
#include "ui_theme.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static ui_ha_view_t state;
static ui_ha_cards_t draft;
static lv_obj_t *root, *content, *status_label, *connection_label, *editor;
static lv_obj_t *entity_select, *entity_details, *name_button, *room_button;
static lv_timer_t *timer;
static int server_page, editing, edit_index = -1, editor_entity_count;
static char (*editor_entities)[HA_CLIENT_ENTITY_ID_MAX];
static ui_ha_card_t card_draft;
static char entity_caption[HA_CLIENT_NAME_MAX + 4];
static char room_filter[UI_HA_ROOM_MAX];
static char draft_url[HA_CLIENT_URL_MAX], draft_token[HA_CLIENT_TOKEN_MAX];
static char notice[192];
static uint64_t seen_completed, seen_generation;
static int config_dirty, redraw;

static void render(void);
static void render_editor(void);
static void wipe_token(void)
{
    volatile char *p = draft_token;
    for(size_t i = 0; i < sizeof(draft_token); i++) p[i] = 0;
}
static const ha_client_entity_t *find_entity(const char *id)
{
    for(size_t i = 0; i < state.entity_count; i++)
        if(!strcmp(state.entities[i].entity_id, id)) return &state.entities[i];
    return NULL;
}
static void set_notice(const char *text)
{
    if(text != notice) snprintf(notice, sizeof(notice), "%s", text ? text : "");
    if(status_label) {
        lv_label_set_text(status_label, ui_tr(notice));
        lv_obj_set_style_text_font(status_label, ui_font_for_text(ui_tr(notice), &lv_font_montserrat_16), 0);
    }
}
static lv_obj_t *text(lv_obj_t *parent, const char *value, int x, int y, int w, int size, uint32_t color)
{
    lv_obj_t *o = ui_label(parent, value, size == 22 ? &lv_font_montserrat_22 : size == 18 ? &lv_font_montserrat_18 : &lv_font_montserrat_16, color);
    lv_obj_set_pos(o, x, y);
    lv_obj_set_width(o, w);
    lv_label_set_long_mode(o, LV_LABEL_LONG_WRAP);
    return o;
}
static lv_obj_t *button(lv_obj_t *parent, const char *label, int x, int y, int w,
                        lv_event_cb_t cb, intptr_t data, int disabled)
{
    lv_obj_t *b = ui_command_button(parent, x, y, w, label, 0x3DA5FF);
    lv_obj_set_height(b, 48);
    lv_obj_t *caption = lv_obj_get_child(b, 0);
    lv_obj_set_width(caption, w - 20);
    lv_label_set_long_mode(caption, LV_LABEL_LONG_DOT);
    lv_obj_set_style_text_align(caption, LV_TEXT_ALIGN_CENTER, 0);
    if(cb) lv_obj_add_event_cb(b, cb, LV_EVENT_CLICKED, (void *)data);
    if(disabled) lv_obj_add_state(b, LV_STATE_DISABLED);
    return b;
}
static const char *connection_text(void)
{
    if(state.demo) return "Demo server";
    if(!state.initialized) return "Service unavailable";
    switch(state.connection) {
    case HA_CLIENT_CONNECTION_CONNECTED: return state.stale ? "Offline - showing saved state" : "Connected";
    case HA_CLIENT_CONNECTION_CONNECTING: return "Connecting...";
    case HA_CLIENT_CONNECTION_OFFLINE: return "Offline - showing saved state";
    case HA_CLIENT_CONNECTION_AUTH_FAILED: return "Access denied";
    case HA_CLIENT_CONNECTION_ERROR: return "Connection error";
    default: return "Not configured";
    }
}
static int controls_enabled(const ha_client_entity_t *entity)
{
    return entity && entity->available && !state.busy && !state.stale &&
           state.connection == HA_CLIENT_CONNECTION_CONNECTED;
}
static void close_editor(void)
{
    if(editor) lv_obj_delete(editor);
    editor = entity_select = entity_details = name_button = room_button = NULL;
    free(editor_entities);
    editor_entities = NULL;
}
static void switch_page(lv_event_t *e)
{
    server_page = (int)(intptr_t)lv_event_get_user_data(e);
    if(!server_page) wipe_token();
    if(server_page && !config_dirty) snprintf(draft_url, sizeof(draft_url), "%s", state.config.base_url);
    render();
}
static void url_submit(const char *value, void *unused)
{
    (void)unused;
    snprintf(draft_url, sizeof(draft_url), "%s", value);
    config_dirty = 1;
    render();
}
static void token_submit(const char *value, void *unused)
{
    (void)unused;
    snprintf(draft_token, sizeof(draft_token), "%s", value);
    config_dirty = 1;
    render();
}
static void edit_config(lv_event_t *e)
{
    int token = (int)(intptr_t)lv_event_get_user_data(e);
    ui_input_dialog_config_t cfg = {0};
    cfg.title = token ? "Access token" : "Server URL";
    cfg.placeholder = token ? "Paste a long-lived access token" : "https://home.example.com:8123";
    cfg.initial_text = token ? "" : draft_url;
    cfg.password_mode = cfg.password_no_reveal = token;
    cfg.max_length = token ? HA_CLIENT_TOKEN_MAX - 1 : HA_CLIENT_URL_MAX - 1;
    cfg.submit_cb = token ? token_submit : url_submit;
    ui_input_dialog_open(&cfg);
}
static void config_action(lv_event_t *e)
{
    ui_ha_action_t action = (ui_ha_action_t)(intptr_t)lv_event_get_user_data(e);
    if(state.busy) return;
    if((strncmp(draft_url, "http://", 7) && strncmp(draft_url, "https://", 8)) ||
       strpbrk(draft_url, " \t\r\n@?#") || !strstr(draft_url, "://")[3]) {
        set_notice("Enter a valid HTTP or HTTPS server URL");
        return;
    }
    if(!draft_token[0] && (!state.config.token_configured || strcmp(draft_url, state.config.base_url))) {
        set_notice("A new server requires an access token");
        return;
    }
    if(ui_ha_backend_submit(action, draft_url, draft_token, NULL, 0, NULL)) {
        /* Keep a tested draft masked until Save; tests do not persist it. */
        if(action == UI_HA_SAVE) wipe_token();
        set_notice(action == UI_HA_TEST ? "Testing connection..." : "Saving and connecting...");
        ui_ha_backend_read(0, &state);
        render();
    }
}
static void refresh_cb(lv_event_t *e)
{
    (void)e;
    if(ui_ha_backend_submit(UI_HA_REFRESH, NULL, NULL, NULL, 0, NULL)) {
        set_notice("Refreshing entities...");
        ui_ha_backend_read(0, &state);
        render();
    }
}
static void panel_edit_cb(lv_event_t *e)
{
    int cancel = (int)(intptr_t)lv_event_get_user_data(e);
    if(state.busy) return;
    if(cancel) { editing = 0; set_notice("Panel edits cancelled"); }
    else if(!editing) { draft = state.cards; editing = 1; }
    else if(ui_ha_backend_submit(UI_HA_CARDS, NULL, NULL, NULL, 0, &draft)) {
        set_notice("Saving panel...");
        ui_ha_backend_read(0, &state);
    }
    render();
}
static void room_cb(lv_event_t *e)
{
    char selected[UI_HA_ROOM_MAX];
    lv_dropdown_get_selected_str(lv_event_get_target(e), selected, sizeof(selected));
    snprintf(room_filter, sizeof(room_filter), "%s", lv_dropdown_get_selected(lv_event_get_target(e)) ? selected : "");
    render();
}
static void control_cb(lv_event_t *e)
{
    lv_obj_t *obj = lv_event_get_target(e);
    size_t card_index = (size_t)(uintptr_t)lv_event_get_user_data(e);
    if(card_index >= state.cards.count) return;
    const char *id = state.cards.cards[card_index].entity_id;
    const ha_client_entity_t *entity = find_entity(id);
    if(!controls_enabled(entity)) return;
    ui_ha_action_t action;
    double value;
    if(lv_obj_check_type(obj, &lv_switch_class)) { action = UI_HA_POWER; value = lv_obj_has_state(obj, LV_STATE_CHECKED); }
    else {
        /* Capability, not entity domain, determines the numeric control. */
        action = (entity->capabilities & HA_CLIENT_CAP_BRIGHTNESS) ? UI_HA_BRIGHTNESS :
                 (entity->capabilities & HA_CLIENT_CAP_COVER_POSITION) ? UI_HA_POSITION : UI_HA_TEMPERATURE;
        value = lv_slider_get_value(obj);
        if(action == UI_HA_TEMPERATURE) value /= 10.0;
        if(action == UI_HA_TEMPERATURE && entity->temperature_step.present && entity->temperature_step.value > 0) {
            double base = entity->min_temperature.value;
            value = base + round((value - base) / entity->temperature_step.value) * entity->temperature_step.value;
            if(value < entity->min_temperature.value) value = entity->min_temperature.value;
            if(value > entity->max_temperature.value) value = entity->max_temperature.value;
        }
    }
    if(ui_ha_backend_submit(action, NULL, NULL, id, value, NULL)) {
        set_notice("Applying control and reading state...");
        ui_ha_backend_read(0, &state);
        redraw = 1; /* Rebuild after this LVGL event has returned. */
    }
}
static void card_name_submit(const char *value, void *unused)
{
    (void)unused;
    snprintf(card_draft.label, sizeof(card_draft.label), "%s", value);
    render_editor();
}
static void card_room_submit(const char *value, void *unused)
{
    (void)unused;
    snprintf(card_draft.room, sizeof(card_draft.room), "%s", value);
    render_editor();
}
static void card_text_cb(lv_event_t *e)
{
    int is_room = (int)(intptr_t)lv_event_get_user_data(e);
    ui_input_dialog_config_t cfg = {0};
    cfg.title = is_room ? "Room" : "Card name";
    cfg.initial_text = is_room ? card_draft.room : card_draft.label;
    cfg.placeholder = is_room ? "Unassigned" : "Use entity name";
    cfg.max_length = is_room ? UI_HA_ROOM_MAX / 4 - 1 : UI_HA_LABEL_MAX / 4 - 1;
    cfg.submit_cb = is_room ? card_room_submit : card_name_submit;
    ui_input_dialog_open(&cfg);
}
static void update_entity_details(void)
{
    if(!entity_details) return;
    const ha_client_entity_t *entity = find_entity(card_draft.entity_id);
    const char *name = entity ? entity->name : ui_tr("Entity missing");
    lv_label_set_text_fmt(entity_details, "%s\n%s", name, card_draft.entity_id);
    lv_obj_set_style_text_font(entity_details, ui_font_for_text(name, &lv_font_montserrat_16), 0);
    lv_obj_scroll_to_y(lv_obj_get_parent(entity_details), 0, LV_ANIM_OFF);
    /* The closed native dropdown otherwise paints long text over its arrow.
     * Only its caption is shortened; options, details and IDs stay complete. */
    char *caption = entity_caption;
    snprintf(caption, sizeof(entity_caption), "%s", name);
    for(char *p = caption; *p; p++) if(*p == '\n' || *p == '\r') *p = ' ';
    size_t length = strlen(caption);
    const lv_font_t *font = lv_obj_get_style_text_font(entity_select, 0);
    lv_point_t size;
    lv_text_get_size(&size, caption, font, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_EXPAND);
    int max_w = lv_obj_get_content_width(entity_select) - 32;
    while(length && size.x > max_w) {
        do { length--; } while(length && ((unsigned char)caption[length] & 0xC0) == 0x80);
        memcpy(caption + length, "...", 4);
        lv_text_get_size(&size, caption, font, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_EXPAND);
    }
    /* lv_dropdown_set_text borrows this storage, including after callbacks. */
    lv_dropdown_set_text(entity_select, caption);
    lv_obj_invalidate(entity_select);
}
static void constrain_dropdown(lv_obj_t *dropdown)
{
    lv_obj_t *list = lv_dropdown_get_list(dropdown);
    /* lv_dropdown_open resets width to LV_SIZE_CONTENT. A style maximum
     * survives that reset. Keep one physical line per option: wrapping the
     * native label would break LVGL's row-to-option hit testing. */
    lv_obj_set_style_max_width(list, lv_obj_get_width(dropdown), 0);
    int max_h = ui_screen_height() / 2;
    if(max_h > 320) max_h = 320;
    lv_obj_set_style_max_height(list, max_h, 0);
    lv_obj_set_scroll_dir(list, LV_DIR_ALL);
    lv_obj_set_style_bg_color(list, lv_color_hex(0x151B22), 0);
    lv_obj_set_style_text_color(list, lv_color_hex(0xF2F5F8), 0);
    lv_obj_set_style_border_color(list, lv_color_hex(0x25303A), 0);
    lv_obj_set_style_text_font(list, ui_font_for_text("实体", &lv_font_montserrat_16), 0);
    lv_obj_set_style_text_line_space(list, 24, 0);
    lv_obj_set_style_bg_color(list, lv_color_hex(0x25C281), LV_PART_SELECTED | LV_STATE_CHECKED);
    lv_obj_set_style_text_color(list, lv_color_hex(0x0B0F14), LV_PART_SELECTED | LV_STATE_CHECKED);
    lv_obj_set_style_text_font(list, ui_font_for_text("实体", &lv_font_montserrat_16), LV_PART_SELECTED);
    lv_obj_set_style_text_line_space(list, 24, LV_PART_SELECTED);
}
static void entity_cb(lv_event_t *e)
{
    unsigned index = lv_dropdown_get_selected(lv_event_get_target(e));
    if(index < (unsigned)editor_entity_count) {
        const char *id = editor_entities[index];
        snprintf(card_draft.entity_id, sizeof(card_draft.entity_id), "%s", id);
        update_entity_details();
    }
}
static void editor_done_cb(lv_event_t *e)
{
    int save = (int)(intptr_t)lv_event_get_user_data(e);
    if(save) {
        if(!card_draft.entity_id[0]) { set_notice("Select an entity first"); return; }
        for(size_t i = 0; i < draft.count; i++)
            if((int)i != edit_index && !strcmp(draft.cards[i].entity_id, card_draft.entity_id)) {
                set_notice("This entity already has a card"); return;
            }
        if(edit_index < 0 && draft.count >= HA_CLIENT_MAX_SELECTED) return;
        draft.cards[edit_index < 0 ? draft.count++ : (size_t)edit_index] = card_draft;
    }
    close_editor();
    render();
}
static void render_editor(void)
{
    close_editor();
    editor = lv_obj_create(root);
    lv_obj_set_size(editor, LV_PCT(100), LV_PCT(100));
    lv_obj_set_style_bg_color(editor, lv_color_hex(0x0B0F14), 0);
    lv_obj_set_style_bg_opa(editor, LV_OPA_COVER, 0);
    lv_obj_set_style_pad_all(editor, 16, 0);
    int w = ui_screen_width() - 96;
    if(w > 760) w = 760;
    lv_obj_t *box = ui_panel(editor, 0, 0, w, 460);
    lv_obj_center(box);
    text(box, edit_index < 0 ? "Add card" : "Edit card", 0, 0, w - 36, 22, 0xF2F5F8);
    text(box, "Entity", 0, 40, w - 36, 16, 0x9AA4AF);
    editor_entities = calloc(state.entity_count + 1, sizeof(*editor_entities));
    size_t option_bytes = (state.entity_count + 1) * (HA_CLIENT_NAME_MAX + HA_CLIENT_ENTITY_ID_MAX + 8) + 32;
    char *options = calloc(1, option_bytes);
    size_t used = 0;
    unsigned selected = 0;
    editor_entity_count = 0;
    if(options && editor_entities && card_draft.entity_id[0] && !find_entity(card_draft.entity_id)) {
        snprintf(editor_entities[editor_entity_count++], HA_CLIENT_ENTITY_ID_MAX, "%s", card_draft.entity_id);
        used = (size_t)snprintf(options, option_bytes, "%s (%s)", ui_tr("Entity missing"), card_draft.entity_id);
    }
    if(options && editor_entities) for(size_t i = 0; i < state.entity_count; i++) {
        const ha_client_entity_t *entity = &state.entities[i];
        int duplicate = 0;
        for(size_t j = 0; j < draft.count; j++)
            if((int)j != edit_index && !strcmp(draft.cards[j].entity_id, entity->entity_id)) duplicate = 1;
        if(duplicate) continue;
        if(!strcmp(entity->entity_id, card_draft.entity_id)) selected = (unsigned)editor_entity_count;
        snprintf(editor_entities[editor_entity_count++], HA_CLIENT_ENTITY_ID_MAX, "%s", entity->entity_id);
        /* HA names are data: avoid dropdown delimiter injection. */
        char name[HA_CLIENT_NAME_MAX];
        snprintf(name, sizeof(name), "%s", entity->name);
        for(char *p = name; *p; p++) if(*p == '\n' || *p == '\r') *p = ' ';
        used += (size_t)snprintf(options + used, option_bytes - used, "%s%s (%s)", used ? "\n" : "", name, entity->entity_id);
    }
    entity_select = lv_dropdown_create(box);
    lv_obj_set_pos(entity_select, 0, 65);
    lv_obj_set_size(entity_select, w - 36, 48);
    lv_obj_set_style_bg_color(entity_select, lv_color_hex(0x151B22), 0);
    lv_obj_set_style_text_color(entity_select, lv_color_hex(0xF2F5F8), 0);
    lv_obj_set_style_border_color(entity_select, lv_color_hex(0x25303A), 0);
    lv_obj_set_style_text_font(entity_select, ui_font_for_text("实体", &lv_font_montserrat_16), 0);
    lv_dropdown_set_options(entity_select, used ? options : ui_tr("No entities available"));
    lv_dropdown_set_selected(entity_select, selected);
    if(editor_entity_count) snprintf(card_draft.entity_id, sizeof(card_draft.entity_id), "%s", editor_entities[selected]);
    if(!editor_entity_count) lv_obj_add_state(entity_select, LV_STATE_DISABLED);
    lv_obj_add_event_cb(entity_select, entity_cb, LV_EVENT_VALUE_CHANGED, NULL);
    /* Resolve the explicit control width before sizing its screen-level list. */
    lv_obj_update_layout(entity_select);
    constrain_dropdown(entity_select);
    free(options);
    lv_obj_t *details = ui_scroll_panel(box, 0, 124, w - 36, 80);
    lv_obj_set_style_pad_all(details, 6, 0);
    lv_obj_set_scroll_dir(details, LV_DIR_VER);
    entity_details = text(details, "", 0, 0, w - 52, 16, 0xCBD5E1);
    update_entity_details();
    name_button = button(box, card_draft.label[0] ? card_draft.label : "Card name: use entity name", 0, 216, w - 36, card_text_cb, 0, 0);
    room_button = button(box, card_draft.room[0] ? card_draft.room : "Room: Unassigned", 0, 278, w - 36, card_text_cb, 1, 0);
    text(box, "Scroll sideways for full names and IDs", 0, 338, w - 36, 16, 0x9AA4AF);
    button(box, "Cancel", 0, 380, (w - 48) / 2, editor_done_cb, 0, 0);
    button(box, "Save card", (w - 48) / 2 + 12, 380, (w - 48) / 2, editor_done_cb, 1, !editor_entity_count);
}
static void card_edit_cb(lv_event_t *e)
{
    edit_index = (int)(intptr_t)lv_event_get_user_data(e);
    memset(&card_draft, 0, sizeof(card_draft));
    if(edit_index >= 0) card_draft = draft.cards[edit_index];
    render_editor();
}
static void card_delete_cb(lv_event_t *e)
{
    size_t index = (size_t)(uintptr_t)lv_event_get_user_data(e);
    if(index >= draft.count) return;
    memmove(&draft.cards[index], &draft.cards[index + 1], (draft.count - index - 1) * sizeof(draft.cards[0]));
    draft.count--;
    render();
}
static void add_card(lv_obj_t *parent, size_t index, int x, int y, int w)
{
    const ui_ha_card_t *card = editing ? &draft.cards[index] : &state.cards.cards[index];
    const ha_client_entity_t *entity = find_entity(card->entity_id);
    int enabled = controls_enabled(entity);
    lv_obj_t *tile = ui_panel(parent, x, y, w, 208);
    lv_obj_set_style_pad_all(tile, 14, 0);
    if(entity && entity->power_known && entity->power_on) {
        lv_obj_set_style_border_color(tile, lv_color_hex(0x25C281), 0);
        lv_obj_set_style_border_width(tile, 2, 0);
    }
    const char *name = card->label[0] ? card->label : entity && entity->name[0] ? entity->name : card->entity_id;
    lv_obj_t *title = text(tile, name, 0, 0, w - 102, 22, 0xF2F5F8);
    lv_obj_set_height(title, 54);
    lv_label_set_long_mode(title, LV_LABEL_LONG_DOT);
    text(tile, card->room[0] ? card->room : "Unassigned", 0, 56, w - 32, 16, 0x9AA4AF);
    const char *value = !entity ? "Entity missing" : !entity->available ? "Unavailable" : state.stale ? "Offline - showing saved state" : entity->state;
    lv_obj_t *reading = text(tile, value, 0, 82, w - 32, 18, 0xCBD5E1);
    lv_obj_set_height(reading, 30);
    lv_label_set_long_mode(reading, LV_LABEL_LONG_DOT);
    if(editing) {
        button(tile, "Edit", 0, 132, (w - 42) / 2, card_edit_cb, (intptr_t)index, state.busy);
        button(tile, "Remove", (w - 42) / 2 + 10, 132, (w - 42) / 2, card_delete_cb, (intptr_t)index, state.busy);
        return;
    }
    if(!entity) return;
    if(entity->capabilities & HA_CLIENT_CAP_POWER) {
        lv_obj_t *toggle = lv_switch_create(tile);
        lv_obj_set_pos(toggle, w - 88, 0);
        lv_obj_set_size(toggle, 56, 36);
        lv_obj_set_style_bg_color(toggle, lv_color_hex(0x293440), LV_PART_MAIN);
        lv_obj_set_style_bg_color(toggle, lv_color_hex(0x25C281), LV_PART_INDICATOR | LV_STATE_CHECKED);
        lv_obj_set_ext_click_area(toggle, 6);
        if(entity->power_known && entity->power_on) lv_obj_add_state(toggle, LV_STATE_CHECKED);
        if(!enabled || !entity->power_known) lv_obj_add_state(toggle, LV_STATE_DISABLED);
        lv_obj_add_event_cb(toggle, control_cb, LV_EVENT_VALUE_CHANGED, (void *)(uintptr_t)index);
    }
    double low = 0, high = 100, current = 0;
    int numeric = 0;
    char description[96];
    if((entity->capabilities & HA_CLIENT_CAP_BRIGHTNESS) && entity->brightness.present) {
        high = 255; current = entity->brightness.value; numeric = 1;
        snprintf(description, sizeof(description), "%s %.0f%%", ui_tr("Brightness"), current * 100 / 255);
    } else if((entity->capabilities & HA_CLIENT_CAP_COVER_POSITION) && entity->cover_position.present) {
        current = entity->cover_position.value; numeric = 1;
        snprintf(description, sizeof(description), "%s %.0f%%", ui_tr("Position"), current);
    } else if((entity->capabilities & HA_CLIENT_CAP_TEMPERATURE) && entity->target_temperature.present &&
              entity->min_temperature.present && entity->max_temperature.present && entity->temperature_step.present &&
              entity->temperature_step.value > 0 && entity->min_temperature.value < entity->max_temperature.value) {
        low = entity->min_temperature.value * 10; high = entity->max_temperature.value * 10;
        current = entity->target_temperature.value * 10; numeric = 1;
        snprintf(description, sizeof(description), "%s %.1f %s", ui_tr("Target temperature"), current / 10, entity->temperature_unit);
    }
    if(numeric && isfinite(low) && isfinite(high) && isfinite(current) && low >= -10000 && high <= 10000) {
        text(tile, description, 0, 118, w - 32, 16, 0x9AA4AF);
        lv_obj_t *slider = lv_slider_create(tile);
        lv_obj_set_pos(slider, 12, 160);
        lv_obj_set_size(slider, w - 58, 14);
        lv_obj_set_style_bg_color(slider, lv_color_hex(0x293440), LV_PART_MAIN);
        lv_obj_set_style_bg_color(slider, lv_color_hex(0x25C281), LV_PART_INDICATOR);
        lv_obj_set_style_bg_color(slider, lv_color_hex(0x25C281), LV_PART_KNOB);
        lv_obj_set_ext_click_area(slider, 14);
        lv_slider_set_range(slider, (int)low, (int)high);
        lv_slider_set_value(slider, (int)current, LV_ANIM_OFF);
        if(!enabled) lv_obj_add_state(slider, LV_STATE_DISABLED);
        lv_obj_add_event_cb(slider, control_cb, LV_EVENT_RELEASED, (void *)(uintptr_t)index);
    }
}
static void render_panel(int w, int h)
{
    button(content, editing ? "Save panel" : "Edit panel", 0, 0, 144, panel_edit_cb, 0, state.busy || !state.initialized);
    if(editing) {
        button(content, "Add card", 156, 0, 132, card_edit_cb, -1, state.busy || draft.count >= HA_CLIENT_MAX_SELECTED || !state.entity_count);
        button(content, "Cancel", 300, 0, 124, panel_edit_cb, 1, state.busy);
    } else button(content, "Refresh", 156, 0, 132, refresh_cb, 0, state.busy || !state.config.token_configured);
    const ui_ha_cards_t *cards = editing ? &draft : &state.cards;
    char rooms[HA_CLIENT_MAX_SELECTED * UI_HA_ROOM_MAX + 48];
    snprintf(rooms, sizeof(rooms), "%s", ui_tr("All rooms"));
    char unique[HA_CLIENT_MAX_SELECTED][UI_HA_ROOM_MAX];
    int count = 0, selected = 0;
    for(size_t i = 0; i < cards->count; i++) {
        const char *room = cards->cards[i].room[0] ? cards->cards[i].room : ui_tr("Unassigned");
        int found = 0;
        for(int j = 0; j < count; j++) if(!strcmp(unique[j], room)) found = 1;
        if(found) continue;
        snprintf(unique[count], UI_HA_ROOM_MAX, "%s", room);
        if(!strcmp(room_filter, room)) selected = count + 1;
        count++;
        size_t len = strlen(rooms);
        snprintf(rooms + len, sizeof(rooms) - len, "\n%s", room);
    }
    if(!selected) room_filter[0] = 0;
    lv_obj_t *filter = lv_dropdown_create(content);
    lv_obj_set_pos(filter, 0, 60);
    lv_obj_set_size(filter, w, 48);
    lv_obj_set_style_bg_color(filter, lv_color_hex(0x151B22), 0);
    lv_obj_set_style_text_color(filter, lv_color_hex(0xF2F5F8), 0);
    lv_obj_set_style_border_color(filter, lv_color_hex(0x25303A), 0);
    lv_obj_set_style_text_font(filter, ui_font_for_text("房间", &lv_font_montserrat_18), 0);
    lv_dropdown_set_options(filter, rooms);
    lv_dropdown_set_selected(filter, (unsigned)selected);
    lv_obj_update_layout(filter);
    constrain_dropdown(filter);
    lv_obj_add_event_cb(filter, room_cb, LV_EVENT_VALUE_CHANGED, NULL);
    lv_obj_t *grid = ui_scroll_panel(content, 0, 120, w, h - 120);
    lv_obj_set_style_pad_all(grid, 0, 0);
    lv_obj_set_style_bg_opa(grid, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(grid, 0, 0);
    int columns = ui_is_landscape() ? 3 : 1;
    int tile_w = (w - (columns - 1) * 12) / columns;
    size_t visible = 0;
    for(size_t i = 0; i < cards->count; i++) {
        const char *room = cards->cards[i].room[0] ? cards->cards[i].room : ui_tr("Unassigned");
        if(room_filter[0] && strcmp(room_filter, room)) continue;
        add_card(grid, i, (int)(visible % columns) * (tile_w + 12), (int)(visible / columns) * 220, tile_w);
        visible++;
    }
    if(!visible) {
        const char *message = !state.config.token_configured ? "Connect your Home Assistant server in Server settings" :
                              !state.entity_count ? "No entities available. Refresh or check the server" :
                              "Your panel is empty. Choose Edit panel, then Add card";
        text(grid, message, 16, 24, w - 32, 22, 0x9AA4AF);
    }
}
static void render_server(int w, int h)
{
    lv_obj_t *form = ui_scroll_panel(content, 0, 0, w, h);
    lv_obj_set_style_pad_all(form, 16, 0);
    int inner = w - 34;
    int field_w = ui_is_landscape() ? (inner - 32) / 2 : inner;
    text(form, "Server URL", 0, 0, field_w, 18, 0xF2F5F8);
    button(form, draft_url[0] ? draft_url : "Set server URL", 0, 32, field_w, edit_config, 0, state.busy);
    int token_x = ui_is_landscape() ? field_w + 32 : 0;
    int token_y = ui_is_landscape() ? 0 : 108;
    text(form, "Access token", token_x, token_y, field_w, 18, 0xF2F5F8);
    button(form, draft_token[0] ? "New token: ********" : state.config.token_configured ? "Stored token: ********" : "Set access token", token_x, token_y + 32, field_w, edit_config, 1, state.busy);
    int note_y = ui_is_landscape() ? 100 : 216;
    text(form, "Leave the token empty to keep it for the same server. A new server requires a new token.", 0, note_y, inner, 16, 0x9AA4AF);
    int action_y = note_y + (ui_is_landscape() ? 58 : 90);
    int btn_w = (inner - 12) / 2;
    button(form, "Test connection", 0, action_y, btn_w, config_action, UI_HA_TEST, state.busy || !state.initialized);
    button(form, "Save and connect", btn_w + 12, action_y, btn_w, config_action, UI_HA_SAVE, state.busy || !state.initialized);
    if(state.demo) text(form, "Demo mode - no real server is contacted", 0, action_y + 70, inner, 18, 0xF5A524);
}
static void render(void)
{
    if(!root) return;
    if(content) lv_obj_delete(content);
    int w = ui_page_panel_width();
    int top = ui_page_top_y(144);
    int h = ui_screen_height() - top - 130;
    content = lv_obj_create(root);
    lv_obj_set_pos(content, ui_page_panel_x(), top + 76);
    lv_obj_set_size(content, w, h);
    lv_obj_set_style_pad_all(content, 0, 0);
    lv_obj_set_style_border_width(content, 0, 0);
    lv_obj_set_style_bg_opa(content, LV_OPA_TRANSP, 0);
    lv_obj_clear_flag(content, LV_OBJ_FLAG_SCROLLABLE);
    if(server_page) render_server(w, h);
    else render_panel(w, h);
    set_notice(notice);
}
static void update(lv_timer_t *unused)
{
    (void)unused;
    uint64_t old_revision = state.revision;
    int changed = ui_ha_backend_read(old_revision, &state);
    if(redraw) { redraw = 0; render(); }
    if(!changed) return;
    if(connection_label) {
        lv_label_set_text(connection_label, ui_tr(connection_text()));
        lv_obj_set_style_text_font(connection_label, ui_font_for_text(ui_tr(connection_text()), &lv_font_montserrat_16), 0);
    }
    int complete = state.completed != seen_completed;
    if(complete) {
        seen_completed = state.completed;
        if(state.result != HA_CLIENT_OK) set_notice(ui_ha_error_text(state.result));
        else if(state.action == UI_HA_TEST) set_notice("Connection test passed. Save to connect");
        else if(state.action == UI_HA_SAVE) {
            config_dirty = 0;
            snprintf(draft_url, sizeof(draft_url), "%s", state.config.base_url);
            set_notice("Server saved and connected");
        } else if(state.action == UI_HA_CARDS) { editing = 0; set_notice("Panel saved"); }
        else set_notice("State synchronized");
    }
    if(state.config_generation != seen_generation) {
        seen_generation = state.config_generation;
        editing = 0;
        room_filter[0] = 0;
        close_editor();
    }
    if(!config_dirty) snprintf(draft_url, sizeof(draft_url), "%s", state.config.base_url);
    if(!editor && (!editing || complete) && (!server_page || complete)) render();
    if(state.error != HA_CLIENT_OK && !state.busy && !notice[0]) set_notice(ui_ha_error_text(state.error));
}
void ui_home_assistant_create(lv_obj_t *scr)
{
    root = scr;
    server_page = editing = config_dirty = 0;
    room_filter[0] = notice[0] = 0;
    wipe_token();
    ui_ha_backend_start();
    ui_ha_backend_read(0, &state);
    seen_completed = state.completed;
    seen_generation = state.config_generation;
    snprintf(draft_url, sizeof(draft_url), "%s", state.config.base_url);
    ui_create_header(scr, "Home Assistant");
    int top = ui_page_top_y(144), x = ui_page_panel_x(), w = ui_page_panel_width();
    button(root, "Panel", x, top + 8, 124, switch_page, 0, 0);
    button(root, "Server", x + 136, top + 8, 124, switch_page, 1, 0);
    connection_label = text(root, connection_text(), x + 276, top + 18, w - 276, 16, 0x9AA4AF);
    status_label = text(root, "", x, ui_screen_height() - 46, w, 16, 0x9AA4AF);
    lv_obj_set_height(status_label, 42);
    render();
    timer = lv_timer_create(update, 250, NULL);
}
void ui_home_assistant_cleanup(void)
{
    if(timer) lv_timer_delete(timer);
    timer = NULL;
    close_editor();
    root = content = status_label = connection_label = NULL;
    wipe_token();
}
int ui_home_assistant_handle_back(void)
{
    if(!root) return 0;
    if(editor) { close_editor(); render(); return 1; }
    if(editing) { editing = 0; render(); return 1; }
    if(server_page) { server_page = 0; wipe_token(); render(); return 1; }
    return 0;
}

void ui_home_assistant_show_server(void)
{
    if(!root) return;
    server_page = 1;
    if(!config_dirty) snprintf(draft_url, sizeof(draft_url), "%s", state.config.base_url);
    render();
}
