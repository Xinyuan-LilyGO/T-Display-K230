#include "ui_icons.h"

#include "ui_icon_assets.h"
#include "ui_christmas.h"
#include "ui_iphone_glass.h"
#include "ui_retro_theme.h"
#include "ui_minecraft.h"

#include <stdlib.h>
#include <string.h>

#define UI_ICON_BASE "/root/app/k230_phone_ui/icons/app/"
#define UI_ICON_FILE(name) UI_ICON_BASE name ".png"

typedef struct icon_box_entry {
    struct icon_box_entry *next;
    lv_obj_t *box;
    lv_obj_t *background;
    lv_obj_t *outline;
    lv_obj_t *glyph;
    lv_obj_t *marker;
    lv_obj_t *arrow;
    int semantic_index;
    int monochrome_glyph;
    bool settings_row;
} icon_box_entry_t;

static icon_box_entry_t *icon_boxes;

static const uint32_t icon_backgrounds[UI_THEME_COUNT] = {
    0x1B2631, 0x182B41, 0xFFFFFF, 0xFAFFFC, 0xFFFBFD, 0x1E4235, 0x647CB9, 0x2D6B80, 0xFFC34E, 0x201A2D, 0x6B815B, 0xFFFBFD,
};

static int christmas_index(int index, int settings)
{
    if(!settings) return index;
    switch((page_id_t)index) {
    case PAGE_WEATHER: return 2;
    case PAGE_ETHERNET: return 0;
    case PAGE_WIFI:
    case PAGE_BLE: return 1;
    default: return index;
    }
}

static const uint32_t semantic_colors[UI_THEME_COUNT][6] = {
    {0x3DA5FF, 0x2563EB, 0x25C281, 0x94A3B8, 0x8B5CF6, 0xF59E0B},
    {0x72BCFF, 0x7EA4FF, 0x72BCFF, 0xA8C4E7, 0xB5C1FF, 0xF2B880},
    {0x2E82D0, 0x336ED0, 0x167A58, 0x5B6C7D, 0x3A66A8, 0xB16A1E},
    {0x2B83C8, 0x3568C6, 0x22694B, 0x52705E, 0x3D7772, 0x9A6B24},
    {0xC34D82, 0x9857A1, 0xB63E78, 0x865E73, 0x9857A1, 0xB66A32},
    {0xF4AFB8, 0x9FD5B5, 0xF1C778, 0x9FD5B5, 0xF4AFB8, 0xF1C778},
    {0xF0F5FF, 0xF0F5FF, 0xF0F5FF, 0xF0F5FF, 0xF0F5FF, 0xF0F5FF},
    {0xECFAFF, 0xECFAFF, 0xECFAFF, 0xECFAFF, 0xECFAFF, 0xECFAFF},
    {0x754109, 0x842F21, 0x216237, 0x754109, 0x842F21, 0x216237},
    {0xC4F45C, 0xBDA0EF, 0xFFA45C, 0xC4F45C, 0xBDA0EF, 0xFFA45C},
    {0xE8F3D6, 0xFFE1A0, 0xE8F3D6, 0xE8F3D6, 0xFFE1A0, 0xE8F3D6},
    {0xC34D82, 0x9857A1, 0xB63E78, 0x865E73, 0x9857A1, 0xB66A32},
};

static uint32_t icon_background_color(int theme)
{
    lv_color_t color;

    if(theme < 0 || theme >= UI_THEME_COUNT) {
        theme = 0;
    }
    if(theme != UI_THEME_CUSTOM) {
        return icon_backgrounds[theme];
    }
    color = ui_theme_color_for_index(theme, 0x171F28);
    return ((uint32_t)color.red << 16) | ((uint32_t)color.green << 8) |
           color.blue;
}

static void icon_box_apply_theme(lv_obj_t *box)
{
    static const int radii[UI_THEME_COUNT] = {
        4, LV_RADIUS_CIRCLE, 15, 26, LV_RADIUS_CIRCLE, 24, 24, 24, 0, 0, 0, LV_RADIUS_CIRCLE,
    };
    int theme = ui_theme_current();
    lv_color_t accent = ui_theme_color(0x25C281);

    if(theme < 0 || theme >= UI_THEME_COUNT) {
        theme = 0;
    }

    ui_theme_set_bg_fixed(box, lv_color_hex(0x000000), 0);
    lv_obj_set_style_radius(box, radii[theme], 0);
    if(theme == 4) {
        lv_obj_set_style_bg_color(box,
                                  lv_color_hex(icon_background_color(theme)), 0);
        lv_obj_set_style_bg_opa(box, LV_OPA_COVER, 0);
        lv_obj_set_style_border_width(box, 1, 0);
        lv_obj_set_style_border_color(box, accent, 0);
        lv_obj_set_style_outline_width(box, 2, 0);
        lv_obj_set_style_outline_pad(box, 0, 0);
        lv_obj_set_style_outline_color(box, accent, 0);
        lv_obj_set_style_shadow_width(box, 4, 0);
        lv_obj_set_style_shadow_opa(box, LV_OPA_20, 0);
        lv_obj_set_style_shadow_color(box, lv_color_hex(0x7D3150), 0);
    } else {
        lv_obj_set_style_bg_opa(box, LV_OPA_TRANSP, 0);
        lv_obj_set_style_border_width(box, 0, 0);
        lv_obj_set_style_outline_width(box, 0, 0);
    }
    lv_obj_set_style_shadow_width(box, theme == 1 || theme == 4 ? 7 : 0, 0);
    if(theme == 1 || theme == 4) {
        lv_obj_set_style_shadow_opa(box, LV_OPA_20, 0);
        lv_obj_set_style_shadow_color(box, accent, 0);
    }
}

static void icon_box_deleted(lv_event_t *event)
{
    lv_obj_t *box = lv_event_get_target(event);
    icon_box_entry_t **entry = &icon_boxes;

    while(*entry) {
        icon_box_entry_t *current = *entry;

        if(current->box == box) {
            *entry = current->next;
            free(current);
        } else {
            entry = &current->next;
        }
    }
}

static icon_box_entry_t *icon_box_find(lv_obj_t *box)
{
    icon_box_entry_t *entry;

    for(entry = icon_boxes; entry; entry = entry->next) {
        if(entry->box == box) {
            return entry;
        }
    }
    return NULL;
}

static icon_box_entry_t *icon_box_track(lv_obj_t *box, int semantic_index,
                                        bool settings_row)
{
    icon_box_entry_t *entry = icon_box_find(box);

    if(entry) {
        entry->semantic_index = semantic_index;
        return entry;
    }

    entry = malloc(sizeof(*entry));
    if(!entry) {
        return NULL;
    }
    memset(entry, 0, sizeof(*entry));
    entry->box = box;
    entry->semantic_index = semantic_index;
    entry->settings_row = settings_row;
    if(!settings_row) {
        entry->background = lv_image_create(box);
        entry->outline = lv_image_create(box);
        lv_obj_clear_flag(entry->background,
                          LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_clear_flag(entry->outline,
                          LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    }
    ui_christmas_icon(box, christmas_index(semantic_index, settings_row), settings_row);
    ui_iphone_glass_surface(box, 1);
    ui_retro_theme_icon(box, semantic_index, settings_row);
    entry->next = icon_boxes;
    icon_boxes = entry;
    lv_obj_add_event_cb(box, icon_box_deleted, LV_EVENT_DELETE, NULL);
    return entry;
}

static const char *ui_icon_name_for_page(page_id_t page)
{
    switch(page) {
    case PAGE_HOME_ASSISTANT:
        return "home_assistant";
    case PAGE_CAMERA:
        return "camera";
    case PAGE_QR_SCANNER:
        return "qrcode";
    case PAGE_NETWORK:
        return "network";
    case PAGE_WIFI:
        return "wifi";
    case PAGE_WIFI_IPERF:
        return "wifi_test";
    case PAGE_ETHERNET:
        return "ethernet";
    case PAGE_BLE:
        return "bluetooth";
    case PAGE_MUSIC:
        return "music";
    case PAGE_VIDEO:
        return "video";
    case PAGE_NET_RADIO:
        return "radio";
    case PAGE_RECORDER:
        return "record";
    case PAGE_MIC_FFT:
        return "mic_fft";
    case PAGE_LORA:
        return "lora";
    case PAGE_RF_EXPLORER:
        return "radio";
    case PAGE_MESHTASTIC:
        return "meshtastic";
    case PAGE_LORA_FLRC:
        return "lora_flrc";
    case PAGE_HALOW:
        return "halow";
    case PAGE_LORAWAN:
        return "lorawan";
    case PAGE_ADSB:
        return "adsb";
    case PAGE_NES:
        return "nes";
    case PAGE_GAMEBOY:
        return "gameboy";
    case PAGE_SYSTEM:
        return "system";
    case PAGE_STORAGE_EXPAND:
        return "mtp";
    case PAGE_DISPLAY:
        return "display";
    case PAGE_DISPLAY_TEST:
        return "screen_test";
    case PAGE_LANGUAGE:
        return "language";
    case PAGE_TIME:
        return "time";
    case PAGE_AUDIO_SETTINGS:
    case PAGE_AUDIO_OUTPUT:
        return "audio";
    case PAGE_NOTIFICATION_SETTINGS:
        return "notifications";
    case PAGE_HAPTIC:
        return "touch";
    case PAGE_APP_STARTUP:
        return "startup";
    case PAGE_I2S_TEST:
        return "i2s";
    case PAGE_I2C_SCAN:
        return "i2c";
    case PAGE_HDMI_TEST:
        return "hdmi";
    case PAGE_FAN:
        return "fan";
    case PAGE_SENSORS:
        return "sensors";
    case PAGE_BQ25896:
        return "charger";
    case PAGE_BATTERY:
        return "battery";
    case PAGE_KEYBOARD_SETTINGS:
    case PAGE_KEYBOARD_HOTKEYS:
    case PAGE_KEYBOARD_HOTKEY_ACTION:
    case PAGE_KEYBOARD_TEST:
        return "keyboard";
    case PAGE_BUTTON_TEST:
    case PAGE_INT0_TEST:
    case PAGE_TOUCH_TEST:
        return "touch";
    case PAGE_XL9555_TEST:
        return "led";
    case PAGE_CELLULAR:
        return "cellular";
    case PAGE_USB_MODEM:
        return "usb_modem";
    case PAGE_FILES:
        return "mtp";
    case PAGE_AI:
        return "number_gesture";
    case PAGE_AI_RPS:
        return "rps";
    case PAGE_XIAOZHI:
    case PAGE_PICOCLAW:
        return "ai";
    case PAGE_RTSP:
        return "rtsp";
    case PAGE_TERMINAL:
        return "terminal";
    case PAGE_ABOUT:
        return "about";
    case PAGE_GALLERY:
        return "gallery";
    case PAGE_SCREENSHOT:
        return "screenshot";
    case PAGE_MOTION:
        return "motion";
    case PAGE_SETTINGS:
        return "settings";
    case PAGE_LOGS:
        return "logs";
    case PAGE_REBOOT:
        return "reboot";
    case PAGE_NRF52840_DFU:
        return "dfu";
    case PAGE_NRF9151_MTP_UPGRADE:
        return "mtp";
    case PAGE_HOME:
    default:
        return NULL;
    }
}

const char *ui_icon_path_for_page(page_id_t page)
{
    switch(page) {
    case PAGE_HOME_ASSISTANT:
        return UI_ICON_FILE("home_assistant");
    case PAGE_CAMERA:
        return UI_ICON_FILE("camera");
    case PAGE_QR_SCANNER:
        return UI_ICON_FILE("qrcode");
    case PAGE_WEATHER:
        return "/root/app/k230_phone_ui/icons/weather/weather-icons/56/partly-cloudy.png";
    case PAGE_NETWORK:
        return UI_ICON_FILE("network");
    case PAGE_WIFI:
        return UI_ICON_FILE("wifi");
    case PAGE_WIFI_IPERF:
        return UI_ICON_FILE("wifi_test");
    case PAGE_ETHERNET:
        return UI_ICON_FILE("ethernet");
    case PAGE_BLE:
        return UI_ICON_FILE("bluetooth");
    case PAGE_MUSIC:
        return UI_ICON_FILE("music");
    case PAGE_VIDEO:
        return UI_ICON_FILE("video");
    case PAGE_NET_RADIO:
        return UI_ICON_FILE("radio");
    case PAGE_RECORDER:
        return UI_ICON_FILE("record");
    case PAGE_MIC_FFT:
        return UI_ICON_FILE("mic_fft");
    case PAGE_LORA:
        return UI_ICON_FILE("lora");
    case PAGE_RF_EXPLORER:
        return UI_ICON_FILE("radio");
    case PAGE_MESHTASTIC:
        return UI_ICON_FILE("meshtastic");
    case PAGE_LORA_FLRC:
        return UI_ICON_FILE("lora_flrc");
    case PAGE_HALOW:
        return UI_ICON_FILE("halow");
    case PAGE_LORAWAN:
        return UI_ICON_FILE("lorawan");
    case PAGE_ADSB:
        return UI_ICON_FILE("adsb");
    case PAGE_NES:
        return UI_ICON_FILE("nes");
    case PAGE_GAMEBOY:
        return UI_ICON_FILE("gameboy");
    case PAGE_SYSTEM:
        return UI_ICON_FILE("system");
    case PAGE_STORAGE_EXPAND:
        return UI_ICON_FILE("mtp");
    case PAGE_DISPLAY:
        return UI_ICON_FILE("display");
    case PAGE_DISPLAY_TEST:
        return UI_ICON_FILE("screen_test");
    case PAGE_LANGUAGE:
        return UI_ICON_FILE("language");
    case PAGE_TIME:
        return UI_ICON_FILE("time");
    case PAGE_AUDIO_SETTINGS:
    case PAGE_AUDIO_OUTPUT:
        return UI_ICON_FILE("audio");
    case PAGE_NOTIFICATION_SETTINGS:
        return UI_ICON_FILE("notifications");
    case PAGE_HAPTIC:
        return UI_ICON_FILE("touch");
    case PAGE_APP_STARTUP:
        return UI_ICON_FILE("startup");
    case PAGE_I2S_TEST:
        return UI_ICON_FILE("i2s");
    case PAGE_I2C_SCAN:
        return UI_ICON_FILE("i2c");
    case PAGE_HDMI_TEST:
        return UI_ICON_FILE("hdmi");
    case PAGE_FAN:
        return UI_ICON_FILE("fan");
    case PAGE_SENSORS:
        return UI_ICON_FILE("sensors");
    case PAGE_BQ25896:
        return UI_ICON_FILE("charger");
    case PAGE_BATTERY:
        return UI_ICON_FILE("battery");
    case PAGE_KEYBOARD_SETTINGS:
    case PAGE_KEYBOARD_HOTKEYS:
    case PAGE_KEYBOARD_HOTKEY_ACTION:
    case PAGE_KEYBOARD_TEST:
        return UI_ICON_FILE("keyboard");
    case PAGE_BUTTON_TEST:
    case PAGE_INT0_TEST:
    case PAGE_TOUCH_TEST:
        return UI_ICON_FILE("touch");
    case PAGE_XL9555_TEST:
        return UI_ICON_FILE("led");
    case PAGE_CELLULAR:
        return UI_ICON_FILE("cellular");
    case PAGE_USB_MODEM:
        return UI_ICON_FILE("usb_modem");
    case PAGE_FILES:
        return UI_ICON_FILE("mtp");
    case PAGE_AI:
        return UI_ICON_FILE("number_gesture");
    case PAGE_AI_RPS:
        return UI_ICON_FILE("rps");
    case PAGE_XIAOZHI:
    case PAGE_PICOCLAW:
        return UI_ICON_FILE("ai");
    case PAGE_RTSP:
        return UI_ICON_FILE("rtsp");
    case PAGE_TERMINAL:
        return UI_ICON_FILE("terminal");
    case PAGE_ABOUT:
        return UI_ICON_FILE("about");
    case PAGE_GALLERY:
        return UI_ICON_FILE("gallery");
    case PAGE_SCREENSHOT:
        return UI_ICON_FILE("screenshot");
    case PAGE_MOTION:
        return UI_ICON_FILE("motion");
    case PAGE_SETTINGS:
        return UI_ICON_FILE("settings");
    case PAGE_LOGS:
        return UI_ICON_FILE("logs");
    case PAGE_REBOOT:
        return UI_ICON_FILE("reboot");
    case PAGE_NRF52840_DFU:
        return UI_ICON_FILE("dfu");
    case PAGE_HOME:
    default:
        return NULL;
    }
}

int ui_page_has_asset_icon(page_id_t page)
{
    const char *name = ui_icon_name_for_page(page);
    const char *path = ui_icon_path_for_page(page);

    if(name && ui_icon_asset_for_name(name)) {
        return 1;
    }
    return path && ui_path_exists(path);
}

void ui_style_icon_box_for_page(lv_obj_t *box, int semantic_index)
{
    icon_box_entry_t *entry = icon_box_track(box, semantic_index, false);
    icon_box_apply_theme(box);
    if(entry) {
            int theme = ui_theme_current();
            const lv_image_dsc_t *asset = ui_icon_skin_asset(theme);
            lv_color_t accent = ui_theme_color(0x25C281);
            int size = lv_obj_get_width(box);
            int scale = size > 0 ? size * 256 / 96 : 256;

            lv_image_set_src(entry->background, asset);
            lv_image_set_scale(entry->background, scale);
            lv_obj_set_style_image_recolor(entry->background,
                                           lv_color_hex(icon_background_color(theme)), 0);
            lv_obj_set_style_image_recolor_opa(entry->background,
                                               LV_OPA_COVER, 0);
            if(theme == 4 || ui_retro_theme_active() || theme == UI_THEME_CHRISTMAS || (theme == UI_THEME_IPHONE_GLASS || theme == UI_THEME_LIQUID_GLASS)) {
                lv_obj_add_flag(entry->background, LV_OBJ_FLAG_HIDDEN);
            } else {
                lv_obj_clear_flag(entry->background, LV_OBJ_FLAG_HIDDEN);
            }
            lv_obj_center(entry->background);
            lv_obj_move_background(entry->background);
            lv_image_set_src(entry->outline,
                             ui_icon_skin_outline_asset(ui_theme_current()));
            lv_image_set_scale(entry->outline, scale);
            lv_obj_set_style_image_recolor(entry->outline,
                                           accent, 0);
            lv_obj_set_style_image_recolor_opa(entry->outline,
                                               LV_OPA_COVER, 0);
            lv_obj_set_flag(entry->outline, LV_OBJ_FLAG_HIDDEN, ui_retro_theme_active() || theme == UI_THEME_CHRISTMAS || (theme == UI_THEME_IPHONE_GLASS || theme == UI_THEME_LIQUID_GLASS));
            lv_obj_center(entry->outline);
    }
}

static void settings_icon_box_apply_theme(lv_obj_t *box)
{
    lv_obj_set_style_radius(box, 16, 0);
    ui_theme_set_bg_fixed(box,
                          lv_color_hex(icon_background_color(ui_theme_current())), 0);
    lv_obj_set_style_bg_opa(box, ui_theme_current() == UI_THEME_CHRISTMAS ? LV_OPA_TRANSP : LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(box, 0, 0);
    lv_obj_set_style_outline_width(box, 0, 0);
    lv_obj_set_style_shadow_width(box, 0, 0);
}

void ui_style_settings_icon_box(lv_obj_t *box, int semantic_index)
{
    icon_box_track(box, semantic_index, true);
    settings_icon_box_apply_theme(box);
}

void ui_icons_apply_theme(void)
{
    icon_box_entry_t *entry;

    for(entry = icon_boxes; entry; entry = entry->next) {
        if(lv_obj_is_valid(entry->box)) {
            int theme = ui_theme_current();

            if(entry->settings_row) {
                settings_icon_box_apply_theme(entry->box);
            } else {
                icon_box_apply_theme(entry->box);
                lv_color_t accent = ui_theme_color(0x25C281);
                int size = lv_obj_get_width(entry->box);
                int scale = size > 0 ? size * 256 / 96 : 256;

                lv_image_set_src(entry->background,
                                 ui_icon_skin_asset(theme));
                lv_image_set_scale(entry->background, scale);
                lv_obj_set_style_image_recolor(
                    entry->background,
                    lv_color_hex(icon_background_color(theme)), 0);
                lv_obj_set_style_image_recolor_opa(entry->background,
                                                   LV_OPA_COVER, 0);
                if(theme == 4 || ui_retro_theme_active() || theme == UI_THEME_CHRISTMAS || (theme == UI_THEME_IPHONE_GLASS || theme == UI_THEME_LIQUID_GLASS)) {
                    lv_obj_add_flag(entry->background, LV_OBJ_FLAG_HIDDEN);
                } else {
                    lv_obj_clear_flag(entry->background, LV_OBJ_FLAG_HIDDEN);
                }
                lv_obj_center(entry->background);
                lv_image_set_src(entry->outline,
                                 ui_icon_skin_outline_asset(theme));
                lv_image_set_scale(entry->outline, scale);
                lv_obj_set_style_image_recolor(
                    entry->outline,
                    accent, 0);
                lv_obj_set_style_image_recolor_opa(entry->outline,
                                                   LV_OPA_COVER, 0);
                lv_obj_set_flag(entry->outline, LV_OBJ_FLAG_HIDDEN, ui_retro_theme_active() || theme == UI_THEME_CHRISTMAS || (theme == UI_THEME_IPHONE_GLASS || theme == UI_THEME_LIQUID_GLASS));
                lv_obj_center(entry->outline);
            }
            {
                if(entry->glyph && (entry->monochrome_glyph || (theme == UI_THEME_MINECRAFT && !ui_is_landscape()))) {
                    lv_obj_set_style_image_recolor(entry->glyph,
                        lv_color_hex(theme == UI_THEME_CHRISTMAS ?
                            ui_christmas_ink(christmas_index(entry->semantic_index, entry->settings_row)) :
                            ui_icon_semantic_color(entry->semantic_index)), 0);
                    lv_obj_set_style_image_recolor_opa(entry->glyph,
                                                       LV_OPA_COVER, 0);
                } else if(entry->glyph) {
                    lv_obj_set_style_image_recolor_opa(entry->glyph, LV_OPA_TRANSP, 0);
                }
                if(entry->arrow) {
                    lv_obj_set_style_text_color(entry->arrow,
                        lv_color_hex(theme == UI_THEME_CHRISTMAS ?
                            ui_christmas_ink(christmas_index(entry->semantic_index, 1)) : 0x9AA4AF), 0);
                }
                if(entry->marker) {
                    lv_obj_set_flag(entry->marker, LV_OBJ_FLAG_HIDDEN, ui_retro_theme_active() || theme == UI_THEME_CHRISTMAS || (theme == UI_THEME_IPHONE_GLASS || theme == UI_THEME_LIQUID_GLASS));
                    lv_obj_set_style_bg_color(
                        entry->marker,
                        lv_color_hex(ui_icon_semantic_color(entry->semantic_index)),
                        0);
                    lv_obj_set_style_outline_color(
                        entry->marker,
                        lv_color_hex(icon_background_color(theme)), 0);
                }
            }
        }
    }
}

void ui_style_settings_arrow(lv_obj_t *box, lv_obj_t *arrow)
{
    icon_box_entry_t *entry = icon_box_find(box);
    if(!entry) return;
    entry->arrow = arrow;
    if(ui_theme_current() == UI_THEME_CHRISTMAS)
        lv_obj_set_style_text_color(arrow,
            lv_color_hex(ui_christmas_ink(christmas_index(entry->semantic_index, 1))), 0);
}

uint32_t ui_icon_semantic_color(int index)
{
    int theme = ui_theme_current();

    if(theme < 0 || theme >= UI_THEME_COUNT) {
        theme = 0;
    }
    if(index < 0) {
        index = -index;
    }
    if(theme == UI_THEME_CHRISTMAS) return ui_christmas_ink(index);
    if(ui_retro_theme_active()) return ui_retro_theme_ink(index);
    return theme == UI_THEME_CUSTOM ? ui_theme_semantic_color(index) :
           semantic_colors[theme][index % 6];
}

static lv_obj_t *icon_add_semantic_marker(lv_obj_t *parent, uint32_t color)
{
    lv_obj_t *marker = lv_obj_create(parent);
    int theme = ui_theme_current();
    int parent_size = lv_obj_get_width(parent);

    if(theme < 0 || theme >= UI_THEME_COUNT) {
        theme = 0;
    }

    lv_obj_set_size(marker, 5, 5);
    lv_obj_set_pos(marker, parent_size > 10 ? parent_size - 10 : 0,
                    parent_size > 10 ? parent_size - 10 : 0);
    lv_obj_set_style_bg_color(marker, lv_color_hex(color), 0);
    lv_obj_set_style_bg_opa(marker, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(marker, 0, 0);
    lv_obj_set_style_outline_width(marker, 2, 0);
    lv_obj_set_style_outline_pad(marker, 0, 0);
    lv_obj_set_style_outline_color(
        marker, lv_color_hex(icon_background_color(theme)), 0);
    lv_obj_set_style_radius(marker, LV_RADIUS_CIRCLE, 0);
    lv_obj_clear_flag(marker, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_flag(marker, LV_OBJ_FLAG_HIDDEN, ui_retro_theme_active() || theme == UI_THEME_CHRISTMAS || (theme == UI_THEME_IPHONE_GLASS || theme == UI_THEME_LIQUID_GLASS));
    return marker;
}

static void icon_box_bind_content(lv_obj_t *parent, lv_obj_t *glyph,
                                  lv_obj_t *marker, int monochrome_glyph)
{
    icon_box_entry_t *entry = icon_box_find(parent);

    if(entry) {
        entry->glyph = glyph;
        entry->marker = marker;
        entry->monochrome_glyph = monochrome_glyph;
    }
}

lv_obj_t *ui_create_page_icon(lv_obj_t *parent, page_id_t page,
                              const char *fallback_symbol,
                              const lv_font_t *fallback_font,
                              uint32_t fallback_color, int icon_px)
{
    icon_box_entry_t *entry = icon_box_find(parent);
    if(ui_theme_current() == UI_THEME_CHRISTMAS && entry) {
        fallback_color = ui_christmas_ink(christmas_index(entry->semantic_index, entry->settings_row));
    }
    const char *name = ui_icon_name_for_page(page);
    const lv_image_dsc_t *asset =
        name ? ui_icon_asset_for_name_size(name, icon_px) : NULL;
    const char *path = ui_icon_path_for_page(page);

    if(asset) {
        lv_obj_t *img = lv_image_create(parent);
        lv_obj_t *marker;
        int ratio = page == PAGE_HOME_ASSISTANT ? 54 : 68;
        int icon_px_inner = icon_px > 0 ? (icon_px * ratio) / 100 : 96;
        int source_w = (int)asset->header.w;
        int scale = source_w > 0 ? (icon_px_inner * 256) / source_w : 256;

        if(scale < 1) {
            scale = 1;
        }

        lv_image_set_src(img, asset);
        lv_image_set_scale(img, scale);
        lv_obj_set_style_image_recolor(img, lv_color_hex(fallback_color), 0);
        lv_obj_set_style_image_recolor_opa(img, LV_OPA_COVER, 0);
        lv_obj_center(img);
        lv_obj_clear_flag(img, LV_OBJ_FLAG_SCROLLABLE);
        ui_make_click_forwarder(img);
        marker = icon_add_semantic_marker(parent, fallback_color);
        icon_box_bind_content(parent, img, marker, 1);
        return img;
    }

    if(path && ui_path_exists(path)) {
        lv_obj_t *img = lv_image_create(parent);
        lv_obj_t *marker;
        int ratio = page == PAGE_HOME_ASSISTANT ? 58 : 74;
        int icon_px_inner = icon_px > 0 ? (icon_px * ratio) / 100 : 96;
        int monochrome = page == PAGE_WEATHER;
        int scale = monochrome ? LV_SCALE_NONE : (icon_px_inner * 256) / 96;

        lv_image_set_src(img, path);
        lv_image_set_scale(img, scale > 0 ? scale : 1);
        if(monochrome || (ui_theme_current() == UI_THEME_MINECRAFT && !ui_is_landscape())) {
            lv_obj_set_style_image_recolor(img, lv_color_hex(fallback_color), 0);
            lv_obj_set_style_image_recolor_opa(img, LV_OPA_COVER, 0);
        }
        lv_obj_center(img);
        lv_obj_clear_flag(img, LV_OBJ_FLAG_SCROLLABLE);
        ui_make_click_forwarder(img);
        marker = icon_add_semantic_marker(parent, fallback_color);
        icon_box_bind_content(parent, img, marker, monochrome);
        return img;
    }

    lv_obj_t *icon = ui_label(parent, fallback_symbol ? fallback_symbol : "",
                              fallback_font, fallback_color);
    if(!ui_is_landscape()) {
        /* Font symbols need the same raw Minecraft ink as image masks;
         * the generic text palette would map this light ink to parchment text. */
        ui_minecraft_grid_label(icon);
        lv_obj_set_local_style_prop(icon, LV_STYLE_TEXT_COLOR,
            (lv_style_value_t){.color = lv_color_hex(ui_minecraft_ink(
                entry ? entry->semantic_index : (int)page))}, LV_STATE_USER_4);
    }
    lv_obj_center(icon);
    ui_make_click_forwarder(icon);
    icon_box_bind_content(parent, NULL,
                          icon_add_semantic_marker(parent, fallback_color),
                          0);
    return icon;
}
