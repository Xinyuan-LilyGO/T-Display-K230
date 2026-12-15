#define _POSIX_C_SOURCE 200809L
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include "ui_hardware.h"
#include "ui_icons.h"
/* Include the page to verify its internal draft state alongside real LVGL
 * events. Everything rendered/edited here is the production implementation. */
#include "../src/ui_home_assistant.c"
static int test_w = 1232, test_h = 568, test_rotation = 270, hardware;
static lv_indev_data_t pointer_data;
static ui_extension_keyboard_key_cb_t hardware_cb;
static void *hardware_data;
int app_display_logical_width(void) { return test_w; }
int app_display_logical_height(void) { return test_h; }
int app_edge_back_enabled(void) { return 1; }
int app_display_rotation_degrees(void) { return test_rotation; }
void app_request_fast_refresh(void) {}
void app_nav_back(void) {}
int app_current_page_is(page_id_t p) { return p == PAGE_HOME_ASSISTANT; }
void ui_haptic_bind_touch(lv_obj_t *o) { (void)o; }
void ui_haptic_play_keyboard(void) {}
void ui_extension_keyboard_focus_obj(lv_obj_t *o) { (void)o; }
int ui_extension_keyboard_active(void) { return hardware; }
void ui_extension_keyboard_set_key_cb(ui_extension_keyboard_key_cb_t cb, void *data) { hardware_cb = cb; hardware_data = data; }
int ui_extension_keyboard_pinyin_enabled(void) { return 0; }
void ui_extension_keyboard_set_pinyin_enabled(int e) { (void)e; }
int ui_meshtastic_handle_voice_key(int pressed) { (void)pressed; return 0; }
int ui_prefs_get(const char *key, char *out, size_t n, const char *fallback) { (void)key; snprintf(out, n, "%s", fallback); return 0; }
int ui_prefs_set(const char *key, const char *value) { (void)key; (void)value; return 0; }
void ui_icon_draw_glyph(lv_obj_t *p, page_id_t id, uint32_t color, int size) { (void)p; (void)id; (void)color; (void)size; }
static void flush(lv_display_t *d, const lv_area_t *a, unsigned char *p) { (void)a; (void)p; lv_display_flush_ready(d); }
static void pointer_read(lv_indev_t *indev, lv_indev_data_t *data) { (void)indev; *data = pointer_data; }
static void tick(unsigned ms)
{
    for(unsigned i = 0; i < ms; i += 10) {
        struct timespec t = {0, 10000000}; nanosleep(&t, NULL);
        lv_tick_inc(10); lv_timer_handler();
    }
}
static void settle(void)
{
    tick(120);
    for(unsigned i = 0; i < 250 && state.busy; i++) tick(10);
    tick(300);
    assert(!state.busy);
}
static lv_obj_t *label_named(lv_obj_t *parent, const char *name)
{
    if(lv_obj_check_type(parent, &lv_label_class) && !strcmp(lv_label_get_text(parent), name)) return parent;
    for(uint32_t i = 0; i < lv_obj_get_child_count(parent); i++) {
        lv_obj_t *match = label_named(lv_obj_get_child(parent, i), name);
        if(match) return match;
    }
    return NULL;
}
static void click(const char *name)
{
    lv_obj_t *label = label_named(lv_layer_top(), name);
    if(!label && editor) label = label_named(editor, name);
    if(!label) label = label_named(root, name);
    assert(label);
    lv_obj_t *b = lv_obj_get_parent(label);
    assert(!lv_obj_has_state(b, LV_STATE_DISABLED));
    lv_obj_send_event(b, LV_EVENT_CLICKED, NULL);
    tick(20);
}
static lv_obj_t *find_class(lv_obj_t *parent, const lv_obj_class_t *cls)
{
    if(lv_obj_check_type(parent, cls)) return parent;
    for(uint32_t i = 0; i < lv_obj_get_child_count(parent); i++) {
        lv_obj_t *match = find_class(lv_obj_get_child(parent, i), cls);
        if(match) return match;
    }
    return NULL;
}
static void input(const char *name, const char *value)
{
    click(name);
    lv_obj_t *ta = find_class(lv_layer_top(), &lv_textarea_class);
    assert(ta);
    lv_textarea_set_text(ta, value);
    /* Shared input submits asynchronously; exercise the same READY event. */
    lv_obj_send_event(ta, LV_EVENT_READY, NULL);
    tick(40);
}
static void snapshot(const char *path)
{
    lv_obj_update_layout(root);
    lv_draw_buf_t *buf = lv_snapshot_take(root, LV_COLOR_FORMAT_RGB888);
    assert(buf);
    FILE *fp = fopen(path, "wb"); assert(fp);
    fprintf(fp, "P6\n%u %u\n255\n", (unsigned)buf->header.w, (unsigned)buf->header.h);
    for(uint32_t y = 0; y < buf->header.h; y++) for(uint32_t x = 0; x < buf->header.w; x++) {
        const unsigned char *p = buf->data + y * buf->header.stride + x * 3;
        unsigned char rgb[] = {p[2], p[1], p[0]}; fwrite(rgb, 3, 1, fp);
    }
    fclose(fp); lv_draw_buf_destroy(buf);
}
static void configure(const char *url)
{
    click("Server"); input(draft_url[0] ? draft_url : "Set server URL", url);
    input(state.config.token_configured ? "Stored token: ********" : "Set access token", "fixture-secret-never-log");
    if(!state.config.token_configured) {
        click("Test connection"); settle(); assert(state.result == HA_CLIENT_OK && draft_token[0]);
    }
    click("Save and connect"); settle();
}
static void add_entity(unsigned index, const char *name, const char *room)
{
    click("Add card");
    assert(entity_select && editor_entity_count);
    lv_dropdown_set_selected(entity_select, index);
    lv_obj_send_event(entity_select, LV_EVENT_VALUE_CHANGED, NULL);
    if(name) input("Card name: use entity name", name);
    if(room) input("Room: Unassigned", room);
    click("Save card");
}
extern void ui_ha_mock_offline(void);
extern void ui_ha_mock_reorder(void);
extern void ui_ha_mock_unavailable(void);
static void assert_popup_bounds(lv_obj_t *dropdown)
{
    lv_obj_t *list = lv_dropdown_get_list(dropdown);
    lv_area_t bounds;
    lv_obj_update_layout(list);
    lv_obj_get_coords(list, &bounds);
    assert(bounds.x1 >= 0 && bounds.y1 >= 0);
    assert(bounds.x2 < test_w && bounds.y2 < test_h);
    assert(lv_obj_get_width(list) <= lv_obj_get_width(dropdown));
}
static void long_entity_picker_test(lv_display_t *disp)
{
    /* Realistic server size, duplicate long name prefixes and long unique IDs.
     * The native dropdown must keep one physical line per entity for hit tests. */
    lv_indev_t *pointer = lv_indev_create();
    lv_indev_set_type(pointer, LV_INDEV_TYPE_POINTER);
    lv_indev_set_read_cb(pointer, pointer_read);
    for(int rotation = 0; rotation < 4; rotation++) {
        test_rotation = rotation * 90;
        test_w = rotation % 2 ? 1232 : 568;
        test_h = rotation % 2 ? 568 : 1232;
        lv_obj_clean(lv_screen_active());
        lv_display_set_resolution(disp, test_w, test_h);
        ui_home_assistant_create(lv_screen_active());
        state.initialized = 1; state.busy = 0; state.cards.count = 0;
        state.entity_count = 862;
        for(size_t i = 0; i < state.entity_count; i++) {
            ha_client_entity_t *entity = &state.entities[i];
            memset(entity, 0, sizeof(*entity));
            snprintf(entity->name, sizeof(entity->name),
                     "This shared long friendly name stays readable even when it contains many words and identical prefixes across the entire server - 房间设备完整名称 %04zu", i);
            snprintf(entity->entity_id, sizeof(entity->entity_id),
                     "sensor.this_is_a_very_long_unique_entity_identifier_with_many_segments_which_must_never_be_truncated_when_binding_the_card_abcdefghijklmnopqrstuvwxyz_abcdefghijklmnopqrstuvwxyz_%04zu", i);
        }
        render(); click("Edit panel"); click("Add card");
        assert(editor_entity_count == 862);
        lv_dropdown_open(entity_select); tick(40);
        assert_popup_bounds(entity_select);
        lv_obj_t *list = lv_dropdown_get_list(entity_select);
        assert(lv_obj_get_scroll_right(list) > 0);
        assert(lv_obj_get_scroll_bottom(list) > 0);
        lv_obj_scroll_to_x(list, LV_COORD_MAX, LV_ANIM_OFF);
        lv_obj_scroll_to_y(list, LV_COORD_MAX, LV_ANIM_OFF);
        tick(40);
        assert(lv_obj_get_scroll_x(list) > 0 && lv_obj_get_scroll_y(list) > 0);
        assert_popup_bounds(entity_select);
        lv_obj_t *label = lv_obj_get_child(list, 0);
        lv_area_t label_bounds, list_bounds;
        lv_obj_get_coords(label, &label_bounds);
        lv_obj_get_coords(list, &list_bounds);
        int font_h = lv_font_get_line_height(lv_obj_get_style_text_font(label, 0));
        int unit_h = font_h + lv_obj_get_style_text_line_space(label, 0);
        pointer_data.point.x = (list_bounds.x1 + list_bounds.x2) / 2;
        pointer_data.point.y = label_bounds.y1 + 861 * unit_h + font_h / 2;
        assert(pointer_data.point.y >= list_bounds.y1 && pointer_data.point.y <= list_bounds.y2);
        pointer_data.state = LV_INDEV_STATE_PRESSED; tick(50);
        pointer_data.state = LV_INDEV_STATE_RELEASED; tick(50);
        assert(!lv_dropdown_is_open(entity_select));
        assert(lv_dropdown_get_selected(entity_select) == 861);
        assert(!strcmp(card_draft.entity_id, state.entities[861].entity_id));
        assert(strstr(lv_label_get_text(entity_details), state.entities[861].name));
        assert(strstr(lv_label_get_text(entity_details), state.entities[861].entity_id));
        assert(strstr(lv_dropdown_get_text(entity_select), "..."));
        lv_obj_t *details = lv_obj_get_parent(entity_details);
        assert(lv_obj_get_width(entity_details) <= lv_obj_get_content_width(details));
        lv_obj_scroll_to_y(details, LV_COORD_MAX, LV_ANIM_OFF); tick(40);
        assert(lv_obj_get_scroll_y(details) > 0);
        char path[64]; snprintf(path, sizeof(path), "ha-picker-details-%d.ppm", test_rotation);
        snapshot(path);
        lv_dropdown_open(entity_select); tick(40); assert_popup_bounds(entity_select);
        snprintf(path, sizeof(path), "ha-picker-%d.ppm", test_rotation);
        snapshot(path);
        lv_dropdown_close(entity_select); click("Save card");
        assert(draft.count == 1 && !strcmp(draft.cards[0].entity_id, state.entities[861].entity_id));
        click("Cancel"); assert(state.cards.count == 0);
        /* The room filter uses the same native list sizing rules. */
        state.cards.count = 1;
        memset(&state.cards.cards[0], 0, sizeof(state.cards.cards[0]));
        memset(state.cards.cards[0].room, 'R', UI_HA_ROOM_MAX - 1);
        render();
        lv_obj_t *filter = find_class(content, &lv_dropdown_class);
        lv_dropdown_open(filter); tick(40); assert_popup_bounds(filter);
        lv_dropdown_close(filter);
        ui_home_assistant_cleanup();
    }
    lv_indev_delete(pointer);
    puts("PASS: 862 long entities, four popup boundaries, horizontal/vertical scrolling, pointer selection by full entity ID, wrapped full details and room dropdown");
}
static void character_layout_test(lv_display_t *disp)
{
    const int themes[] = {UI_THEME_EVA, UI_THEME_CHRISTMAS, UI_THEME_MINECRAFT, UI_THEME_MARIO};
    const char *names[] = {"Living light", "Smart socket", "Indoor temperature", "Living curtain", "Bedroom AC", "Bedside light"};
    for(int portrait = 0; portrait < 2; portrait++) {
        test_w = portrait ? 568 : 1232; test_h = portrait ? 1232 : 568;
        lv_obj_clean(lv_screen_active());
        lv_display_set_resolution(disp, test_w, test_h);
        ui_home_assistant_create(lv_screen_active());
        lv_timer_pause(timer); /* Deterministic fixture, no network or real credentials. */
        state.initialized = 1; state.busy = state.stale = 0;
        state.connection = HA_CLIENT_CONNECTION_CONNECTED;
        state.config.token_configured = 1;
        state.entity_count = state.cards.count = 64;
        for(size_t i = 0; i < 64; i++) {
            ha_client_entity_t *entity = &state.entities[i];
            memset(entity, 0, sizeof(*entity));
            memset(&state.cards.cards[i], 0, sizeof(state.cards.cards[i]));
            snprintf(entity->entity_id, sizeof(entity->entity_id), "sensor.fixture_%02zu", i);
            snprintf(entity->name, sizeof(entity->name), "%s %zu", names[i % 6], i + 1);
            snprintf(entity->state, sizeof(entity->state), "%s", i % 6 == 2 ? "24 °C" : "on");
            if(i == 8) snprintf(entity->state, sizeof(entity->state), "2026-12-14T07:01:27+00:00");
            entity->available = 1;
            entity->power_known = i % 6 != 2 && i % 6 != 3;
            entity->power_on = i % 2 == 0;
            entity->capabilities = entity->power_known ? HA_CLIENT_CAP_POWER : 0;
            if(i % 6 == 0 || i % 6 == 5) {
                entity->capabilities |= HA_CLIENT_CAP_BRIGHTNESS;
                entity->brightness = (ha_client_number_t){true, 184};
            }
            if(i % 6 == 3) {
                entity->capabilities |= HA_CLIENT_CAP_COVER_POSITION;
                entity->cover_position = (ha_client_number_t){true, 45};
            }
            if(i % 6 == 4) {
                entity->capabilities |= HA_CLIENT_CAP_TEMPERATURE;
                entity->target_temperature = (ha_client_number_t){true, 26};
                entity->min_temperature = (ha_client_number_t){true, 16};
                entity->max_temperature = (ha_client_number_t){true, 30};
                entity->temperature_step = (ha_client_number_t){true, .5};
                snprintf(entity->temperature_unit, sizeof(entity->temperature_unit), "°C");
            }
            snprintf(state.cards.cards[i].entity_id, HA_CLIENT_ENTITY_ID_MAX, "%s", entity->entity_id);
            snprintf(state.cards.cards[i].room, UI_HA_ROOM_MAX, "%s", i % 2 ? "Bedroom" : "Living");
        }
        for(size_t t = 0; t < sizeof(themes) / sizeof(themes[0]); t++) {
            assert(ui_theme_apply(themes[t]) == 0);
            card_scroll = 0;
            if(card_grid) lv_obj_scroll_to_y(card_grid, 0, LV_ANIM_OFF);
            set_notice("State synchronized");
            render(); lv_obj_update_layout(root);
            assert(!lv_obj_has_flag(root, LV_OBJ_FLAG_SCROLLABLE));
            assert(!lv_obj_has_flag(content, LV_OBJ_FLAG_SCROLLABLE));
            assert(lv_obj_get_scroll_dir(card_grid) == LV_DIR_VER);
            assert(visible_cards == 64 && !strcmp(lv_label_get_text(count_label), "64 / 64 Cards"));
            lv_obj_t *timestamp = label_named(card_grid, "2026-12-14T07:01:27+00:00");
            assert(timestamp && lv_label_get_long_mode(timestamp) == LV_LABEL_LONG_DOT);
            lv_area_t reading_bounds, tile_bounds;
            lv_obj_get_coords(timestamp, &reading_bounds);
            lv_obj_get_coords(lv_obj_get_parent(timestamp), &tile_bounds);
            assert(reading_bounds.y2 < tile_bounds.y2);
            lv_obj_t *first = lv_obj_get_child(card_grid, 0), *second = lv_obj_get_child(card_grid, 1);
            assert(portrait ? lv_obj_get_x(first) == lv_obj_get_x(second) : lv_obj_get_y(first) == lv_obj_get_y(second));
            if(!portrait) {
                lv_area_t grid_bounds, third_row_bounds;
                lv_obj_get_coords(card_grid, &grid_bounds);
                lv_obj_get_coords(lv_obj_get_child(card_grid, 8), &third_row_bounds);
                assert(third_row_bounds.y2 <= grid_bounds.y2);
            }
            const lv_image_dsc_t *art = ui_ha_character(themes[t]);
            assert(art && art->header.h <= 32 && art->header.w <= 66);
            char path[96];
            snprintf(path, sizeof(path), "ha-%s-%s.ppm", ui_theme_id(themes[t]), portrait ? "portrait" : "landscape");
            snapshot(path);
            lv_area_t filter_before, filter_after;
            lv_obj_t *filter = find_class(content, &lv_dropdown_class);
            lv_obj_get_coords(filter, &filter_before);
            lv_obj_scroll_to_y(card_grid, LV_COORD_MAX, LV_ANIM_OFF);
            lv_obj_update_layout(root);
            int bottom = lv_obj_get_scroll_y(card_grid);
            assert(bottom > 1000 && lv_obj_get_scroll_bottom(card_grid) <= 1);
            lv_obj_get_coords(filter, &filter_after);
            assert(!memcmp(&filter_before, &filter_after, sizeof(filter_before)));
            render(); assert(lv_obj_get_scroll_y(card_grid) == bottom);
            snprintf(path, sizeof(path), "ha-%s-%s-scroll.ppm", ui_theme_id(themes[t]), portrait ? "portrait" : "landscape");
            snapshot(path);
            lv_dropdown_set_selected(find_class(content, &lv_dropdown_class), 1);
            lv_obj_send_event(find_class(content, &lv_dropdown_class), LV_EVENT_VALUE_CHANGED, NULL);
            assert(visible_cards == 32 && lv_obj_get_scroll_y(card_grid) == 0);
            assert(!strcmp(lv_label_get_text(count_label), "32 / 64 Cards"));
            lv_dropdown_set_selected(find_class(content, &lv_dropdown_class), 0);
            lv_obj_send_event(find_class(content, &lv_dropdown_class), LV_EVENT_VALUE_CHANGED, NULL);
            click("Edit panel");
            snprintf(path, sizeof(path), "ha-%s-%s-edit.ppm", ui_theme_id(themes[t]), portrait ? "portrait" : "landscape");
            snapshot(path);
            click("Remove"); assert(draft.count == 63 && visible_cards == 63);
            click("Cancel"); assert(state.cards.count == 64 && visible_cards == 64);
            click("Server");
            snprintf(path, sizeof(path), "ha-%s-%s-server.ppm", ui_theme_id(themes[t]), portrait ? "portrait" : "landscape");
            snapshot(path);
            click("Panel");
            /* Check the actual CJK font path and count label used on device. */
            assert(ui_i18n_set_language(UI_LANG_ZH) == 0);
            static const char *zh_names[] = {"客厅灯", "智能插座", "室内温度", "客厅窗帘", "卧室空调", "床头灯"};
            for(size_t i = 0; i < 64; i++) {
                snprintf(state.entities[i].name, HA_CLIENT_NAME_MAX, "%s %zu", zh_names[i % 6], i + 1);
                snprintf(state.cards.cards[i].room, UI_HA_ROOM_MAX, "%s", i % 2 ? "卧室" : "客厅");
            }
            render();
            assert(strstr(lv_label_get_text(count_label), "张卡片"));
            snprintf(path, sizeof(path), "ha-%s-%s-zh.ppm", ui_theme_id(themes[t]), portrait ? "portrait" : "landscape");
            snapshot(path);
            assert(ui_i18n_set_language(UI_LANG_EN) == 0);
            for(size_t i = 0; i < 64; i++) {
                snprintf(state.entities[i].name, HA_CLIENT_NAME_MAX, "%s %zu", names[i % 6], i + 1);
                snprintf(state.cards.cards[i].room, UI_HA_ROOM_MAX, "%s", i % 2 ? "Bedroom" : "Living");
            }
        }
        ui_home_assistant_cleanup();
    }
    puts("PASS: four character palettes, 64 cards, three landscape columns, portrait stack, fixed header/filter/footer, end-of-list access, retained scroll after redraw, filtered count, remove/cancel and configuration pages");
}
int main(void)
{
    unlink("/tmp/k230-ha-ui-test-cards.bin");
    lv_init();
#if LV_USE_FREETYPE
    assert(ui_fonts_init() == 0);
#endif
    lv_display_t *disp = lv_display_create(test_w, test_h);
    static unsigned char pixels[1232 * 64 * 4];
    lv_display_set_color_format(disp, LV_COLOR_FORMAT_XRGB8888);
    lv_display_set_buffers(disp, pixels, NULL, sizeof(pixels), LV_DISPLAY_RENDER_MODE_PARTIAL);
    lv_display_set_flush_cb(disp, flush);
    ui_theme_init();
    lv_obj_set_style_bg_color(lv_screen_active(), lv_color_hex(0x0B0F14), 0);
    ui_home_assistant_create(lv_screen_active()); tick(400);
    assert(state.initialized && state.entity_count == 0);
    configure("https://demo.invalid:8123");
    assert(state.result == HA_CLIENT_OK && state.entity_count == 8 && !draft_token[0]);
    click("Test connection"); settle();
    assert(strstr(notice, "test passed"));
    assert(!ui_home_assistant_handle_back() || !server_page);
    click("Edit panel"); add_entity(0, "Ceiling", "Living");
    add_entity(4, "Bedside", "Bedroom");
    add_entity(2, "Blind", "Living");
    add_entity(2, "Thermostat", "Bedroom");
    assert(draft.count == 4 && strcmp(draft.cards[0].entity_id, draft.cards[1].entity_id));
    click("Save panel"); settle(); assert(state.cards.count == 4 && !editing);
    const ha_client_entity_t *a = find_entity(state.cards.cards[0].entity_id);
    const ha_client_entity_t *b = find_entity(state.cards.cards[1].entity_id);
    assert(a && b && !a->power_on && !b->power_on);
    lv_obj_t *toggle = find_class(content, &lv_switch_class); assert(toggle);
    lv_obj_add_state(toggle, LV_STATE_CHECKED); lv_obj_send_event(toggle, LV_EVENT_VALUE_CHANGED, NULL); settle();
    assert(find_entity(state.cards.cards[0].entity_id)->power_on);
    assert(!find_entity(state.cards.cards[1].entity_id)->power_on);
    lv_obj_t *slider = find_class(content, &lv_slider_class); assert(slider);
    lv_slider_set_value(slider, 0, LV_ANIM_OFF); lv_obj_send_event(slider, LV_EVENT_RELEASED, NULL); settle();
    assert(find_entity(state.cards.cards[0].entity_id)->brightness.value == 0);
    assert(!strcmp(state.cards.cards[0].label, "Ceiling"));
    lv_obj_t *grid = lv_obj_get_child(content, -1);
    slider = find_class(lv_obj_get_child(grid, 2), &lv_slider_class); assert(slider);
    lv_slider_set_value(slider, 0, LV_ANIM_OFF); lv_obj_send_event(slider, LV_EVENT_RELEASED, NULL); settle();
    assert(find_entity("cover.living_curtain")->cover_position.value == 0);
    grid = lv_obj_get_child(content, -1);
    click("+"); settle();
    assert(find_entity("climate.bedroom")->target_temperature.value == 26.5);
    lv_obj_t *filter = find_class(content, &lv_dropdown_class); assert(filter);
    lv_dropdown_set_selected(filter, 1); lv_obj_send_event(filter, LV_EVENT_VALUE_CHANGED, NULL); tick(30);
    grid = lv_obj_get_child(content, -1); assert(lv_obj_get_child_count(grid) == 2);
    snapshot("ha-panel-landscape.ppm");
    filter = find_class(content, &lv_dropdown_class);
    lv_dropdown_set_selected(filter, 0); lv_obj_send_event(filter, LV_EVENT_VALUE_CHANGED, NULL);
    click("Edit panel"); click("Edit"); input("Ceiling", "Renamed");
    lv_dropdown_set_selected(entity_select, 1); lv_obj_send_event(entity_select, LV_EVENT_VALUE_CHANGED, NULL);
    click("Save card"); assert(!strcmp(draft.cards[0].label, "Renamed"));
    click("Remove"); assert(draft.count == 3); click("Cancel"); assert(state.cards.count == 4);
    click("Edit panel"); click("Edit");
    char stable_id[HA_CLIENT_ENTITY_ID_MAX]; snprintf(stable_id, sizeof(stable_id), "%s", card_draft.entity_id);
    ui_ha_mock_reorder(); tick(500);
    lv_dropdown_set_selected(entity_select, 0); lv_obj_send_event(entity_select, LV_EVENT_VALUE_CHANGED, NULL);
    assert(!strcmp(card_draft.entity_id, stable_id)); click("Save card"); click("Cancel");
    /* Reopening restores the saved layout and keeps the worker/request alive. */
    ui_home_assistant_cleanup(); lv_obj_clean(lv_screen_active());
    ui_home_assistant_create(lv_screen_active()); tick(300); assert(state.cards.count == 4);
    for(int rotation = 0; rotation < 4; rotation++) {
        test_w = rotation % 2 ? 1232 : 568; test_h = rotation % 2 ? 568 : 1232;
        ui_home_assistant_cleanup(); lv_obj_clean(lv_screen_active());
        lv_display_set_resolution(disp, test_w, test_h); ui_home_assistant_create(lv_screen_active());
        tick(50); lv_obj_update_layout(root);
        assert(lv_obj_get_width(content) <= test_w && lv_obj_get_height(content) > 150);
        for(int theme = 0; theme < UI_THEME_COUNT; theme++) { assert(ui_theme_apply(theme) == 0); tick(10); }
        if(rotation == 0) snapshot("ha-panel-portrait.ppm");
        click("Server"); tick(30); assert(lv_obj_get_height(content) > 150);
        if(rotation == 1) snapshot("ha-server-landscape.ppm");
        ui_home_assistant_handle_back();
    }
    hardware = 1; ui_input_set_soft_keyboard_enabled(0); click("Server"); click("Stored token: ********");
    assert(ui_input_sensitive_active() && hardware_cb);
    lv_obj_t *ta = find_class(lv_layer_top(), &lv_textarea_class); assert(ta);
    assert(lv_textarea_get_password_mode(ta) && lv_textarea_get_password_show_time(ta) == 0);
    hardware_cb(1, 'z', 1, hardware_data); assert(!strcmp(lv_textarea_get_text(ta), "z"));
    lv_textarea_set_password_mode(ta,false);lv_textarea_set_one_line(ta,false);lv_textarea_set_text(ta,"abc\ndef\nghi");
    lv_obj_update_layout(ta);lv_textarea_set_cursor_pos(ta,5);
    hardware_cb(1,LV_KEY_LEFT,1,hardware_data);assert(lv_textarea_get_cursor_pos(ta)==4);
    hardware_cb(1,LV_KEY_RIGHT,1,hardware_data);assert(lv_textarea_get_cursor_pos(ta)==5);
    hardware_cb(1,LV_KEY_UP,1,hardware_data);assert(lv_textarea_get_cursor_pos(ta)<4);
    hardware_cb(1,LV_KEY_DOWN,1,hardware_data);assert(lv_textarea_get_cursor_pos(ta)>=4);
    ui_input_handle_back(); assert(!ui_input_sensitive_active());
    hardware = 0; ui_input_set_soft_keyboard_enabled(1);
    configure("https://auth.invalid"); assert(state.result == HA_CLIENT_ERROR_AUTH);
    assert(!strcmp(state.config.base_url, "https://demo.invalid:8123"));
    ui_home_assistant_handle_back();
    ui_ha_mock_unavailable(); tick(500); assert(!controls_enabled(find_entity(state.cards.cards[0].entity_id)));
    ui_ha_mock_offline(); tick(500); assert(state.stale);
    toggle = find_class(content, &lv_switch_class); assert(toggle && lv_obj_has_state(toggle, LV_STATE_DISABLED));
    configure("https://empty.invalid"); assert(state.entity_count == 0 && state.cards.count == 0);
    ui_home_assistant_handle_back(); assert(label_named(content, "No entities available. Refresh or check the server"));
    ui_home_assistant_cleanup(); ui_ha_backend_stop();
    character_layout_test(disp);
    long_entity_picker_test(disp);
    puts("PASS: configuration, masked soft/hardware input, async failures, same-domain identity, zero brightness, card edit/rebind/delete/cancel/persistence, four orientations, twelve themes, unavailable/offline controls");
    return 0;
}
