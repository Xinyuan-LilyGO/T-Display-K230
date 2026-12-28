#include "ui_file_manager.h"
#include "ui_i18n.h"
#include "file_manager_387_assets.h"
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef EMSCRIPTEN_KEEPALIVE
#define EMSCRIPTEN_KEEPALIVE
#endif

typedef enum { FM_DIR, FM_IMAGE, FM_AUDIO, FM_VIDEO, FM_DOC } fm_kind_t;
typedef enum { FM_SORT_NAME_ASC, FM_SORT_NAME_DESC,
               FM_SORT_TIME_NEWEST, FM_SORT_TIME_OLDEST } fm_sort_t;
typedef struct {
    const char *name, *size, *time, *preview;
    fm_kind_t kind;
    int parent;
    int64_t time_key;
} fm_entry_t;

/* Static mock records use directory paths documented by the K230 source.
 * The Web page never reads or changes a host or device filesystem. */
static const fm_entry_t entries[] = {
    { "photos", "3 samples", "Today", "", FM_DIR, -1, 202612261035 },
    { "screenshots", "3 samples", "Today", "", FM_DIR, -1, 202612261102 },
    { "music", "4 samples", "Yesterday", "", FM_DIR, -1, 202612251730 },
    { "videos", "2 samples", "Dec 24", "", FM_DIR, -1, 202612241625 },
    { "recordings", "2 samples", "Today", "", FM_DIR, -1, 202612260958 },
    { "notification", "Empty sample", "Dec 23", "", FM_DIR, -1, 202612231415 },
    { "qrcode", "1 sample", "Today", "", FM_DIR, -1, 202612261105 },
    { "backups", "1 sample", "Dec 24", "", FM_DIR, -1, 202612241640 },
    { "maps", "1 sample", "Today", "", FM_DIR, -1, 202612261030 },
    { "app", "K230 Phone UI", "Today", "", FM_DIR, -1, 202612261100 },
    { "nrf52840", "firmware", "Dec 24", "", FM_DIR, -1, 202612241200 },
    { "nrf9151", "firmware", "Dec 24", "", FM_DIR, -1, 202612241210 },

    { "IMG_20261226_1035.jpg", "2.8 MB", "Today 10:35", "1600 x 1200 JPEG\nLocal camera photo sample.", FM_IMAGE, 0, 202612261035 },
    { "IMG_20261226_1028.jpg", "3.1 MB", "Today 10:28", "1600 x 1200 JPEG\nLocal camera photo sample.", FM_IMAGE, 0, 202612261028 },
    { "IMG_20261225_1742.jpg", "2.4 MB", "Yesterday", "1280 x 960 JPEG\nLocal camera photo sample.", FM_IMAGE, 0, 202612251742 },

    { "screenshot_20261226_1102.png", "1.2 MB", "Today 11:02", "1232 x 568 PNG\nLauncher screenshot sample.", FM_IMAGE, 1, 202612261102 },
    { "screenshot_20261226_1058.png", "1.1 MB", "Today 10:58", "568 x 1232 PNG\nLauncher screenshot sample.", FM_IMAGE, 1, 202612261058 },
    { "screenshot_20261225_1815.png", "980 KB", "Yesterday", "1232 x 568 PNG\nLauncher screenshot sample.", FM_IMAGE, 1, 202612251815 },

    { "ambient-loop.mp3", "4.2 MB", "Yesterday", "02:18\nLocal audio sample.", FM_AUDIO, 2, 202612251730 },
    { "k230-demo.wav", "2.8 MB", "Yesterday", "00:42\nLocal audio sample.", FM_AUDIO, 2, 202612251136 },
    { "voice-preview.mp3", "3.5 MB", "Dec 23", "01:06\nLocal audio sample.", FM_AUDIO, 2, 202612231655 },
    { "notification-chime.wav", "180 KB", "Dec 22", "00:08\nLocal audio sample.", FM_AUDIO, 2, 202612221212 },

    { "video01.mp4", "18.7 MB", "Dec 24", "00:24\nLocal video sample.", FM_VIDEO, 3, 202612241625 },
    { "video02.mp4", "11.2 MB", "Dec 22", "00:18\nLocal video sample.", FM_VIDEO, 3, 202612221515 },

    { "REC_20261226_095800.wav", "8.4 MB", "Today 09:58", "00:52\nLocal recording sample.", FM_AUDIO, 4, 202612260958 },
    { "REC_20261225_142200.wav", "12.1 MB", "Yesterday", "01:14\nLocal recording sample.", FM_AUDIO, 4, 202612251422 },

    { "last.txt", "46 B", "Today 11:05", "K230 QR result sample.\nNo camera or scanner is opened.", FM_DOC, 6, 202612261105 },
    { "latest.k230backup", "84.2 MB", "Dec 24 16:40", "K230 backup archive sample.\nNo restore operation is available.", FM_DOC, 7, 202612241640 },

    { "openstreetmap", "1 sample", "Today", "", FM_DIR, 8, 202612261030 },
    { "12", "1 sample", "Today", "", FM_DIR, 28, 202612261030 },
    { "2048", "1 sample", "Today", "", FM_DIR, 29, 202612261030 },
    { "1364.png", "214 KB", "Today", "Offline map tile PNG sample.\nPath shape follows the K230 map cache.", FM_IMAGE, 30, 202612261030 },

    { "k230_phone_ui", "3 samples", "Today", "", FM_DIR, 9, 202612261100 },
    { "firmware", "1 sample", "Dec 24", "", FM_DIR, 10, 202612241200 },
    { "firmware", "2 samples", "Dec 24", "", FM_DIR, 11, 202612241210 },

    { "voice-chat-r6.md", "8 KB", "Today", "Voice Chat local preview notes.", FM_DOC, 32, 202612261100 },
    { "long_filename_for_k230_file_manager_layout_validation_sample.txt", "12 KB", "Today", "Long-name fixture under the K230 application path.\nThe details area keeps the full name.", FM_DOC, 32, 202612261058 },
    { "launcher-config.json", "3 KB", "Today", "{\"sample\":true,\"path\":\"/root/app/k230_phone_ui\"}", FM_DOC, 32, 202612261059 },
    { "firmware.zip", "5.2 MB", "Dec 24", "nRF52840 firmware package sample.\nNo update operation is available.", FM_DOC, 33, 202612241200 },
    { "manifest.json", "2 KB", "Dec 24", "nRF9151 firmware manifest sample.\nNo update operation is available.", FM_DOC, 34, 202612241210 },
    { "image.bin", "1.8 MB", "Dec 24", "nRF9151 image sample.\nNo update operation is available.", FM_DOC, 34, 202612241209 },
};
#define FM_ENTRY_COUNT ((int)(sizeof(entries) / sizeof(entries[0])))
#define FM_ROOT (-1)

static int fm_order[FM_ENTRY_COUNT];

typedef struct {
    lv_obj_t *root, *path, *toolbar, *list, *detail, *sort;
    int directory, selected, sort_mode, visible_count;
    int edge_start_x, edge_start_y;
    int list_start_x, list_start_y;
    bool edge_tracking, list_tracking, list_dragged;
} fm_state_t;
static fm_state_t fm;

static lv_obj_t *fm_label(lv_obj_t *parent, const char *text,
                          const lv_font_t *font, uint32_t color,
                          int x, int y, int w, int h);

/* The storage values are local Web-fixture data. They make the capacity bar
 * deterministic while keeping the page independent from a host filesystem. */
#define FM_STORAGE_CAPACITY_MB 32768
#define FM_STORAGE_USED_MB 19046

static int fm_storage_used_percent(void)
{
    return (FM_STORAGE_USED_MB * 100 + FM_STORAGE_CAPACITY_MB / 2) /
           FM_STORAGE_CAPACITY_MB;
}

static void fm_storage_bar(lv_obj_t *parent, int x, int y, int w)
{
    lv_obj_t *track = lv_obj_create(parent);
    lv_obj_remove_style_all(track);
    lv_obj_set_pos(track, x, y);
    lv_obj_set_size(track, w, 12);
    lv_obj_set_style_bg_color(track, ui_theme_color(0x2A3541), 0);
    lv_obj_set_style_bg_opa(track, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(track, 6, 0);
    lv_obj_clear_flag(track, LV_OBJ_FLAG_CLICKABLE);

    int fill_w = (w * FM_STORAGE_USED_MB + FM_STORAGE_CAPACITY_MB / 2) /
                 FM_STORAGE_CAPACITY_MB;
    lv_obj_t *fill = lv_obj_create(track);
    lv_obj_remove_style_all(fill);
    lv_obj_set_pos(fill, 0, 0);
    lv_obj_set_size(fill, fill_w, 12);
    lv_obj_set_style_bg_color(fill, ui_theme_color(0x25C281), 0);
    lv_obj_set_style_bg_opa(fill, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(fill, 6, 0);
    lv_obj_clear_flag(fill, LV_OBJ_FLAG_CLICKABLE);

    int used_gb_tenths = (FM_STORAGE_USED_MB * 10 + 512) / 1024;
    int free_mb = FM_STORAGE_CAPACITY_MB - FM_STORAGE_USED_MB;
    int free_gb_tenths = (free_mb * 10 + 512) / 1024;
    char usage[96];
    snprintf(usage, sizeof(usage), "%d.%d GB used · %d.%d GB free",
             used_gb_tenths / 10, used_gb_tenths % 10,
             free_gb_tenths / 10, free_gb_tenths % 10);
    fm_label(parent, usage, &lv_font_montserrat_14, 0xAAB6C4,
             x, y + 17, w, 20);
}

static void fm_bubble(lv_obj_t *obj)
{
    if(obj) lv_obj_add_flag(obj, LV_OBJ_FLAG_EVENT_BUBBLE);
}

static lv_obj_t *fm_surface(lv_obj_t *parent, int x, int y, int w, int h,
                            bool scrollable)
{
    lv_obj_t *obj = lv_obj_create(parent);
    lv_obj_remove_style_all(obj);
    lv_obj_set_pos(obj, x, y);
    lv_obj_set_size(obj, w, h);
    lv_obj_set_style_bg_color(obj, ui_theme_color(0x151B22), 0);
    lv_obj_set_style_bg_opa(obj, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(obj, 1, 0);
    lv_obj_set_style_border_color(obj, ui_theme_color(0x25303A), 0);
    lv_obj_set_style_radius(obj, 10, 0);
    lv_obj_set_style_pad_all(obj, 0, 0);
    if(scrollable) {
        lv_obj_add_flag(obj, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_set_scroll_dir(obj, LV_DIR_VER);
        lv_obj_set_scrollbar_mode(obj, LV_SCROLLBAR_MODE_AUTO);
        lv_obj_set_style_pad_bottom(obj, 10, 0);
    } else {
        lv_obj_clear_flag(obj, LV_OBJ_FLAG_SCROLLABLE);
    }
    return obj;
}

static lv_obj_t *fm_scroll_area(lv_obj_t *parent, int x, int y, int w, int h)
{
    lv_obj_t *obj = lv_obj_create(parent);
    lv_obj_remove_style_all(obj);
    lv_obj_set_pos(obj, x, y);
    lv_obj_set_size(obj, w, h);
    lv_obj_add_flag(obj, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_scroll_dir(obj, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(obj, LV_SCROLLBAR_MODE_AUTO);
    lv_obj_set_style_pad_all(obj, 0, 0);
    return obj;
}

static lv_obj_t *fm_label(lv_obj_t *parent, const char *text,
                          const lv_font_t *font, uint32_t color,
                          int x, int y, int w, int h)
{
    lv_obj_t *label = ui_label(parent, text, font, color);
    lv_obj_set_pos(label, x, y);
    if(w > 0) lv_obj_set_width(label, w);
    if(h > 0) lv_obj_set_height(label, h);
    fm_bubble(label);
    return label;
}

static const char *fm_kind_name(fm_kind_t kind)
{
    switch(kind) {
    case FM_IMAGE: return ui_tr("Image");
    case FM_AUDIO: return ui_tr("Audio");
    case FM_VIDEO: return ui_tr("Video");
    case FM_DOC: return ui_tr("Document");
    default: return ui_tr("Folder");
    }
}

static uint32_t fm_kind_color(fm_kind_t kind)
{
    switch(kind) {
    case FM_IMAGE: return 0xEC4899;
    case FM_AUDIO: return 0xF1C778;
    case FM_VIDEO: return 0xA78BFA;
    case FM_DOC: return 0x60A5FA;
    default: return 0x25C281;
    }
}

static const lv_image_dsc_t *fm_asset(int idx, fm_kind_t kind)
{
    if(kind == FM_DIR) return idx == 5 ? &fm387_empty_folder_28 : &fm387_folder_28;
    if(kind == FM_IMAGE) {
        if(idx == 15 || idx == 16 || idx == 17) return &fm387_screenshot_28;
        return &fm387_photo_28;
    }
    if(kind == FM_AUDIO) return &fm387_music_28;
    if(kind == FM_VIDEO) return &fm387_video_28;
    return &fm387_document_28;
}

static lv_obj_t *fm_icon(lv_obj_t *parent, const lv_image_dsc_t *asset,
                         uint32_t color, int x, int y, int size)
{
    lv_obj_t *image = lv_image_create(parent);
    lv_image_set_src(image, asset);
    lv_obj_set_pos(image, x, y);
    lv_obj_set_size(image, size, size);
    lv_obj_set_style_image_recolor(image, ui_theme_color(color), 0);
    lv_obj_set_style_image_recolor_opa(image, LV_OPA_COVER, 0);
    fm_bubble(image);
    return image;
}

static int fm_parent(int directory)
{
    if(directory < 0 || directory >= FM_ENTRY_COUNT) return FM_ROOT;
    return entries[directory].parent;
}

static void fm_build_path(char *buf, size_t len, int target)
{
    int chain[12], count = 0;
    int dir = target;
    while(dir >= 0 && count < (int)(sizeof(chain) / sizeof(chain[0]))) {
        chain[count++] = dir;
        dir = fm_parent(dir);
    }
    int used = snprintf(buf, len, "/root");
    for(int i = count - 1; i >= 0 && used > 0 && (size_t)used < len; --i) {
        used += snprintf(buf + used, len - (size_t)used, "/%s", entries[chain[i]].name);
    }
}

static int fm_compare(const void *left, const void *right)
{
    int a = *(const int *)left;
    int b = *(const int *)right;
    bool adir = entries[a].kind == FM_DIR;
    bool bdir = entries[b].kind == FM_DIR;
    if(adir != bdir) return adir ? -1 : 1;
    int result = 0;
    if(fm.sort_mode == FM_SORT_NAME_ASC || fm.sort_mode == FM_SORT_NAME_DESC)
        result = strcmp(entries[a].name, entries[b].name);
    else if(entries[a].time_key < entries[b].time_key)
        result = -1;
    else if(entries[a].time_key > entries[b].time_key)
        result = 1;
    if(fm.sort_mode == FM_SORT_NAME_DESC || fm.sort_mode == FM_SORT_TIME_NEWEST)
        result = -result;
    return result ? result : a - b;
}

static const char *fm_sort_text(void)
{
    switch(fm.sort_mode) {
    case FM_SORT_NAME_DESC: return "Name ↓";
    case FM_SORT_TIME_NEWEST: return "Time ↓";
    case FM_SORT_TIME_OLDEST: return "Time ↑";
    default: return "Name ↑";
    }
}

static const lv_image_dsc_t *fm_sort_asset(void)
{
    return (fm.sort_mode <= FM_SORT_NAME_DESC) ? &fm387_sort_name_28 : &fm387_sort_time_28;
}


static void fm_detail_close(void)
{
    if(fm.detail) {
        lv_obj_del(fm.detail);
        fm.detail = NULL;
    }
}

static void fm_render(void);
static void fm_edge_event(lv_event_t *event);
static void fm_back_event(lv_event_t *event);
static void fm_item_event(lv_event_t *event);
static void fm_list_gesture_event(lv_event_t *event);

static void fm_back_event(lv_event_t *event);

static void fm_list_input_event(lv_event_t *event)
{
    if(lv_event_get_code(event) != LV_EVENT_PRESSED || !fm.list) return;
    lv_indev_t *indev = lv_indev_active();
    if(!indev) return;
    lv_point_t point;
    lv_area_t area;
    lv_indev_get_point(indev, &point);
    lv_obj_get_coords(fm.list, &area);
    int width = ui_screen_width();
    int row_h = ui_is_landscape() ? 54 : (width <= 390 ? 66 : 70);
    int row_gap = 5;
    int rel_y = point.y - area.y1 + lv_obj_get_scroll_y(fm.list);
    int slot = (rel_y - 4) / (row_h + row_gap);
    if(rel_y < 4 || slot < 0) return;
    if(fm.directory >= 0) {
        if(slot == 0) {
            fm.directory = fm_parent(fm.directory);
            fm.selected = -1;
            fm_render();
            return;
        }
        slot--;
    }
    if(slot < 0 || slot >= fm.visible_count) return;
    int idx = fm_order[slot];
    if(idx < 0 || idx >= FM_ENTRY_COUNT) return;
    if(entries[idx].kind == FM_DIR) {
        fm.directory = idx;
        fm.selected = -1;
        fm_detail_close();
        fm_render();
        return;
    }
    fm.selected = idx;
    fm_detail_close();
    if(ui_is_landscape()) {
        fm_render();
        return;
    }
    int height = ui_screen_height();
    int detail_w = width - (width <= 390 ? 24 : 32);
    int detail_h = height < 900 ? height - 160 : 560;
    int detail_x = (width - detail_w) / 2;
    int detail_y = height - detail_h - 16;
    fm.detail = fm_surface(lv_layer_top(), detail_x, detail_y, detail_w, detail_h, true);
    lv_obj_add_flag(fm.detail, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(fm.detail, fm_edge_event, LV_EVENT_PRESSED, NULL);
    lv_obj_add_event_cb(fm.detail, fm_edge_event, LV_EVENT_RELEASED, NULL);
    lv_obj_add_event_cb(fm.detail, fm_edge_event, LV_EVENT_PRESS_LOST, NULL);
    fm_bubble(fm.detail);
    lv_obj_t *close = lv_obj_create(fm.detail);
    lv_obj_remove_style_all(close);
    lv_obj_set_pos(close, detail_w - 48, 10);
    lv_obj_set_size(close, 36, 36);
    lv_obj_add_flag(close, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(close, fm_back_event, LV_EVENT_CLICKED, NULL);
    fm_icon(close, &fm387_details_close_28, 0xF2F5F8, 4, 4, 28);
    fm_bubble(close);
    lv_obj_t *heading = fm_label(fm.detail, entries[idx].name, &lv_font_montserrat_20,
                                 0xF2F5F8, 18, 12, detail_w - 76, 84);
    lv_label_set_long_mode(heading, LV_LABEL_LONG_WRAP);
    fm_icon(fm.detail, fm_asset(idx, entries[idx].kind), fm_kind_color(entries[idx].kind),
            18, 106, 32);
    char info[384], parent_path[224];
    fm_build_path(parent_path, sizeof(parent_path), entries[idx].parent);
    snprintf(info, sizeof(info), "%s · %s · %s\n%s\n\n%s",
             fm_kind_name(entries[idx].kind), entries[idx].size,
             entries[idx].time, parent_path,
             entries[idx].preview && entries[idx].preview[0] ? entries[idx].preview : ui_tr("Local sample preview"));
    fm_label(fm.detail, info, &lv_font_montserrat_16, 0xAAB6C4,
             62, 106, detail_w - 82, detail_h - 180);
}

static void fm_back_event(lv_event_t *event)
{
    (void)event;
    if(fm.detail) {
        fm_detail_close();
        fm.selected = -1;
        fm_render();
        return;
    }
    if(fm.selected >= 0) {
        fm.selected = -1;
        fm_render();
        return;
    }
    if(fm.directory >= 0) {
        fm.directory = fm_parent(fm.directory);
        fm_render();
        return;
    }
    app_nav_back();
}

static void fm_sort_event(lv_event_t *event)
{
    (void)event;
    fm.sort_mode = (fm.sort_mode + 1) % 4;
    fm_render();
}


static void fm_item_event(lv_event_t *event)
{
    if(fm.list_dragged) return;
    int idx = (int)(intptr_t)lv_event_get_user_data(event);
    if(idx == -2) {
        fm.directory = fm_parent(fm.directory);
        fm.selected = -1;
        fm_render();
        return;
    }
    if(idx < 0 || idx >= FM_ENTRY_COUNT) return;
    if(entries[idx].kind == FM_DIR) {
        fm.directory = idx;
        fm.selected = -1;
        fm_detail_close();
        fm_render();
        return;
    }

    fm.selected = idx;
    fm_detail_close();
    if(ui_is_landscape()) {
        fm_render();
        return;
    }

    int width = ui_screen_width();
    int height = ui_screen_height();
    int detail_w = width - (width <= 390 ? 24 : 32);
    int detail_h = height < 900 ? height - 160 : 560;
    int detail_x = (width - detail_w) / 2;
    int detail_y = height - detail_h - 16;
    fm.detail = fm_surface(lv_layer_top(), detail_x, detail_y, detail_w, detail_h, true);
    lv_obj_add_flag(fm.detail, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(fm.detail, fm_edge_event, LV_EVENT_PRESSED, NULL);
    lv_obj_add_event_cb(fm.detail, fm_edge_event, LV_EVENT_RELEASED, NULL);
    lv_obj_add_event_cb(fm.detail, fm_edge_event, LV_EVENT_PRESS_LOST, NULL);
    fm_bubble(fm.detail);

    lv_obj_t *close = lv_obj_create(fm.detail);
    lv_obj_remove_style_all(close);
    lv_obj_set_pos(close, detail_w - 48, 10);
    lv_obj_set_size(close, 36, 36);
    lv_obj_add_flag(close, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(close, fm_back_event, LV_EVENT_CLICKED, NULL);
    fm_icon(close, &fm387_details_close_28, 0xF2F5F8, 4, 4, 28);
    fm_bubble(close);

    lv_obj_t *heading = fm_label(fm.detail, entries[idx].name, &lv_font_montserrat_20,
                                 0xF2F5F8, 18, 12, detail_w - 76, 84);
    lv_label_set_long_mode(heading, LV_LABEL_LONG_WRAP);
    fm_icon(fm.detail, fm_asset(idx, entries[idx].kind), fm_kind_color(entries[idx].kind),
            18, 106, 32);
    char info[384];
    char parent_path[224];
    fm_build_path(parent_path, sizeof(parent_path), entries[idx].parent);
    snprintf(info, sizeof(info), "%s · %s · %s\n%s\n\n%s",
             fm_kind_name(entries[idx].kind), entries[idx].size,
             entries[idx].time, parent_path,
             entries[idx].preview && entries[idx].preview[0] ? entries[idx].preview : ui_tr("Local sample preview"));
    fm_label(fm.detail, info, &lv_font_montserrat_16, 0xAAB6C4,
             62, 106, detail_w - 82, detail_h - 180);
}


static void fm_edge_event(lv_event_t *event)
{
    lv_indev_t *indev = lv_indev_active();
    if(!indev) return;
    lv_point_t point;
    lv_indev_get_point(indev, &point);
    lv_event_code_t code = lv_event_get_code(event);
    if(code == LV_EVENT_PRESSED) {
        fm.edge_tracking = point.x <= 56 || point.x >= ui_screen_width() - 56;
        fm.edge_start_x = point.x;
        fm.edge_start_y = point.y;
    } else if((code == LV_EVENT_RELEASED || code == LV_EVENT_PRESS_LOST) && fm.edge_tracking) {
        int dx = point.x - fm.edge_start_x;
        int dy = point.y - fm.edge_start_y;
        if(abs(dx) > 96 && abs(dx) > abs(dy) * 12 / 10) fm_back_event(NULL);
        fm.edge_tracking = false;
    }
}

static void fm_list_gesture_event(lv_event_t *event)
{
    lv_indev_t *indev = lv_indev_active();
    if(!indev) return;
    lv_point_t point;
    lv_indev_get_point(indev, &point);
    lv_event_code_t code = lv_event_get_code(event);
    if(code == LV_EVENT_PRESSED) {
        fm.list_tracking = true;
        fm.list_dragged = false;
        fm.list_start_x = point.x;
        fm.list_start_y = point.y;
        return;
    }
    if(!fm.list_tracking) return;
    if(code == LV_EVENT_PRESSING) {
        int dx = point.x - fm.list_start_x;
        int dy = point.y - fm.list_start_y;
        /* A 12 px slop separates a deliberate row short-press from a list
         * drag.  LVGL keeps ownership of the vertical scroll after this
         * threshold and rows never open during the drag. */
        if(abs(dx) > 12 || abs(dy) > 12) fm.list_dragged = true;
        return;
    }
    if(code == LV_EVENT_PRESS_LOST) {
        fm.list_tracking = false;
        fm.list_dragged = true;
    } else if(code == LV_EVENT_RELEASED) {
        /* Keep list_dragged set through LV_EVENT_CLICKED so a dragged row
         * cannot be activated by event bubbling.  The next PRESSED resets it. */
        fm.list_tracking = false;
    }
}

static lv_obj_t *fm_action(lv_obj_t *parent, int x, int y, int w, int h,
                           const char *text, const lv_image_dsc_t *asset,
                           uint32_t color, lv_event_cb_t callback, intptr_t data)
{
    lv_obj_t *button = lv_obj_create(parent);
    lv_obj_remove_style_all(button);
    lv_obj_set_pos(button, x, y);
    lv_obj_set_size(button, w, h);
    lv_obj_set_style_bg_color(button, ui_theme_color(0x202A35), 0);
    lv_obj_set_style_bg_opa(button, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(button, 1, 0);
    lv_obj_set_style_border_color(button, ui_theme_color(0x25303A), 0);
    lv_obj_set_style_radius(button, 8, 0);
    lv_obj_add_flag(button, LV_OBJ_FLAG_CLICKABLE);
    if(callback) lv_obj_add_event_cb(button, callback, LV_EVENT_CLICKED, (void *)data);
    if(asset) fm_icon(button, asset, color, 8, (h - 28) / 2, 28);
    fm_label(button, text, &lv_font_montserrat_16, 0xF2F5F8,
             asset ? 44 : 12, (h - 22) / 2, w - (asset ? 52 : 24), 24);
    fm_bubble(button);
    return button;
}

static void fm_render(void)
{
    if(!fm.root) return;
    if(fm.detail) {
        lv_obj_del(fm.detail);
        fm.detail = NULL;
    }
    lv_obj_clean(fm.root);
    fm.path = fm.toolbar = fm.list = fm.sort = NULL;

    int width = ui_screen_width();
    int height = ui_screen_height();
    int content_top = ui_status_bar_height() + 10;
    int content_bottom = height - 12;
    int margin = ui_is_landscape() ? 44 : (width <= 390 ? 16 : 24);

    int left_x = margin;
    int left_w = ui_is_landscape() ? 248 : width - margin * 2;
    int list_x = ui_is_landscape() ? left_x + left_w + 16 : margin;
    int list_w = ui_is_landscape() ? width - list_x - margin : width - margin * 2;

    if(ui_is_landscape()) {
        /* The left strip holds sorting and the selected-file details. It is
         * deliberately unboxed so the file list receives the full right pane. */
        fm_icon(fm.root, &fm387_storage_32, 0x25C281, left_x + 2, content_top + 2, 32);
        fm_label(fm.root, ui_tr("SD card"), &lv_font_montserrat_18, 0xF2F5F8,
                 left_x + 44, content_top + 5, left_w - 48, 24);
        fm_label(fm.root, ui_tr("Local sample · /root"), &lv_font_montserrat_14, 0xAAB6C4,
                 left_x + 2, content_top + 40, left_w - 8, 20);
        fm_label(fm.root, ui_tr("Storage"), &lv_font_montserrat_14, 0xAAB6C4,
                 left_x + 2, content_top + 66, left_w - 8, 20);
        fm_storage_bar(fm.root, left_x + 2, content_top + 88, left_w - 8);
        fm_label(fm.root, ui_tr("Sort"), &lv_font_montserrat_14, 0xAAB6C4,
                 left_x + 2, content_top + 134, 60, 20);
        fm.sort = fm_action(fm.root, left_x, content_top + 154, left_w, 42,
                            fm_sort_text(), fm_sort_asset(), 0x25C281,
                            fm_sort_event, 0);
        fm_label(fm.root, ui_tr("Details"), &lv_font_montserrat_14, 0xAAB6C4,
                 left_x + 2, content_top + 212, left_w - 8, 20);

        if(fm.selected >= 0 && fm.selected < FM_ENTRY_COUNT) {
            int idx = fm.selected;
            char info[320];
            fm_icon(fm.root, fm_asset(idx, entries[idx].kind),
                    fm_kind_color(entries[idx].kind), left_x + 2, content_top + 242, 32);
            lv_obj_t *name = fm_label(fm.root, entries[idx].name,
                                      &lv_font_montserrat_18, 0xF2F5F8,
                                      left_x + 44, content_top + 240,
                                      left_w - 48, 92);
            lv_label_set_long_mode(name, LV_LABEL_LONG_WRAP);
            char parent_path[224];
            fm_build_path(parent_path, sizeof(parent_path), entries[idx].parent);
            snprintf(info, sizeof(info), "%s · %s · %s\n%s\n\n%s",
                     fm_kind_name(entries[idx].kind), entries[idx].size,
                     entries[idx].time, parent_path,
                     entries[idx].preview && entries[idx].preview[0] ?
                         entries[idx].preview : ui_tr("Local sample preview"));
            lv_obj_t *details = fm_label(fm.root, info, &lv_font_montserrat_14,
                                         0xAAB6C4, left_x + 2, content_top + 338,
                                         left_w - 8, content_bottom - content_top - 340);
            lv_label_set_long_mode(details, LV_LABEL_LONG_WRAP);
        } else {
            fm_label(fm.root, ui_tr("Select a file\nto see its details."),
                     &lv_font_montserrat_16, 0xAAB6C4,
                     left_x + 2, content_top + 248, left_w - 8, 56);
        }

        int path_y = content_bottom - 34;
        int list_y = content_top;
        int list_h = path_y - list_y - 8;
        fm.list = fm_scroll_area(fm.root, list_x, list_y, list_w, list_h);
        lv_obj_add_event_cb(fm.list, fm_edge_event, LV_EVENT_PRESSED, NULL);
        lv_obj_add_event_cb(fm.list, fm_edge_event, LV_EVENT_RELEASED, NULL);
        lv_obj_add_event_cb(fm.list, fm_edge_event, LV_EVENT_PRESS_LOST, NULL);
        lv_obj_add_event_cb(fm.list, fm_list_gesture_event, LV_EVENT_PRESSED, NULL);
        lv_obj_add_event_cb(fm.list, fm_list_gesture_event, LV_EVENT_PRESSING, NULL);
        lv_obj_add_event_cb(fm.list, fm_list_gesture_event, LV_EVENT_RELEASED, NULL);
        lv_obj_add_event_cb(fm.list, fm_list_gesture_event, LV_EVENT_PRESS_LOST, NULL);
        fm_bubble(fm.list);
        int count = 0;
        for(int i = 0; i < FM_ENTRY_COUNT; ++i)
            if(entries[i].parent == fm.directory) fm_order[count++] = i;
        qsort(fm_order, count, sizeof(fm_order[0]), fm_compare);
        fm.visible_count = count + (fm.directory >= 0 ? 1 : 0);

        int row_h = 54;
        int row_gap = 5;
        if(count == 0) {
            fm_icon(fm.list, &fm387_empty_folder_32, 0xAAB6C4,
                    list_w / 2 - 16, 34, 32);
            fm_label(fm.list, ui_tr("This folder is empty"), &lv_font_montserrat_18,
                     0xF2F5F8, 0, 78, list_w, 24);
            fm_label(fm.list, ui_tr("No sample files at this path"), &lv_font_montserrat_14,
                     0xAAB6C4, 0, 108, list_w, 20);
        }
        if(fm.directory >= 0) {
            lv_obj_t *up = lv_obj_create(fm.list);
            lv_obj_remove_style_all(up);
            lv_obj_set_pos(up, 4, 4);
            lv_obj_set_size(up, list_w - 16, row_h);
            lv_obj_set_style_bg_color(up, ui_theme_color(0x202A35), 0);
            lv_obj_set_style_bg_opa(up, LV_OPA_COVER, 0);
            lv_obj_set_style_radius(up, 8, 0);
            lv_obj_add_flag(up, LV_OBJ_FLAG_CLICKABLE);
            lv_obj_add_event_cb(up, fm_item_event, LV_EVENT_CLICKED, (void *)(intptr_t)-2);
            fm_icon(up, &fm387_folder_open_28, 0xAAB6C4, 12, 13, 28);
            fm_label(up, "..", &lv_font_montserrat_16, 0xF2F5F8,
                     52, 16, list_w - 90, 22);
            fm_bubble(up);
        }
        for(int n = 0; n < count; ++n) {
            int idx = fm_order[n];
            int y = (n + (fm.directory >= 0 ? 1 : 0)) * (row_h + row_gap) + 4;
            int row_w = list_w - 16;
            lv_obj_t *row = lv_obj_create(fm.list);
            lv_obj_remove_style_all(row);
            lv_obj_set_pos(row, 4, y);
            lv_obj_set_size(row, row_w, row_h);
            lv_obj_set_style_bg_color(row,
                                      ui_theme_color(idx == fm.selected ? 0x203C33 : 0x202A35), 0);
            lv_obj_set_style_bg_opa(row, LV_OPA_COVER, 0);
            lv_obj_set_style_radius(row, 8, 0);
            lv_obj_add_flag(row, LV_OBJ_FLAG_CLICKABLE);
            lv_obj_add_event_cb(row, fm_item_event, LV_EVENT_CLICKED, (void *)(intptr_t)idx);
            fm_icon(row, fm_asset(idx, entries[idx].kind),
                    fm_kind_color(entries[idx].kind), 12, 13, 28);
            int name_w = row_w - 52 - 176 - 24;
            lv_obj_t *name = fm_label(row, entries[idx].name,
                                      &lv_font_montserrat_18, 0xF2F5F8,
                                      52, 15, name_w, 24);
            lv_label_set_long_mode(name, LV_LABEL_LONG_DOT);
            fm_label(row, entries[idx].size, &lv_font_montserrat_14,
                     0xAAB6C4, row_w - 176, 17, 78, 20);
            fm_label(row, entries[idx].time, &lv_font_montserrat_14,
                     0xAAB6C4, row_w - 92, 17, 82, 20);
            fm_bubble(row);
        }

        char path[224];
        fm_build_path(path, sizeof(path), fm.directory);
        lv_obj_t *path_label_landscape = fm_label(fm.root, path, &lv_font_montserrat_16, 0xAAB6C4,
                 list_x + 4, path_y + 4, list_w - 8, 22);
        lv_label_set_long_mode(path_label_landscape, LV_LABEL_LONG_DOT);
        return;
    }

    /* Portrait and phone retain a single-column file list. Controls remain
     * above the list and the current real K230 path stays at the bottom. */
    fm_icon(fm.root, &fm387_storage_32, 0x25C281,
            margin + 2, content_top + 2, 32);
    fm_label(fm.root, ui_tr("SD card · /root"), &lv_font_montserrat_16, 0xF2F5F8,
             margin + 44, content_top + 6, list_w - 48, 24);
    int sort_y = content_top + 44;
    fm.sort = fm_action(fm.root, margin, sort_y, list_w, 40,
                        fm_sort_text(), fm_sort_asset(), 0x25C281,
                        fm_sort_event, 0);

    int path_h = 34;
    int path_y = content_bottom - path_h;
    int list_y = sort_y + 48;
    int list_h = path_y - list_y - 8;
    fm.list = fm_scroll_area(fm.root, margin, list_y, list_w, list_h);
    lv_obj_add_event_cb(fm.list, fm_edge_event, LV_EVENT_PRESSED, NULL);
    lv_obj_add_event_cb(fm.list, fm_edge_event, LV_EVENT_RELEASED, NULL);
    lv_obj_add_event_cb(fm.list, fm_edge_event, LV_EVENT_PRESS_LOST, NULL);
    lv_obj_add_event_cb(fm.list, fm_list_gesture_event, LV_EVENT_PRESSED, NULL);
    lv_obj_add_event_cb(fm.list, fm_list_gesture_event, LV_EVENT_PRESSING, NULL);
    lv_obj_add_event_cb(fm.list, fm_list_gesture_event, LV_EVENT_RELEASED, NULL);
    lv_obj_add_event_cb(fm.list, fm_list_gesture_event, LV_EVENT_PRESS_LOST, NULL);
    fm_bubble(fm.list);
    int count = 0;
    for(int i = 0; i < FM_ENTRY_COUNT; ++i)
        if(entries[i].parent == fm.directory) fm_order[count++] = i;
    qsort(fm_order, count, sizeof(fm_order[0]), fm_compare);
    int row_h = width <= 390 ? 66 : 70;
    int row_gap = 5;
    fm.visible_count = count + (fm.directory >= 0 ? 1 : 0);
    if(fm.directory >= 0) {
        lv_obj_t *up = lv_obj_create(fm.list);
        lv_obj_remove_style_all(up);
        lv_obj_set_pos(up, 4, 4);
        lv_obj_set_size(up, list_w - 16, row_h);
        lv_obj_set_style_bg_color(up, ui_theme_color(0x202A35), 0);
        lv_obj_set_style_bg_opa(up, LV_OPA_COVER, 0);
        lv_obj_set_style_radius(up, 8, 0);
        lv_obj_add_flag(up, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_event_cb(up, fm_item_event, LV_EVENT_CLICKED, (void *)(intptr_t)-2);
        fm_icon(up, &fm387_folder_open_28, 0xAAB6C4, 12, (row_h - 28) / 2, 28);
        fm_label(up, "..", &lv_font_montserrat_18, 0xF2F5F8,
                 52, 18, list_w - 92, 24);
        fm_bubble(up);
    }
    if(count == 0) {
        int empty_y = fm.directory >= 0 ? row_h + 16 : 16;
        fm_icon(fm.list, &fm387_empty_folder_32, 0xAAB6C4,
                list_w / 2 - 16, empty_y + 26, 32);
        fm_label(fm.list, ui_tr("This folder is empty"), &lv_font_montserrat_18,
                 0xF2F5F8, 0, empty_y + 70, list_w, 24);
        fm_label(fm.list, ui_tr("No sample files at this path"), &lv_font_montserrat_14,
                 0xAAB6C4, 0, empty_y + 100, list_w, 20);
    } else {
        for(int n = 0; n < count; ++n) {
            int idx = fm_order[n];
            int y = (n + (fm.directory >= 0 ? 1 : 0)) * (row_h + row_gap) + 4;
            int row_w = list_w - 16;
            lv_obj_t *row = lv_obj_create(fm.list);
            lv_obj_remove_style_all(row);
            lv_obj_set_pos(row, 4, y);
            lv_obj_set_size(row, row_w, row_h);
            lv_obj_set_style_bg_color(row,
                                      ui_theme_color(idx == fm.selected ? 0x203C33 : 0x202A35), 0);
            lv_obj_set_style_bg_opa(row, LV_OPA_COVER, 0);
            lv_obj_set_style_radius(row, 8, 0);
            lv_obj_add_flag(row, LV_OBJ_FLAG_CLICKABLE);
            lv_obj_add_event_cb(row, fm_item_event, LV_EVENT_CLICKED, (void *)(intptr_t)idx);
            fm_icon(row, fm_asset(idx, entries[idx].kind),
                    fm_kind_color(entries[idx].kind), 12, (row_h - 28) / 2, 28);
            lv_obj_t *name = fm_label(row, entries[idx].name,
                                      &lv_font_montserrat_18, 0xF2F5F8,
                                      52, 8, row_w - 64, 28);
            lv_label_set_long_mode(name, LV_LABEL_LONG_DOT);
            char metadata[128];
            snprintf(metadata, sizeof(metadata), "%s · %s",
                     entries[idx].size, entries[idx].time);
            fm_label(row, metadata, &lv_font_montserrat_14, 0xAAB6C4,
                     52, row_h - 26, row_w - 64, 20);
            fm_bubble(row);
        }
    }

    char path[224];
    fm_build_path(path, sizeof(path), fm.directory);
    lv_obj_t *path_label = fm_label(fm.root, path, &lv_font_montserrat_14,
                                    0xAAB6C4, margin + 2, path_y + 7,
                                    list_w - 4, 20);
    lv_label_set_long_mode(path_label, LV_LABEL_LONG_DOT);
}

void ui_file_manager_create(lv_obj_t *parent)
{
    memset(&fm, 0, sizeof(fm));
    fm.root = parent;
    fm.directory = FM_ROOT;
    fm.selected = -1;
    fm.sort_mode = FM_SORT_NAME_ASC;
    lv_obj_add_event_cb(parent, fm_edge_event, LV_EVENT_PRESSED, NULL);
    lv_obj_add_event_cb(parent, fm_edge_event, LV_EVENT_RELEASED, NULL);
    lv_obj_add_event_cb(parent, fm_edge_event, LV_EVENT_PRESS_LOST, NULL);
    fm_render();
}

void ui_file_manager_cleanup(void)
{
    if(fm.detail) lv_obj_del(fm.detail);
    fm = (fm_state_t){0};
}

EMSCRIPTEN_KEEPALIVE int file_manager_observe(int field, int index)
{
    if(!fm.root) return -1;
    if(field == 0) return fm.directory;
    if(field == 1) return fm.sort_mode;
    if(field == 2) return fm.selected;
    if(field == 3) return fm.visible_count;
    if(field == 4 && index >= 0 && index < fm.visible_count)
        return index == 0 && fm.directory >= 0 ? -2 : fm_order[index - (fm.directory >= 0 ? 1 : 0)];
    if(field == 5) return FM_STORAGE_CAPACITY_MB;
    if(field == 6) return FM_STORAGE_USED_MB;
    if(field == 7) return fm_storage_used_percent();
    return -1;
}
