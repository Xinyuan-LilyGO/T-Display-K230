#include "ui_home_assistant.h"
#include "ui_ha_backend.h"
#include "ui_i18n.h"
#include "ui_input.h"
#include "ui_theme.h"
#include "ui_ha_assets.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static ui_ha_view_t state;
static ui_ha_cards_t draft;
static lv_obj_t *root, *content, *status_label, *connection_label, *editor, *card_grid, *count_label;
static int card_scroll, rendered_server, visible_cards;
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
static const char *connection_text(void);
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
        const char *shown = ui_tr(notice[0] ? notice : connection_text());
        lv_label_set_text(status_label, shown);
        lv_obj_set_style_text_font(status_label, ui_font_for_text(shown, &lv_font_montserrat_16), 0);
    }
}
static lv_obj_t *text(lv_obj_t *parent, const char *value, int x, int y, int w, int size, uint32_t color)
{
    lv_obj_t *o = ui_label(parent, value, size == 32 ? &lv_font_montserrat_32 : size == 22 ? &lv_font_montserrat_22 : size == 18 ? &lv_font_montserrat_18 : &lv_font_montserrat_16, color);
    lv_obj_set_pos(o, x, y);
    lv_obj_set_width(o, w);
    lv_label_set_long_mode(o, LV_LABEL_LONG_WRAP);
    return o;
}
static lv_obj_t *ha_panel(lv_obj_t *parent, int x, int y, int w, int h)
{
    lv_obj_t *panel = ui_panel(parent, x, y, w, h);
    lv_obj_set_style_bg_color(panel, lv_color_hex(UI_THEME_HA_SURFACE), 0);
    lv_obj_set_style_border_color(panel, lv_color_hex(UI_THEME_HA_EDGE), 0);
    return panel;
}
static lv_obj_t *ha_scroll_panel(lv_obj_t *parent, int x, int y, int w, int h)
{
    lv_obj_t *panel = ui_scroll_panel(parent, x, y, w, h);
    lv_obj_set_style_bg_color(panel, lv_color_hex(UI_THEME_HA_SURFACE), 0);
    lv_obj_set_style_border_color(panel, lv_color_hex(UI_THEME_HA_EDGE), 0);
    return panel;
}
static lv_obj_t *button(lv_obj_t *parent, const char *label, int x, int y, int w,
                        lv_event_cb_t cb, intptr_t data, int disabled)
{
    lv_obj_t *b = ui_command_button(parent, x, y, w, label, UI_THEME_HA_INK);
    lv_obj_set_style_bg_color(b, lv_color_hex(UI_THEME_HA_SURFACE), 0);
    lv_obj_set_style_border_color(b, lv_color_hex(UI_THEME_HA_EDGE), 0);
    lv_obj_set_style_border_width(b, 1, 0);
    lv_obj_set_style_radius(b, 6, 0);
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
    card_scroll = 0;
    if(card_grid) lv_obj_scroll_to_y(card_grid, 0, LV_ANIM_OFF);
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
static void temperature_step_cb(lv_event_t *e)
{
    uintptr_t data = (uintptr_t)lv_event_get_user_data(e);
    size_t index = data / 2;
    if(index >= state.cards.count) return;
    const ha_client_entity_t *entity = find_entity(state.cards.cards[index].entity_id);
    if(!controls_enabled(entity) || !entity->target_temperature.present ||
       !entity->min_temperature.present || !entity->max_temperature.present ||
       !entity->temperature_step.present || entity->temperature_step.value <= 0) return;
    double step = entity->temperature_step.value, base = entity->min_temperature.value;
    double value = base + round((entity->target_temperature.value + (data % 2 ? step : -step) - base) / step) * step;
    value = fmax(base, fmin(entity->max_temperature.value, value));
    if(ui_ha_backend_submit(UI_HA_TEMPERATURE, NULL, NULL, entity->entity_id, value, NULL)) {
        set_notice("Applying control and reading state...");
        ui_ha_backend_read(0, &state);
        redraw = 1;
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
    lv_obj_set_style_bg_color(list, lv_color_hex(UI_THEME_HA_SURFACE), 0);
    lv_obj_set_style_text_color(list, lv_color_hex(UI_THEME_HA_INK), 0);
    lv_obj_set_style_border_color(list, lv_color_hex(UI_THEME_HA_EDGE), 0);
    lv_obj_set_style_text_font(list, ui_font_for_text("实体", &lv_font_montserrat_16), 0);
    lv_obj_set_style_text_line_space(list, 24, 0);
    lv_obj_set_style_bg_color(list, lv_color_hex(UI_THEME_HA_ACCENT), LV_PART_SELECTED | LV_STATE_CHECKED);
    lv_obj_set_style_text_color(list, lv_color_hex(UI_THEME_HA_BG), LV_PART_SELECTED | LV_STATE_CHECKED);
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
    lv_obj_set_style_bg_color(editor, lv_color_hex(UI_THEME_HA_BG), 0);
    lv_obj_set_style_bg_opa(editor, LV_OPA_COVER, 0);
    lv_obj_set_style_pad_all(editor, 16, 0);
    int w = ui_screen_width() - 96;
    if(w > 760) w = 760;
    lv_obj_t *box = ha_panel(editor, 0, 0, w, 460);
    lv_obj_center(box);
    text(box, edit_index < 0 ? "Add card" : "Edit card", 0, 0, w - 36, 22, UI_THEME_HA_INK);
    text(box, "Entity", 0, 40, w - 36, 16, UI_THEME_HA_MUTED);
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
    lv_obj_set_style_bg_color(entity_select, lv_color_hex(UI_THEME_HA_SURFACE), 0);
    lv_obj_set_style_text_color(entity_select, lv_color_hex(UI_THEME_HA_INK), 0);
    lv_obj_set_style_border_color(entity_select, lv_color_hex(UI_THEME_HA_EDGE), 0);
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
    lv_obj_t *details = ha_scroll_panel(box, 0, 124, w - 36, 80);
    lv_obj_set_style_pad_all(details, 6, 0);
    lv_obj_set_scroll_dir(details, LV_DIR_VER);
    entity_details = text(details, "", 0, 0, w - 52, 16, UI_THEME_HA_INK);
    update_entity_details();
    name_button = button(box, card_draft.label[0] ? card_draft.label : "Card name: use entity name", 0, 216, w - 36, card_text_cb, 0, 0);
    room_button = button(box, card_draft.room[0] ? card_draft.room : "Room: Unassigned", 0, 278, w - 36, card_text_cb, 1, 0);
    text(box, "Scroll sideways for full names and IDs", 0, 338, w - 36, 16, UI_THEME_HA_MUTED);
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
static void icon_line(lv_layer_t *layer, int x, int y, int x2, int y2, lv_color_t color)
{
    lv_draw_line_dsc_t d;
    lv_draw_line_dsc_init(&d);
    d.p1.x = x; d.p1.y = y; d.p2.x = x2; d.p2.y = y2;
    d.color = color; d.width = 2; d.round_start = d.round_end = 1;
    lv_draw_line(layer, &d);
}
static void device_icon_draw(lv_event_t *e)
{
    lv_area_t a;
    lv_obj_get_coords(lv_event_get_target(e), &a);
    int x = a.x1 + 10, y = a.y1 + 10;
    unsigned cap = (unsigned)(uintptr_t)lv_event_get_user_data(e);
    lv_layer_t *layer = lv_event_get_layer(e);
    lv_color_t color = ui_theme_color(UI_THEME_HA_ACCENT);
    lv_draw_rect_dsc_t d;
    lv_draw_rect_dsc_init(&d);
    d.bg_opa = LV_OPA_TRANSP; d.border_color = color; d.border_width = 2; d.radius = 3;
    if(cap & HA_CLIENT_CAP_BRIGHTNESS) {
        lv_area_t bulb = {x + 5, y + 1, x + 17, y + 14};
        d.radius = 7; lv_draw_rect(layer, &d, &bulb);
        icon_line(layer, x + 8, y + 15, x + 14, y + 15, color);
        icon_line(layer, x + 9, y + 19, x + 13, y + 19, color);
    } else if(cap & HA_CLIENT_CAP_COVER_POSITION) {
        lv_area_t blind = {x + 3, y + 2, x + 19, y + 21};
        lv_draw_rect(layer, &d, &blind);
        for(int row = 7; row < 20; row += 4) icon_line(layer, x + 6, y + row, x + 16, y + row, color);
    } else if(cap & HA_CLIENT_CAP_TEMPERATURE) {
        for(int i = 0; i < 3; i++) {
            int dx = i == 0 ? 0 : i == 1 ? 9 : -9;
            icon_line(layer, x + 11 - dx, y + (i == 0 ? 0 : 5), x + 11 + dx, y + (i == 0 ? 22 : 17), color);
        }
    } else if(cap & HA_CLIENT_CAP_POWER) {
        lv_area_t plug = {x + 3, y + 4, x + 19, y + 20};
        lv_draw_rect(layer, &d, &plug);
        icon_line(layer, x + 8, y + 8, x + 8, y + 12, color);
        icon_line(layer, x + 14, y + 8, x + 14, y + 12, color);
    } else {
        lv_area_t tube = {x + 8, y + 1, x + 14, y + 16};
        lv_draw_rect(layer, &d, &tube);
        lv_area_t bulb = {x + 6, y + 14, x + 16, y + 23};
        d.radius = 5; d.bg_color = color; d.bg_opa = LV_OPA_COVER;
        lv_draw_rect(layer, &d, &bulb);
    }
}
static void add_card(lv_obj_t *parent, size_t index, int x, int y, int w)
{
    const ui_ha_card_t *card = editing ? &draft.cards[index] : &state.cards.cards[index];
    const ha_client_entity_t *entity = find_entity(card->entity_id);
    int enabled = controls_enabled(entity);
    lv_obj_t *tile = ha_panel(parent, x, y, w, 132);
    lv_obj_set_style_pad_all(tile, 13, 0);
    lv_obj_set_style_bg_color(tile, lv_color_hex(entity && entity->power_known && entity->power_on ? UI_THEME_HA_ON : UI_THEME_HA_SURFACE), 0);
    lv_obj_set_style_border_color(tile, lv_color_hex(UI_THEME_HA_EDGE), 0);
    lv_obj_set_style_radius(tile, 6, 0);
    lv_obj_t *badge = ha_panel(tile, 0, 0, 42, 42);
    lv_obj_set_style_pad_all(badge, 0, 0);
    lv_obj_set_style_border_width(badge, 0, 0);
    lv_obj_set_style_bg_color(badge, lv_color_hex(UI_THEME_HA_BG), 0);
    lv_obj_add_event_cb(badge, device_icon_draw, LV_EVENT_DRAW_MAIN,
                        (void *)(uintptr_t)(entity ? entity->capabilities : 0));
    const char *name = card->label[0] ? card->label : entity && entity->name[0] ? entity->name : card->entity_id;
    int has_toggle = !editing && entity && (entity->capabilities & HA_CLIENT_CAP_POWER);
    lv_obj_t *title = text(tile, name, 52, 0, w - 82 - (has_toggle ? 58 : 0), 22, UI_THEME_HA_INK);
    lv_obj_set_height(title, 27);
    lv_label_set_long_mode(title, LV_LABEL_LONG_DOT);
    char subtitle[UI_HA_ROOM_MAX + 64];
    snprintf(subtitle, sizeof(subtitle), "%s%s%s", card->room[0] ? card->room : ui_tr("Unassigned"),
             entity && entity->power_known ? " / " : "",
             entity && entity->power_known ? ui_tr(entity->power_on ? "On" : "Off") : "");
    lv_obj_t *room = text(tile, subtitle, 52, 28, w - 82 - (has_toggle ? 58 : 0), 16, UI_THEME_HA_MUTED);
    lv_label_set_long_mode(room, LV_LABEL_LONG_DOT);
    if(editing) {
        button(tile, "Edit", 0, 60, (w - 38) / 2, card_edit_cb, (intptr_t)index, state.busy);
        lv_obj_t *remove = button(tile, "Remove", (w - 38) / 2 + 10, 60, (w - 38) / 2, card_delete_cb, (intptr_t)index, state.busy);
        lv_obj_set_style_text_color(lv_obj_get_child(remove, 0), lv_color_hex(UI_THEME_HA_DANGER), 0);
        return;
    }
    if(!entity || !entity->available || state.stale) {
        lv_label_set_text(room, ui_tr(!entity ? "Entity missing" : !entity->available ? "Unavailable" : "Offline - showing saved state"));
    }
    if(entity && !entity->power_known && !(entity->capabilities & (HA_CLIENT_CAP_BRIGHTNESS | HA_CLIENT_CAP_COVER_POSITION | HA_CLIENT_CAP_TEMPERATURE))) {
        lv_obj_t *reading = text(tile, entity->state, 0, 64, w - 28,
                                  strlen(entity->state) > 16 ? 18 : 32, UI_THEME_HA_INK);
        lv_obj_set_height(reading, 42);
        lv_label_set_long_mode(reading, LV_LABEL_LONG_DOT);
    }
    if(!entity) return;
    if(entity->capabilities & HA_CLIENT_CAP_POWER) {
        lv_obj_t *toggle = lv_switch_create(tile);
        lv_obj_set_pos(toggle, w - 80, 8);
        lv_obj_set_size(toggle, 50, 28);
        /* Default switch padding scales with display DPI, unlike this compact
         * card's pixel geometry. Keep the thumb visible on the physical panel. */
        lv_obj_set_style_pad_all(toggle, -3, LV_PART_KNOB);
        ui_theme_set_bg_fixed(toggle, lv_color_white(), LV_PART_KNOB);
        lv_obj_set_style_bg_color(toggle, lv_color_hex(UI_THEME_HA_EDGE), LV_PART_MAIN);
        lv_obj_set_style_bg_color(toggle, lv_color_hex(UI_THEME_HA_ACCENT), LV_PART_INDICATOR | LV_STATE_CHECKED);
        lv_obj_set_ext_click_area(toggle, 9);
        if(entity->power_known && entity->power_on) lv_obj_add_state(toggle, LV_STATE_CHECKED);
        if(!enabled || !entity->power_known) lv_obj_add_state(toggle, LV_STATE_DISABLED);
        lv_obj_add_event_cb(toggle, control_cb, LV_EVENT_VALUE_CHANGED, (void *)(uintptr_t)index);
    }
    double low = 0, high = 100, current = 0;
    int numeric = 0, temperature = 0;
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
        current = entity->target_temperature.value * 10; numeric = temperature = 1;
        snprintf(description, sizeof(description), "%s %.1f %s", ui_tr("Target temperature"), current / 10, entity->temperature_unit);
    }
    if(numeric && isfinite(low) && isfinite(high) && isfinite(current) && low >= -10000 && high <= 10000) {
        if(temperature) {
            char value[48];
            snprintf(value, sizeof(value), "%.1f %s", current / 10, entity->temperature_unit);
            button(tile, "-", 0, 60, 44, temperature_step_cb, (intptr_t)(index * 2), !enabled || current <= low);
            lv_obj_t *target = text(tile, value, 54, 72, w - 136, 22, UI_THEME_HA_INK);
            lv_obj_set_style_text_align(target, LV_TEXT_ALIGN_CENTER, 0);
            button(tile, "+", w - 72, 60, 44, temperature_step_cb, (intptr_t)(index * 2 + 1), !enabled || current >= high);
            return;
        }
        text(tile, description, 0, 57, w - 28, 16, UI_THEME_HA_MUTED);
        lv_obj_t *slider = lv_slider_create(tile);
        lv_obj_set_pos(slider, 8, 89);
        lv_obj_set_size(slider, w - 46, 8);
        lv_obj_set_style_pad_all(slider, 6, LV_PART_KNOB);
        lv_obj_set_style_bg_color(slider, lv_color_hex(UI_THEME_HA_EDGE), LV_PART_MAIN);
        lv_obj_set_style_bg_color(slider, lv_color_hex(UI_THEME_HA_ACCENT), LV_PART_INDICATOR);
        lv_obj_set_style_bg_color(slider, lv_color_hex(UI_THEME_HA_ACCENT), LV_PART_KNOB);
        lv_obj_set_ext_click_area(slider, 14);
        lv_slider_set_range(slider, (int)low, (int)high);
        lv_slider_set_value(slider, (int)current, LV_ANIM_OFF);
        if(!enabled) lv_obj_add_state(slider, LV_STATE_DISABLED);
        lv_obj_add_event_cb(slider, control_cb, LV_EVENT_RELEASED, (void *)(uintptr_t)index);
    }
}
static void character_draw(lv_event_t *e)
{
    const lv_image_dsc_t *art = ui_ha_character(ui_theme_current());
    if(!art) return;
    lv_area_t area;
    lv_obj_get_coords(lv_event_get_target(e), &area);
    area.x1 += (lv_area_get_width(&area) - art->header.w) / 2;
    area.y1 += (lv_area_get_height(&area) - art->header.h) / 2;
    area.x2 = area.x1 + art->header.w - 1;
    area.y2 = area.y1 + art->header.h - 1;
    lv_draw_image_dsc_t dsc;
    lv_draw_image_dsc_init(&dsc);
    dsc.src = art;
    lv_draw_image(lv_event_get_layer(e), &dsc, &area);
}
static void back_cb(lv_event_t *e)
{
    (void)e;
    app_nav_back();
}
static void panel_heading(int w)
{
    int wide = ui_is_landscape() && w >= 1050;
    int title_x = app_edge_back_enabled() ? 40 : 108;
    if(!app_edge_back_enabled()) button(content, LV_SYMBOL_LEFT, 0, 0, 56, back_cb, 0, 0);
    lv_obj_t *home = ui_label(content, LV_SYMBOL_HOME, &lv_font_montserrat_28, UI_THEME_HA_ACCENT);
    lv_obj_set_pos(home, title_x - 40, 8);
    lv_obj_t *title = ui_label(content, "Home Assistant", wide ? &lv_font_montserrat_32 : &lv_font_montserrat_24, UI_THEME_HA_INK);
    lv_obj_set_pos(title, title_x, 5);
    lv_obj_update_layout(title);
    lv_obj_t *art = lv_obj_create(content);
    lv_obj_remove_style_all(art);
    lv_obj_set_pos(art, title_x + lv_obj_get_width(title) + 10, 4);
    lv_obj_set_size(art, 66, 32);
    lv_obj_clear_flag(art, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_event_cb(art, character_draw, LV_EVENT_DRAW_MAIN, NULL);
    int y = wide ? 0 : 56;
    int x = wide ? w - (server_page ? 260 : 404) : 0;
    if(server_page) {
        button(content, "Panel", x, y, 124, switch_page, 0, 0);
        button(content, "Server", x + 136, y, 124, switch_page, 1, 0);
    } else {
        lv_obj_t *edit = button(content, editing ? "Save panel" : "Edit panel", x, y, 144, panel_edit_cb, 0, state.busy || !state.initialized);
        lv_obj_set_style_bg_color(edit, lv_color_hex(UI_THEME_HA_ON), 0);
        if(editing) {
            button(content, "Add card", x + 156, y, 124, card_edit_cb, -1, state.busy || draft.count >= HA_CLIENT_MAX_SELECTED || !state.entity_count);
            button(content, "Cancel", x + 292, y, 112, panel_edit_cb, 1, state.busy);
        } else {
            button(content, "Refresh", x + 156, y, 124, refresh_cb, 0, state.busy || !state.config.token_configured);
            button(content, "Server", x + 292, y, 112, switch_page, 1, 0);
        }
    }
}
static void render_panel(int w, int h)
{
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
    int wide = ui_is_landscape() && w >= 1050;
    int filter_x = wide ? (app_edge_back_enabled() ? 388 : 448) : w - 140;
    int filter_w = wide ? (app_edge_back_enabled() ? 240 : 204) : 140;
    int grid_y = wide ? 56 : 116;
    lv_obj_t *filter = lv_dropdown_create(content);
    lv_obj_set_pos(filter, filter_x, 0);
    lv_obj_set_size(filter, filter_w, 48);
    lv_obj_set_style_pad_all(filter, 8, 0);
    lv_obj_set_style_radius(filter, 6, 0);
    lv_obj_set_style_border_width(filter, 1, 0);
    lv_obj_set_style_bg_color(filter, lv_color_hex(UI_THEME_HA_ON), 0);
    lv_obj_set_style_text_color(filter, lv_color_hex(UI_THEME_HA_INK), 0);
    lv_obj_set_style_border_color(filter, lv_color_hex(UI_THEME_HA_EDGE), 0);
    lv_obj_set_style_text_font(filter, ui_font_for_text("房间", &lv_font_montserrat_18), 0);
    lv_dropdown_set_options(filter, rooms);
    lv_dropdown_set_selected(filter, (unsigned)selected);
    lv_obj_update_layout(filter);
    constrain_dropdown(filter);
    lv_obj_add_event_cb(filter, room_cb, LV_EVENT_VALUE_CHANGED, NULL);
    if(wide) {
        int connection_x = filter_x + filter_w + 12;
        connection_label = text(content, connection_text(), connection_x, 14, w - 404 - connection_x - 12, 16, UI_THEME_HA_MUTED);
        lv_label_set_long_mode(connection_label, LV_LABEL_LONG_DOT);
    }
    card_grid = ha_scroll_panel(content, 0, grid_y, w, h - grid_y);
    lv_obj_set_style_pad_all(card_grid, 0, 0);
    lv_obj_set_style_bg_opa(card_grid, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(card_grid, 0, 0);
    lv_obj_set_scroll_dir(card_grid, LV_DIR_VER);
    lv_obj_clear_flag(card_grid, LV_OBJ_FLAG_SCROLL_CHAIN_HOR | LV_OBJ_FLAG_SCROLL_CHAIN_VER);
    lv_obj_set_style_pad_right(card_grid, 4, 0);
    int columns = ui_is_landscape() ? 3 : 1;
    int tile_w = (w - 4 - (columns - 1) * 12) / columns;
    visible_cards = 0;
    for(size_t i = 0; i < cards->count; i++) {
        const char *room = cards->cards[i].room[0] ? cards->cards[i].room : ui_tr("Unassigned");
        if(room_filter[0] && strcmp(room_filter, room)) continue;
        add_card(card_grid, i, (visible_cards % columns) * (tile_w + 12), (visible_cards / columns) * 142, tile_w);
        visible_cards++;
    }
    char total[96];
    snprintf(total, sizeof(total), "%d / %zu %s", visible_cards, cards->count, ui_tr("Cards"));
    lv_label_set_text(count_label, total);
    lv_obj_set_style_text_font(count_label, ui_font_for_text(total, &lv_font_montserrat_16), 0);
    if(!visible_cards) {
        const char *message = !state.config.token_configured ? "Connect your Home Assistant server in Server settings" :
                              !state.entity_count ? "No entities available. Refresh or check the server" :
                              "Your panel is empty. Choose Edit panel, then Add card";
        text(card_grid, message, 16, 24, w - 32, 22, UI_THEME_HA_MUTED);
    }
    lv_obj_update_layout(card_grid);
    lv_obj_scroll_to_y(card_grid, card_scroll, LV_ANIM_OFF);
}
static void render_server(int w, int h)
{
    lv_obj_t *form = ha_scroll_panel(content, 0, 0, w, h);
    lv_obj_set_style_pad_all(form, 16, 0);
    int inner = w - 34;
    int field_w = ui_is_landscape() ? (inner - 32) / 2 : inner;
    text(form, "Server URL", 0, 0, field_w, 18, UI_THEME_HA_INK);
    button(form, draft_url[0] ? draft_url : "Set server URL", 0, 32, field_w, edit_config, 0, state.busy);
    int token_x = ui_is_landscape() ? field_w + 32 : 0;
    int token_y = ui_is_landscape() ? 0 : 108;
    text(form, "Access token", token_x, token_y, field_w, 18, UI_THEME_HA_INK);
    button(form, draft_token[0] ? "New token: ********" : state.config.token_configured ? "Stored token: ********" : "Set access token", token_x, token_y + 32, field_w, edit_config, 1, state.busy);
    int note_y = ui_is_landscape() ? 100 : 216;
    text(form, "Leave the token empty to keep it for the same server. A new server requires a new token.", 0, note_y, inner, 16, UI_THEME_HA_MUTED);
    int action_y = note_y + (ui_is_landscape() ? 58 : 90);
    int btn_w = (inner - 12) / 2;
    button(form, "Test connection", 0, action_y, btn_w, config_action, UI_HA_TEST, state.busy || !state.initialized);
    button(form, "Save and connect", btn_w + 12, action_y, btn_w, config_action, UI_HA_SAVE, state.busy || !state.initialized);
    if(state.demo) text(form, "Demo mode - no real server is contacted", 0, action_y + 70, inner, 18, UI_THEME_HA_ACCENT);
}
static void render(void)
{
    if(!root) return;
    if(card_grid && !rendered_server) card_scroll = lv_obj_get_scroll_y(card_grid);
    if(content) lv_obj_delete(content);
    card_grid = connection_label = NULL;
    rendered_server = server_page;
    int x = ui_is_landscape() ? 32 : 24;
    int top = 64, w = ui_screen_width() - x * 2;
    int h = ui_screen_height() - top - 32;
    content = lv_obj_create(root);
    lv_obj_set_pos(content, x, top);
    lv_obj_set_size(content, w, h);
    lv_obj_set_style_pad_all(content, 0, 0);
    lv_obj_set_style_border_width(content, 0, 0);
    lv_obj_set_style_bg_opa(content, LV_OPA_TRANSP, 0);
    lv_obj_clear_flag(content, LV_OBJ_FLAG_SCROLLABLE);
    panel_heading(w);
    if(server_page) {
        int offset = ui_is_landscape() ? 86 : 140;
        connection_label = text(content, connection_text(), 0, offset - 28, w, 16, UI_THEME_HA_MUTED);
        lv_obj_t *body = content;
        /* Keep the page heading fixed while the configuration form scrolls. */
        content = ha_panel(body, 0, offset, w, h - offset);
        lv_obj_set_style_pad_all(content, 0, 0);
        lv_obj_set_style_bg_opa(content, LV_OPA_TRANSP, 0);
        lv_obj_set_style_border_width(content, 0, 0);
        render_server(w, h - offset);
        content = body;
        lv_label_set_text(count_label, "");
    } else render_panel(w, h);
    set_notice(notice);
    if(editor) lv_obj_move_foreground(editor);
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
    card_scroll = rendered_server = visible_cards = 0;
    card_grid = content = connection_label = NULL;
    lv_obj_clear_flag(root, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_bg_color(root, lv_color_hex(UI_THEME_HA_BG), 0);
    lv_obj_t *footer = ha_panel(root, 0, ui_screen_height() - 28, ui_screen_width(), 28);
    lv_obj_set_style_pad_all(footer, 0, 0);
    lv_obj_set_style_radius(footer, 0, 0);
    lv_obj_set_style_bg_color(footer, lv_color_hex(UI_THEME_HA_BAR), 0);
    int w = ui_screen_width() - 64;
    status_label = text(footer, "", 32, 4, w - 180, 16, UI_THEME_HA_BAR_INK);
    lv_obj_set_height(status_label, 20);
    lv_label_set_long_mode(status_label, LV_LABEL_LONG_DOT);
    count_label = text(footer, "", ui_screen_width() - 212, 4, 180, 16, UI_THEME_HA_BAR_INK);
    lv_obj_set_style_text_align(count_label, LV_TEXT_ALIGN_RIGHT, 0);
    render();
    timer = lv_timer_create(update, 250, NULL);
}
void ui_home_assistant_cleanup(void)
{
    if(timer) lv_timer_delete(timer);
    timer = NULL;
    close_editor();
    root = content = status_label = connection_label = card_grid = count_label = NULL;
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
