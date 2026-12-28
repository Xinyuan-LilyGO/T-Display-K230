#include "ui_layout_v4.h"
#include "ui_christmas.h"
#include "ui_iphone_glass.h"
#include "ui_retro_theme.h"
#include "ui_minecraft.h"
#include <dirent.h>
#include <errno.h>
#include <ctype.h>
#include <fcntl.h>
#include <linux/input.h>
#include <linux/videodev2.h>
#include <pthread.h>
#include <signal.h>
#include <setjmp.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/statvfs.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/utsname.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#include <arpa/inet.h>
#include <ifaddrs.h>
#include <netinet/in.h>
#include <lvgl/lvgl.h>
#include <lvgl/src/core/lv_refr.h>
#include <lvgl/src/debugging/sysmon/lv_sysmon.h>
#include <lvgl/src/drivers/display/drm/lv_linux_drm.h>
#include <lvgl/src/drivers/evdev/lv_evdev.h>
#include <lvgl/src/libs/lodepng/lodepng.h>
#if LV_USE_FFMPEG
#include <lvgl/src/libs/ffmpeg/lv_ffmpeg.h>
#endif
#include <jpeglib.h>
#include <png.h>
#include <v4l2-drm.h>

#include "ui_nrf9151_manager.h"
#include "ui_nrf52840_manager.h"
#include "ui_power_manager.h"
#include "ui_haptic.h"
#include "ui_status_shade.h"
#include "ui_status_model.h"
#include "ui_build_info.h"
#include "ui_weather.h"
#include "ui_backup.h"

/* Dedicated rasterized lock-screen clock faces generated from
 * Montserrat-Medium.ttf. They avoid scaling the 48px UI glyph. */
extern const lv_font_t lv_font_lock_clock_180;
extern const lv_font_t lv_font_lock_clock_240;

#ifndef LV_SYMBOL_WIFI
#define LV_SYMBOL_WIFI "WiFi"
#endif
#ifndef LV_SYMBOL_BLUETOOTH
#define LV_SYMBOL_BLUETOOTH "BT"
#endif
#ifndef LV_SYMBOL_GPS
#define LV_SYMBOL_GPS "GPS"
#endif
#ifndef LV_SYMBOL_BATTERY_FULL
#define LV_SYMBOL_BATTERY_FULL "BAT"
#endif
#ifndef LV_SYMBOL_BATTERY_3
#define LV_SYMBOL_BATTERY_3 LV_SYMBOL_BATTERY_FULL
#endif
#ifndef LV_SYMBOL_BATTERY_2
#define LV_SYMBOL_BATTERY_2 LV_SYMBOL_BATTERY_FULL
#endif
#ifndef LV_SYMBOL_BATTERY_1
#define LV_SYMBOL_BATTERY_1 LV_SYMBOL_BATTERY_FULL
#endif
#ifndef LV_SYMBOL_BATTERY_EMPTY
#define LV_SYMBOL_BATTERY_EMPTY LV_SYMBOL_BATTERY_FULL
#endif

#define TOUCH_MAX_X 1060
#define TOUCH_MAX_Y 2400
#define SCREEN_W 568
#define SCREEN_H 1232
#define TOUCH_CANVAS_X 24
#define TOUCH_CANVAS_Y 318
#define TOUCH_CANVAS_W 520
#define TOUCH_CANVAS_H 700
#define TOUCH_TRAIL_POINTS 32
#define TOUCH_MULTI_TRAIL_POINTS 8
#define TOUCH_TRACE_PATH "/tmp/k230_touch_trace.log"
#define TOUCH_TRACE_UI_WINDOW_US 3000000ULL
#define TOUCH_TRACE_SLOW_US 50000ULL
#define TOUCH_TRACE_RAW_LOG_INTERVAL_US 100000ULL
#define TOUCH_DRAW_INTERVAL_US 16000ULL
#define INPUT_BITS_PER_LONG ((int)(sizeof(unsigned long) * 8U))
#define INPUT_ABS_BITS_LEN ((ABS_MAX / INPUT_BITS_PER_LONG) + 1)
#define DISPLAY_REFR_PERIOD_MS 16
#define PORTRAIT_SCROLL_REPAIR_INTERVAL_US 12000ULL
#define PORTRAIT_SCROLL_REPAIR_DEFAULT_PERCENT 38
#define PORTRAIT_SCROLL_REPAIR_EXTRA_PX 24
#define PAGE_TRANSITION_ANIM_MS 180
#define PAGE_TRANSITION_MODE_COUNT 6
#define MOTION_BAR_COUNT 8
#define MOTION_BOX_COUNT 4
#define CAMERA_CAPTURE_BIN "/root/app/k230_phone_ui/k230_camera_capture"
#define CAMERA_PHOTO_DIR "/root/photos"
#define SCREENSHOT_DIR "/root/screenshots"
#define SCREENSHOT_LOG "/tmp/k230_screenshot.log"
#define REBOOT_DIAG_LOG "/tmp/k230_reboot_diag.log"
#define STORAGE_EXPAND_HELPER "/root/app/k230_phone_ui/k230_storage_expand.sh"
#define STORAGE_EXPAND_STATUS "/tmp/k230_storage_expand.status"
#define STORAGE_EXPAND_PENDING "/etc/k230_storage_expand_pending"
#define STORAGE_EXPAND_UI_LOG "/tmp/k230_storage_expand_ui.log"
#define CAMERA_CAPTURE_DEVICE 1
#define CAMERA_CAPTURE_W 1920
#define CAMERA_CAPTURE_H 1080
#define CAMERA_PREVIEW_W 640
#define CAMERA_PREVIEW_H 360
#define CAMERA_FOCUS_SYSFS "/sys/bus/i2c/devices/0-000c/focus_position"
#define CAMERA_FOCUS_POWER_CONTROL "/sys/bus/i2c/devices/0-000c/power/control"
#define CAMERA_FOCUS_MIN_POS 0
#define CAMERA_FOCUS_MAX_POS 1023
#define CAMERA_FOCUS_COARSE_STEP 128
#define CAMERA_FOCUS_TAP_RADIUS 192
#define CAMERA_FOCUS_TAP_COARSE_STEP 64
#define CAMERA_FOCUS_FINE_STEP 24
#define CAMERA_FOCUS_FINE_RADIUS 48
#define CAMERA_FOCUS_SETTLE_US 90000ULL
#define CAMERA_FOCUS_FRAME_WAIT_US 180000ULL
#define CAMERA_FOCUS_DISCARD_FRAMES 1
#define CAMERA_FOCUS_SAMPLE_FRAMES 3
#define CAMERA_FOCUS_MARKER_SIZE 86
#define CAMERA_FOCUS_APPROACH_DELTA 96
#define CAMERA_FOCUS_APPROACH_SETTLE_US 60000ULL
#define CAMERA_FOCUS_MAX_CANDIDATES 48
#define CAMERA_FOCUS_VERIFY_TRIES 3
#define CAMERA_FOCUS_VERIFY_RATIO_PCT 62ULL
#define CAMERA_FOCUS_AFM_ENABLE (V4L2_CID_USER_BASE + 0x3A00)
#define CAMERA_FOCUS_AFM_WIN_A_SHARPNESS (V4L2_CID_USER_BASE + 0x3A06)
#define CAMERA_FOCUS_AFM_WIN_B_SHARPNESS (V4L2_CID_USER_BASE + 0x3A07)
#define CAMERA_FOCUS_AFM_WIN_C_SHARPNESS (V4L2_CID_USER_BASE + 0x3A08)
#define CAMERA_FOCUS_AFM_WIN_A_LUMINANCE (V4L2_CID_USER_BASE + 0x3A09)
#define CAMERA_FOCUS_AFM_WIN_A_PIXEL_CNT (V4L2_CID_USER_BASE + 0x3A0C)
#define CAMERA_STORED_THUMB_W 360
#define CAMERA_STORED_THUMB_H 640
#define CAMERA_STORED_THUMB_BYTES (CAMERA_STORED_THUMB_W * CAMERA_STORED_THUMB_H * 2)
#define CAMERA_PREVIEW_VIEW_PORTRAIT_W 520
#define CAMERA_PREVIEW_VIEW_PORTRAIT_H 890
#define CAMERA_PREVIEW_VIEW_MAX_W 928
#define CAMERA_PREVIEW_VIEW_MAX_H 890
#define CAMERA_PREVIEW_VIEW_BYTES (CAMERA_PREVIEW_VIEW_MAX_W * CAMERA_PREVIEW_VIEW_MAX_H * 2)
#define CAMERA_GALLERY_VIEW_MAX_W 1232
#define CAMERA_GALLERY_VIEW_MAX_H 1178
#define CAMERA_GALLERY_VIEW_BYTES (CAMERA_GALLERY_VIEW_MAX_W * CAMERA_GALLERY_VIEW_MAX_H * 2)
#define CAMERA_GALLERY_MAX_ITEMS 24
#define CAMERA_GALLERY_THUMB_W 160
#define CAMERA_GALLERY_THUMB_H 120
#define CAMERA_GALLERY_THUMB_BYTES (CAMERA_GALLERY_THUMB_W * CAMERA_GALLERY_THUMB_H * 2)
#define CAMERA_PREVIEW_INTERVAL_US 66000ULL
#define CAMERA_FACE_MAX_BOXES 4
#define CAMERA_FACE_GRID_MAX_W 80
#define CAMERA_FACE_GRID_MAX_H 80
#define CAMERA_FACE_GRID_MAX_CELLS (CAMERA_FACE_GRID_MAX_W * CAMERA_FACE_GRID_MAX_H)
#define CAMERA_FACE_DETECT_INTERVAL_US 700000ULL
#define NET_WIFI_IFACE "wlan0"
#define NET_ETH_IFACE "eth0"
#define STATUS_BAR_H 54
#define STATUS_BAR_SAFE_SIDE 30
#define STATUS_BAR_ITEM_W 32
#define STATUS_BAR_ITEM_H 30
#define STATUS_BAR_ITEM_GAP 6
#define STATUS_BAR_AUDIO_W 46
#define STATUS_BAR_LTE_W 40
#define STATUS_BAR_BATTERY_W 74
#define STATUS_BATTERY_REFRESH_US 10000000ULL
#ifndef NET_MAX_APS
#define NET_MAX_APS 6
#endif
#define NET_SSID_MAX 64
#define NET_PASS_MAX 64
#define NET_STATUS_MAX 160
#define NET_WIFI_CONF "/tmp/k230_wifi_ui.conf"
#define NET_WIFI_CONNECT_LOG "/tmp/k230_wifi_connect.log"
#define NET_WIFI_SCAN_LOG "/tmp/k230_wifi_scan.log"
#define BACKLIGHT_PATH_MAX 160
#define BACKLIGHT_MIN_PERCENT 8
#define DISPLAY_ORIENTATION_PORTRAIT "portrait"
#define DISPLAY_ORIENTATION_LANDSCAPE "landscape"
#define DISPLAY_ROTATION_ENV "K230_DISPLAY_ROTATION"
#define DISPLAY_ORIENTATION_ENV "K230_DISPLAY_ORIENTATION"
#define DISPLAY_ROTATION_RESTART_ENV "K230_DISPLAY_ROTATION_RESTART"
#define DISPLAY_ROTATION_PREF_KEY "display.rotation"
#define DISPLAY_BRIGHTNESS_PREF_KEY "display.brightness"
#define PAGE_TRANSITION_PREF_KEY "display.page_transition"
#define DISPLAY_TIMEOUT_DEFAULT_S 0
#define DISPLAY_TIMEOUT_MODE_COUNT 5
#define PREF_AUDIO_OUTPUT "audio.output"
#define AUDIO_OUTPUT_HEADPHONES "headphones"
#define AUDIO_OUTPUT_EXTERNAL "external"
#define STATUS_AUDIO_EARPHONE_ICON "/root/app/k230_phone_ui/icons/status/earphone.png"
#define STATUS_AUDIO_SPEAKER_ICON "/root/app/k230_phone_ui/icons/status/speaker.png"
#define STATUS_GPS_ICON "/root/app/k230_phone_ui/icons/status/gps.png"
#define STATUS_WIFI_ICON "/root/app/k230_phone_ui/icons/status/wifi.png"
#define STATUS_BLUETOOTH_ICON "/root/app/k230_phone_ui/icons/status/bluetooth.png"
#define PHONE_UI_BIN "/root/app/k230_phone_ui/k230_phone_ui"
#define EDGE_BACK_LOG_PATH "/tmp/k230_edge_back.log"
#define EDGE_BACK_START_PX 36
#define EDGE_BACK_TRIGGER_PX 120
#define EDGE_BACK_MAX_VERTICAL_PX 96
#define POWER_KEY_NAME "K230 PMU Power Key"
#define POWER_SHUTDOWN_PREVIEW_DELAY_US 800000ULL
#define POWER_SHUTDOWN_PROGRESS_US 3400000ULL
#define POWER_SHUTDOWN_FADE_US 700000ULL
#define POWER_SHUTDOWN_CANCEL_LIMIT_US 5000000ULL
#define POWER_SHUTDOWN_UPDATE_US 80000ULL
#ifndef K230_R58_COMPACT_SWITCH_TEST
#define K230_R58_COMPACT_SWITCH_TEST 0
#endif
#ifndef K230_R59_PERSISTENT_PANEL_UI
#define K230_R59_PERSISTENT_PANEL_UI 1
#endif
#ifndef K230_HIDE_KEYBOARD_BASE_APPS_UNTIL_DETECTED
#define K230_HIDE_KEYBOARD_BASE_APPS_UNTIL_DETECTED 0
#endif
#ifndef K230_CAMERA_FACE_KPU
#define K230_CAMERA_FACE_KPU 0
#endif
#ifndef K230_ENABLE_DEV_APPS
#define K230_ENABLE_DEV_APPS 0
#endif
#ifndef K230_PAGE_SMOKE_TEST
#define K230_PAGE_SMOKE_TEST 0
#endif

#include "ui_common.h"
#include "ui_icons.h"
#include "ui_i18n.h"
#include "ui_aquarium.h"
#include "ui_network_proxy.h"
#include "ui_file_manager.h"
#if K230_CAMERA_FACE_KPU
#include "camera_face_detect.h"
#endif
#include "ui_ai_demo.h"
#include "ui_ai_apps.h"
#include "ui_audio.h"
#include "ui_online_music.h"
#include "ui_online_music_backend.h"
#include "ui_ble.h"
#include "ui_cellular.h"
#include "ui_display_test.h"
#include "ui_ethernet.h"
#include "ui_hardware.h"
#include "ui_halow.h"
#include "ui_hdmi_test.h"
#include "ui_i2c_scan.h"
#include "ui_i2s_test.h"
#include "ui_i18n.h"
#include "ui_input.h"
#include "ui_multitouch.h"
#include "ui_language.h"
#include "ui_lora.h"
#include "ui_meshtastic.h"
#include "ui_mic_spectrum.h"
#include "ui_nes.h"
#include "ui_gameboy.h"
#include "ui_nrf52840_dfu.h"
#include "ui_nrf9151_mtp_upgrade.h"
#include "ui_picoclaw.h"
#include "ui_home_assistant.h"
#include "ui_qr_scanner.h"
#include "ui_prefs.h"
#include "ui_rtsp.h"
#include "ui_settings.h"
#include "ui_terminal.h"
#include "ui_time_settings.h"
#include "ui_usb_modem.h"
#include "ui_usb_storage.h"
#include "ui_video_player.h"
#include "ui_wifi.h"
#include "ui_wifi_iperf.h"
#include "ui_xiaozhi.h"

typedef struct {
    const char *title;
    const char *symbol;
    uint32_t color;
    page_id_t page;
} app_item_t;

typedef struct {
    char ssid[NET_SSID_MAX];
    char security[32];
    char quality[24];
    char signal[32];
    int encrypted;
} wifi_ap_info_t;

typedef struct {
    char ssid[NET_SSID_MAX];
    char password[NET_PASS_MAX];
} wifi_connect_request_t;

typedef struct {
    char photo[192];
    char thumb[192];
    time_t mtime;
} camera_gallery_item_t;

typedef struct {
    int x;
    int y;
    int w;
    int h;
    int score;
} camera_face_box_t;

static volatile int running = 1;
static volatile sig_atomic_t screenshot_requested;
static int app_exit_code;
static volatile int fast_refresh_pending;
static pthread_t ui_main_thread;
static int ui_main_thread_valid;
static lv_indev_t *evdev_indev;
static lv_indev_read_cb_t evdev_original_read_cb;
static char input_path[64];
static page_id_t current_page = PAGE_HOME;
static int lora_home_probe_state = -2;
static page_id_t page_stack[8];
static int page_stack_len;
static lv_obj_t *app_screen;
static lv_obj_t *ui_stage_obj;
static lv_obj_t *page_root;
static lv_obj_t *status_bar_obj;
static int status_bar_shade_overlay;
static int status_preview_theme = -1;
static lv_obj_t *status_group_obj;
static lv_obj_t *status_audio_item_obj;
static lv_obj_t *status_audio_earphone_img;
static lv_obj_t *status_audio_speaker_img;
static lv_obj_t *status_location_label;
static lv_obj_t *status_lte_item_obj;
static lv_obj_t *status_lte_bars[4];
static lv_obj_t *status_lte_x_label;
static lv_obj_t *status_wifi_item_obj;
static lv_obj_t *status_wifi_label;
static lv_obj_t *status_ble_label;
static lv_obj_t *status_proxy_item_obj;
static lv_obj_t *status_proxy_label;
static lv_obj_t *status_battery_shell_obj;
static lv_obj_t *status_battery_tip_obj;
static lv_obj_t *status_battery_level_obj;
static lv_obj_t *status_battery_percent_label;
static int status_battery_charging_visual;
static unsigned int status_battery_animation_phase;
static lv_obj_t *transition_old_page;
static int page_transition_active;
static lv_obj_t *time_label;
static lv_obj_t *home_time_label;
static lv_obj_t *date_label;
static lv_obj_t *home_temp_value_label;
static lv_obj_t *home_power_source_value_label;
static lv_obj_t *home_power_draw_value_label;
static lv_obj_t *home_eth_title_label;
static lv_obj_t *home_eth_value_label;
static lv_obj_t *home_temp_badge;
static lv_obj_t *home_power_source_badge;
static lv_obj_t *home_power_draw_badge;
static lv_obj_t *home_eth_badge;
static lv_obj_t *home_eth_badge_text_label;
static lv_obj_t *home_summary_battery_label;
static lv_obj_t *home_summary_ip_label;
static lv_obj_t *home_summary_battery_fill;
static lv_obj_t *home_summary_weather_icon;
static lv_obj_t *home_summary_weather_temperature;
static lv_obj_t *home_summary_weather_city;
static lv_obj_t *home_summary_battery_icon;
static lv_obj_t *home_summary_battery_tip;
static int home_summary_battery_track_width;
static int home_summary_portrait;
static lv_obj_t *home_apps_scroll;
static uint64_t home_telemetry_last_us;
static lv_timer_t *home_telemetry_timer;
static pthread_mutex_t home_telemetry_lock = PTHREAD_MUTEX_INITIALIZER;
static int home_telemetry_worker_active;
static int home_telemetry_cache_valid;
static unsigned int home_telemetry_generation;
static unsigned int home_telemetry_displayed_generation;
static char home_temp_cache[64] = "--";
static char home_power_source_cache[64] = "--";
static char home_power_draw_cache[64] = "--";
static char home_eth_title_cache[32] = "Network IP";
static char home_eth_symbol_cache[8] = "NET";
static char home_eth_cache[64] = "--";
static uint32_t home_temp_cache_color = 0x9AA4AF;
static uint32_t home_power_source_cache_color = 0x9AA4AF;
static uint32_t home_power_draw_cache_color = 0x9AA4AF;
static uint32_t home_eth_cache_color = 0x9AA4AF;
static int32_t home_saved_scroll_y;
static int home_saved_scroll_valid;
static int home_restore_scroll_on_create;
static lv_obj_t *touch_area;
static lv_obj_t *touch_marker;
static lv_obj_t *touch_trail[TOUCH_TRAIL_POINTS];
static lv_obj_t *touch_multi_marker[UI_MULTITOUCH_MAX_POINTS];
static lv_obj_t *touch_multi_marker_label[UI_MULTITOUCH_MAX_POINTS];
static lv_obj_t *touch_multi_trail[UI_MULTITOUCH_MAX_POINTS][TOUCH_MULTI_TRAIL_POINTS];
static lv_obj_t *touch_state_label;
static lv_obj_t *touch_xy_label;
static lv_obj_t *touch_count_label;
static lv_obj_t *touch_latency_label;
static lv_obj_t *touch_mt_status_label;
static lv_obj_t *compact_title_label;
static lv_obj_t *compact_state_label;
static lv_obj_t *compact_detail_label;
static lv_obj_t *compact_hint_label;
static lv_obj_t *compact_accent;
static lv_obj_t *r59_title_label;
static lv_obj_t *r59_state_label;
static lv_obj_t *r59_detail_label;
static lv_obj_t *r59_accent;
static lv_obj_t *r59_info_name[4];
static lv_obj_t *r59_info_value[4];
static lv_obj_t *r59_action_label[2];
static lv_obj_t *motion_rate_label;
static lv_obj_t *motion_bars[MOTION_BAR_COUNT];
static lv_obj_t *motion_boxes[MOTION_BOX_COUNT];
static lv_obj_t *camera_preview_canvas;
static lv_obj_t *camera_preview_hint_label;
static lv_obj_t *camera_status_label;
static lv_obj_t *camera_meta_label;
static lv_obj_t *camera_last_label;
static lv_obj_t *camera_capture_flash_obj;
static lv_obj_t *camera_capture_toast_obj;
static lv_obj_t *camera_capture_toast_label;
static lv_obj_t *camera_gallery_canvas;
static lv_obj_t *camera_gallery_hint_label;
static lv_obj_t *camera_flip_h_btn;
static lv_obj_t *camera_flip_v_btn;
static lv_obj_t *camera_focus_marker;
static lv_obj_t *camera_rtsp_notice_overlay;
static lv_obj_t *network_wifi_state_label;
static lv_obj_t *network_wifi_ip_label;
static lv_obj_t *network_eth_state_label;
static lv_obj_t *network_eth_ip_label;
static lv_obj_t *network_status_label;
static lv_obj_t *network_selected_label;
static lv_obj_t *network_ap_btn[NET_MAX_APS];
static lv_obj_t *network_ap_title[NET_MAX_APS];
static lv_obj_t *network_ap_meta[NET_MAX_APS];
static lv_obj_t *network_password_ta;
static lv_obj_t *display_brightness_label;
static lv_obj_t *display_backlight_label;
static lv_obj_t *display_orientation_label;
static lv_obj_t *display_rotation_btn[4];
static lv_obj_t *display_font_label;
static lv_obj_t *display_font_btn[3];
static lv_obj_t *display_transition_label;
static lv_obj_t *display_transition_btn[PAGE_TRANSITION_MODE_COUNT];
static lv_obj_t *display_timeout_label;
static lv_obj_t *display_timeout_btn[DISPLAY_TIMEOUT_MODE_COUNT];
static lv_obj_t *display_auto_off_switch;
static lv_obj_t *display_keyboard_auto_rotate_switch;
static lv_obj_t *screen_lock_overlay;
static lv_obj_t *screen_lock_clock_label;
static lv_obj_t *screen_lock_date_label;
static lv_obj_t *screen_lock_hint_label;
static lv_display_t *main_display;
static int32_t motion_bar_travel[MOTION_BAR_COUNT];
static int32_t motion_bar_x[MOTION_BAR_COUNT];
static int8_t motion_bar_dir[MOTION_BAR_COUNT];
static int32_t motion_box_angle[MOTION_BOX_COUNT];
static lv_timer_t *touch_timer;
static lv_timer_t *network_timer;
static uint32_t touch_sample_count;
static pthread_mutex_t touch_state_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_mutex_t touch_log_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_mutex_t network_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_t touch_trace_thread;
static FILE *touch_trace_fp;
static volatile int touch_trace_running;
static int touch_trace_verbose;
static uint64_t app_start_us;
static uint64_t last_ui_action_us;
static uint64_t last_render_start_us;
static uint64_t last_flush_start_us;
static uint64_t last_flush_wait_start_us;
static uint64_t last_raw_syn_app_us;
static uint64_t last_raw_syn_kernel_us;
static uint64_t last_raw_lag_us;
static uint32_t last_raw_seq;
static int32_t last_raw_x = -1;
static int32_t last_raw_y = -1;
static int32_t last_raw_screen_x = -1;
static int32_t last_raw_screen_y = -1;
static int last_raw_pressed;
static uint64_t last_touch_draw_us;
static int32_t last_touch_draw_x = -1;
static int32_t last_touch_draw_y = -1;
static int last_touch_label_state = -1;
static int32_t last_touch_label_x = -1;
static int32_t last_touch_label_y = -1;
static uint32_t last_touch_label_raw_seq;
static uint32_t touch_trail_index;
static uint32_t touch_multi_trail_index[UI_MULTITOUCH_MAX_POINTS];
static int32_t touch_multi_last_x[UI_MULTITOUCH_MAX_POINTS];
static int32_t touch_multi_last_y[UI_MULTITOUCH_MAX_POINTS];
static int32_t touch_canvas_x = TOUCH_CANVAS_X;
static int32_t touch_canvas_y = TOUCH_CANVAS_Y;
static int32_t touch_canvas_w = TOUCH_CANVAS_W;
static int32_t touch_canvas_h = TOUCH_CANVAS_H;
static uint64_t motion_start_us;
static uint64_t motion_last_frame_us;
static uint64_t motion_frame_sum_us;
static uint64_t motion_frame_min_us;
static uint64_t motion_frame_max_us;
static uint64_t motion_last_stats_us;
static uint32_t motion_frame_count;
static uint32_t motion_frame_dt_count;
static uint32_t motion_update_count;
static uint8_t camera_stored_thumb_buf[CAMERA_STORED_THUMB_BYTES];
static uint8_t camera_preview_buf[CAMERA_PREVIEW_VIEW_BYTES];
static uint8_t camera_preview_frame_buf[CAMERA_PREVIEW_VIEW_BYTES];
static uint8_t camera_capture_frame_buf[CAMERA_PREVIEW_VIEW_BYTES];
static uint8_t camera_gallery_buf[CAMERA_GALLERY_VIEW_BYTES];
static uint8_t camera_gallery_thumb_buf[CAMERA_GALLERY_MAX_ITEMS][CAMERA_GALLERY_THUMB_BYTES];
static camera_gallery_item_t camera_gallery_items[CAMERA_GALLERY_MAX_ITEMS];
static int camera_gallery_count;
static int camera_gallery_selected;
static int camera_gallery_view_open;
static int32_t camera_gallery_press_x;
static int32_t camera_gallery_press_y;
static pthread_mutex_t camera_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_mutex_t camera_preview_thread_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_mutex_t camera_face_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_mutex_t camera_focus_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t camera_face_cond = PTHREAD_COND_INITIALIZER;
static pthread_cond_t camera_focus_cond = PTHREAD_COND_INITIALIZER;
static lv_timer_t *camera_timer;
static pthread_t camera_preview_thread;
static pthread_t camera_face_thread;
static pthread_t camera_focus_thread;
static int camera_preview_thread_valid;
static int camera_face_thread_valid;
static int camera_focus_thread_valid;
static int camera_face_pending;
static int camera_face_busy;
static int camera_face_stop;
static int camera_focus_pending;
static int camera_focus_busy;
static int camera_focus_stop;
static int camera_focus_startup_requested;
static unsigned camera_focus_req_x;
static unsigned camera_focus_req_y;
static int camera_focus_req_full_scan;
static unsigned int camera_focus_req_seq;
static uint8_t *camera_face_request_buf;
static unsigned camera_face_request_w;
static unsigned camera_face_request_h;
static unsigned camera_face_result_w;
static unsigned camera_face_result_h;
static uint64_t camera_face_last_submit_us;
static camera_face_box_t camera_face_boxes[CAMERA_FACE_MAX_BOXES];
static volatile int camera_preview_stop;
static volatile int camera_busy;
static volatile int camera_result_ready;
static int camera_preview_frame_ready;
static int camera_preview_have_frame;
static int camera_capture_frame_valid;
static unsigned camera_capture_frame_w;
static unsigned camera_capture_frame_h;
static int camera_capture_feedback_seq;
static int camera_capture_feedback_seen_seq;
static uint32_t camera_capture_toast_until;
static int camera_preview_active;
static int camera_preview_last_result;
static uint32_t camera_preview_frame_count;
static int camera_face_count;
static int camera_preview_flip_h;
static int camera_preview_flip_v;
static int camera_last_result = -1;
static char camera_status_text[128] = "Ready";
static char camera_preview_status_text[128] = "Preview idle";
static char camera_focus_status_text[128];
static uint64_t camera_focus_status_until_us;
static uint64_t camera_focus_marker_until_us;
static int camera_focus_display_busy;
static int camera_focus_last_result = -1;
static int camera_focus_last_pos = -1;
static uint64_t camera_focus_last_metric;
static int camera_focus_afm_fd = -1;
static char camera_focus_afm_node[32];
static int camera_focus_afm_warned;
static char camera_last_photo_path[192];
static char camera_last_thumb_path[192];
static wifi_ap_info_t network_aps[NET_MAX_APS];
static int network_ap_count;
static int network_selected_ap = -1;
static int network_scan_busy;
static int network_connect_busy;
static int network_result_ready;
static char network_status_text[NET_STATUS_MAX] = "Tap Scan to search WiFi";
static char network_selected_ssid[NET_SSID_MAX];
static char backlight_brightness_path[BACKLIGHT_PATH_MAX];
static char backlight_max_path[BACKLIGHT_PATH_MAX];
static int backlight_max_value;
static int backlight_current_value;
static char display_orientation_value[16] = "0";
static int display_rotation_degrees;
static char page_transition_effect[16] = "off";
static int display_timeout_loaded;
static int display_timeout_s = DISPLAY_TIMEOUT_DEFAULT_S;
static int edge_back_pref_loaded;
static int edge_back_enabled;
static int edge_back_tracking;
static lv_point_t edge_back_start_point;
static int edge_back_direction;
static uint64_t edge_back_lvgl_suppress_until_us;
static int edge_back_raw_tracking;
static lv_point_t edge_back_raw_start_point;
static int edge_back_raw_direction;
static volatile int edge_back_raw_pending;
static volatile int edge_back_raw_pending_page;
static pthread_mutex_t edge_back_raw_state_lock = PTHREAD_MUTEX_INITIALIZER;
static int edge_back_raw_pending_direction;
static int edge_back_raw_pending_y;
static int edge_back_raw_hint_active;
static int edge_back_raw_hint_direction;
static int edge_back_raw_hint_y;
static int edge_back_raw_hint_distance;
static uint32_t edge_back_raw_hint_generation;
static lv_obj_t *edge_back_hint_obj;
static lv_obj_t *edge_back_hint_label;
static int edge_back_hint_opa;
static int settings_subpage_context;
static pthread_t power_key_thread;
static int power_key_thread_started;
static volatile int power_key_thread_stop;
static pthread_mutex_t power_key_lock = PTHREAD_MUTEX_INITIALIZER;
static int power_key_pressed;
static uint64_t power_key_press_us;
static unsigned int power_key_generation;
static char power_key_device_path[64];
static lv_obj_t *shutdown_overlay_obj;
static lv_obj_t *shutdown_progress_arc;
static lv_obj_t *shutdown_detail_label;
static lv_obj_t *shutdown_hint_label;
static lv_obj_t *screenshot_toast_obj;
static lv_obj_t *storage_expand_overlay;
static lv_obj_t *storage_expand_spinner;
static lv_obj_t *storage_expand_title_label;
static lv_obj_t *storage_expand_detail_label;
static lv_obj_t *storage_expand_action_btn;
static lv_obj_t *storage_expand_action_label;
static lv_timer_t *storage_expand_timer;
static int storage_expand_action_reboot;
static lv_obj_t *entry_block_dialog;
static lv_obj_t *entry_probe_dialog;
static lv_timer_t *entry_probe_timer;
static pthread_mutex_t entry_probe_lock = PTHREAD_MUTEX_INITIALIZER;
static int entry_probe_active;
static int entry_probe_done;
static int entry_probe_allowed;
static page_id_t entry_probe_page;
static char entry_probe_title[128];
static char entry_probe_reason[192];
static lv_obj_t *reboot_status_label;
static lv_obj_t *reboot_confirm_btn;
static int reboot_confirm_started;
static int shutdown_visual_active;
static int shutdown_visual_committed;
static int shutdown_visual_poweroff_started;
static int shutdown_visual_low_battery_reason;
static uint64_t shutdown_visual_start_us;
static uint64_t shutdown_visual_commit_us;
static uint64_t shutdown_visual_last_update_us;
static int shutdown_saved_screen_backlight;
static int shutdown_saved_keyboard_backlight;
static int shutdown_last_progress = -1;
static int shutdown_last_fade_log_progress = -1;
static char status_wifi_state[24] = "on";
static char status_ble_state[24] = "offline";
static int status_network_ethernet;
static int status_wifi_visible = 1;
static pthread_mutex_t status_state_lock = PTHREAD_MUTEX_INITIALIZER;
static int status_bar_update_pending;
static pthread_mutex_t status_hw_lock = PTHREAD_MUTEX_INITIALIZER;
static int status_battery_cache_valid;
static int status_battery_available_cache;
static int status_battery_soc_cache = -1;
static int status_battery_charging_cache;
static int status_battery_charge_done_cache;
static int status_battery_refresh_busy;
static uint64_t status_battery_next_refresh_us;
static uint64_t touch_block_last_log_us;

static lv_style_t style_panel;
static lv_style_t style_text_primary;
static lv_style_t style_text_secondary;
static lv_style_t style_chip;
static lv_style_t style_button;
static lv_style_t style_button_pressed;
static lv_style_t style_icon;
static int styles_ready;

static const app_item_t app_items[] = {
    {"Camera", LV_SYMBOL_VIDEO, 0x3DA5FF, PAGE_CAMERA},
    {"QR Scan", "QR", 0x22C55E, PAGE_QR_SCANNER},
    {"Music", LV_SYMBOL_AUDIO, 0x2563EB, PAGE_MUSIC},
    {"Online Music", LV_SYMBOL_AUDIO, 0x25C281, PAGE_ONLINE_MUSIC},
    {"Network Proxy", "P", 0x60A5FA, PAGE_NETWORK_PROXY},
    {"File Manager", LV_SYMBOL_LIST, 0x41C7C7, PAGE_FILE_MANAGER},
    {"Video", LV_SYMBOL_VIDEO, 0xF43F5E, PAGE_VIDEO},
    {"Radio", LV_SYMBOL_VOLUME_MAX, 0x25C281, PAGE_NET_RADIO},
    {"I2S Test", "I2S", 0x14B8A6, PAGE_I2S_TEST},
    {"I2C Scan", "I2C", 0x22C55E, PAGE_I2C_SCAN},
    {"Battery", "BAT", 0xA3E635, PAGE_BATTERY},
    {"Keyboard", "KEY", 0xF97316, PAGE_KEYBOARD_TEST},
    {"Hotkeys", "F1", 0x3DA5FF, PAGE_KEYBOARD_HOTKEYS},
    {"LED Test", "LED", 0x22D3EE, PAGE_XL9555_TEST},
    {"Cellular", "LTE", 0x60A5FA, PAGE_CELLULAR},
    {"USB Modem", "5G", 0x38BDF8, PAGE_USB_MODEM},
    {"Terminal", ">_", 0xCBD5E1, PAGE_TERMINAL},
    {"Record", LV_SYMBOL_STOP, 0xEF4D5A, PAGE_RECORDER},
    {"Mic FFT", LV_SYMBOL_BARS, 0x22D3EE, PAGE_MIC_FFT},
    {"LoRa", LV_SYMBOL_UPLOAD, 0x7C3AED, PAGE_LORA},
    {"ADS-B", "1090", 0xF59E0B, PAGE_ADSB},
    {"RF Explorer", "RF", 0x25C281, PAGE_RF_EXPLORER},
    {"Meshtastic", "MESH", 0x10B981, PAGE_MESHTASTIC},
#if K230_ENABLE_DEV_APPS
    {"LoRa FLRC", "FLRC", 0xA855F7, PAGE_LORA_FLRC},
    {"Halow", "Ha", 0x25C281, PAGE_HALOW},
#endif
    {"LoRaWAN", "WAN", 0x14B8A6, PAGE_LORAWAN},
    {"NES", "NES", 0xF97316, PAGE_NES},
    {"Game Boy", "GB", 0x8CBF3F, PAGE_GAMEBOY},
    {"Number Gesture", "123", 0xFF6B6B, PAGE_AI},
    {"Rock Paper Scissors", "RPS", 0xEF4D5A, PAGE_AI_RPS},
    {"Xiaozhi", "AI", 0x60A5FA, PAGE_XIAOZHI},
    {"PicoClaw", "PC", 0x38BDF8, PAGE_PICOCLAW},
    {"Home Assistant", LV_SYMBOL_HOME, 0x38BDF8, PAGE_HOME_ASSISTANT},
    {"RTSP", LV_SYMBOL_VIDEO, 0x22C55E, PAGE_RTSP},
    {"Wi-Fi", "WiFi", 0x25C281, PAGE_WIFI},
#if K230_ENABLE_DEV_APPS
    {"WiFi Test", "iperf", 0x10B981, PAGE_WIFI_IPERF},
#endif
    {"Bluetooth", "BT", 0x3B82F6, PAGE_BLE},
    {"nRF DFU", "DFU", 0x3B82F6, PAGE_NRF52840_DFU},
    {"MTP", "MTP", 0x41C7C7, PAGE_FILES},
    {"Gallery", LV_SYMBOL_IMAGE, 0xEC4899, PAGE_GALLERY},
    {"Screenshot", LV_SYMBOL_IMAGE, 0x22C55E, PAGE_SCREENSHOT},
    {"Settings", LV_SYMBOL_SETTINGS, 0x94A3B8, PAGE_SETTINGS},
    {"System", LV_SYMBOL_LIST, 0xF5A524, PAGE_SYSTEM},
    {"Display", LV_SYMBOL_EYE_OPEN, 0x8B5CF6, PAGE_DISPLAY},
    {"Screen Test", "RGB", 0x22C55E, PAGE_DISPLAY_TEST},
    {"HDMI", "HDMI", 0x60A5FA, PAGE_HDMI_TEST},
    {"Touch", "TCH", 0x22D3EE, PAGE_TOUCH_TEST},
    {"Motion", LV_SYMBOL_PLAY, 0xF97316, PAGE_MOTION},
    {"About", LV_SYMBOL_WARNING, 0xA3E635, PAGE_ABOUT},
    {"Reboot", LV_SYMBOL_POWER, 0xEF4D5A, PAGE_REBOOT},
    {"Cyber Aquarium", LV_SYMBOL_TINT, 0x28C7BD, PAGE_AQUARIUM},
};

static void render_page(page_id_t page, lv_screen_load_anim_t anim_type,
                        uint32_t anim_ms);
static void cleanup_page_state(void);
static int camera_gallery_handle_back(void);
static void edge_back_load_pref(void);
static void edge_back_event_cb(lv_event_t *event);
static void edge_back_hint_hide(void);
static int display_logical_width(void);
static int display_logical_height(void);
static void load_runtime_display_orientation(void);
static void apply_display_orientation(lv_display_t *disp);
static void apply_ui_stage_transform(void);
static void style_fullscreen_root(lv_obj_t *obj);
static int display_drm_rotation_from_orientation(void);
static void restart_for_display_orientation(const char *value);
static void apply_display_rotation_change(int old_degrees, const char *reason);
static void show_rotation_startup_cover(lv_display_t *disp);
static void display_orientation_event_cb(lv_event_t *event);
static void display_update_orientation_controls(void);
static void display_update_timeout_controls(void);
static void page_transition_load_pref(void);
static int page_transition_enabled(void);
static void display_update_transition_controls(void);
static void motion_reset_stats(uint64_t now);
static void motion_step_frame_locked(uint64_t now);
static void network_set_status_locked(const char *fmt, ...);
static void *wifi_scan_thread_cb(void *arg);
static void *wifi_connect_thread_cb(void *arg);
static void update_home_telemetry_labels(int force);
static void home_summary_refresh(void);
static void status_ethernet_draw(lv_event_t *event)
{
    if(!status_network_ethernet)return;
    lv_area_t a;lv_obj_get_coords(lv_event_get_target(event),&a);
    int x=(a.x1+a.x2)/2-12,y=(a.y1+a.y2)/2-10;
    static const int lines[][4]={{0,0,24,0},{0,0,0,16},{24,0,24,16},{0,16,8,16},
        {24,16,16,16},{8,16,8,21},{16,16,16,21},{8,21,16,21},
        {5,4,5,8},{10,4,10,8},{15,4,15,8},{20,4,20,8}};
    for(unsigned i=0;i<sizeof(lines)/sizeof(lines[0]);i++) {
        lv_draw_line_dsc_t d;lv_draw_line_dsc_init(&d);d.width=2;d.color=ui_theme_color(0x25C281);
        d.p1.x=x+lines[i][0];d.p1.y=y+lines[i][1];d.p2.x=x+lines[i][2];d.p2.y=y+lines[i][3];
        lv_draw_line(lv_event_get_layer(event),&d);
    }
}

static void status_bar_update(lv_timer_t *timer);
static void request_fast_refresh(void);
static void screen_lock_update_geometry(void);
static void screen_lock_set_visible(int visible);
static void start_power_key_monitor(void);
static void stop_power_key_monitor(void);
static void power_key_shutdown_visual_poll(void);
static void low_battery_shutdown_visual_poll(void);
static void status_bar_relayout(void);
static void status_apply_theme_visibility(void);
static lv_obj_t *label(lv_obj_t *parent, const char *text,
                       const lv_font_t *font, uint32_t color);
static lv_obj_t *panel(lv_obj_t *parent, int x, int y, int w, int h);
static lv_obj_t *command_button(lv_obj_t *parent, int x, int y, int w,
                                const char *text, uint32_t color);

/* Queue screenshots in the UI loop; LVGL is never called from a signal handler. */
static void screenshot_signal_handler(int sig)
{
    (void)sig;
    screenshot_requested = 1;
}

static void sig_handler(int sig)
{
    (void)sig;
    running = 0;
}

static uint64_t monotonic_us(void)
{
    struct timespec ts;

    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000000ULL + (uint64_t)ts.tv_nsec / 1000ULL;
}

static uint64_t input_event_us(const struct input_event *event)
{
    return (uint64_t)event->input_event_sec * 1000000ULL +
           (uint64_t)event->input_event_usec;
}

static const char *page_name(page_id_t page)
{
    switch(page) {
    case PAGE_HOME:
        return "Home";
    case PAGE_CAMERA:
        return "Camera";
    case PAGE_QR_SCANNER:
        return "QR Scanner";
    case PAGE_NETWORK:
        return "Network";
    case PAGE_WIFI:
        return "Wi-Fi";
    case PAGE_WIFI_IPERF:
        return "WiFi iperf";
    case PAGE_ETHERNET:
        return "Ethernet";
    case PAGE_BLE:
        return "Bluetooth";
    case PAGE_NRF52840_DFU:
        return "nRF52840 DFU";
    case PAGE_NRF9151_MTP_UPGRADE:
        return "nRF9151/XDFU";
    case PAGE_ONLINE_MUSIC:
        return "Online Music";
    case PAGE_AQUARIUM:
        return "Aquarium";
    case PAGE_NETWORK_PROXY:
        return "Network Proxy";
    case PAGE_FILE_MANAGER:
        return "File Manager";
    case PAGE_MUSIC:
        return "Music";
    case PAGE_VIDEO:
        return "Video";
    case PAGE_NET_RADIO:
        return "Radio";
    case PAGE_RECORDER:
        return "Recorder";
    case PAGE_MIC_FFT:
        return "Mic FFT";
    case PAGE_LORA:
        return "LoRa";
    case PAGE_ADSB:
        return "ADS-B";
    case PAGE_RF_EXPLORER:
        return "RF Explorer";
    case PAGE_MESHTASTIC:
        return "Meshtastic";
    case PAGE_LORA_FLRC:
        return "LoRa FLRC";
    case PAGE_HALOW:
        return "Halow";
    case PAGE_LORAWAN:
        return "LoRaWAN";
    case PAGE_NES:
        return "NES";
    case PAGE_GAMEBOY:
        return "Game Boy";
    case PAGE_WEATHER:
        return "Weather Settings";
    case PAGE_SYSTEM:
        return "System";
    case PAGE_STORAGE_EXPAND:
        return "Expand storage";
    case PAGE_BACKUP:
        return "Backup & restore";
    case PAGE_DISPLAY:
        return "Display";
    case PAGE_DISPLAY_TEST:
        return "Screen Test";
    case PAGE_LANGUAGE:
        return "Language";
    case PAGE_TIME:
        return "Date & time";
    case PAGE_AUDIO_SETTINGS:
        return "Audio";
    case PAGE_AUDIO_OUTPUT:
        return "Audio output";
    case PAGE_NOTIFICATION_SETTINGS:
        return "Notifications";
    case PAGE_HAPTIC:
        return "Haptics";
    case PAGE_APP_STARTUP:
        return "Startup apps";
    case PAGE_I2S_TEST:
        return "I2S Test";
    case PAGE_I2C_SCAN:
        return "I2C Scan";
    case PAGE_HDMI_TEST:
        return "HDMI";
    case PAGE_FAN:
        return "Fan";
    case PAGE_SENSORS:
        return "Sensors";
    case PAGE_BQ25896:
        return "Charger";
    case PAGE_BATTERY:
        return "Battery";
    case PAGE_KEYBOARD_SETTINGS:
        return "Keyboard settings";
    case PAGE_KEYBOARD_HOTKEYS:
        return "F-key hotkeys";
    case PAGE_KEYBOARD_HOTKEY_ACTION:
        return "F-key action";
    case PAGE_KEYBOARD_TEST:
        return "Keyboard";
    case PAGE_BUTTON_TEST:
        return "Buttons";
    case PAGE_INT0_TEST:
        return "INT0 Test";
    case PAGE_XL9555_TEST:
        return "LED Test";
    case PAGE_CELLULAR:
        return "Cellular";
    case PAGE_USB_MODEM:
        return "USB Modem";
    case PAGE_FILES:
        return "MTP";
    case PAGE_AI:
        return "Number Gesture";
    case PAGE_AI_RPS:
        return "Rock Paper Scissors";
    case PAGE_XIAOZHI:
        return "Xiaozhi";
    case PAGE_HOME_ASSISTANT:
        return "Home Assistant";
    case PAGE_PICOCLAW:
        return "PicoClaw";
    case PAGE_RTSP:
        return "RTSP";
    case PAGE_TERMINAL:
        return "Terminal";
    case PAGE_ABOUT:
        return "About";
    case PAGE_GALLERY:
        return "Gallery";
    case PAGE_SCREENSHOT:
        return "Screenshot";
    case PAGE_TOUCH_TEST:
        return "Touch";
    case PAGE_MOTION:
        return "Motion";
    case PAGE_SETTINGS:
        return "Settings";
    case PAGE_LOGS:
        return "Logs";
    case PAGE_REBOOT:
        return "Reboot";
    default:
        return "Unknown";
    }
}

static int page_uses_lora_radio(page_id_t page)
{
    return page == PAGE_LORA ||
           page == PAGE_ADSB ||
           page == PAGE_RF_EXPLORER ||
           page == PAGE_LORA_FLRC ||
           page == PAGE_LORAWAN;
}

static void touch_trace_log(const char *fmt, ...)
{
    va_list ap;
    char msg[384];
    uint64_t now = monotonic_us();
    double since_start_ms = app_start_us ? (double)(now - app_start_us) / 1000.0 : 0.0;

    va_start(ap, fmt);
    vsnprintf(msg, sizeof(msg), fmt, ap);
    va_end(ap);

    pthread_mutex_lock(&touch_log_lock);
    if(!touch_trace_fp) {
        touch_trace_fp = fopen(TOUCH_TRACE_PATH, "a");
    }
    if(touch_trace_fp) {
        fprintf(touch_trace_fp, "%10.3fms %s\n", since_start_ms, msg);
        fflush(touch_trace_fp);
    }
    if(strncmp(msg, "RAW ", 4) != 0) {
        fprintf(stderr, "[touch-trace %10.3fms] %s\n", since_start_ms, msg);
        fflush(stderr);
    }
    pthread_mutex_unlock(&touch_log_lock);
}

static void edge_back_log(const char *fmt, ...)
{
    FILE *fp;
    va_list ap;
    char msg[384];
    uint64_t now = monotonic_us();
    double since_start_ms = app_start_us ?
                            (double)(now - app_start_us) / 1000.0 : 0.0;

    va_start(ap, fmt);
    vsnprintf(msg, sizeof(msg), fmt, ap);
    va_end(ap);

    pthread_mutex_lock(&touch_log_lock);
    fp = fopen(EDGE_BACK_LOG_PATH, "a");
    if(fp) {
        fprintf(fp, "%10.3fms %s\n", since_start_ms, msg);
        fclose(fp);
    }
    pthread_mutex_unlock(&touch_log_lock);

    touch_trace_log("EDGE_BACK_%s", msg);
}

static const char *edge_back_edge_name(int direction)
{
    if(direction > 0) {
        return "left";
    }
    if(direction < 0) {
        return "right";
    }
    return "none";
}

static int edge_back_direction_for_x(int32_t x)
{
    int w = display_logical_width();

    if(x <= EDGE_BACK_START_PX) {
        return 1;
    }
    if(w > EDGE_BACK_START_PX && x >= w - EDGE_BACK_START_PX) {
        return -1;
    }
    return 0;
}

static int edge_back_is_near_edge(int32_t x)
{
    int w = display_logical_width();

    return x <= EDGE_BACK_START_PX * 2 ||
           (w > EDGE_BACK_START_PX * 2 &&
            x >= w - EDGE_BACK_START_PX * 2);
}

static void edge_back_raw_hint_publish(int active, int direction, int y,
                                       int distance)
{
    pthread_mutex_lock(&edge_back_raw_state_lock);
    edge_back_raw_hint_active = active;
    edge_back_raw_hint_direction = active ? direction : 0;
    edge_back_raw_hint_y = y;
    edge_back_raw_hint_distance = distance > 0 ? distance : 0;
    edge_back_raw_hint_generation++;
    pthread_mutex_unlock(&edge_back_raw_state_lock);
}

static void edge_back_raw_mark_pending(int page, int direction, int y)
{
    pthread_mutex_lock(&edge_back_raw_state_lock);
    edge_back_raw_pending_page = page;
    edge_back_raw_pending_direction = direction;
    edge_back_raw_pending_y = y;
    edge_back_raw_pending = 1;
    edge_back_raw_hint_active = 0;
    edge_back_raw_hint_generation++;
    pthread_mutex_unlock(&edge_back_raw_state_lock);
}

static void edge_back_raw_trace(uint32_t seq, int pressed, int32_t screen_x,
                                int32_t screen_y)
{
    static int raw_down;
    const char *reason = NULL;
    uint64_t now = ui_monotonic_us();

    if(edge_back_lvgl_suppress_until_us &&
       now < edge_back_lvgl_suppress_until_us) {
        reason = "suppress";
    } else if(!edge_back_enabled) {
        reason = "disabled";
    } else if(current_page == PAGE_HOME && !ui_status_shade_is_open()) {
        reason = "home";
    } else if(page_transition_active) {
        reason = "transition";
    } else if(screen_x < 0 || screen_y < 0) {
        reason = "invalid_point";
    }

    if(reason) {
        if(raw_down && edge_back_raw_tracking) {
            edge_back_log("RAW_ABORT seq=%lu reason=%s page=%s edge=%s",
                          (unsigned long)seq, reason, page_name(current_page),
                          edge_back_edge_name(edge_back_raw_direction));
        }
        if(!pressed) {
            edge_back_raw_tracking = 0;
            edge_back_raw_direction = 0;
            edge_back_raw_hint_publish(0, 0, screen_y, 0);
        }
        raw_down = pressed;
        return;
    }

    if(pressed && !raw_down) {
        edge_back_raw_start_point.x = screen_x;
        edge_back_raw_start_point.y = screen_y;
        edge_back_raw_direction = edge_back_direction_for_x(screen_x);
        edge_back_raw_tracking = edge_back_raw_direction != 0;
        if(edge_back_raw_tracking) {
            edge_back_log("RAW_START seq=%lu page=%s edge=%s x=%ld y=%ld "
                          "start_px=%d width=%d",
                          (unsigned long)seq, page_name(current_page),
                          edge_back_edge_name(edge_back_raw_direction),
                          (long)screen_x, (long)screen_y,
                          EDGE_BACK_START_PX, display_logical_width());
            edge_back_raw_hint_publish(1, edge_back_raw_direction, screen_y, 0);
        } else if(edge_back_is_near_edge(screen_x)) {
            edge_back_log("RAW_NEAR_EDGE_SKIP seq=%lu page=%s x=%ld y=%ld "
                          "start_px=%d width=%d",
                          (unsigned long)seq, page_name(current_page),
                          (long)screen_x, (long)screen_y,
                          EDGE_BACK_START_PX, display_logical_width());
        }
    } else if(pressed && raw_down) {
        if(edge_back_raw_tracking) {
            int dx = screen_x - edge_back_raw_start_point.x;
            int dy = screen_y - edge_back_raw_start_point.y;
            int horizontal = edge_back_raw_direction * dx;

            if(abs(dy) > EDGE_BACK_MAX_VERTICAL_PX) {
                edge_back_log("RAW_HINT_ABORT seq=%lu page=%s edge=%s dx=%d dy=%d "
                              "max_dy=%d",
                              (unsigned long)seq, page_name(current_page),
                              edge_back_edge_name(edge_back_raw_direction),
                              dx, dy, EDGE_BACK_MAX_VERTICAL_PX);
                edge_back_raw_tracking = 0;
                edge_back_raw_direction = 0;
                edge_back_raw_hint_publish(0, 0, screen_y, 0);
            } else {
                edge_back_raw_hint_publish(1, edge_back_raw_direction,
                                           screen_y, horizontal);
            }
        }
    } else if(!pressed && raw_down) {
        if(edge_back_raw_tracking) {
            int dx = screen_x - edge_back_raw_start_point.x;
            int dy = screen_y - edge_back_raw_start_point.y;
            int horizontal = edge_back_raw_direction * dx;

            if(horizontal >= EDGE_BACK_TRIGGER_PX &&
               abs(dy) <= EDGE_BACK_MAX_VERTICAL_PX) {
                edge_back_raw_mark_pending((int)current_page,
                                           edge_back_raw_direction, screen_y);
                edge_back_log("RAW_TRIGGER seq=%lu page=%s edge=%s dx=%d dy=%d",
                              (unsigned long)seq, page_name(current_page),
                              edge_back_edge_name(edge_back_raw_direction),
                              dx, dy);
            } else {
                edge_back_log("RAW_CANCEL seq=%lu page=%s edge=%s dx=%d dy=%d "
                              "trigger=%d max_dy=%d",
                              (unsigned long)seq, page_name(current_page),
                              edge_back_edge_name(edge_back_raw_direction),
                              dx, dy, EDGE_BACK_TRIGGER_PX,
                              EDGE_BACK_MAX_VERTICAL_PX);
                edge_back_raw_hint_publish(0, 0, screen_y, 0);
            }
        }
        edge_back_raw_tracking = 0;
        edge_back_raw_direction = 0;
    }

    raw_down = pressed;
}

static int touch_trace_ui_active(uint64_t now)
{
    return last_ui_action_us && now >= last_ui_action_us &&
           now - last_ui_action_us < TOUCH_TRACE_UI_WINDOW_US;
}

static void trace_ui_action(const char *tag, page_id_t page)
{
    uint64_t now = monotonic_us();
    uint64_t raw_app_us;
    uint64_t raw_lag_us;
    uint32_t raw_seq;
    int32_t raw_x;
    int32_t raw_y;
    int32_t raw_screen_x;
    int32_t raw_screen_y;
    int raw_pressed;

    pthread_mutex_lock(&touch_state_lock);
    raw_app_us = last_raw_syn_app_us;
    raw_lag_us = last_raw_lag_us;
    raw_seq = last_raw_seq;
    raw_x = last_raw_x;
    raw_y = last_raw_y;
    raw_screen_x = last_raw_screen_x;
    raw_screen_y = last_raw_screen_y;
    raw_pressed = last_raw_pressed;
    pthread_mutex_unlock(&touch_state_lock);

    last_ui_action_us = now;

    if(raw_seq) {
        touch_trace_log("%s page=%s raw_seq=%lu raw_age=%.3fms raw_lag=%.3fms "
                        "raw=(%ld,%ld) screen=(%ld,%ld) state=%s",
                        tag, page_name(page), (unsigned long)raw_seq,
                        raw_app_us ? (double)(now - raw_app_us) / 1000.0 : -1.0,
                        (double)raw_lag_us / 1000.0, (long)raw_x, (long)raw_y,
                        (long)raw_screen_x, (long)raw_screen_y,
                        raw_pressed ? "down" : "up");
    } else {
        touch_trace_log("%s page=%s raw_seq=none", tag, page_name(page));
    }
}

static int display_orientation_is_landscape(void)
{
    return display_rotation_degrees == 90 || display_rotation_degrees == 270;
}

static int display_degrees_is_landscape(int degrees)
{
    return degrees == 90 || degrees == 270;
}

static int parse_display_rotation_degrees(const char *value)
{
    if(!value) {
        return 0;
    }
    if(strcmp(value, DISPLAY_ORIENTATION_LANDSCAPE) == 0 ||
       strcmp(value, "90") == 0 || strcmp(value, "90deg") == 0) {
        return 90;
    }
    if(strcmp(value, "180") == 0 || strcmp(value, "180deg") == 0) {
        return 180;
    }
    if(strcmp(value, "270") == 0 || strcmp(value, "270deg") == 0) {
        return 270;
    }
    return 0;
}

static void set_display_rotation_degrees(int degrees)
{
    switch(degrees) {
    case 90:
    case 180:
    case 270:
        display_rotation_degrees = degrees;
        break;
    default:
        display_rotation_degrees = 0;
        break;
    }
    snprintf(display_orientation_value, sizeof(display_orientation_value), "%d",
             display_rotation_degrees);
}

static int display_drm_rotation_from_orientation(void)
{
    return display_rotation_degrees / 90;
}

static void load_runtime_display_orientation(void)
{
    const char *value = getenv(DISPLAY_ROTATION_ENV);
    const char *source = "default";
    char pref_value[16];

    if(value) {
        source = "rotation-env";
    } else {
        value = getenv(DISPLAY_ORIENTATION_ENV);
        if(value) {
            source = "legacy-env";
        } else if(ui_prefs_get(DISPLAY_ROTATION_PREF_KEY, pref_value,
                               sizeof(pref_value), "0") == 0) {
            value = pref_value;
            source = "prefs";
        }
    }

    set_display_rotation_degrees(parse_display_rotation_degrees(value));
    touch_trace_log("DISPLAY_ROTATION_START degrees=%d source=%s persistent=on",
                    display_rotation_degrees, source);
}

static void save_runtime_display_orientation(void)
{
    int rc = ui_prefs_set(DISPLAY_ROTATION_PREF_KEY, display_orientation_value);

    touch_trace_log("DISPLAY_ROTATION_SAVE degrees=%d value=%s rc=%d",
                    display_rotation_degrees, display_orientation_value, rc);
}

int app_display_rotation_degrees(void)
{
    return display_rotation_degrees;
}

void app_set_display_rotation_degrees(int degrees)
{
    int old_degrees = display_rotation_degrees;

    set_display_rotation_degrees(degrees);
    save_runtime_display_orientation();
    touch_trace_log("DISPLAY_ROTATION_APP_SET degrees=%d persistent=on",
                    display_rotation_degrees);
    apply_display_rotation_change(old_degrees, "app");
}

static int page_transition_mode_valid(const char *mode)
{
    return mode && (strcmp(mode, "off") == 0 || strcmp(mode, "fade") == 0 ||
                    strcmp(mode, "slide_left") == 0 ||
                    strcmp(mode, "slide_right") == 0 ||
                    strcmp(mode, "slide_up") == 0 ||
                    strcmp(mode, "cover") == 0 ||
                    strcmp(mode, "rise") == 0 || strcmp(mode, "slide") == 0);
}

static const char *page_transition_normalize_mode(const char *mode)
{
    if(!mode) {
        return "off";
    }
    if(strcmp(mode, "rise") == 0) {
        return "slide_up";
    }
    if(strcmp(mode, "slide") == 0) {
        return "slide_left";
    }
    return page_transition_mode_valid(mode) ? mode : "off";
}

static void page_transition_load_pref(void)
{
    char value[16];

    ui_prefs_get(PAGE_TRANSITION_PREF_KEY, value, sizeof(value), "off");
    snprintf(page_transition_effect, sizeof(page_transition_effect), "%s",
             page_transition_normalize_mode(value));
}

static int page_transition_enabled(void)
{
    return strcmp(page_transition_effect, "off") != 0;
}

static void page_transition_save_pref(const char *mode)
{
    mode = page_transition_normalize_mode(mode);
    snprintf(page_transition_effect, sizeof(page_transition_effect), "%s",
             mode);
    ui_prefs_set(PAGE_TRANSITION_PREF_KEY, page_transition_effect);
    touch_trace_log("PAGE_TRANSITION_PREF mode=%s", page_transition_effect);
}

static int display_timeout_valid(int seconds)
{
    return ui_power_manager_timeout_valid(seconds);
}

static void display_timeout_load_pref(void)
{
    if(display_timeout_loaded) {
        return;
    }
    display_timeout_s = ui_power_manager_timeout_s();
    display_timeout_loaded = 1;
}

static void display_timeout_save_pref(int seconds)
{
    if(!display_timeout_valid(seconds)) {
        seconds = DISPLAY_TIMEOUT_DEFAULT_S;
    }
    ui_power_manager_set_timeout_s(seconds);
    display_timeout_s = ui_power_manager_timeout_s();
    display_timeout_loaded = 1;
    touch_trace_log("DISPLAY_TIMEOUT_PREF seconds=%d", seconds);
    app_note_user_activity();
}

static const char *display_timeout_label_text(int seconds)
{
    return ui_power_manager_timeout_label(seconds);
}

static void display_auto_off_event_cb(lv_event_t *event)
{
    lv_obj_t *sw = lv_event_get_target(event);

    ui_power_manager_set_auto_off(sw && lv_obj_has_state(sw, LV_STATE_CHECKED));
    display_update_timeout_controls();
    request_fast_refresh();
}

void app_note_user_activity(void)
{
    ui_power_manager_note_activity();
}

static int display_idle_is_dimmed(void)
{
    return ui_power_manager_screen_off();
}

static int touch_input_blocked(void)
{
    return ui_power_manager_touch_blocked() ||
           ui_nrf9151_mtp_upgrade_input_locked();
}

static void display_idle_poll(void)
{
    ui_power_manager_poll();
    screen_lock_set_visible(ui_power_manager_locked());
}

static void restart_for_display_orientation(const char *value)
{
    int degrees;

    if(!value) {
        return;
    }

    degrees = parse_display_rotation_degrees(value);
    set_display_rotation_degrees(degrees);

    if(main_display) {
        lv_obj_t *overlay = lv_obj_create(lv_layer_top());
        lv_obj_t *spinner;
        lv_obj_t *label;

        lv_obj_set_pos(overlay, 0, 0);
        lv_obj_set_size(overlay, display_logical_width(),
                        display_logical_height());
        lv_obj_set_style_bg_color(overlay, lv_color_hex(0x05070A), 0);
        lv_obj_set_style_bg_opa(overlay, LV_OPA_COVER, 0);
        lv_obj_set_style_border_width(overlay, 0, 0);
        lv_obj_set_style_pad_all(overlay, 0, 0);
        lv_obj_clear_flag(overlay, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_add_flag(overlay, LV_OBJ_FLAG_IGNORE_LAYOUT);

        spinner = lv_spinner_create(overlay);
        lv_obj_set_size(spinner, 72, 72);
        lv_obj_center(spinner);

        label = lv_label_create(overlay);
        lv_label_set_text_fmt(label, "Rotate %d deg", display_rotation_degrees);
        lv_obj_set_style_text_color(label, lv_color_hex(0xDDE7F0), 0);
        lv_obj_align_to(label, spinner, LV_ALIGN_OUT_BOTTOM_MID, 0, 18);

        lv_refr_now(main_display);
        usleep(50000);
    }

    touch_trace_log("DISPLAY_ROTATION_RESTART degrees=%d persistent=on",
                    display_rotation_degrees);
    setenv(DISPLAY_ROTATION_ENV, display_orientation_value, 1);
    setenv(DISPLAY_ORIENTATION_ENV, display_orientation_value, 1);
    setenv(DISPLAY_ROTATION_RESTART_ENV, "1", 1);
    om_prepare_exec();
    if(current_page == PAGE_ONLINE_MUSIC) setenv("K230_ONLINE_MUSIC_RESUME_UI", "1", 1);
#if K230_PAGE_SMOKE_TEST
    /* Keep the fullswitch harness active after the normal rotation exec. */
    execl("/proc/self/exe", "k230_phone_ui", NULL);
#else
    execl(PHONE_UI_BIN, "k230_phone_ui", NULL);
#endif
    om_cancel_exec();
    touch_trace_log("DISPLAY_ORIENTATION_RESTART_FAILED errno=%d", errno);
}

static void apply_display_rotation_change(int old_degrees, const char *reason)
{
    if(old_degrees == display_rotation_degrees) {
        display_update_orientation_controls();
        request_fast_refresh();
        return;
    }

    if(!main_display ||
       display_degrees_is_landscape(old_degrees) !=
       display_degrees_is_landscape(display_rotation_degrees)) {
        touch_trace_log("DISPLAY_ROTATION_CHANGE degrees=%d old=%d "
                        "mode=restart reason=%s",
                        display_rotation_degrees, old_degrees,
                        reason ? reason : "unknown");
        restart_for_display_orientation(display_orientation_value);
        return;
    }

    touch_trace_log("DISPLAY_ROTATION_CHANGE degrees=%d old=%d "
                    "mode=runtime reason=%s",
                    display_rotation_degrees, old_degrees,
                    reason ? reason : "unknown");
    lv_linux_drm_set_rotation(main_display,
                              display_drm_rotation_from_orientation());
    apply_display_orientation(main_display);
    render_page(current_page, LV_SCREEN_LOAD_ANIM_NONE, 0);
    display_update_orientation_controls();
    lv_refr_now(main_display);
}

static void show_rotation_startup_cover(lv_display_t *disp)
{
    const char *restart_env = getenv(DISPLAY_ROTATION_RESTART_ENV);
    lv_obj_t *cover;
    lv_obj_t *spinner;

    if(!disp || !restart_env || strcmp(restart_env, "1") != 0) {
        return;
    }

    cover = lv_obj_create(NULL);
    lv_obj_set_pos(cover, 0, 0);
    lv_obj_set_size(cover, display_logical_width(), display_logical_height());
    lv_obj_set_style_bg_color(cover, lv_color_hex(0x05070A), 0);
    lv_obj_set_style_bg_opa(cover, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(cover, 0, 0);
    lv_obj_set_style_pad_all(cover, 0, 0);
    lv_obj_clear_flag(cover, LV_OBJ_FLAG_SCROLLABLE);

    spinner = lv_spinner_create(cover);
    lv_obj_set_size(spinner, 72, 72);
    lv_obj_center(spinner);

    lv_screen_load(cover);
    touch_trace_log("DISPLAY_ROTATION_STARTUP_COVER degrees=%d",
                    display_rotation_degrees);
    lv_refr_now(disp);
}

static int32_t map_axis(int32_t raw, int32_t raw_max, int32_t out_size)
{
    if(raw < 0) {
        return -1;
    }
    if(raw_max <= 0 || out_size <= 1) {
        return 0;
    }
    if(raw > raw_max) {
        raw = raw_max;
    }
    return raw * (out_size - 1) / raw_max;
}

static int32_t map_axis_reverse(int32_t raw, int32_t raw_max, int32_t out_size)
{
    int32_t mapped = map_axis(raw, raw_max, out_size);

    return mapped >= 0 ? (out_size - 1) - mapped : -1;
}

static void display_map_raw_touch(int32_t raw_x, int32_t raw_y, int32_t *screen_x,
                                  int32_t *screen_y)
{
    int logical_w = display_logical_width();
    int logical_h = display_logical_height();
    int32_t x = -1;
    int32_t y = -1;

    switch(display_rotation_degrees) {
    case 90:
        x = map_axis(raw_y, TOUCH_MAX_Y, logical_w);
        y = map_axis_reverse(raw_x, TOUCH_MAX_X, logical_h);
        break;
    case 180:
        x = map_axis_reverse(raw_x, TOUCH_MAX_X, logical_w);
        y = map_axis_reverse(raw_y, TOUCH_MAX_Y, logical_h);
        break;
    case 270:
        x = map_axis_reverse(raw_y, TOUCH_MAX_Y, logical_w);
        y = map_axis(raw_x, TOUCH_MAX_X, logical_h);
        break;
    default:
        x = map_axis(raw_x, TOUCH_MAX_X, logical_w);
        y = map_axis(raw_y, TOUCH_MAX_Y, logical_h);
        break;
    }

    if(screen_x) {
        *screen_x = x;
    }
    if(screen_y) {
        *screen_y = y;
    }
}

static void evdev_guarded_read_cb(lv_indev_t *indev, lv_indev_data_t *data)
{
    static int shade_blocked_last;

    if(evdev_original_read_cb) {
        evdev_original_read_cb(indev, data);
    }
    if(ui_status_shade_touch_blocked()) {
        /* A claimed pull or a just-released one owns the touch sequence:
         * swallow the press. On the first tick of the window, end any LVGL
         * press that started on the page below with an out-of-range point so
         * a drag/cancel never clicks through; keeping the point valid for
         * the remaining ticks avoids LVGL warning spam on every refresh. */
        if(data) {
            if(!shade_blocked_last &&
               data->state == LV_INDEV_STATE_PRESSED) {
                data->point.x = -10000;
                data->point.y = -10000;
            }
            data->state = LV_INDEV_STATE_RELEASED;
        }
        shade_blocked_last = 1;
    } else {
        shade_blocked_last = 0;
    }
    if(touch_input_blocked()) {
        uint64_t now = monotonic_us();
        if(data) {
            data->state = LV_INDEV_STATE_RELEASED;
        }
        if(now - touch_block_last_log_us > 1000000ULL) {
            touch_block_last_log_us = now;
            touch_trace_log("TOUCH_BLOCKED screen_off idle=%d boot0=%d",
                            display_idle_is_dimmed(),
                            ui_hardware_boot0_screen_off());
        }
    }
}

static void trace_raw_state(uint32_t seq, int pressed, int32_t raw_x, int32_t raw_y,
                            uint64_t kernel_us, uint64_t recv_us)
{
    static uint64_t last_raw_log_us;
    static int last_raw_log_pressed = -1;
    int32_t screen_x = -1;
    int32_t screen_y = -1;
    uint64_t lag_us = 0;
    int should_log;

    display_map_raw_touch(raw_x, raw_y, &screen_x, &screen_y);
    if(kernel_us && recv_us >= kernel_us) {
        lag_us = recv_us - kernel_us;
    }

    pthread_mutex_lock(&touch_state_lock);
    last_raw_seq = seq;
    last_raw_syn_app_us = recv_us;
    last_raw_syn_kernel_us = kernel_us;
    last_raw_lag_us = lag_us;
    last_raw_x = raw_x;
    last_raw_y = raw_y;
    last_raw_screen_x = screen_x;
    last_raw_screen_y = screen_y;
    last_raw_pressed = pressed;
    pthread_mutex_unlock(&touch_state_lock);

    should_log = last_raw_log_pressed != pressed ||
                 recv_us - last_raw_log_us >= TOUCH_TRACE_RAW_LOG_INTERVAL_US;

    if(should_log) {
        last_raw_log_us = recv_us;
        last_raw_log_pressed = pressed;
        touch_trace_log("RAW seq=%lu state=%s raw=(%ld,%ld) screen=(%ld,%ld) "
                        "kernel=%llu.%06llu recv_lag=%.3fms",
                        (unsigned long)seq, pressed ? "down" : "up",
                        (long)raw_x, (long)raw_y, (long)screen_x, (long)screen_y,
                        (unsigned long long)(kernel_us / 1000000ULL),
                        (unsigned long long)(kernel_us % 1000000ULL),
                        (double)lag_us / 1000.0);
    }
    if(touch_input_blocked()) {
        uint64_t now = monotonic_us();
        if(now - touch_block_last_log_us > 1000000ULL) {
            touch_block_last_log_us = now;
            touch_trace_log("RAW_IGNORED_SCREEN_OFF seq=%lu idle=%d boot0=%d",
                            (unsigned long)seq, display_idle_is_dimmed(),
                            ui_hardware_boot0_screen_off());
        }
        return;
    }
    if(ui_power_manager_locked()) {
        /* The first touch on the lock clock only unlocks it. Do not let the
         * same edge gesture become a page-back action underneath the shade. */
        ui_power_manager_note_activity();
        edge_back_raw_tracking = 0;
        edge_back_raw_direction = 0;
        edge_back_raw_hint_publish(0, 0, screen_y, 0);
        return;
    }
    app_note_user_activity();
    {
        /* Feed the press to both gesture trackers so a corner-started swipe
         * can still become edge-back; after the press the shade owns the
         * sequence while it tracks/claims it. */
        int shade_own = ui_status_shade_raw_touch(pressed, screen_x,
                                                  screen_y);

        if(pressed || !shade_own) {
            edge_back_raw_trace(seq, pressed, screen_x, screen_y);
        }
    }
}

static void *touch_trace_thread_main(void *arg)
{
    struct input_event event;
    uint32_t seq = 0;
    int32_t raw_x = -1;
    int32_t raw_y = -1;
    int pressed = 0;
    int changed = 0;
    int fd;
    int clock_id = CLOCK_MONOTONIC;
    const char *path = (const char *)arg;

    fd = open(path, O_RDONLY | O_NONBLOCK | O_CLOEXEC);
    if(fd < 0) {
        touch_trace_log("TRACE_OPEN_FAILED device=%s errno=%d (%s)", path, errno,
                        strerror(errno));
        return NULL;
    }

    if(ioctl(fd, EVIOCSCLOCKID, &clock_id) < 0) {
        touch_trace_log("TRACE_CLOCK_WARN EVIOCSCLOCKID failed errno=%d (%s)", errno,
                        strerror(errno));
    }

    touch_trace_log("TRACE_START device=%s log=%s", path, TOUCH_TRACE_PATH);

    while(touch_trace_running) {
        ssize_t rd = read(fd, &event, sizeof(event));

        if(rd == (ssize_t)sizeof(event)) {
            if(event.type == EV_ABS) {
                if(event.code == ABS_X || event.code == ABS_MT_POSITION_X) {
                    raw_x = event.value;
                    changed = 1;
                } else if(event.code == ABS_Y || event.code == ABS_MT_POSITION_Y) {
                    raw_y = event.value;
                    changed = 1;
                } else if(event.code == ABS_MT_TRACKING_ID) {
                    pressed = event.value >= 0;
                    changed = 1;
                }
            } else if(event.type == EV_KEY &&
                      (event.code == BTN_TOUCH || event.code == BTN_MOUSE)) {
                pressed = event.value != 0;
                changed = 1;
            } else if(event.type == EV_SYN && event.code == SYN_REPORT) {
                if(changed) {
                    seq++;
                    trace_raw_state(seq, pressed, raw_x, raw_y, input_event_us(&event),
                                    monotonic_us());
                    changed = 0;
                }
            }
            continue;
        }

        if(rd < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) {
            usleep(2000);
            continue;
        }
        if(rd < 0 && errno == EINTR) {
            continue;
        }
        if(rd < 0) {
            touch_trace_log("TRACE_READ_FAILED errno=%d (%s)", errno, strerror(errno));
            break;
        }

        usleep(2000);
    }

    close(fd);
    touch_trace_log("TRACE_STOP");
    return NULL;
}

static void start_touch_trace(const char *path)
{
    touch_trace_running = 1;
    if(pthread_create(&touch_trace_thread, NULL, touch_trace_thread_main, (void *)path) != 0) {
        touch_trace_running = 0;
        touch_trace_log("TRACE_THREAD_FAILED");
        return;
    }
    pthread_detach(touch_trace_thread);
}

static void motion_note_frame(uint64_t now)
{
    if(current_page != PAGE_MOTION) {
        return;
    }

    if(motion_last_frame_us) {
        uint64_t dt = now - motion_last_frame_us;

        motion_frame_sum_us += dt;
        if(motion_frame_min_us == 0 || dt < motion_frame_min_us) {
            motion_frame_min_us = dt;
        }
        if(dt > motion_frame_max_us) {
            motion_frame_max_us = dt;
        }
        motion_frame_dt_count++;
    }

    motion_last_frame_us = now;
    motion_frame_count++;
}

static void display_trace_event_cb(lv_event_t *event)
{
    lv_event_code_t code = lv_event_get_code(event);
    uint64_t now = monotonic_us();
    int active = touch_trace_ui_active(now);

    if(code == LV_EVENT_REFR_START) {
        motion_step_frame_locked(now);
    } else if(code == LV_EVENT_RENDER_START) {
        last_render_start_us = now;
        motion_note_frame(now);
        if(touch_trace_verbose && active) {
            touch_trace_log("RENDER_START after_ui=%.3fms",
                            (double)(now - last_ui_action_us) / 1000.0);
        }
    } else if(code == LV_EVENT_RENDER_READY) {
        uint64_t dur = last_render_start_us ? now - last_render_start_us : 0;
        if((touch_trace_verbose && active) || dur > TOUCH_TRACE_SLOW_US) {
            touch_trace_log("RENDER_READY duration=%.3fms", (double)dur / 1000.0);
        }
    } else if(code == LV_EVENT_FLUSH_START) {
        last_flush_start_us = now;
        if(touch_trace_verbose && active) {
            touch_trace_log("FLUSH_START after_ui=%.3fms",
                            (double)(now - last_ui_action_us) / 1000.0);
        }
    } else if(code == LV_EVENT_FLUSH_FINISH) {
        uint64_t dur = last_flush_start_us ? now - last_flush_start_us : 0;
        if((touch_trace_verbose && active) || dur > TOUCH_TRACE_SLOW_US) {
            touch_trace_log("FLUSH_FINISH duration=%.3fms", (double)dur / 1000.0);
        }
    } else if(code == LV_EVENT_FLUSH_WAIT_START) {
        last_flush_wait_start_us = now;
        if(touch_trace_verbose && active) {
            touch_trace_log("FLUSH_WAIT_START after_ui=%.3fms",
                            (double)(now - last_ui_action_us) / 1000.0);
        }
    } else if(code == LV_EVENT_FLUSH_WAIT_FINISH) {
        uint64_t dur = last_flush_wait_start_us ? now - last_flush_wait_start_us : 0;
        if((touch_trace_verbose && active) || dur > TOUCH_TRACE_SLOW_US) {
            touch_trace_log("FLUSH_WAIT_FINISH duration=%.3fms", (double)dur / 1000.0);
        }
    }
}

static void init_styles(void)
{
    if(styles_ready) {
        return;
    }

    lv_style_init(&style_panel);
    lv_style_set_bg_color(&style_panel, lv_color_hex(0x171B20));
    lv_style_set_bg_opa(&style_panel, LV_OPA_COVER);
    lv_style_set_radius(&style_panel, 8);
    lv_style_set_border_width(&style_panel, 1);
    lv_style_set_border_color(&style_panel, lv_color_hex(0x2A3037));
    lv_style_set_pad_all(&style_panel, 16);

    lv_style_init(&style_text_primary);
    lv_style_set_text_color(&style_text_primary, lv_color_hex(0xF2F5F8));

    lv_style_init(&style_text_secondary);
    lv_style_set_text_color(&style_text_secondary, lv_color_hex(0x9AA4AF));

    lv_style_init(&style_chip);
    lv_style_set_bg_color(&style_chip, lv_color_hex(0x222832));
    lv_style_set_bg_opa(&style_chip, LV_OPA_COVER);
    lv_style_set_radius(&style_chip, 8);
    lv_style_set_pad_hor(&style_chip, 10);
    lv_style_set_pad_ver(&style_chip, 5);

    lv_style_init(&style_button);
    lv_style_set_bg_color(&style_button, lv_color_hex(0x222832));
    lv_style_set_bg_opa(&style_button, LV_OPA_COVER);
    lv_style_set_radius(&style_button, 8);
    lv_style_set_border_width(&style_button, 1);
    lv_style_set_border_color(&style_button, lv_color_hex(0x2A3037));
    lv_style_set_pad_all(&style_button, 8);

    lv_style_init(&style_button_pressed);
    lv_style_set_bg_color(&style_button_pressed, lv_color_hex(0x2D3744));
    lv_style_set_translate_y(&style_button_pressed, 2);

    lv_style_init(&style_icon);
    lv_style_set_radius(&style_icon, 8);
    lv_style_set_bg_opa(&style_icon, LV_OPA_COVER);
    lv_style_set_border_width(&style_icon, 0);

    styles_ready = 1;
}

/* Theme hook: shared styles are not per-object, so refresh them here after
 * every theme apply. Per-object colors are handled by ui_theme tracking. */
static void app_apply_theme_styles(int theme_index)
{
    (void)theme_index;

    lv_style_set_bg_color(&style_panel, ui_theme_map_color(0x171B20, 0));
    lv_style_set_border_color(&style_panel, ui_theme_map_color(0x2A3037, 2));
    lv_style_set_text_color(&style_text_primary,
                            ui_theme_map_color(0xF2F5F8, 1));
    lv_style_set_text_color(&style_text_secondary,
                            ui_theme_map_color(0x9AA4AF, 1));
    lv_style_set_bg_color(&style_chip, ui_theme_map_color(0x222832, 0));
    lv_style_set_bg_color(&style_button, ui_theme_map_color(0x222832, 0));
    lv_style_set_border_color(&style_button,
                              ui_theme_map_color(0x2A3037, 2));
    lv_style_set_bg_color(&style_button_pressed,
                          ui_theme_map_color(0x2D3744, 0));
    ui_icons_apply_theme();
    ui_fonts_apply_theme(main_display);
    status_bar_relayout();
    status_bar_update(NULL);
    ui_weather_apply_theme();
    ui_christmas_apply();
    ui_iphone_glass_apply();
    ui_retro_theme_apply();
    if(time_label && lv_obj_is_valid(time_label))
        lv_obj_set_local_style_prop(time_label, LV_STYLE_TEXT_COLOR,
            (lv_style_value_t){.color = ui_theme_current() == UI_THEME_MARIO ? lv_color_hex(0xFFF4CC) :
                ui_theme_current() == UI_THEME_MINECRAFT ? lv_color_hex(0xEEF0DE) : ui_theme_color(0xF2F5F8)}, 0);
    ui_status_shade_theme_changed();
}

static lv_obj_t *label(lv_obj_t *parent, const char *text, const lv_font_t *font,
                       uint32_t color)
{
    return ui_label(parent, text, font, color);
}

static void set_opa_anim_cb(void *obj, int32_t value)
{
    lv_obj_set_style_opa((lv_obj_t *)obj, (lv_opa_t)value, 0);
}

static void start_opa_anim(lv_obj_t *obj, int32_t from, int32_t to, uint32_t delay,
                           uint32_t duration)
{
    lv_anim_t anim;

    lv_anim_init(&anim);
    lv_anim_set_var(&anim, obj);
    lv_anim_set_exec_cb(&anim, set_opa_anim_cb);
    lv_anim_set_values(&anim, from, to);
    lv_anim_set_delay(&anim, delay);
    lv_anim_set_duration(&anim, duration);
    lv_anim_set_path_cb(&anim, lv_anim_path_ease_out);
    lv_anim_start(&anim);
}

static void animate_page_enter(lv_obj_t *scr, lv_screen_load_anim_t anim_type)
{
    (void)anim_type;

    if(strcmp(page_transition_effect, "fade") != 0) {
        return;
    }
    lv_obj_set_style_opa(scr, LV_OPA_TRANSP, 0);
    start_opa_anim(scr, LV_OPA_TRANSP, LV_OPA_COVER, 0,
                   PAGE_TRANSITION_ANIM_MS);
}

static lv_obj_t *panel(lv_obj_t *parent, int x, int y, int w, int h)
{
    lv_obj_t *obj = lv_obj_create(parent);
    int fit_w = ui_fit_width(parent, x, w);

    ui_theme_set_opacity_role(obj, "panel");
    lv_obj_add_style(obj, &style_panel, 0);
    lv_obj_set_pos(obj, x, y);
    lv_obj_set_size(obj, fit_w, h);
    lv_obj_clear_flag(obj, LV_OBJ_FLAG_SCROLLABLE);
    return obj;
}

static void portrait_scroll_refresh_cb(lv_event_t *event)
{
    static uint64_t last_refresh_us;
    static int config_logged;
    uint64_t now;
    lv_event_code_t code;
    lv_obj_t *screen;
    lv_obj_t *target;
    lv_area_t repair_area;
    const char *enabled_env;
    const char *percent_env;
    int repair_percent = PORTRAIT_SCROLL_REPAIR_DEFAULT_PERCENT;
    int force_refresh;
    int logical_w;
    int logical_h;
    int repair_h;
    int y1;

    if(display_logical_width() >= display_logical_height()) {
        return;
    }

    code = lv_event_get_code(event);
    enabled_env = getenv("K230_PORTRAIT_SCROLL_REPAIR");
    if(!enabled_env || strcmp(enabled_env, "1") != 0) {
        return;
    }
    percent_env = getenv("K230_PORTRAIT_SCROLL_REPAIR_PERCENT");
    if(percent_env && percent_env[0]) {
        int value = atoi(percent_env);

        if(value >= 20 && value <= 70) {
            repair_percent = value;
        }
    }

    if(!config_logged) {
        touch_trace_log("PORTRAIT_SCROLL_REPAIR percent=%d interval_us=%llu",
                        repair_percent,
                        (unsigned long long)PORTRAIT_SCROLL_REPAIR_INTERVAL_US);
        config_logged = 1;
    }

    force_refresh = (code == LV_EVENT_SCROLL_BEGIN ||
                     code == LV_EVENT_SCROLL_END);
    now = monotonic_us();
    if(!force_refresh && last_refresh_us != 0ULL &&
       now - last_refresh_us < PORTRAIT_SCROLL_REPAIR_INTERVAL_US) {
        return;
    }
    last_refresh_us = now;

    target = lv_event_get_target(event);
    if(target) {
        lv_obj_invalidate(target);
    }

    screen = lv_scr_act();
    logical_w = display_logical_width();
    logical_h = display_logical_height();
    repair_h = logical_h * repair_percent / 100;
    if(repair_h < 120) {
        repair_h = 120;
    }
    y1 = logical_h - repair_h - PORTRAIT_SCROLL_REPAIR_EXTRA_PX;
    if(y1 < 0) {
        y1 = 0;
    }
    if(logical_w > 0 && logical_h > 0 && screen) {
        lv_area_set(&repair_area, 0, y1, logical_w - 1, logical_h - 1);
        lv_obj_invalidate_area(screen, &repair_area);
    }
    request_fast_refresh();
}

static lv_obj_t *scroll_panel(lv_obj_t *parent, int x, int y, int w, int h)
{
    lv_obj_t *obj = panel(parent, x, y, w, h);

    lv_obj_add_flag(obj, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_scroll_dir(obj, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(obj, LV_SCROLLBAR_MODE_AUTO);
    lv_obj_set_style_pad_bottom(obj, 48, 0);
    lv_obj_add_event_cb(obj, portrait_scroll_refresh_cb,
                        LV_EVENT_SCROLL_BEGIN, NULL);
    lv_obj_add_event_cb(obj, portrait_scroll_refresh_cb,
                        LV_EVENT_SCROLL, NULL);
    lv_obj_add_event_cb(obj, portrait_scroll_refresh_cb,
                        LV_EVENT_SCROLL_END, NULL);
    return obj;
}

static lv_obj_t *scroll_region(lv_obj_t *parent, int x, int y, int w, int h)
{
    lv_obj_t *obj = lv_obj_create(parent);

    lv_obj_set_pos(obj, x, y);
    lv_obj_set_size(obj, w, h);
    lv_obj_set_style_bg_opa(obj, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(obj, 0, 0);
    lv_obj_set_style_pad_all(obj, 0, 0);
    lv_obj_set_style_pad_bottom(obj, 12, 0);
    lv_obj_set_scroll_dir(obj, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(obj, LV_SCROLLBAR_MODE_AUTO);
    lv_obj_add_flag(obj, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_event_cb(obj, portrait_scroll_refresh_cb,
                        LV_EVENT_SCROLL_BEGIN, NULL);
    lv_obj_add_event_cb(obj, portrait_scroll_refresh_cb,
                        LV_EVENT_SCROLL, NULL);
    lv_obj_add_event_cb(obj, portrait_scroll_refresh_cb,
                        LV_EVENT_SCROLL_END, NULL);
    return obj;
}

static int page_body_width(void)
{
    int w = display_logical_width() - ui_page_side_margin() * 2;

    return w > 280 ? w : 280;
}

static int page_content_top_y(int y)
{
    if(display_orientation_is_landscape() && app_edge_back_enabled() &&
       y >= 140) {
        return 64;
    }
    return y;
}

static int page_body_height_from(int y)
{
    int h = display_logical_height() - page_content_top_y(y) - 24;

    return h > 180 ? h : 180;
}

static int path_exists(const char *path)
{
    return access(path, F_OK) == 0;
}

static void trim_text(char *text)
{
    size_t len;
    char *start;

    if(!text) {
        return;
    }

    start = text;
    while(*start && isspace((unsigned char)*start)) {
        start++;
    }
    if(start != text) {
        memmove(text, start, strlen(start) + 1U);
    }

    len = strlen(text);
    while(len > 0 && isspace((unsigned char)text[len - 1U])) {
        text[--len] = '\0';
    }
}

static int read_file_first_line(const char *path, char *buf, size_t len)
{
    FILE *fp;

    if(!path || !buf || len == 0) {
        return -1;
    }

    fp = fopen(path, "r");
    if(!fp) {
        return -1;
    }

    if(!fgets(buf, len, fp)) {
        fclose(fp);
        return -1;
    }

    fclose(fp);
    buf[strcspn(buf, "\r\n")] = '\0';
    trim_text(buf);
    return 0;
}

static int read_cmd_first_line(const char *cmd, char *buf, size_t len)
{
    FILE *fp;
    int rc;

    if(!cmd || !buf || len == 0) {
        return -1;
    }

    fp = popen(cmd, "r");
    if(!fp) {
        return -1;
    }

    if(!fgets(buf, len, fp)) {
        buf[0] = '\0';
        rc = pclose(fp);
        (void)rc;
        return -1;
    }

    rc = pclose(fp);
    (void)rc;
    buf[strcspn(buf, "\r\n")] = '\0';
    trim_text(buf);
    return buf[0] ? 0 : -1;
}

static void read_os_pretty(char *buf, size_t len)
{
    FILE *fp;
    char line[160];

    if(!buf || len == 0) {
        return;
    }

    snprintf(buf, len, "Buildroot");
    fp = fopen("/etc/os-release", "r");
    if(!fp) {
        return;
    }

    while(fgets(line, sizeof(line), fp)) {
        char *value;

        if(strncmp(line, "PRETTY_NAME=", 12) != 0) {
            continue;
        }

        value = line + 12;
        value[strcspn(value, "\r\n")] = '\0';
        if(value[0] == '"' && strlen(value) > 1U) {
            value++;
            value[strcspn(value, "\"")] = '\0';
        }
        snprintf(buf, len, "%s", value);
        break;
    }

    fclose(fp);
}

static void read_kernel_release(char *buf, size_t len)
{
    struct utsname uts;

    if(!buf || len == 0) {
        return;
    }

    if(uname(&uts) == 0) {
        snprintf(buf, len, "%s", uts.release);
    } else {
        snprintf(buf, len, "Unknown");
    }
}

static void read_cpu_summary(char *buf, size_t len)
{
    FILE *fp;
    char line[256];
    char uarch[64] = "";
    char isa[96] = "";
    char isa_short[32] = "";

    if(!buf || len == 0) {
        return;
    }

    snprintf(buf, len, "RISC-V");
    fp = fopen("/proc/cpuinfo", "r");
    if(!fp) {
        return;
    }

    while(fgets(line, sizeof(line), fp)) {
        char *sep;

        if(strncmp(line, "uarch", 5) != 0 && strncmp(line, "isa", 3) != 0) {
            continue;
        }

        sep = strchr(line, ':');
        if(!sep) {
            continue;
        }
        sep++;
        trim_text(sep);
        sep[strcspn(sep, "\r\n")] = '\0';

        if(strncmp(line, "uarch", 5) == 0) {
            snprintf(uarch, sizeof(uarch), "%s", sep);
        } else if(strncmp(line, "isa", 3) == 0) {
            snprintf(isa, sizeof(isa), "%s", sep);
        }
    }

    fclose(fp);

    if(isa[0]) {
        size_t n = strcspn(isa, "_ \t\r\n");
        if(n >= sizeof(isa_short)) {
            n = sizeof(isa_short) - 1U;
        }
        memcpy(isa_short, isa, n);
        isa_short[n] = '\0';
    }

    if(uarch[0] && isa_short[0]) {
        snprintf(buf, len, "%s / %s", uarch, isa_short);
    } else if(uarch[0]) {
        snprintf(buf, len, "%s", uarch);
    } else if(isa_short[0]) {
        snprintf(buf, len, "%s", isa_short);
    }
}

static int read_mem_totals(unsigned long *total_kb, unsigned long *avail_kb);

static void read_mem_summary(char *buf, size_t len)
{
    unsigned long total_kb = 0;
    unsigned long avail_kb = 0;

    if(!buf || len == 0) {
        return;
    }

    snprintf(buf, len, "Unknown");
    if(read_mem_totals(&total_kb, &avail_kb) == 0 && total_kb > 0) {
        snprintf(buf, len, "%luMB / %luMB", avail_kb / 1024UL,
                 total_kb / 1024UL);
    }
}

static int read_cpu_temp_summary(char *buf, size_t len)
{
    double temp_c = 0.0;

    if(!buf || len == 0) {
        return -1;
    }
    if(ui_hardware_get_cpu_temp_c(&temp_c) == 0 &&
       temp_c > -40.0 && temp_c < 150.0) {
        snprintf(buf, len, "%.1f C", temp_c);
        return 0;
    }
    snprintf(buf, len, "--");
    return -1;
}

static int read_power_source_summary(char *buf, size_t len)
{
    int usb_present = 0;
    int vbus_mv = 0;
    int vbat_mv = 0;

    if(!buf || len == 0) {
        return -1;
    }
    if(ui_bq25896_get_power_state(&usb_present, &vbus_mv, &vbat_mv) == 0) {
        if(usb_present) {
            if(vbus_mv > 0) {
                snprintf(buf, len, "USB %dmV", vbus_mv);
            } else {
                snprintf(buf, len, "USB");
            }
        } else {
            if(vbat_mv > 0) {
                snprintf(buf, len, "Battery %.2fV", (double)vbat_mv / 1000.0);
            } else {
                snprintf(buf, len, "Battery");
            }
        }
        return 0;
    }
    snprintf(buf, len, "USB");
    return -1;
}

static int read_power_draw_summary(char *buf, size_t len)
{
    int current_ma = 0;

    if(!buf || len == 0) {
        return -1;
    }
    if(ui_bq27220_get_current_ma(&current_ma) != 0) {
        snprintf(buf, len, "--");
        return -1;
    }

    snprintf(buf, len, "%+dmA", current_ma);
    return 0;
}

static int read_home_network_summary(char *title, size_t title_len,
                                     char *symbol, size_t symbol_len,
                                     char *buf, size_t len, uint32_t *color)
{
    char iface[64];int rc=ui_network_active_ipv4(iface,sizeof(iface),buf,len);
    int ethernet=!strcmp(iface,NET_ETH_IFACE),wifi=!strcmp(iface,NET_WIFI_IFACE);
    if(title&&title_len)snprintf(title,title_len,"%s",ethernet?"Ethernet IP":wifi?"WiFi IP":"Network IP");
    if(symbol&&symbol_len)snprintf(symbol,symbol_len,"%s",ethernet?"ETH":wifi?"WIFI":"NET");
    if(color)*color=rc?0x9AA4AF:ethernet?0x25C281:0x22D3EE;
    return rc;
}

static void *home_telemetry_thread_cb(void *arg)
{
    char temp_text[64];
    char power_source_text[64];
    char power_draw_text[64];
    char eth_title[32];
    char eth_symbol[8];
    char eth_text[64];
    uint32_t temp_color;
    uint32_t source_color;
    uint32_t draw_color;
    uint32_t eth_color;

    (void)arg;

    temp_color = read_cpu_temp_summary(temp_text, sizeof(temp_text)) == 0 ?
                 0xF5A524 : 0x9AA4AF;
    source_color = read_power_source_summary(power_source_text,
                                             sizeof(power_source_text)) == 0 ?
                   0x25C281 : 0x9AA4AF;
    draw_color = read_power_draw_summary(power_draw_text,
                                         sizeof(power_draw_text)) == 0 ?
                 0x22D3EE : 0x9AA4AF;
    read_home_network_summary(eth_title, sizeof(eth_title),
                              eth_symbol, sizeof(eth_symbol),
                              eth_text, sizeof(eth_text), &eth_color);

    pthread_mutex_lock(&home_telemetry_lock);
    snprintf(home_temp_cache, sizeof(home_temp_cache), "%s", temp_text);
    snprintf(home_power_source_cache, sizeof(home_power_source_cache), "%s",
             power_source_text);
    snprintf(home_power_draw_cache, sizeof(home_power_draw_cache), "%s",
             power_draw_text);
    snprintf(home_eth_title_cache, sizeof(home_eth_title_cache), "%s",
             eth_title);
    snprintf(home_eth_symbol_cache, sizeof(home_eth_symbol_cache), "%s",
             eth_symbol);
    snprintf(home_eth_cache, sizeof(home_eth_cache), "%s", eth_text);
    home_temp_cache_color = temp_color;
    home_power_source_cache_color = source_color;
    home_power_draw_cache_color = draw_color;
    home_eth_cache_color = eth_color;
    home_telemetry_cache_valid = 1;
    home_telemetry_generation++;
    home_telemetry_worker_active = 0;
    pthread_mutex_unlock(&home_telemetry_lock);
    return NULL;
}

static void home_telemetry_start_worker(void)
{
    pthread_t thread;
    int should_start = 0;

    pthread_mutex_lock(&home_telemetry_lock);
    if(!home_telemetry_worker_active) {
        home_telemetry_worker_active = 1;
        should_start = 1;
    }
    pthread_mutex_unlock(&home_telemetry_lock);

    if(!should_start) {
        return;
    }

    if(pthread_create(&thread, NULL, home_telemetry_thread_cb, NULL) == 0) {
        pthread_detach(thread);
    } else {
        pthread_mutex_lock(&home_telemetry_lock);
        home_telemetry_worker_active = 0;
        pthread_mutex_unlock(&home_telemetry_lock);
    }
}

static void update_home_telemetry_labels(int force)
{
    char temp_text[64];
    char power_source_text[64];
    char power_draw_text[64];
    char eth_title[32];
    char eth_symbol[8];
    char eth_text[64];
    uint32_t temp_color;
    uint32_t source_color;
    uint32_t draw_color;
    uint32_t eth_color;
    unsigned int generation;
    int cache_valid;
    uint64_t now_us = ui_monotonic_us();

    if(!home_temp_value_label && !home_power_source_value_label &&
       !home_power_draw_value_label && !home_eth_value_label) {
        return;
    }
    if(force || !home_telemetry_last_us ||
       now_us - home_telemetry_last_us >= 3000000ULL) {
        home_telemetry_last_us = now_us;
        home_telemetry_start_worker();
    }

    pthread_mutex_lock(&home_telemetry_lock);
    cache_valid = home_telemetry_cache_valid;
    generation = home_telemetry_generation;
    snprintf(temp_text, sizeof(temp_text), "%s", home_temp_cache);
    snprintf(power_source_text, sizeof(power_source_text), "%s",
             home_power_source_cache);
    snprintf(power_draw_text, sizeof(power_draw_text), "%s",
             home_power_draw_cache);
    snprintf(eth_title, sizeof(eth_title), "%s", home_eth_title_cache);
    snprintf(eth_symbol, sizeof(eth_symbol), "%s", home_eth_symbol_cache);
    snprintf(eth_text, sizeof(eth_text), "%s", home_eth_cache);
    temp_color = home_temp_cache_color;
    source_color = home_power_source_cache_color;
    draw_color = home_power_draw_cache_color;
    eth_color = home_eth_cache_color;
    pthread_mutex_unlock(&home_telemetry_lock);

    if(!cache_valid ||
       (!force && generation == home_telemetry_displayed_generation)) {
        return;
    }
    home_telemetry_displayed_generation = generation;

    if(home_temp_value_label && lv_obj_is_valid(home_temp_value_label)) {
        lv_label_set_text(home_temp_value_label, temp_text);
        lv_obj_set_style_text_color(home_temp_value_label,
                                    lv_color_hex(temp_color), 0);
    }
    if(home_temp_badge && lv_obj_is_valid(home_temp_badge)) {
        lv_obj_set_style_bg_color(home_temp_badge, lv_color_hex(temp_color), 0);
    }
    if(home_power_source_value_label &&
       lv_obj_is_valid(home_power_source_value_label)) {
        lv_label_set_text(home_power_source_value_label, power_source_text);
        lv_obj_set_style_text_color(home_power_source_value_label,
                                    lv_color_hex(source_color), 0);
    }
    if(home_power_source_badge && lv_obj_is_valid(home_power_source_badge)) {
        lv_obj_set_style_bg_color(home_power_source_badge,
                                  lv_color_hex(source_color), 0);
    }
    if(home_power_draw_value_label &&
       lv_obj_is_valid(home_power_draw_value_label)) {
        lv_label_set_text(home_power_draw_value_label, power_draw_text);
        lv_obj_set_style_text_color(home_power_draw_value_label,
                                    lv_color_hex(draw_color), 0);
    }
    if(home_power_draw_badge && lv_obj_is_valid(home_power_draw_badge)) {
        lv_obj_set_style_bg_color(home_power_draw_badge,
                                  lv_color_hex(draw_color), 0);
    }
    if(home_eth_title_label && lv_obj_is_valid(home_eth_title_label)) {
        lv_label_set_text(home_eth_title_label, eth_title);
    }
    if(home_eth_value_label && lv_obj_is_valid(home_eth_value_label)) {
        lv_label_set_text(home_eth_value_label, eth_text);
        lv_obj_set_style_text_color(home_eth_value_label,
                                    lv_color_hex(eth_color), 0);
    }
    if(home_eth_badge && lv_obj_is_valid(home_eth_badge)) {
        lv_obj_set_style_bg_color(home_eth_badge, lv_color_hex(eth_color), 0);
    }
    if(home_eth_badge_text_label &&
       lv_obj_is_valid(home_eth_badge_text_label)) {
        lv_label_set_text(home_eth_badge_text_label, eth_symbol);
    }
}

static void home_telemetry_timer_cb(lv_timer_t *timer)
{
    (void)timer;

    if(current_page != PAGE_HOME) {
        return;
    }
    update_home_telemetry_labels(0);
    home_summary_refresh();
}

static int read_mem_totals(unsigned long *total_kb, unsigned long *avail_kb)
{
    FILE *fp;
    char line[128];
    unsigned long total = 0;
    unsigned long avail = 0;

    if(total_kb) {
        *total_kb = 0;
    }
    if(avail_kb) {
        *avail_kb = 0;
    }

    fp = fopen("/proc/meminfo", "r");
    if(!fp) {
        return -1;
    }

    while(fgets(line, sizeof(line), fp)) {
        if(sscanf(line, "MemTotal: %lu kB", &total) == 1) {
            continue;
        }
        if(sscanf(line, "MemAvailable: %lu kB", &avail) == 1) {
            break;
        }
    }

    fclose(fp);
    if(total <= 0) {
        return -1;
    }

    if(total_kb) {
        *total_kb = total;
    }
    if(avail_kb) {
        *avail_kb = avail;
    }
    return 0;
}

static void read_storage_summary(char *buf, size_t len)
{
    struct statvfs vfs;
    unsigned long total_mb;
    unsigned long free_mb;

    if(!buf || len == 0) {
        return;
    }

    if(statvfs("/", &vfs) != 0 || vfs.f_frsize == 0) {
        snprintf(buf, len, "Unknown");
        return;
    }

    total_mb = (unsigned long)((uint64_t)vfs.f_blocks * vfs.f_frsize /
                               (1024ULL * 1024ULL));
    free_mb = (unsigned long)((uint64_t)vfs.f_bavail * vfs.f_frsize /
                              (1024ULL * 1024ULL));
    snprintf(buf, len, "%luMB free %luMB", total_mb, free_mb);
}

typedef struct {
    char state[32];
    char message[160];
    char rootdev[80];
    char disk[80];
    unsigned long disk_mb;
    unsigned long part_mb;
    unsigned long fs_total_mb;
    unsigned long fs_free_mb;
} storage_expand_status_t;

static void storage_expand_status_init(storage_expand_status_t *status)
{
    if(!status) {
        return;
    }
    memset(status, 0, sizeof(*status));
    snprintf(status->state, sizeof(status->state), "%s", "unknown");
}

static void storage_expand_trim_line(char *text)
{
    size_t len;

    if(!text) {
        return;
    }
    len = strlen(text);
    while(len > 0 && (text[len - 1] == '\n' || text[len - 1] == '\r')) {
        text[--len] = '\0';
    }
}

static int storage_expand_read_status(storage_expand_status_t *status)
{
    FILE *fp;
    char line[256];

    if(!status) {
        return -1;
    }
    storage_expand_status_init(status);

    fp = fopen(STORAGE_EXPAND_STATUS, "r");
    if(!fp) {
        return -1;
    }

    while(fgets(line, sizeof(line), fp)) {
        char *eq;
        char *key;
        char *value;

        storage_expand_trim_line(line);
        eq = strchr(line, '=');
        if(!eq) {
            continue;
        }
        *eq = '\0';
        key = line;
        value = eq + 1;

        if(strcmp(key, "state") == 0) {
            snprintf(status->state, sizeof(status->state), "%s", value);
        } else if(strcmp(key, "message") == 0) {
            snprintf(status->message, sizeof(status->message), "%s", value);
        } else if(strcmp(key, "rootdev") == 0) {
            snprintf(status->rootdev, sizeof(status->rootdev), "%s", value);
        } else if(strcmp(key, "disk") == 0) {
            snprintf(status->disk, sizeof(status->disk), "%s", value);
        } else if(strcmp(key, "disk_mb") == 0) {
            status->disk_mb = strtoul(value, NULL, 10);
        } else if(strcmp(key, "part_mb") == 0) {
            status->part_mb = strtoul(value, NULL, 10);
        } else if(strcmp(key, "fs_total_mb") == 0) {
            status->fs_total_mb = strtoul(value, NULL, 10);
        } else if(strcmp(key, "fs_free_mb") == 0) {
            status->fs_free_mb = strtoul(value, NULL, 10);
        }
    }

    fclose(fp);
    return 0;
}

static void storage_expand_refresh_status_file(void)
{
    int rc;

    if(access(STORAGE_EXPAND_HELPER, X_OK) != 0) {
        return;
    }

    rc = system(STORAGE_EXPAND_HELPER
                " status >/dev/null 2>>" STORAGE_EXPAND_UI_LOG);
    if(rc != 0) {
        touch_trace_log("STORAGE_EXPAND_STATUS_REFRESH_FAILED rc=%d", rc);
    }
}

static int storage_expand_state_is_terminal(const char *state)
{
    return state &&
           (strcmp(state, "done") == 0 ||
            strcmp(state, "already") == 0 ||
            strcmp(state, "failed") == 0 ||
            strcmp(state, "reboot_required") == 0);
}

static const char *storage_expand_state_title(const char *state)
{
    if(!state) {
        return "Preparing storage expansion";
    }
    if(strcmp(state, "ready") == 0) {
        return "Ready to expand storage";
    }
    if(strcmp(state, "partitioning") == 0) {
        return "Expanding root partition";
    }
    if(strcmp(state, "resizing") == 0) {
        return "Growing ext4 filesystem";
    }
    if(strcmp(state, "done") == 0) {
        return "Storage expansion complete";
    }
    if(strcmp(state, "already") == 0) {
        return "Cannot expand further";
    }
    if(strcmp(state, "reboot_required") == 0) {
        return "Reboot required to complete storage expansion";
    }
    if(strcmp(state, "failed") == 0) {
        return "Storage expansion failed";
    }
    return "Expanding storage";
}

static void storage_expand_format_detail(const storage_expand_status_t *status,
                                         char *buf, size_t len)
{
    const char *line;

    if(!buf || len == 0) {
        return;
    }
    if(!status) {
        snprintf(buf, len, "%s", ui_tr("Checking current storage"));
        return;
    }

    line = ui_tr("Do not power off, reset, or remove the SD card while storage is being expanded.");
    if(strcmp(status->state, "already") == 0) {
        snprintf(buf, len,
                 "%s\n%s: %lu MB  %s: %lu MB",
                 ui_tr("Full SD card is already in use."),
                 ui_tr("Rootfs"), status->fs_total_mb,
                 ui_tr("Free"), status->fs_free_mb);
        return;
    }
    if(storage_expand_state_is_terminal(status->state)) {
        line = ui_tr(storage_expand_state_title(status->state));
    }

    snprintf(buf, len,
             "%s\n%s: %lu MB  %s: %lu MB  %s: %lu MB",
             line,
             ui_tr("SD card"), status->disk_mb,
             ui_tr("Rootfs"), status->fs_total_mb,
             ui_tr("Free"), status->fs_free_mb);
}

static void storage_expand_close_overlay(void)
{
    if(storage_expand_timer) {
        lv_timer_delete(storage_expand_timer);
        storage_expand_timer = NULL;
    }
    if(storage_expand_overlay && lv_obj_is_valid(storage_expand_overlay)) {
        lv_obj_delete(storage_expand_overlay);
    }
    storage_expand_overlay = NULL;
    storage_expand_spinner = NULL;
    storage_expand_title_label = NULL;
    storage_expand_detail_label = NULL;
    storage_expand_action_btn = NULL;
    storage_expand_action_label = NULL;
    storage_expand_action_reboot = 0;
}

static void storage_expand_action_event_cb(lv_event_t *event)
{
    (void)event;

    if(storage_expand_action_reboot) {
        int rc;

        if(storage_expand_title_label &&
           lv_obj_is_valid(storage_expand_title_label)) {
            lv_label_set_text(storage_expand_title_label,
                              ui_tr("Rebooting..."));
        }
        rc = system("(sync; reboot -f || reboot) >" STORAGE_EXPAND_UI_LOG
                    " 2>&1 &");
        if(rc != 0) {
            touch_trace_log("STORAGE_EXPAND_REBOOT_FAILED rc=%d", rc);
        }
        return;
    }

    storage_expand_close_overlay();
    if(current_page == PAGE_STORAGE_EXPAND) {
        app_refresh_current_page();
    }
}

static void storage_expand_update_overlay(void)
{
    storage_expand_status_t status;
    char detail[320];
    const char *title_text;
    int terminal;
    int reboot_required;

    if(!storage_expand_overlay || !lv_obj_is_valid(storage_expand_overlay)) {
        return;
    }

    if(storage_expand_read_status(&status) != 0) {
        storage_expand_status_init(&status);
        snprintf(status.state, sizeof(status.state), "%s", "running");
    }

    title_text = storage_expand_state_title(status.state);
    storage_expand_format_detail(&status, detail, sizeof(detail));
    terminal = storage_expand_state_is_terminal(status.state);
    reboot_required = strcmp(status.state, "reboot_required") == 0;

    if(storage_expand_title_label &&
       lv_obj_is_valid(storage_expand_title_label)) {
        lv_label_set_text(storage_expand_title_label, ui_tr(title_text));
    }
    if(storage_expand_detail_label &&
       lv_obj_is_valid(storage_expand_detail_label)) {
        lv_label_set_text(storage_expand_detail_label, detail);
    }
    if(storage_expand_spinner && lv_obj_is_valid(storage_expand_spinner)) {
        if(terminal) {
            lv_obj_add_flag(storage_expand_spinner, LV_OBJ_FLAG_HIDDEN);
        } else {
            lv_obj_clear_flag(storage_expand_spinner, LV_OBJ_FLAG_HIDDEN);
        }
    }
    if(storage_expand_action_btn &&
       lv_obj_is_valid(storage_expand_action_btn)) {
        if(terminal) {
            lv_obj_clear_flag(storage_expand_action_btn, LV_OBJ_FLAG_HIDDEN);
            storage_expand_action_reboot = reboot_required;
            if(storage_expand_action_label &&
               lv_obj_is_valid(storage_expand_action_label)) {
                lv_label_set_text(storage_expand_action_label,
                                  ui_tr(reboot_required ? "Reboot" : "OK"));
                lv_obj_center(storage_expand_action_label);
            }
        } else {
            lv_obj_add_flag(storage_expand_action_btn, LV_OBJ_FLAG_HIDDEN);
        }
    }
}

static void storage_expand_timer_cb(lv_timer_t *timer)
{
    (void)timer;
    storage_expand_update_overlay();
}

static void storage_expand_show_progress_overlay(void)
{
    int w = display_logical_width();
    int h = display_logical_height();
    int card_w = display_orientation_is_landscape() ? 520 : 456;
    int card_h = 298;
    lv_obj_t *card;

    storage_expand_close_overlay();

    if(card_w > w - 48) {
        card_w = w - 48;
    }
    if(card_w < 300) {
        card_w = w - 24;
    }
    if(card_h > h - 48) {
        card_h = h - 48;
    }

    storage_expand_overlay = lv_obj_create(lv_layer_top());
    ui_set_fullscreen(storage_expand_overlay);
    lv_obj_set_style_bg_color(storage_expand_overlay, lv_color_hex(0x000000), 0);
    lv_obj_set_style_bg_opa(storage_expand_overlay, LV_OPA_70, 0);
    lv_obj_set_style_border_width(storage_expand_overlay, 0, 0);
    lv_obj_set_style_pad_all(storage_expand_overlay, 0, 0);
    lv_obj_clear_flag(storage_expand_overlay, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(storage_expand_overlay, LV_OBJ_FLAG_CLICKABLE);

    card = lv_obj_create(storage_expand_overlay);
    lv_obj_set_size(card, card_w, card_h);
    lv_obj_center(card);
    lv_obj_set_style_bg_color(card, lv_color_hex(0x101720), 0);
    lv_obj_set_style_bg_opa(card, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(card, lv_color_hex(0x314154), 0);
    lv_obj_set_style_border_width(card, 1, 0);
    lv_obj_set_style_radius(card, 8, 0);
    lv_obj_set_style_pad_all(card, 0, 0);
    lv_obj_clear_flag(card, LV_OBJ_FLAG_SCROLLABLE);

    storage_expand_spinner = lv_spinner_create(card);
    lv_obj_set_size(storage_expand_spinner, 64, 64);
    lv_obj_align(storage_expand_spinner, LV_ALIGN_TOP_MID, 0, 24);
    lv_obj_set_style_arc_color(storage_expand_spinner,
                               lv_color_hex(0x263342), LV_PART_MAIN);
    lv_obj_set_style_arc_color(storage_expand_spinner,
                               lv_color_hex(0x25C281), LV_PART_INDICATOR);

    storage_expand_title_label = label(card, "Expanding storage",
                                       &lv_font_montserrat_22, 0xF2F5F8);
    lv_obj_set_width(storage_expand_title_label, card_w - 48);
    lv_label_set_long_mode(storage_expand_title_label, LV_LABEL_LONG_DOT);
    lv_obj_set_style_text_align(storage_expand_title_label,
                                LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(storage_expand_title_label, LV_ALIGN_TOP_MID, 0, 102);

    storage_expand_detail_label = label(card,
                                        "Do not power off, reset, or remove the SD card while storage is being expanded.",
                                        &lv_font_montserrat_16, 0xCBD5E1);
    lv_obj_set_size(storage_expand_detail_label, card_w - 48, card_h - 226);
    lv_label_set_long_mode(storage_expand_detail_label, LV_LABEL_LONG_WRAP);
    lv_obj_set_style_text_align(storage_expand_detail_label,
                                LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(storage_expand_detail_label, LV_ALIGN_TOP_MID, 0, 146);

    storage_expand_action_btn = command_button(card, (card_w - 176) / 2,
                                               card_h - 82, 176, "OK",
                                               0x25C281);
    storage_expand_action_label = lv_obj_get_child(storage_expand_action_btn, 0);
    lv_obj_add_flag(storage_expand_action_btn, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_event_cb(storage_expand_action_btn,
                        storage_expand_action_event_cb, LV_EVENT_CLICKED,
                        NULL);

    storage_expand_timer = lv_timer_create(storage_expand_timer_cb, 500, NULL);
    storage_expand_update_overlay();
}

static void storage_expand_confirm_cancel_event_cb(lv_event_t *event)
{
    (void)event;
    storage_expand_close_overlay();
}

static void storage_expand_confirm_expand_event_cb(lv_event_t *event)
{
    int rc;

    (void)event;
    storage_expand_close_overlay();
    unlink(STORAGE_EXPAND_STATUS);
    storage_expand_show_progress_overlay();
    if(access(STORAGE_EXPAND_HELPER, X_OK) != 0) {
        FILE *fp = fopen(STORAGE_EXPAND_STATUS, "w");
        if(fp) {
            fprintf(fp, "state=failed\nmessage=Expansion helper missing\n");
            fclose(fp);
        }
        storage_expand_update_overlay();
        return;
    }
    rc = system("(" STORAGE_EXPAND_HELPER " expand) >" STORAGE_EXPAND_UI_LOG
                " 2>&1 &");
    if(rc != 0) {
        FILE *fp = fopen(STORAGE_EXPAND_STATUS, "w");
        if(fp) {
            fprintf(fp, "state=failed\nmessage=Failed to start helper\n");
            fclose(fp);
        }
    }
}

static void storage_expand_show_confirm_dialog(void)
{
    int w = display_logical_width();
    int h = display_logical_height();
    int card_w = display_orientation_is_landscape() ? 560 : 456;
    int card_h = 286;
    int button_w = 176;
    int button_gap = 18;
    int buttons_total;
    int button_x;
    lv_obj_t *card;
    lv_obj_t *title;
    lv_obj_t *detail;
    lv_obj_t *cancel;
    lv_obj_t *expand;

    storage_expand_close_overlay();

    if(card_w > w - 48) {
        card_w = w - 48;
    }
    if(card_w < 300) {
        card_w = w - 24;
    }
    if(card_h > h - 48) {
        card_h = h - 48;
    }

    storage_expand_overlay = lv_obj_create(lv_layer_top());
    ui_set_fullscreen(storage_expand_overlay);
    lv_obj_set_style_bg_color(storage_expand_overlay, lv_color_hex(0x000000), 0);
    lv_obj_set_style_bg_opa(storage_expand_overlay, LV_OPA_70, 0);
    lv_obj_set_style_border_width(storage_expand_overlay, 0, 0);
    lv_obj_set_style_pad_all(storage_expand_overlay, 0, 0);
    lv_obj_clear_flag(storage_expand_overlay, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(storage_expand_overlay, LV_OBJ_FLAG_CLICKABLE);

    card = lv_obj_create(storage_expand_overlay);
    lv_obj_set_size(card, card_w, card_h);
    lv_obj_center(card);
    lv_obj_set_style_bg_color(card, lv_color_hex(0x101720), 0);
    lv_obj_set_style_bg_opa(card, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(card, lv_color_hex(0x314154), 0);
    lv_obj_set_style_border_width(card, 1, 0);
    lv_obj_set_style_radius(card, 8, 0);
    lv_obj_set_style_pad_all(card, 0, 0);
    lv_obj_clear_flag(card, LV_OBJ_FLAG_SCROLLABLE);

    title = label(card, "Expand storage", &lv_font_montserrat_24, 0xF2F5F8);
    lv_obj_set_pos(title, 24, 24);
    lv_obj_set_width(title, card_w - 48);
    lv_label_set_long_mode(title, LV_LABEL_LONG_DOT);

    detail = label(card,
                   "Expand the root filesystem to use the full SD card capacity. Do not power off, reset, or remove the SD card during this operation.",
                   &lv_font_montserrat_18, 0xCBD5E1);
    lv_obj_set_pos(detail, 24, 76);
    lv_obj_set_width(detail, card_w - 48);
    lv_label_set_long_mode(detail, LV_LABEL_LONG_WRAP);

    if(button_w * 2 + button_gap > card_w - 48) {
        button_w = (card_w - 48 - button_gap) / 2;
    }
    buttons_total = button_w * 2 + button_gap;
    button_x = (card_w - buttons_total) / 2;
    if(button_x < 24) {
        button_x = 24;
    }

    cancel = command_button(card, button_x, card_h - 82, button_w,
                            "Cancel", 0xCBD5E1);
    lv_obj_add_event_cb(cancel, storage_expand_confirm_cancel_event_cb,
                        LV_EVENT_CLICKED, NULL);
    expand = command_button(card, button_x + button_w + button_gap,
                            card_h - 82, button_w, "Expand", 0x25C281);
    lv_obj_add_event_cb(expand, storage_expand_confirm_expand_event_cb,
                        LV_EVENT_CLICKED, NULL);
}

static void storage_expand_button_event_cb(lv_event_t *event)
{
    storage_expand_status_t status;

    (void)event;
    storage_expand_refresh_status_file();
    if(storage_expand_read_status(&status) == 0 &&
       strcmp(status.state, "already") == 0) {
        storage_expand_show_progress_overlay();
        return;
    }

    storage_expand_show_confirm_dialog();
}

static void storage_expand_create_card(lv_obj_t *body, int y, int side_gap)
{
    lv_obj_t *card;
    lv_obj_t *summary;
    lv_obj_t *detail;
    lv_obj_t *warning;
    lv_obj_t *badge;
    lv_obj_t *bang;
    lv_obj_t *btn;
    char storage[80];
    storage_expand_status_t status;
    int parent_w = body ? lv_obj_get_width(body) : page_body_width();
    int parent_h = body ? lv_obj_get_height(body) : page_body_height_from(154);
    int card_x = side_gap;
    int card_w;
    int card_h;
    int already_expanded;
    int badge_size;
    int top_y;
    int summary_y;
    int detail_y;
    int warning_y;
    int warning_h;
    int button_gap_y;
    int button_w;
    int button_x;
    int button_y;

    if(parent_w <= 0) {
        parent_w = page_body_width();
    }
    if(parent_h <= 0) {
        parent_h = page_body_height_from(154);
    }
    card_w = parent_w - side_gap * 2;
    if(card_w < 320) {
        card_w = parent_w;
        card_x = 0;
    }
    if(card_w < 300) {
        card_w = 300;
    }
    card_h = parent_h - y;
    if(card_h < 280) {
        card_h = 280;
    }

    card = panel(body, card_x, y, card_w, card_h);
    lv_obj_set_style_bg_color(card, lv_color_hex(0x111820), 0);

    storage_expand_refresh_status_file();
    storage_expand_status_init(&status);
    already_expanded = storage_expand_read_status(&status) == 0 &&
                       strcmp(status.state, "already") == 0;
    read_storage_summary(storage, sizeof(storage));

    badge_size = display_orientation_is_landscape() ? 54 : 68;
    top_y = display_orientation_is_landscape() ? 22 : 44;
    summary_y = top_y + badge_size + 18;
    detail_y = summary_y + 50;
    warning_y = detail_y + (display_orientation_is_landscape() ? 54 : 70);

    badge = lv_obj_create(card);
    lv_obj_set_size(badge, badge_size, badge_size);
    lv_obj_set_pos(badge, (card_w - badge_size) / 2, top_y);
    lv_obj_set_style_radius(badge, badge_size / 2, 0);
    lv_obj_set_style_bg_color(badge, lv_color_hex(0xF5A524), 0);
    lv_obj_set_style_bg_opa(badge, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(badge, 0, 0);
    lv_obj_set_style_pad_all(badge, 0, 0);
    lv_obj_clear_flag(badge, LV_OBJ_FLAG_SCROLLABLE);

    bang = label(badge, LV_SYMBOL_WARNING, &lv_font_montserrat_32, 0x111820);
    lv_obj_center(bang);

    summary = label(card, storage, &lv_font_montserrat_24, 0xF2F5F8);
    lv_obj_set_pos(summary, 24, summary_y);
    lv_obj_set_width(summary, card_w - 48);
    lv_obj_set_style_text_align(summary, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_long_mode(summary, LV_LABEL_LONG_DOT);

    detail = label(card,
                   already_expanded ? "Storage already uses full SD card" :
                   "Use full SD card capacity for apps and media.",
                   &lv_font_montserrat_18, 0xCBD5E1);
    lv_obj_set_pos(detail, 24, detail_y);
    lv_obj_set_width(detail, card_w - 48);
    lv_obj_set_style_text_align(detail, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_long_mode(detail, LV_LABEL_LONG_WRAP);

    warning = label(card,
                    already_expanded ? "No further expansion is available." :
                    "Do not power off, reset, or remove the SD card while storage is being expanded.",
                    &lv_font_montserrat_16, 0x9AA4AF);
    lv_obj_set_pos(warning, 24, warning_y);
    lv_obj_set_width(warning, card_w - 48);
    lv_obj_set_style_text_align(warning, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_long_mode(warning, LV_LABEL_LONG_WRAP);

    button_w = display_orientation_is_landscape() ? 210 : 190;
    if(button_w > card_w - 36) {
        button_w = card_w - 36;
    }
    button_x = (card_w - button_w) / 2;
    if(button_x < 24) {
        button_x = 24;
    }
    warning_h = display_orientation_is_landscape() ? 42 : 64;
    button_gap_y = display_orientation_is_landscape() ? 18 : 24;
    button_y = warning_y + warning_h + button_gap_y;
    if(button_y + 60 > card_h - 24) {
        button_y = card_h - 84;
    }
    if(button_y < warning_y + 42) {
        button_y = warning_y + 42;
    }
    btn = command_button(card, button_x, button_y, button_w,
                         already_expanded ? "OK" : "Expand",
                         0x25C281);
    lv_obj_add_event_cb(btn, storage_expand_button_event_cb, LV_EVENT_CLICKED,
                        NULL);
}

static void storage_expand_finish_pending_startup(void)
{
    int rc;

    if(access(STORAGE_EXPAND_PENDING, F_OK) != 0 ||
       access(STORAGE_EXPAND_HELPER, X_OK) != 0) {
        return;
    }

    rc = system("(" STORAGE_EXPAND_HELPER " finish) >" STORAGE_EXPAND_UI_LOG
                " 2>&1 &");
    if(rc != 0) {
        touch_trace_log("STORAGE_EXPAND_FINISH_START_FAILED rc=%d", rc);
    }
}

static int read_iface_ip(const char *iface, char *buf, size_t len)
{
    return ui_read_iface_ip(iface,buf,len);
}

static void read_iface_state(const char *iface, char *buf, size_t len,
                             uint32_t *color)
{
    char path[128];
    char oper[32];
    char carrier[8];
    char ip[64];

    if(!iface || !buf || len == 0) {
        return;
    }

    snprintf(path, sizeof(path), "/sys/class/net/%s", iface);
    if(!path_exists(path)) {
        snprintf(buf, len, "Missing");
        if(color) {
            *color = 0x9AA4AF;
        }
        return;
    }

    snprintf(path, sizeof(path), "/sys/class/net/%s/operstate", iface);
    if(read_file_first_line(path, oper, sizeof(oper)) != 0) {
        snprintf(oper, sizeof(oper), "unknown");
    }

    snprintf(path, sizeof(path), "/sys/class/net/%s/carrier", iface);
    if(read_file_first_line(path, carrier, sizeof(carrier)) != 0) {
        snprintf(carrier, sizeof(carrier), "?");
    }

    if(read_iface_ip(iface, ip, sizeof(ip)) == 0) {
        snprintf(buf, len, "%s  %s", oper, ip);
        if(color) {
            *color = 0x25C281;
        }
    } else if(strcmp(carrier, "1") == 0 || strcmp(oper, "up") == 0) {
        snprintf(buf, len, "%s  no IP", oper);
        if(color) {
            *color = 0xF5A524;
        }
    } else {
        snprintf(buf, len, "%s", oper);
        if(color) {
            *color = 0x9AA4AF;
        }
    }
}

static int find_backlight_device(void)
{
    DIR *dir;
    struct dirent *ent;
    char value[32];

    if(backlight_brightness_path[0] && path_exists(backlight_brightness_path)) {
        return 0;
    }

    backlight_brightness_path[0] = '\0';
    backlight_max_path[0] = '\0';
    backlight_max_value = 0;
    backlight_current_value = 0;

    dir = opendir("/sys/class/backlight");
    if(!dir) {
        return -1;
    }

    while((ent = readdir(dir)) != NULL) {
        if(ent->d_name[0] == '.') {
            continue;
        }

        snprintf(backlight_brightness_path, sizeof(backlight_brightness_path),
                 "/sys/class/backlight/%s/brightness", ent->d_name);
        snprintf(backlight_max_path, sizeof(backlight_max_path),
                 "/sys/class/backlight/%s/max_brightness", ent->d_name);

        if(path_exists(backlight_brightness_path) && path_exists(backlight_max_path)) {
            closedir(dir);
            if(read_file_first_line(backlight_max_path, value, sizeof(value)) == 0) {
                backlight_max_value = atoi(value);
            }
            if(read_file_first_line(backlight_brightness_path, value, sizeof(value)) == 0) {
                backlight_current_value = atoi(value);
            }
            if(backlight_max_value <= 0) {
                backlight_max_value = 255;
            }
            return 0;
        }
    }

    closedir(dir);
    backlight_brightness_path[0] = '\0';
    backlight_max_path[0] = '\0';
    return -1;
}

static int backlight_min_value(void)
{
    int minimum = backlight_max_value > 0 ?
                  backlight_max_value * BACKLIGHT_MIN_PERCENT / 100 : 1;

    if(minimum < 1) {
        minimum = 1;
    }
    return minimum;
}

static int clamp_backlight_value(int value)
{
    int min_value = backlight_min_value();

    if(backlight_max_value > 0 && value > backlight_max_value) {
        value = backlight_max_value;
    }
    if(value < min_value) {
        value = min_value;
    }

    return value;
}

static int write_backlight_value(int value)
{
    FILE *fp;

    if(find_backlight_device() != 0) {
        return -1;
    }

    value = clamp_backlight_value(value);

    fp = fopen(backlight_brightness_path, "w");
    if(!fp) {
        return -1;
    }

    fprintf(fp, "%d\n", value);
    fclose(fp);
    backlight_current_value = value;
    return 0;
}

int app_get_backlight_state(int *value, int *max_value)
{
    if(find_backlight_device() != 0) {
        return -1;
    }
    if(value) {
        *value = backlight_current_value;
    }
    if(max_value) {
        *max_value = backlight_max_value;
    }
    return 0;
}

int app_get_battery_soc_cached(int *soc)
{
    int cache_valid;
    int available;
    int value;

    pthread_mutex_lock(&status_hw_lock);
    cache_valid = status_battery_cache_valid;
    available = status_battery_available_cache;
    value = status_battery_soc_cache;
    pthread_mutex_unlock(&status_hw_lock);

    if(!cache_valid || !available || value < 0 || value > 100) {
        return -1;
    }
    if(soc) {
        *soc = value;
    }
    return 0;
}

void app_set_backlight_value(int percent)
{
    char pref_value[24];
    int value;

    if(find_backlight_device() != 0 || backlight_max_value <= 0) {
        return;
    }
    if(percent < BACKLIGHT_MIN_PERCENT) {
        percent = BACKLIGHT_MIN_PERCENT;
    }
    if(percent > 100) {
        percent = 100;
    }
    value = backlight_max_value * percent / 100;
    if(value < backlight_min_value()) {
        value = backlight_min_value();
    }
    if(write_backlight_value(value) == 0) {
        snprintf(pref_value, sizeof(pref_value), "%d",
                 backlight_current_value);
        ui_prefs_set(DISPLAY_BRIGHTNESS_PREF_KEY, pref_value);
    }
}

static void apply_display_brightness_pref(void)
{
    char value[32];
    char *end;
    long parsed;

    if(ui_prefs_get(DISPLAY_BRIGHTNESS_PREF_KEY, value, sizeof(value), "") != 0) {
        value[0] = '\0';
    }

    if(value[0] != '\0') {
        errno = 0;
        parsed = strtol(value, &end, 10);
        if(errno != 0 || end == value) {
            touch_trace_log("DISPLAY_BRIGHTNESS_PREF invalid=%s", value);
            return;
        }

        if(write_backlight_value((int)parsed) == 0) {
            touch_trace_log("DISPLAY_BRIGHTNESS_PREF applied=%d max=%d",
                            backlight_current_value, backlight_max_value);
        } else {
            touch_trace_log("DISPLAY_BRIGHTNESS_PREF apply failed value=%ld",
                            parsed);
        }
        return;
    }

    if(find_backlight_device() == 0 && backlight_current_value <= 0) {
        int target = backlight_max_value > 0 ? backlight_max_value : 255;

        if(write_backlight_value(target) == 0) {
            char pref_value[24];

            snprintf(pref_value, sizeof(pref_value), "%d",
                     backlight_current_value);
            ui_prefs_set(DISPLAY_BRIGHTNESS_PREF_KEY, pref_value);
            touch_trace_log("DISPLAY_BRIGHTNESS_PREF seeded=%d max=%d",
                            backlight_current_value, backlight_max_value);
        }
    }
}

static int has_video_node(void)
{
    DIR *dir = opendir("/dev");
    struct dirent *ent;

    if(!dir) {
        return 0;
    }

    while((ent = readdir(dir)) != NULL) {
        if(strncmp(ent->d_name, "video", 5) == 0) {
            closedir(dir);
            return 1;
        }
    }

    closedir(dir);
    return 0;
}

static const char *read_input_name(const char *event_name, char *buf, size_t len)
{
    char path[128];
    FILE *fp;

    snprintf(path, sizeof(path), "/sys/class/input/%s/device/name", event_name);
    fp = fopen(path, "r");
    if(!fp) {
        return NULL;
    }

    if(!fgets(buf, len, fp)) {
        fclose(fp);
        return NULL;
    }

    buf[strcspn(buf, "\r\n")] = '\0';
    fclose(fp);
    return buf;
}

static int input_bit_is_set(const unsigned long *bits, int bit)
{
    return (bits[bit / INPUT_BITS_PER_LONG] &
            (1UL << (bit % INPUT_BITS_PER_LONG))) != 0;
}

static int input_event_has_touch_abs(const char *path)
{
    unsigned long abs_bits[INPUT_ABS_BITS_LEN];
    int fd;
    int has_mt;
    int has_single;

    fd = open(path, O_RDONLY | O_NONBLOCK | O_CLOEXEC);
    if(fd < 0) {
        return 0;
    }

    memset(abs_bits, 0, sizeof(abs_bits));
    if(ioctl(fd, EVIOCGBIT(EV_ABS, sizeof(abs_bits)), abs_bits) < 0) {
        close(fd);
        return 0;
    }
    close(fd);

    has_mt = input_bit_is_set(abs_bits, ABS_MT_POSITION_X) &&
             input_bit_is_set(abs_bits, ABS_MT_POSITION_Y);
    has_single = input_bit_is_set(abs_bits, ABS_X) &&
                 input_bit_is_set(abs_bits, ABS_Y);
    return has_mt || has_single;
}

static const char *find_input_event(void)
{
    DIR *dir;
    struct dirent *ent;
    char fallback[64] = "";

    if(input_path[0]) {
        return input_path;
    }

    dir = opendir("/dev/input");
    if(!dir) {
        return NULL;
    }

    while((ent = readdir(dir)) != NULL) {
        char name[64];

        if(strncmp(ent->d_name, "event", 5) != 0) {
            continue;
        }

        char full_path[64];
        int has_touch_abs;

        snprintf(full_path, sizeof(full_path), "/dev/input/%s", ent->d_name);
        has_touch_abs = input_event_has_touch_abs(full_path);

        if(read_input_name(ent->d_name, name, sizeof(name)) &&
           has_touch_abs &&
           (strstr(name, "goodix") || strstr(name, "Goodix") ||
            strstr(name, "gt9895") || strstr(name, "GT9895") ||
            strstr(name, "touch") || strstr(name, "Touch"))) {
            snprintf(input_path, sizeof(input_path), "%s", full_path);
            closedir(dir);
            return input_path;
        }

        if(has_touch_abs && !fallback[0]) {
            snprintf(fallback, sizeof(fallback), "%s", full_path);
        }
    }

    closedir(dir);

    if(fallback[0]) {
        snprintf(input_path, sizeof(input_path), "%s", fallback);
        return input_path;
    }

    return NULL;
}

static int find_power_key_event(char *path, size_t path_len)
{
    DIR *dir;
    struct dirent *ent;

    if(!path || path_len == 0) {
        return -1;
    }
    path[0] = '\0';

    dir = opendir("/dev/input");
    if(!dir) {
        return -1;
    }

    while((ent = readdir(dir)) != NULL) {
        char full_path[96];
        char name[128];
        int fd;

        if(strncmp(ent->d_name, "event", 5) != 0) {
            continue;
        }

        snprintf(full_path, sizeof(full_path), "/dev/input/%s", ent->d_name);
        fd = open(full_path, O_RDONLY | O_NONBLOCK | O_CLOEXEC);
        if(fd < 0) {
            continue;
        }
        memset(name, 0, sizeof(name));
        if(ioctl(fd, EVIOCGNAME(sizeof(name) - 1), name) >= 0 &&
           strstr(name, POWER_KEY_NAME)) {
            close(fd);
            snprintf(path, path_len, "%s", full_path);
            closedir(dir);
            return 0;
        }
        close(fd);
    }

    closedir(dir);
    return -1;
}

static void power_key_publish_state(int pressed)
{
    uint64_t now = monotonic_us();

    pthread_mutex_lock(&power_key_lock);
    if(pressed && !power_key_pressed) {
        power_key_press_us = now;
    } else if(!pressed) {
        power_key_press_us = 0;
    }
    power_key_pressed = pressed ? 1 : 0;
    power_key_generation++;
    pthread_mutex_unlock(&power_key_lock);

    if(pressed) {
        ui_power_manager_note_activity();
    }

    touch_trace_log("POWER_KEY_%s", pressed ? "DOWN" : "UP");
}

static void *power_key_thread_main(void *arg)
{
    struct input_event event;
    int fd = -1;

    (void)arg;

    while(!power_key_thread_stop) {
        ssize_t rd;

        if(fd < 0) {
            char path[64];

            if(find_power_key_event(path, sizeof(path)) != 0) {
                usleep(500000);
                continue;
            }
            fd = open(path, O_RDONLY | O_NONBLOCK | O_CLOEXEC);
            if(fd < 0) {
                usleep(500000);
                continue;
            }
            snprintf(power_key_device_path, sizeof(power_key_device_path), "%s",
                     path);
            touch_trace_log("POWER_KEY_DEVICE %s", power_key_device_path);
        }

        rd = read(fd, &event, sizeof(event));
        if(rd == (ssize_t)sizeof(event)) {
            if(event.type == EV_KEY && event.code == KEY_POWER) {
                if(event.value == 1) {
                    power_key_publish_state(1);
                } else if(event.value == 0) {
                    power_key_publish_state(0);
                }
            }
            continue;
        }

        if(rd < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) {
            usleep(10000);
            continue;
        }
        if(rd < 0 && errno == EINTR) {
            continue;
        }
        if(rd < 0) {
            touch_trace_log("POWER_KEY_READ_FAILED errno=%d (%s)", errno,
                            strerror(errno));
        }
        close(fd);
        fd = -1;
        usleep(200000);
    }

    if(fd >= 0) {
        close(fd);
    }
    touch_trace_log("POWER_KEY_STOP");
    return NULL;
}

static void start_power_key_monitor(void)
{
    if(power_key_thread_started) {
        return;
    }

    power_key_thread_stop = 0;
    if(pthread_create(&power_key_thread, NULL, power_key_thread_main, NULL) == 0) {
        power_key_thread_started = 1;
    } else {
        touch_trace_log("POWER_KEY_THREAD_FAILED");
    }
}

static void stop_power_key_monitor(void)
{
    if(!power_key_thread_started) {
        return;
    }

    power_key_thread_stop = 1;
    pthread_join(power_key_thread, NULL);
    power_key_thread_started = 0;
}

static int shutdown_lerp_int(int from, int to, int progress)
{
    if(progress < 0) {
        progress = 0;
    }
    if(progress > 100) {
        progress = 100;
    }
    return from + ((to - from) * progress) / 100;
}

static int shutdown_visual_progress_at(uint64_t now)
{
    uint64_t elapsed;
    uint64_t progress_elapsed = 0;
    int progress;

    if(!shutdown_visual_active || !shutdown_visual_start_us) {
        return 0;
    }

    elapsed = now > shutdown_visual_start_us ?
              now - shutdown_visual_start_us : 0;
    if(elapsed > POWER_SHUTDOWN_PREVIEW_DELAY_US) {
        progress_elapsed = elapsed - POWER_SHUTDOWN_PREVIEW_DELAY_US;
    }
    progress = (int)(progress_elapsed * 100ULL / POWER_SHUTDOWN_PROGRESS_US);
    if(progress > 100) {
        progress = 100;
    }
    return progress;
}

static void shutdown_visual_create(void)
{
    lv_obj_t *arc;
    lv_obj_t *circle;
    lv_obj_t *icon;
    lv_obj_t *brand;
    lv_obj_t *title;
    int w = display_logical_width();
    int h = display_logical_height();
    int landscape = display_orientation_is_landscape();
    int center_y = landscape ? h / 2 : h / 2 - 50;
    int circle_size = landscape ? 104 : 132;
    int arc_size = circle_size + (landscape ? 24 : 30);
    int title_y = center_y + circle_size / 2 + (landscape ? 24 : 34);
    int hint_y = title_y + (landscape ? 90 : 110);

    if(shutdown_overlay_obj && lv_obj_is_valid(shutdown_overlay_obj)) {
        return;
    }

    shutdown_overlay_obj = lv_obj_create(lv_layer_top());
    lv_obj_set_pos(shutdown_overlay_obj, 0, 0);
    lv_obj_set_size(shutdown_overlay_obj, w, h);
    lv_obj_set_style_bg_color(shutdown_overlay_obj, lv_color_hex(0x030507), 0);
    lv_obj_set_style_bg_opa(shutdown_overlay_obj, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(shutdown_overlay_obj, 0, 0);
    lv_obj_set_style_pad_all(shutdown_overlay_obj, 0, 0);
    lv_obj_clear_flag(shutdown_overlay_obj, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_clear_flag(shutdown_overlay_obj, LV_OBJ_FLAG_CLICKABLE);

    brand = label(shutdown_overlay_obj, "LILYGO", &lv_font_montserrat_24,
                  0xA7F3D0);
    lv_obj_set_style_text_letter_space(brand, 2, 0);
    lv_obj_align(brand, LV_ALIGN_TOP_MID, 0, landscape ? 28 : 62);

    arc = lv_arc_create(shutdown_overlay_obj);
    lv_obj_set_size(arc, arc_size, arc_size);
    lv_obj_set_pos(arc, (w - arc_size) / 2, center_y - arc_size / 2);
    lv_arc_set_range(arc, 0, 100);
    lv_arc_set_value(arc, 0);
    lv_arc_set_bg_angles(arc, 0, 360);
    lv_arc_set_rotation(arc, 270);
    lv_arc_set_mode(arc, LV_ARC_MODE_NORMAL);
    lv_obj_set_style_arc_width(arc, landscape ? 6 : 8, LV_PART_MAIN);
    lv_obj_set_style_arc_width(arc, landscape ? 6 : 8, LV_PART_INDICATOR);
    lv_obj_set_style_arc_color(arc, lv_color_hex(0x1D2834), LV_PART_MAIN);
    lv_obj_set_style_arc_color(arc, lv_color_hex(0x25C281), LV_PART_INDICATOR);
    lv_obj_set_style_arc_opa(arc, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_arc_opa(arc, LV_OPA_COVER, LV_PART_INDICATOR);
    lv_obj_set_style_bg_opa(arc, LV_OPA_TRANSP, LV_PART_KNOB);
    lv_obj_set_style_border_opa(arc, LV_OPA_TRANSP, LV_PART_KNOB);
    lv_obj_set_style_pad_all(arc, 0, LV_PART_KNOB);
    lv_obj_clear_flag(arc, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(arc, LV_OBJ_FLAG_SCROLLABLE);
    shutdown_progress_arc = arc;

    circle = lv_obj_create(shutdown_overlay_obj);
    lv_obj_set_size(circle, circle_size, circle_size);
    lv_obj_set_pos(circle, (w - circle_size) / 2, center_y - circle_size / 2);
    lv_obj_set_style_radius(circle, circle_size / 2, 0);
    lv_obj_set_style_bg_color(circle, lv_color_hex(0x0F1720), 0);
    lv_obj_set_style_bg_opa(circle, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(circle, 2, 0);
    lv_obj_set_style_border_color(circle, lv_color_hex(0x25C281), 0);
    lv_obj_set_style_shadow_width(circle, 28, 0);
    lv_obj_set_style_shadow_color(circle, lv_color_hex(0x166534), 0);
    lv_obj_set_style_shadow_opa(circle, LV_OPA_40, 0);
    lv_obj_clear_flag(circle, LV_OBJ_FLAG_SCROLLABLE);

    icon = label(circle, LV_SYMBOL_POWER,
                 landscape ? &lv_font_montserrat_32 : &lv_font_montserrat_48,
                 0xD1FAE5);
    lv_obj_center(icon);

    title = label(shutdown_overlay_obj,
                  shutdown_visual_low_battery_reason ? "Low battery" :
                  "Powering off", &lv_font_montserrat_32,
                  0xF2F5F8);
    lv_obj_set_width(title, w);
    lv_obj_set_style_text_align(title, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_pos(title, 0, title_y);

    shutdown_detail_label = label(shutdown_overlay_obj,
                                  shutdown_visual_low_battery_reason ?
                                  "Battery below shutdown voltage" :
                                  "Saving display state",
                                  &lv_font_montserrat_18, 0x9AA4AF);
    lv_obj_set_width(shutdown_detail_label, w);
    lv_obj_set_style_text_align(shutdown_detail_label, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_pos(shutdown_detail_label, 0, title_y + 48);

    shutdown_hint_label = label(shutdown_overlay_obj,
                                shutdown_visual_low_battery_reason ?
                                "Powering off to protect battery" :
                                "Hold power key",
                                &lv_font_montserrat_16, 0x64748B);
    lv_obj_set_width(shutdown_hint_label, w);
    lv_obj_set_style_text_align(shutdown_hint_label, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_pos(shutdown_hint_label, 0, hint_y);

    lv_obj_move_foreground(shutdown_overlay_obj);
    start_opa_anim(shutdown_overlay_obj, LV_OPA_TRANSP, LV_OPA_COVER, 0, 220);
}

static void shutdown_visual_destroy(void)
{
    if(shutdown_overlay_obj && lv_obj_is_valid(shutdown_overlay_obj)) {
        lv_obj_delete_async(shutdown_overlay_obj);
    }
    shutdown_overlay_obj = NULL;
    shutdown_progress_arc = NULL;
    shutdown_detail_label = NULL;
    shutdown_hint_label = NULL;
}

static void shutdown_visual_begin(uint64_t press_us)
{
    int screen;
    int keyboard;

    if(shutdown_visual_active) {
        return;
    }

    screen = ui_hardware_screen_backlight_get();
    keyboard = ui_hardware_keyboard_backlight_get();
    shutdown_saved_screen_backlight = screen > 0 ? screen : 80;
    shutdown_saved_keyboard_backlight = keyboard >= 0 ? keyboard : 0;
    shutdown_visual_start_us = press_us;
    shutdown_visual_last_update_us = 0;
    shutdown_last_progress = -1;
    shutdown_last_fade_log_progress = -1;
    shutdown_visual_committed = 0;
    shutdown_visual_active = 1;
    ui_power_manager_set_shutdown_fade(1);
    shutdown_visual_create();
    touch_trace_log("SHUTDOWN_VISUAL_BEGIN screen=%d keyboard=%d rotation=%d reason=%s",
                    shutdown_saved_screen_backlight,
                    shutdown_saved_keyboard_backlight,
                    display_rotation_degrees,
                    shutdown_visual_low_battery_reason ? "low-battery" :
                    "power-key");
}

static void shutdown_visual_cancel(void)
{
    if(!shutdown_visual_active || shutdown_visual_committed) {
        return;
    }

    ui_hardware_shutdown_backlights_apply(shutdown_saved_screen_backlight,
                                          shutdown_saved_keyboard_backlight);
    shutdown_visual_destroy();
    shutdown_visual_active = 0;
    shutdown_visual_start_us = 0;
    shutdown_visual_last_update_us = 0;
    shutdown_last_progress = -1;
    shutdown_last_fade_log_progress = -1;
    shutdown_visual_committed = 0;
    shutdown_visual_poweroff_started = 0;
    shutdown_visual_commit_us = 0;
    shutdown_visual_low_battery_reason = 0;
    ui_power_manager_set_shutdown_fade(0);
    touch_trace_log("SHUTDOWN_VISUAL_CANCEL restore_screen=%d restore_keyboard=%d",
                    shutdown_saved_screen_backlight,
                    shutdown_saved_keyboard_backlight);
    request_fast_refresh();
}

static void shutdown_visual_start_poweroff(void)
{
    int rc;

    if(shutdown_visual_poweroff_started) {
        return;
    }
    shutdown_visual_poweroff_started = 1;
    request_fast_refresh();
    rc = system("(sync; poweroff -f || poweroff) "
                ">/tmp/k230_shutdown_visual.log 2>&1 &");
    touch_trace_log("SHUTDOWN_VISUAL_POWEROFF rc=%d", rc);
}

static void shutdown_visual_commit(void)
{
    if(!shutdown_visual_active || shutdown_visual_committed) {
        return;
    }

    shutdown_visual_committed = 1;
    shutdown_visual_commit_us = monotonic_us();
    if(shutdown_progress_arc && lv_obj_is_valid(shutdown_progress_arc)) {
        lv_arc_set_value(shutdown_progress_arc, 100);
    }
    if(shutdown_detail_label && lv_obj_is_valid(shutdown_detail_label)) {
        lv_label_set_text(shutdown_detail_label,
                          shutdown_visual_low_battery_reason ?
                          ui_tr("Protecting battery") :
                          ui_tr("Dimming backlights"));
    }
    if(shutdown_hint_label && lv_obj_is_valid(shutdown_hint_label)) {
        lv_label_set_text(shutdown_hint_label,
                          shutdown_visual_low_battery_reason ?
                          ui_tr("Powering off") :
                          ui_tr("Power off committed"));
    }
    request_fast_refresh();
    touch_trace_log("SHUTDOWN_VISUAL_COMMIT fade_us=%u",
                    POWER_SHUTDOWN_FADE_US);
}

static void shutdown_visual_update(uint64_t now)
{
    uint64_t elapsed;
    uint64_t fade_elapsed = 0;
    uint64_t fade_start_us = POWER_SHUTDOWN_PREVIEW_DELAY_US +
                             POWER_SHUTDOWN_PROGRESS_US;
    int progress;
    int fade_progress = 0;
    int screen_value;
    int keyboard_value;

    if(!shutdown_visual_active) {
        return;
    }
    if(shutdown_visual_last_update_us &&
       now - shutdown_visual_last_update_us < POWER_SHUTDOWN_UPDATE_US) {
        return;
    }
    shutdown_visual_last_update_us = now;

    elapsed = now > shutdown_visual_start_us ?
              now - shutdown_visual_start_us : 0;

    progress = shutdown_visual_progress_at(now);

    if(shutdown_visual_committed) {
        fade_elapsed = shutdown_visual_commit_us && now > shutdown_visual_commit_us ?
                       now - shutdown_visual_commit_us : 0;
        fade_progress = (int)(fade_elapsed * 100ULL / POWER_SHUTDOWN_FADE_US);
        if(fade_progress > 100) {
            fade_progress = 100;
        }
        screen_value = shutdown_lerp_int(shutdown_saved_screen_backlight, 0,
                                         fade_progress);
        keyboard_value = shutdown_lerp_int(shutdown_saved_keyboard_backlight, 0,
                                           fade_progress);
        ui_hardware_shutdown_backlights_step_apply(screen_value,
                                                   keyboard_value);
        if(shutdown_last_fade_log_progress < 0 ||
           fade_progress >= 100 ||
           fade_progress - shutdown_last_fade_log_progress >= 10) {
            shutdown_last_fade_log_progress = fade_progress;
            touch_trace_log("SHUTDOWN_VISUAL_FADE progress=%d screen=%d keyboard=%d",
                            fade_progress, screen_value, keyboard_value);
        }
        if(shutdown_progress_arc && lv_obj_is_valid(shutdown_progress_arc)) {
            lv_arc_set_value(shutdown_progress_arc, 100);
        }
        if(shutdown_detail_label && lv_obj_is_valid(shutdown_detail_label)) {
            lv_label_set_text(shutdown_detail_label,
                              shutdown_visual_low_battery_reason ?
                              (fade_progress >= 100 ? ui_tr("Shutting down") :
                               ui_tr("Protecting battery")) :
                              (fade_progress >= 100 ? ui_tr("Shutting down") :
                               ui_tr("Dimming backlights")));
        }
        if(shutdown_hint_label && lv_obj_is_valid(shutdown_hint_label)) {
            lv_label_set_text(shutdown_hint_label,
                              shutdown_visual_low_battery_reason ?
                              ui_tr("Powering off") :
                              (fade_progress >= 100 ? ui_tr("Powering off") :
                               ui_tr("Release is ignored")));
        }
        request_fast_refresh();
        if(fade_progress >= 100) {
            shutdown_visual_start_poweroff();
        }
        return;
    }
    (void)fade_start_us;

    if(progress != shutdown_last_progress) {
        shutdown_last_progress = progress;
        if(shutdown_progress_arc && lv_obj_is_valid(shutdown_progress_arc)) {
            lv_arc_set_value(shutdown_progress_arc, progress);
        }
        if(shutdown_detail_label && lv_obj_is_valid(shutdown_detail_label)) {
            lv_label_set_text(shutdown_detail_label,
                              shutdown_visual_low_battery_reason ?
                              (progress >= 100 ? ui_tr("Shutting down") :
                               ui_tr("Battery below shutdown voltage")) :
                              (progress >= 100 ? ui_tr("Shutting down") :
                               ui_tr("Keep holding power key")));
        }
        if(shutdown_hint_label && lv_obj_is_valid(shutdown_hint_label) &&
           progress >= 88) {
            lv_label_set_text(shutdown_hint_label,
                              shutdown_visual_low_battery_reason ?
                              ui_tr("Powering off to protect battery") :
                              (progress >= 100 ? ui_tr("Dimming backlights") :
                               ui_tr("Almost there")));
        }
        request_fast_refresh();
    } else if(fade_progress > 0) {
        request_fast_refresh();
    }

    if(progress >= 100) {
        shutdown_visual_commit();
    }
}

static void low_battery_shutdown_visual_poll(void)
{
    uint64_t now = monotonic_us();
    int voltage_mv = 0;
    int threshold_mv = 0;
    int soc_pct = -1;

    if(shutdown_visual_active) {
        return;
    }
    if(ui_hardware_consume_low_battery_shutdown(&voltage_mv, &threshold_mv,
                                                &soc_pct)) {
        shutdown_visual_low_battery_reason = 1;
        shutdown_visual_begin(now - POWER_SHUTDOWN_PREVIEW_DELAY_US);
        touch_trace_log("LOW_BATTERY_SHUTDOWN_DIRECT voltage=%d threshold=%d soc=%d",
                        voltage_mv, threshold_mv, soc_pct);
    }
}

static void power_key_shutdown_visual_poll(void)
{
    uint64_t now = monotonic_us();
    uint64_t press_us;
    int pressed;
    unsigned int generation;

    pthread_mutex_lock(&power_key_lock);
    pressed = power_key_pressed;
    press_us = power_key_press_us;
    generation = power_key_generation;
    pthread_mutex_unlock(&power_key_lock);
    (void)generation;

    if(pressed && press_us &&
       now - press_us >= POWER_SHUTDOWN_PREVIEW_DELAY_US) {
        shutdown_visual_low_battery_reason = 0;
        shutdown_visual_begin(press_us);
    }

    if(!pressed && shutdown_visual_active && !shutdown_visual_low_battery_reason) {
        if(shutdown_visual_committed ||
           shutdown_visual_progress_at(now) >= 100) {
            shutdown_visual_commit();
        } else {
            shutdown_visual_cancel();
            return;
        }
    }

    shutdown_visual_update(now);
}

static void update_time_labels(lv_timer_t *timer)
{
    time_t now = time(NULL);
    struct tm tm_now;
    char time_buf[16];
    char date_buf[64];
    static const char *const en_weekdays[] = {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"};
    static const char *const zh_weekdays[] = {"星期日", "星期一", "星期二", "星期三", "星期四", "星期五", "星期六"};
    static const char *const ja_weekdays[] = {"日曜日", "月曜日", "火曜日", "水曜日", "木曜日", "金曜日", "土曜日"};

    (void)timer;

    localtime_r(&now, &tm_now);
    strftime(time_buf, sizeof(time_buf), "%H:%M", &tm_now);
    if(ui_i18n_is_chinese()) {
        snprintf(date_buf, sizeof(date_buf), "%d月%d日 · %s",
                 tm_now.tm_mon + 1, tm_now.tm_mday,
                 zh_weekdays[tm_now.tm_wday]);
    } else if(ui_i18n_is_japanese()) {
        snprintf(date_buf, sizeof(date_buf), "%d月%d日 · %s",
                 tm_now.tm_mon + 1, tm_now.tm_mday,
                 ja_weekdays[tm_now.tm_wday]);
    } else {
        snprintf(date_buf, sizeof(date_buf), "%s, %s %d",
                 en_weekdays[tm_now.tm_wday],
                 (const char *[]) {"Jan", "Feb", "Mar", "Apr", "May", "Jun",
                                   "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"}[tm_now.tm_mon],
                 tm_now.tm_mday);
    }

    if(time_label) {
        lv_label_set_text(time_label, time_buf);
    }
    if(home_time_label) {
        lv_label_set_text(home_time_label, time_buf);
    }
    if(date_label) {
        lv_label_set_text(date_label, date_buf);
    }
    if(screen_lock_clock_label) {
        lv_label_set_text(screen_lock_clock_label, time_buf);
    }
    if(screen_lock_date_label) {
        lv_label_set_text(screen_lock_date_label, date_buf);
    }
}

static void apply_touch_transform(void)
{
    lv_timer_t *read_timer;
    bool swap_axes = false;
    int32_t calib_x1 = 0;
    int32_t calib_y1 = 0;
    int32_t calib_x2 = TOUCH_MAX_X;
    int32_t calib_y2 = TOUCH_MAX_Y;

    ui_multitouch_set_transform(TOUCH_MAX_X, TOUCH_MAX_Y,
                                display_logical_width(),
                                display_logical_height(),
                                display_rotation_degrees);

    if(!evdev_indev) {
        return;
    }

    if(display_rotation_degrees == 90) {
        swap_axes = true;
        calib_x1 = 0;
        calib_y1 = TOUCH_MAX_X;
        calib_x2 = TOUCH_MAX_Y;
        calib_y2 = 0;
    } else if(display_rotation_degrees == 180) {
        calib_x1 = TOUCH_MAX_X;
        calib_y1 = TOUCH_MAX_Y;
        calib_x2 = 0;
        calib_y2 = 0;
    } else if(display_rotation_degrees == 270) {
        swap_axes = true;
        calib_x1 = TOUCH_MAX_Y;
        calib_y1 = 0;
        calib_x2 = 0;
        calib_y2 = TOUCH_MAX_X;
    }

    lv_evdev_set_swap_axes(evdev_indev, swap_axes);
    lv_evdev_set_calibration(evdev_indev, calib_x1, calib_y1, calib_x2,
                             calib_y2);
    lv_indev_set_scroll_limit(evdev_indev, 4);
    lv_indev_set_scroll_throw(evdev_indev, 0);
    lv_indev_set_long_press_time(evdev_indev, 250);
    lv_indev_set_long_press_repeat_time(evdev_indev, 90);

    read_timer = lv_indev_get_read_timer(evdev_indev);
    if(read_timer) {
        lv_timer_set_period(read_timer, 5);
    }

    touch_trace_log("TOUCH_TRANSFORM rotation=%d logical=%dx%d swap=%d "
                    "calib=(%ld,%ld,%ld,%ld)",
                    display_rotation_degrees, display_logical_width(),
                    display_logical_height(), swap_axes ? 1 : 0,
                    (long)calib_x1, (long)calib_y1, (long)calib_x2,
                    (long)calib_y2);
}

static void apply_display_timing(lv_display_t *disp)
{
    lv_timer_t *refr_timer;

    if(!disp) {
        return;
    }

    refr_timer = lv_display_get_refr_timer(disp);
    if(refr_timer) {
        lv_timer_set_period(refr_timer, DISPLAY_REFR_PERIOD_MS);
        touch_trace_log("DISPLAY_REFR period=%ums", DISPLAY_REFR_PERIOD_MS);
    }
}

static void apply_display_orientation(lv_display_t *disp)
{
    int drm_rotation;

    if(!disp) {
        return;
    }

    drm_rotation = display_drm_rotation_from_orientation();
    lv_display_set_rotation(disp, LV_DISPLAY_ROTATION_0);
    touch_trace_log("DISPLAY_ORIENTATION value=%s drm_rotation=%d "
                    "lvgl_rotation=0 logical=%ldx%ld",
                    display_orientation_value, drm_rotation,
                    (long)lv_display_get_horizontal_resolution(disp),
                    (long)lv_display_get_vertical_resolution(disp));
    if(app_screen) {
        style_fullscreen_root(app_screen);
        apply_ui_stage_transform();
    }
    screen_lock_update_geometry();
    if(evdev_indev) {
        apply_touch_transform();
    }
}

static void request_fast_refresh(void)
{
    lv_timer_t *refr_timer = lv_display_get_refr_timer(NULL);

    if(refr_timer) {
        lv_timer_ready(refr_timer);
    }
}

void app_request_fast_refresh(void)
{
    if(ui_main_thread_valid && pthread_equal(pthread_self(), ui_main_thread)) {
        request_fast_refresh();
        return;
    }
    fast_refresh_pending = 1;
}

static void power_manager_refresh_cb(void *user_data)
{
    (void)user_data;
    app_request_fast_refresh();
}

static void power_manager_trace_cb(const char *message, void *user_data)
{
    (void)user_data;
    touch_trace_log("POWER_MANAGER %s", message ? message : "");
}

static void hardware_screen_toggle_cb(void *user_data)
{
    (void)user_data;
    ui_power_manager_toggle_screen_from_key();
}

void app_refresh_current_page(void)
{
    render_page(current_page, LV_SCREEN_LOAD_ANIM_NONE, 0);
}

int app_current_page_is(page_id_t page)
{
    return current_page == page;
}

static int display_logical_width(void)
{
    return main_display ? (int)lv_display_get_horizontal_resolution(main_display) :
           SCREEN_W;
}

static int display_logical_height(void)
{
    return main_display ? (int)lv_display_get_vertical_resolution(main_display) :
           SCREEN_H;
}

int app_display_logical_width(void)
{
    return display_logical_width();
}

int app_display_logical_height(void)
{
    return display_logical_height();
}

int ui_status_bar_height(void)
{
    return STATUS_BAR_H;
}

lv_obj_t *ui_status_bar_obj(void)
{
    return status_bar_obj;
}

static void style_fullscreen_root(lv_obj_t *obj)
{
    lv_obj_set_pos(obj, 0, 0);
    lv_obj_set_size(obj, display_logical_width(), display_logical_height());
    lv_obj_set_style_bg_color(obj, lv_color_hex(0x0B0D10), 0);
    lv_obj_set_style_bg_opa(obj, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(obj, 0, 0);
    lv_obj_set_style_pad_all(obj, 0, 0);
    lv_obj_clear_flag(obj, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(obj, LV_OBJ_FLAG_OVERFLOW_VISIBLE);
}

static void screen_lock_update_geometry(void)
{
    int width, height;
    int clock_box_h;
    int clock_y;
    int clock_font_size;

    if(!screen_lock_overlay || !lv_obj_is_valid(screen_lock_overlay)) return;
    width = display_logical_width();
    height = display_logical_height();
    lv_obj_set_pos(screen_lock_overlay, 0, 0);
    lv_obj_set_size(screen_lock_overlay, width, height);

    /* Keep a bounded clock region at 70% of the active viewport. The
     * orientation-specific faces are generated at their final raster size,
     * so this layout never scales the old 48px glyph. */
    clock_box_h = (height * 70) / 100;
    if(clock_box_h < 240) clock_box_h = 240;
    clock_y = (height - clock_box_h) / 2;
    clock_font_size = display_orientation_is_landscape() ? 240 : 180;
    if(screen_lock_clock_label) {
        lv_obj_set_size(screen_lock_clock_label, width - 24, clock_box_h);
        lv_obj_set_pos(screen_lock_clock_label, 12, clock_y);
        lv_obj_set_style_text_align(screen_lock_clock_label,
                                    LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_set_style_text_font(screen_lock_clock_label,
                                   clock_font_size == 240 ?
                                   &lv_font_lock_clock_240 :
                                   &lv_font_lock_clock_180, 0);
    }
    if(screen_lock_date_label) {
        lv_obj_set_width(screen_lock_date_label, width - 48);
        lv_obj_set_pos(screen_lock_date_label, 24, clock_y + clock_box_h - 40);
        lv_obj_set_style_text_align(screen_lock_date_label,
                                    LV_TEXT_ALIGN_CENTER, 0);
    }
    if(screen_lock_hint_label) {
        lv_obj_set_width(screen_lock_hint_label, width - 48);
        lv_obj_set_pos(screen_lock_hint_label, 24, height - 72);
        lv_obj_set_style_text_align(screen_lock_hint_label,
                                    LV_TEXT_ALIGN_CENTER, 0);
    }
}

static void screen_lock_wake_event_cb(lv_event_t *event)
{
    (void)event;
    ui_power_manager_note_activity();
    screen_lock_set_visible(0);
    request_fast_refresh();
}

static void screen_lock_create(void)
{
    if(screen_lock_overlay || !lv_layer_top()) return;
    screen_lock_overlay = lv_obj_create(lv_layer_top());
    lv_obj_remove_style_all(screen_lock_overlay);
    lv_obj_set_style_bg_color(screen_lock_overlay, lv_color_hex(0x05070A), 0);
    lv_obj_set_style_bg_opa(screen_lock_overlay, LV_OPA_COVER, 0);
    lv_obj_add_flag(screen_lock_overlay, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_event_cb(screen_lock_overlay, screen_lock_wake_event_cb,
                        LV_EVENT_CLICKED, NULL);

    screen_lock_clock_label = label(screen_lock_overlay, "--:--",
                                    display_orientation_is_landscape() ?
                                    &lv_font_lock_clock_240 :
                                    &lv_font_lock_clock_180, 0xF2F5F8);
    screen_lock_date_label = label(screen_lock_overlay, "",
                                   &lv_font_montserrat_20, 0x9AA4AF);
    screen_lock_hint_label = label(screen_lock_overlay,
                                   ui_tr("Press the power key to wake"),
                                   &lv_font_montserrat_16, 0x8B98A8);
    screen_lock_update_geometry();
}

static void screen_lock_set_visible(int visible)
{
    if(!screen_lock_overlay || !lv_obj_is_valid(screen_lock_overlay)) return;
    screen_lock_update_geometry();
    if(visible) {
        lv_obj_clear_flag(screen_lock_overlay, LV_OBJ_FLAG_HIDDEN);
        lv_obj_move_foreground(screen_lock_overlay);
    } else {
        lv_obj_add_flag(screen_lock_overlay, LV_OBJ_FLAG_HIDDEN);
    }
}

static void apply_ui_stage_transform(void)
{
    if(!ui_stage_obj) {
        return;
    }

    lv_obj_set_size(ui_stage_obj, display_logical_width(),
                    display_logical_height());
    lv_obj_set_style_bg_opa(ui_stage_obj, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(ui_stage_obj, 0, 0);
    lv_obj_set_style_pad_all(ui_stage_obj, 0, 0);
    lv_obj_clear_flag(ui_stage_obj, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(ui_stage_obj, LV_OBJ_FLAG_OVERFLOW_VISIBLE);
    lv_obj_set_style_transform_pivot_x(ui_stage_obj, 0, 0);
    lv_obj_set_style_transform_pivot_y(ui_stage_obj, 0, 0);

    lv_obj_set_pos(ui_stage_obj, 0, 0);
    lv_obj_set_style_translate_x(ui_stage_obj, 0, 0);
    lv_obj_set_style_translate_y(ui_stage_obj, 0, 0);
    lv_obj_set_style_transform_rotation(ui_stage_obj, 0, 0);
    lv_obj_set_style_transform_width(ui_stage_obj, 0, 0);
    lv_obj_set_style_transform_height(ui_stage_obj, 0, 0);
    touch_trace_log("UI_STAGE rotation=%d pos=0x0 size=%dx%d transform=0 "
                    "logical=%dx%d",
                    display_rotation_degrees, display_logical_width(),
                    display_logical_height(), display_logical_width(),
                    display_logical_height());
}

static lv_obj_t *ensure_ui_stage(void)
{
    if(!ui_stage_obj) {
        ui_stage_obj = lv_obj_create(app_screen);
        lv_obj_move_background(ui_stage_obj);
        ui_iphone_glass_wallpaper(ui_stage_obj);
        ui_retro_theme_wallpaper(ui_stage_obj);
    }
    apply_ui_stage_transform();
    return ui_stage_obj;
}

static lv_obj_t *create_page_root(int x)
{
    lv_obj_t *root = lv_obj_create(ensure_ui_stage());

    ui_theme_set_opacity_role(root, "page");
    lv_obj_set_pos(root, 0, 0);
    lv_obj_set_size(root, display_logical_width(), display_logical_height());
    lv_obj_set_style_bg_opa(root, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(root, 0, 0);
    lv_obj_set_style_pad_all(root, 0, 0);
    lv_obj_clear_flag(root, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(root, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(root, edge_back_event_cb, LV_EVENT_PRESSED, NULL);
    lv_obj_add_event_cb(root, edge_back_event_cb, LV_EVENT_PRESSING, NULL);
    lv_obj_add_event_cb(root, edge_back_event_cb, LV_EVENT_RELEASED, NULL);
    lv_obj_add_event_cb(root, edge_back_event_cb, LV_EVENT_PRESS_LOST, NULL);
    lv_obj_set_x(root, x);
    return root;
}

static void page_slide_completed_cb(lv_anim_t *anim)
{
    lv_obj_t *old_page = (lv_obj_t *)lv_anim_get_user_data(anim);

    if(old_page) {
        lv_obj_delete_async(old_page);
    }
    transition_old_page = NULL;
    page_transition_active = 0;
    if(app_screen) {
        lv_obj_invalidate(app_screen);
    }

    if(current_page == PAGE_MOTION) {
        motion_reset_stats(monotonic_us());
    }

    touch_trace_log("PAGE_CONTAINER_ANIM_END page=%s", page_name(current_page));
    request_fast_refresh();
}

static void page_slide_set_x_cb(void *obj, int32_t value)
{
    lv_obj_set_x((lv_obj_t *)obj, value);

    if(app_screen) {
        lv_obj_invalidate(app_screen);
    }
}

static void page_slide_set_y_cb(void *obj, int32_t value)
{
    lv_obj_set_y((lv_obj_t *)obj, value);

    if(app_screen) {
        lv_obj_invalidate(app_screen);
    }
}

static int page_transition_root_offset(int32_t *from_x, int32_t *from_y)
{
    if(!from_x || !from_y) {
        return 0;
    }

    *from_x = 0;
    *from_y = 0;
    if(strcmp(page_transition_effect, "slide_left") == 0) {
        *from_x = display_logical_width();
    } else if(strcmp(page_transition_effect, "slide_right") == 0) {
        *from_x = -display_logical_width();
    } else if(strcmp(page_transition_effect, "slide_up") == 0) {
        *from_y = display_logical_height();
    } else if(strcmp(page_transition_effect, "cover") == 0) {
        *from_y = display_logical_height() / 2;
    } else {
        return 0;
    }
    return 1;
}

static void start_page_move_anim(lv_obj_t *new_page, lv_obj_t *old_page,
                                 int32_t from_x, int32_t from_y,
                                 uint32_t duration)
{
    lv_anim_t anim;
    lv_anim_exec_xcb_t exec_cb;

    transition_old_page = old_page;
    page_transition_active = 1;

    exec_cb = from_y != 0 ? page_slide_set_y_cb : page_slide_set_x_cb;
    lv_anim_init(&anim);
    lv_anim_set_var(&anim, new_page);
    lv_anim_set_exec_cb(&anim, exec_cb);
    lv_anim_set_values(&anim, from_y != 0 ? from_y : from_x, 0);
    lv_anim_set_duration(&anim, duration);
    lv_anim_set_path_cb(&anim, lv_anim_path_ease_out);
    lv_anim_set_user_data(&anim, old_page);
    lv_anim_set_completed_cb(&anim, page_slide_completed_cb);
    touch_trace_log("PAGE_CONTAINER_ANIM_FULL_INVALIDATE on");
    if(strcmp(page_transition_effect, "cover") == 0) {
        lv_obj_set_style_opa(new_page, LV_OPA_TRANSP, 0);
        start_opa_anim(new_page, LV_OPA_TRANSP, LV_OPA_COVER, 0, duration);
    }
    lv_anim_start(&anim);
}

static int nav_transition_busy(page_id_t target)
{
    if(page_transition_active || lv_display_get_screen_loading(NULL)) {
        touch_trace_log("NAV_BUSY target=%s current=%s", page_name(target),
                        page_name(current_page));
        return 1;
    }

    return 0;
}

static void home_restore_scroll_async(void *user_data)
{
    (void)user_data;
    if(home_saved_scroll_valid && home_apps_scroll &&
       lv_obj_is_valid(home_apps_scroll)) {
        lv_obj_scroll_to_y(home_apps_scroll, home_saved_scroll_y, LV_ANIM_OFF);
        home_saved_scroll_valid = 0;
    }
    home_restore_scroll_on_create = 0;
    request_fast_refresh();
}

static void home_capture_scroll(void)
{
    if(home_apps_scroll && lv_obj_is_valid(home_apps_scroll)) {
        home_saved_scroll_y = lv_obj_get_scroll_y(home_apps_scroll);
        home_saved_scroll_valid = 1;
    }
}

static void home_clear_saved_scroll(void)
{
    home_saved_scroll_y = 0;
    home_saved_scroll_valid = 0;
    home_restore_scroll_on_create = 0;
}

static void home_prepare_open(int restore_saved_scroll)
{
    if(restore_saved_scroll && home_saved_scroll_valid) {
        home_restore_scroll_on_create = 1;
        return;
    }
    home_clear_saved_scroll();
}

static void home_apply_scroll_restore(lv_obj_t *apps)
{
    home_apps_scroll = apps;
    if(apps) {
        lv_obj_set_scrollbar_mode(apps, LV_SCROLLBAR_MODE_OFF);
    }
    if(home_restore_scroll_on_create && home_saved_scroll_valid) {
        lv_async_call(home_restore_scroll_async, NULL);
        return;
    }
    home_restore_scroll_on_create = 0;
    if(apps) {
        lv_obj_scroll_to_y(apps, 0, LV_ANIM_OFF);
    }
}

static page_id_t nav_fallback_parent(page_id_t page)
{
    switch(page) {
    case PAGE_WIFI:
    case PAGE_NETWORK_PROXY:
    case PAGE_FILE_MANAGER:
    case PAGE_ETHERNET:
    case PAGE_BLE:
    case PAGE_CELLULAR:
    case PAGE_NRF9151_MTP_UPGRADE:
    case PAGE_USB_MODEM:
    case PAGE_DISPLAY:
    case PAGE_LANGUAGE:
    case PAGE_TIME:
    case PAGE_KEYBOARD_SETTINGS:
    case PAGE_WEATHER:
        return PAGE_SETTINGS;
    case PAGE_KEYBOARD_HOTKEYS:
        return PAGE_KEYBOARD_SETTINGS;
    case PAGE_KEYBOARD_HOTKEY_ACTION:
        return PAGE_KEYBOARD_HOTKEYS;
    case PAGE_AUDIO_SETTINGS:
    case PAGE_AUDIO_OUTPUT:
    case PAGE_NOTIFICATION_SETTINGS:
    case PAGE_HAPTIC:
    case PAGE_FAN:
    case PAGE_SENSORS:
    case PAGE_BQ25896:
    case PAGE_BATTERY:
    case PAGE_APP_STARTUP:
    case PAGE_SYSTEM:
    case PAGE_STORAGE_EXPAND:
    case PAGE_BACKUP:
    case PAGE_ABOUT:
        return PAGE_SETTINGS;
    default:
        return PAGE_HOME;
    }
}

static int page_is_settings_subpage(page_id_t page)
{
    return nav_fallback_parent(page) == PAGE_SETTINGS;
}

static void transition_to_page(page_id_t page, lv_screen_load_anim_t anim_type)
{
    if(page == current_page) {
        return;
    }

    render_page(page, anim_type, PAGE_TRANSITION_ANIM_MS);
}


static void nav_to(page_id_t page)
{
    if(page == current_page) {
        return;
    }
    if(current_page == PAGE_NRF9151_MTP_UPGRADE &&
       ui_nrf9151_mtp_upgrade_is_running()) {
        touch_trace_log("NAV_LOCKED page=%s target=%s", page_name(current_page),
                        page_name(page));
        return;
    }
    if(nav_transition_busy(page)) {
        return;
    }

    if(current_page == PAGE_SETTINGS) {
        ui_settings_capture_scroll();
    }
    if(current_page == PAGE_HOME) {
        home_capture_scroll();
    }
    if(page == PAGE_GALLERY) {
        camera_gallery_view_open = 0;
    }
    if(page == PAGE_SETTINGS) {
        ui_settings_prepare_open(0);
    }
    if(page == PAGE_HOME) {
        home_prepare_open(1);
    }
    if(current_page == PAGE_SETTINGS && page_is_settings_subpage(page)) {
        settings_subpage_context = 1;
    } else if(page == PAGE_SETTINGS || page == PAGE_HOME) {
        settings_subpage_context = 0;
    }

    if(page_stack_len < (int)(sizeof(page_stack) / sizeof(page_stack[0]))) {
        page_stack[page_stack_len++] = current_page;
    }

    transition_to_page(page, LV_SCREEN_LOAD_ANIM_OVER_LEFT);
}

static int camera_gallery_handle_back(void)
{
    if(current_page != PAGE_GALLERY || !camera_gallery_view_open) {
        return 0;
    }

    camera_gallery_view_open = 0;
    touch_trace_log("GALLERY_BACK_TO_GRID selected=%d count=%d",
                    camera_gallery_selected, camera_gallery_count);
    render_page(PAGE_GALLERY, LV_SCREEN_LOAD_ANIM_NONE, 0);
    return 1;
}

static void nav_back(void)
{
    if(ui_status_shade_handle_back()) {
        return;
    }
    if(current_page == PAGE_NRF52840_DFU && ui_nrf52840_dfu_is_running()) {
        return;
    }
    if(current_page == PAGE_NRF9151_MTP_UPGRADE &&
       ui_nrf9151_mtp_upgrade_is_running()) {
        return;
    }
    if(ui_input_handle_back()) {
        return;
    }
    if(ui_xiaozhi_handle_back()) {
        return;
    }
    if(current_page == PAGE_MUSIC && ui_music_handle_back()) {
        return;
    }
    if(current_page == PAGE_ONLINE_MUSIC && ui_online_music_handle_back()) return;
    if(current_page == PAGE_HOME_ASSISTANT && ui_home_assistant_handle_back()) {
        return;
    }
    if(current_page == PAGE_PICOCLAW && ui_picoclaw_handle_back()) {
        return;
    }
    if(camera_gallery_handle_back()) {
        return;
    }
    if(current_page == PAGE_NES && ui_nes_handle_back()) {
        return;
    }
    if(current_page == PAGE_GAMEBOY && ui_gameboy_handle_back()) {
        return;
    }
    if(current_page == PAGE_VIDEO && ui_video_player_handle_back()) {
        return;
    }
    if(current_page == PAGE_MESHTASTIC && ui_meshtastic_handle_back()) {
        return;
    }
    if(current_page == PAGE_LORAWAN && ui_lorawan_handle_back()) {
        return;
    }

    if(page_is_settings_subpage(current_page) && settings_subpage_context &&
       (page_stack_len <= 0 ||
        page_stack[page_stack_len - 1] != PAGE_SETTINGS)) {
        if(nav_transition_busy(PAGE_SETTINGS)) {
            return;
        }
        ui_settings_prepare_open(1);
        settings_subpage_context = 0;
        transition_to_page(PAGE_SETTINGS, LV_SCREEN_LOAD_ANIM_OVER_RIGHT);
        return;
    }

    if(page_stack_len > 0) {
        page_id_t target = page_stack[page_stack_len - 1];

        if(nav_transition_busy(target)) {
            return;
        }

        if(current_page == PAGE_SETTINGS) {
            ui_settings_capture_scroll();
        }
        if(current_page == PAGE_HOME) {
            home_capture_scroll();
        }
        if(target == PAGE_SETTINGS) {
            ui_settings_prepare_open(1);
            settings_subpage_context = 0;
        } else {
            ui_settings_clear_saved_scroll();
        }
        if(target == PAGE_HOME) {
            home_prepare_open(1);
        }

        page_stack_len--;
        transition_to_page(target, LV_SCREEN_LOAD_ANIM_OVER_RIGHT);
    } else if(current_page != PAGE_HOME) {
        page_id_t fallback = nav_fallback_parent(current_page);

        if(nav_transition_busy(fallback)) {
            return;
        }
        if(current_page == PAGE_SETTINGS) {
            ui_settings_clear_saved_scroll();
        }
        if(fallback == PAGE_SETTINGS) {
            ui_settings_prepare_open(1);
            settings_subpage_context = 0;
        } else if(fallback == PAGE_HOME) {
            home_prepare_open(1);
        }
        transition_to_page(fallback, LV_SCREEN_LOAD_ANIM_OVER_RIGHT);
    }
}

static void edge_back_load_pref(void)
{
    if(edge_back_pref_loaded) {
        return;
    }
    edge_back_enabled = 1;
    edge_back_pref_loaded = 1;
}

int app_edge_back_enabled(void)
{
    edge_back_load_pref();
    return edge_back_enabled;
}

void app_set_edge_back_enabled(int enabled)
{
    (void)enabled;
    edge_back_enabled = 1;
    edge_back_pref_loaded = 1;
    edge_back_log("SET ignored always_on=1");
}

void app_edge_back_cancel_gesture(uint32_t suppress_ms)
{
    uint64_t now = ui_monotonic_us();
    uint64_t suppress_us = suppress_ms ? (uint64_t)suppress_ms * 1000ULL :
                           250000ULL;

    pthread_mutex_lock(&edge_back_raw_state_lock);
    edge_back_raw_pending = 0;
    edge_back_raw_hint_active = 0;
    edge_back_raw_hint_generation++;
    pthread_mutex_unlock(&edge_back_raw_state_lock);

    edge_back_tracking = 0;
    edge_back_direction = 0;
    edge_back_raw_tracking = 0;
    edge_back_raw_direction = 0;
    edge_back_lvgl_suppress_until_us = now + suppress_us;
    edge_back_hint_hide();
    edge_back_log("CANCEL_GESTURE page=%s suppress_ms=%lu",
                  page_name(current_page), (unsigned long)suppress_ms);
}

static int edge_back_clamp(int value, int min_value, int max_value)
{
    if(value < min_value) {
        return min_value;
    }
    if(value > max_value) {
        return max_value;
    }
    return value;
}

static void edge_back_hint_fade_done(lv_anim_t *anim)
{
    lv_obj_t *obj = anim ? (lv_obj_t *)anim->var : NULL;

    if(obj && lv_obj_is_valid(obj)) {
        if(obj == edge_back_hint_obj) {
            edge_back_hint_obj = NULL;
            edge_back_hint_label = NULL;
            edge_back_hint_opa = 0;
        }
        lv_obj_delete_async(obj);
    }
}

static void edge_back_hint_ensure(void)
{
    if(edge_back_hint_obj && lv_obj_is_valid(edge_back_hint_obj)) {
        return;
    }

    edge_back_hint_obj = lv_obj_create(lv_layer_top());
    lv_obj_set_size(edge_back_hint_obj, 44, 86);
    lv_obj_set_style_radius(edge_back_hint_obj, 24, 0);
    lv_obj_set_style_bg_color(edge_back_hint_obj, lv_color_hex(0x202A36), 0);
    lv_obj_set_style_bg_opa(edge_back_hint_obj, LV_OPA_80, 0);
    lv_obj_set_style_border_width(edge_back_hint_obj, 0, 0);
    lv_obj_set_style_shadow_width(edge_back_hint_obj, 12, 0);
    lv_obj_set_style_shadow_opa(edge_back_hint_obj, LV_OPA_20, 0);
    lv_obj_set_style_shadow_color(edge_back_hint_obj, lv_color_hex(0x3DA5FF), 0);
    lv_obj_clear_flag(edge_back_hint_obj, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_clear_flag(edge_back_hint_obj, LV_OBJ_FLAG_CLICKABLE);

    edge_back_hint_label = label(edge_back_hint_obj, LV_SYMBOL_LEFT,
                                 &lv_font_montserrat_28, 0xDCEBFF);
    lv_obj_center(edge_back_hint_label);
}

static void edge_back_hint_update(int direction, int y, int distance)
{
    int progress;
    int pill_w;
    int pill_h;
    int x;
    int max_y;
    int width = display_logical_width();
    int height = display_logical_height();

    if(direction == 0) {
        return;
    }

    edge_back_hint_ensure();
    if(!edge_back_hint_obj || !lv_obj_is_valid(edge_back_hint_obj)) {
        return;
    }

    progress = edge_back_clamp(distance * 100 / EDGE_BACK_TRIGGER_PX, 0, 100);
    pill_w = 42 + progress * 18 / 100;
    pill_h = 76 + progress * 18 / 100;
    max_y = height - pill_h - 10;
    y = edge_back_clamp(y - pill_h / 2, 10, max_y > 10 ? max_y : 10);
    if(direction > 0) {
        x = -10 + progress * 12 / 100;
        lv_label_set_text(edge_back_hint_label, LV_SYMBOL_LEFT);
    } else {
        x = width - pill_w + 10 - progress * 12 / 100;
        lv_label_set_text(edge_back_hint_label, LV_SYMBOL_RIGHT);
    }

    edge_back_hint_opa = 112 + progress * 112 / 100;
    lv_anim_delete(edge_back_hint_obj, set_opa_anim_cb);
    lv_obj_set_size(edge_back_hint_obj, pill_w, pill_h);
    lv_obj_set_pos(edge_back_hint_obj, x, y);
    lv_obj_set_style_opa(edge_back_hint_obj, (lv_opa_t)edge_back_hint_opa, 0);
    lv_obj_center(edge_back_hint_label);
}

static void edge_back_hint_hide(void)
{
    lv_anim_t anim;

    if(!edge_back_hint_obj || !lv_obj_is_valid(edge_back_hint_obj) ||
       edge_back_hint_opa <= 0) {
        return;
    }

    lv_anim_delete(edge_back_hint_obj, set_opa_anim_cb);
    lv_anim_init(&anim);
    lv_anim_set_var(&anim, edge_back_hint_obj);
    lv_anim_set_exec_cb(&anim, set_opa_anim_cb);
    lv_anim_set_values(&anim, edge_back_hint_opa, 0);
    lv_anim_set_duration(&anim, 120);
    lv_anim_set_path_cb(&anim, lv_anim_path_ease_out);
    lv_anim_set_completed_cb(&anim, edge_back_hint_fade_done);
    lv_anim_start(&anim);
    edge_back_hint_opa = 0;
}

static void edge_back_event_cb(lv_event_t *event)
{
    lv_event_code_t code = lv_event_get_code(event);
    lv_point_t point;
    uint64_t now;
    int dx;
    int dy;

    edge_back_load_pref();
    now = ui_monotonic_us();
    if(ui_power_manager_locked() &&
       (code == LV_EVENT_PRESSED || code == LV_EVENT_PRESSING ||
        code == LV_EVENT_RELEASED || code == LV_EVENT_PRESS_LOST)) {
        ui_power_manager_note_activity();
        edge_back_tracking = 0;
        edge_back_direction = 0;
        edge_back_hint_hide();
        screen_lock_set_visible(0);
        request_fast_refresh();
        return;
    }
    if(edge_back_lvgl_suppress_until_us &&
       now < edge_back_lvgl_suppress_until_us) {
        if(code == LV_EVENT_RELEASED || code == LV_EVENT_PRESS_LOST ||
           code == LV_EVENT_PRESSING || code == LV_EVENT_PRESSED) {
            edge_back_log("LVGL_SUPPRESS code=%d page=%s",
                          (int)code, page_name(current_page));
            if(code == LV_EVENT_RELEASED || code == LV_EVENT_PRESS_LOST) {
                edge_back_tracking = 0;
                edge_back_direction = 0;
                edge_back_hint_hide();
            }
        }
        return;
    }
    if(!edge_back_enabled || !evdev_indev || current_page == PAGE_HOME ||
       page_transition_active) {
        if(code == LV_EVENT_PRESSED || code == LV_EVENT_RELEASED ||
           code == LV_EVENT_PRESS_LOST || code == LV_EVENT_PRESSING) {
            edge_back_log("LVGL_SKIP code=%d enabled=%d indev=%d page=%s transition=%d",
                          (int)code, edge_back_enabled, evdev_indev ? 1 : 0,
                          page_name(current_page), page_transition_active);
        }
        edge_back_tracking = 0;
        edge_back_direction = 0;
        edge_back_hint_hide();
        return;
    }

    lv_indev_get_point(evdev_indev, &point);
    if(code == LV_EVENT_PRESSED) {
        edge_back_direction = edge_back_direction_for_x(point.x);
        edge_back_tracking = edge_back_direction != 0;
        edge_back_start_point = point;
        if(edge_back_tracking) {
            edge_back_log("LVGL_START page=%s edge=%s x=%ld y=%ld start_px=%d "
                          "width=%d",
                          page_name(current_page),
                          edge_back_edge_name(edge_back_direction),
                          (long)point.x,
                          (long)point.y, EDGE_BACK_START_PX,
                          display_logical_width());
            edge_back_hint_update(edge_back_direction, point.y, 0);
        } else if(edge_back_is_near_edge(point.x)) {
            edge_back_log("LVGL_NEAR_EDGE_SKIP page=%s x=%ld y=%ld start_px=%d "
                          "width=%d",
                          page_name(current_page), (long)point.x,
                          (long)point.y, EDGE_BACK_START_PX,
                          display_logical_width());
        }
        return;
    }

    if(code == LV_EVENT_PRESSING) {
        if(!edge_back_tracking) {
            return;
        }
        dx = point.x - edge_back_start_point.x;
        dy = point.y - edge_back_start_point.y;
        if(abs(dy) > EDGE_BACK_MAX_VERTICAL_PX) {
            edge_back_hint_hide();
            return;
        }
        edge_back_hint_update(edge_back_direction, point.y,
                              edge_back_direction * dx);
        return;
    }

    if(code != LV_EVENT_RELEASED && code != LV_EVENT_PRESS_LOST) {
        return;
    }
    if(!edge_back_tracking) {
        edge_back_hint_hide();
        return;
    }
    edge_back_tracking = 0;
    dx = point.x - edge_back_start_point.x;
    dy = point.y - edge_back_start_point.y;
    if(edge_back_direction * dx >= EDGE_BACK_TRIGGER_PX &&
       abs(dy) <= EDGE_BACK_MAX_VERTICAL_PX) {
        edge_back_raw_pending = 0;
        edge_back_hint_hide();
        edge_back_log("LVGL_TRIGGER page=%s edge=%s dx=%d dy=%d",
                      page_name(current_page),
                      edge_back_edge_name(edge_back_direction), dx, dy);
        if(ui_input_handle_back()) {
            trace_ui_action("LVGL_EDGE_BACK_INPUT", current_page);
            edge_back_direction = 0;
            return;
        }
        if(ui_xiaozhi_handle_back()) {
            trace_ui_action("LVGL_EDGE_BACK_XIAOZHI_FACE", current_page);
            edge_back_direction = 0;
            return;
        }
        if(current_page == PAGE_ONLINE_MUSIC && ui_online_music_handle_back()) {
            edge_back_direction = 0;
            return;
        }
        if(current_page == PAGE_HOME_ASSISTANT && ui_home_assistant_handle_back()) {
            edge_back_direction = 0;
            return;
        }
        if(current_page == PAGE_PICOCLAW && ui_picoclaw_handle_back()) {
            trace_ui_action("LVGL_EDGE_BACK_PICOCLAW", current_page);
            edge_back_direction = 0;
            return;
        }
        if(current_page == PAGE_CELLULAR && ui_cellular_handle_back()) {
            trace_ui_action("LVGL_EDGE_BACK_INNER", PAGE_CELLULAR);
            edge_back_direction = 0;
            return;
        }
        if(camera_gallery_handle_back()) {
            trace_ui_action("LVGL_EDGE_BACK_INNER", PAGE_GALLERY);
            edge_back_direction = 0;
            return;
        }
        trace_ui_action("LVGL_EDGE_BACK", page_stack_len > 0 ?
                        page_stack[page_stack_len - 1] : PAGE_HOME);
        nav_back();
    } else {
        edge_back_log("LVGL_CANCEL page=%s edge=%s dx=%d dy=%d trigger=%d max_dy=%d",
                      page_name(current_page),
                      edge_back_edge_name(edge_back_direction), dx, dy,
                      EDGE_BACK_TRIGGER_PX,
                      EDGE_BACK_MAX_VERTICAL_PX);
        edge_back_hint_hide();
    }
    edge_back_direction = 0;
}

static void edge_back_update_raw_hint(void)
{
    static uint32_t last_generation;
    static int raw_hint_visible;
    uint32_t generation;
    int active;
    int direction;
    int y;
    int distance;

    pthread_mutex_lock(&edge_back_raw_state_lock);
    generation = edge_back_raw_hint_generation;
    active = edge_back_raw_hint_active;
    direction = edge_back_raw_hint_direction;
    y = edge_back_raw_hint_y;
    distance = edge_back_raw_hint_distance;
    pthread_mutex_unlock(&edge_back_raw_state_lock);

    if(generation == last_generation) {
        return;
    }
    last_generation = generation;

    if(active && edge_back_enabled && current_page != PAGE_HOME &&
       !page_transition_active) {
        edge_back_hint_update(direction, y, distance);
        raw_hint_visible = 1;
        return;
    }

    if(raw_hint_visible && !edge_back_tracking) {
        edge_back_hint_hide();
    }
    raw_hint_visible = 0;
}

static void edge_back_consume_raw_pending(void)
{
    int pending_page;
    int pending_direction;
    int pending_y;

    pthread_mutex_lock(&edge_back_raw_state_lock);
    if(!edge_back_raw_pending) {
        pthread_mutex_unlock(&edge_back_raw_state_lock);
        return;
    }

    pending_page = edge_back_raw_pending_page;
    pending_direction = edge_back_raw_pending_direction;
    pending_y = edge_back_raw_pending_y;
    edge_back_raw_pending = 0;
    pthread_mutex_unlock(&edge_back_raw_state_lock);
    if(!edge_back_enabled || page_transition_active ||
       pending_page != (int)current_page ||
       (current_page == PAGE_HOME && !ui_status_shade_is_open())) {
        edge_back_log("RAW_MAIN_SKIP enabled=%d current=%s pending_page=%d transition=%d",
                      edge_back_enabled, page_name(current_page), pending_page,
                      page_transition_active);
        return;
    }

    edge_back_log("RAW_MAIN_TRIGGER page=%s", page_name(current_page));
    edge_back_tracking = 0;
    edge_back_direction = 0;
    edge_back_lvgl_suppress_until_us = ui_monotonic_us() + 250000ULL;
    if(ui_input_handle_back()) {
        trace_ui_action("RAW_EDGE_BACK_INPUT", current_page);
        edge_back_hint_update(pending_direction, pending_y, EDGE_BACK_TRIGGER_PX);
        edge_back_hint_hide();
        return;
    }
    if(ui_xiaozhi_handle_back()) {
        trace_ui_action("RAW_EDGE_BACK_XIAOZHI_FACE", current_page);
        edge_back_hint_update(pending_direction, pending_y, EDGE_BACK_TRIGGER_PX);
        edge_back_hint_hide();
        return;
    }
    if(current_page == PAGE_ONLINE_MUSIC && ui_online_music_handle_back()) return;
    if(current_page == PAGE_HOME_ASSISTANT && ui_home_assistant_handle_back()) {
        return;
    }
    if(current_page == PAGE_PICOCLAW && ui_picoclaw_handle_back()) {
        trace_ui_action("RAW_EDGE_BACK_PICOCLAW", current_page);
        edge_back_hint_update(pending_direction, pending_y, EDGE_BACK_TRIGGER_PX);
        edge_back_hint_hide();
        return;
    }
    if(current_page == PAGE_CELLULAR && ui_cellular_handle_back()) {
        trace_ui_action("RAW_EDGE_BACK_INNER", PAGE_CELLULAR);
        edge_back_hint_update(pending_direction, pending_y, EDGE_BACK_TRIGGER_PX);
        edge_back_hint_hide();
        return;
    }
    if(camera_gallery_handle_back()) {
        trace_ui_action("RAW_EDGE_BACK_INNER", PAGE_GALLERY);
        edge_back_hint_update(pending_direction, pending_y, EDGE_BACK_TRIGGER_PX);
        edge_back_hint_hide();
        return;
    }
    trace_ui_action("RAW_EDGE_BACK", page_stack_len > 0 ?
                    page_stack[page_stack_len - 1] : PAGE_HOME);
    edge_back_hint_update(pending_direction, pending_y, EDGE_BACK_TRIGGER_PX);
    edge_back_hint_hide();
    nav_back();
}

static void entry_block_dialog_close_cb(lv_event_t *event)
{
    lv_obj_t *overlay = (lv_obj_t *)lv_event_get_user_data(event);

    if(overlay && lv_obj_is_valid(overlay)) {
        lv_obj_delete(overlay);
    }
    entry_block_dialog = NULL;
}

static void entry_block_dialog_delete_cb(lv_event_t *event)
{
    (void)event;
    entry_block_dialog = NULL;
}

static void show_entry_block_dialog(const char *title, const char *message)
{
    int w = display_logical_width();
    int h = display_logical_height();
    int card_w = display_orientation_is_landscape() ? 520 : 456;
    int card_h = 242;
    lv_obj_t *card;
    lv_obj_t *title_label;
    lv_obj_t *message_label;
    lv_obj_t *ok_btn;

    if(entry_block_dialog && lv_obj_is_valid(entry_block_dialog)) {
        lv_obj_delete(entry_block_dialog);
        entry_block_dialog = NULL;
    }

    if(card_w > w - 48) {
        card_w = w - 48;
    }
    if(card_w < 300) {
        card_w = w - 24;
    }
    if(card_h > h - 48) {
        card_h = h - 48;
    }

    entry_block_dialog = lv_obj_create(lv_layer_top());
    ui_set_fullscreen(entry_block_dialog);
    lv_obj_set_style_bg_color(entry_block_dialog, lv_color_hex(0x000000), 0);
    lv_obj_set_style_bg_opa(entry_block_dialog, LV_OPA_70, 0);
    lv_obj_set_style_border_width(entry_block_dialog, 0, 0);
    lv_obj_set_style_pad_all(entry_block_dialog, 0, 0);
    lv_obj_clear_flag(entry_block_dialog, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_event_cb(entry_block_dialog, entry_block_dialog_delete_cb,
                        LV_EVENT_DELETE, NULL);

    card = lv_obj_create(entry_block_dialog);
    lv_obj_set_size(card, card_w, card_h);
    lv_obj_center(card);
    lv_obj_set_style_bg_color(card, lv_color_hex(0x101720), 0);
    lv_obj_set_style_bg_opa(card, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(card, lv_color_hex(0x314154), 0);
    lv_obj_set_style_border_width(card, 1, 0);
    lv_obj_set_style_radius(card, 8, 0);
    lv_obj_set_style_pad_all(card, 0, 0);
    lv_obj_clear_flag(card, LV_OBJ_FLAG_SCROLLABLE);

    title_label = ui_label(card, title ? title : "Hardware not detected",
                           &lv_font_montserrat_24, 0xF2F5F8);
    lv_obj_set_width(title_label, card_w - 48);
    lv_label_set_long_mode(title_label, LV_LABEL_LONG_DOT);
    lv_obj_set_pos(title_label, 24, 24);

    message_label = ui_label(card, message ? message : "Hardware not detected",
                             &lv_font_montserrat_18, 0xCBD5E1);
    lv_obj_set_width(message_label, card_w - 48);
    lv_label_set_long_mode(message_label, LV_LABEL_LONG_WRAP);
    lv_obj_set_pos(message_label, 24, 76);

    ok_btn = ui_command_button(card, (card_w - 176) / 2, card_h - 78,
                               176, "OK", 0x25C281);
    lv_obj_add_event_cb(ok_btn, entry_block_dialog_close_cb,
                        LV_EVENT_CLICKED, entry_block_dialog);
}

static void entry_probe_dialog_close(void)
{
    if(entry_probe_dialog && lv_obj_is_valid(entry_probe_dialog)) {
        lv_obj_delete(entry_probe_dialog);
    }
    entry_probe_dialog = NULL;
}

static void entry_probe_timer_cb(lv_timer_t *timer)
{
    page_id_t page;
    int done;
    int allowed;
    char title[128];
    char reason[192];

    (void)timer;

    pthread_mutex_lock(&entry_probe_lock);
    done = entry_probe_done;
    allowed = entry_probe_allowed;
    page = entry_probe_page;
    snprintf(title, sizeof(title), "%s", entry_probe_title);
    snprintf(reason, sizeof(reason), "%s", entry_probe_reason);
    if(done) {
        entry_probe_active = 0;
        entry_probe_done = 0;
    }
    pthread_mutex_unlock(&entry_probe_lock);

    if(!done) {
        return;
    }

    if(entry_probe_timer) {
        lv_timer_delete(entry_probe_timer);
        entry_probe_timer = NULL;
    }
    entry_probe_dialog_close();

    if(allowed) {
        touch_trace_log("NAV_ASYNC_PROBE_OK page=%s", page_name(page));
        nav_to(page);
    } else {
        touch_trace_log("NAV_ASYNC_PROBE_BLOCKED page=%s reason=%s",
                        page_name(page), reason);
        show_entry_block_dialog(title[0] ? title : "Hardware not detected",
                                reason[0] ? reason :
                                "Connect hardware and try again.");
    }
}

static void *entry_probe_worker(void *arg)
{
    page_id_t page = (page_id_t)(intptr_t)arg;
    char message[192] = "";
    char title[128] = "Hardware not detected";
    int allowed = 0;

    if(page == PAGE_NRF52840_DFU) {
        int rc = ui_nrf52840_dfu_preflight(message, sizeof(message));

        allowed = rc == 0;
        snprintf(title, sizeof(title), "%s",
                 rc == -2 ? "nRF52840 UART DFU unsupported" :
                 "nRF52840 not detected");
        if(!message[0]) {
            snprintf(message, sizeof(message), "%s",
                     rc == -2 ?
                     "Update the nRF52840 bootloader before using DFU." :
                     "Connect nRF52840 AT firmware and try again.");
        }
    }

    pthread_mutex_lock(&entry_probe_lock);
    entry_probe_allowed = allowed;
    snprintf(entry_probe_title, sizeof(entry_probe_title), "%s", title);
    snprintf(entry_probe_reason, sizeof(entry_probe_reason), "%s", message);
    entry_probe_done = 1;
    pthread_mutex_unlock(&entry_probe_lock);

    return NULL;
}

static int start_entry_probe(page_id_t page)
{
    lv_obj_t *card;
    lv_obj_t *spinner;
    lv_obj_t *title;
    lv_obj_t *hint;
    pthread_t thread;
    int w = display_logical_width();
    int h = display_logical_height();
    int card_w = display_orientation_is_landscape() ? 420 : 360;
    int card_h = 210;

    if(page != PAGE_NRF52840_DFU) {
        return 0;
    }

    pthread_mutex_lock(&entry_probe_lock);
    if(entry_probe_active) {
        pthread_mutex_unlock(&entry_probe_lock);
        return 1;
    }
    entry_probe_active = 1;
    entry_probe_done = 0;
    entry_probe_allowed = 0;
    entry_probe_page = page;
    entry_probe_title[0] = '\0';
    entry_probe_reason[0] = '\0';
    pthread_mutex_unlock(&entry_probe_lock);

    if(card_w > w - 48) {
        card_w = w - 48;
    }
    if(card_w < 300) {
        card_w = w - 24;
    }

    entry_probe_dialog_close();
    entry_probe_dialog = lv_obj_create(lv_layer_top());
    ui_set_fullscreen(entry_probe_dialog);
    lv_obj_set_style_bg_color(entry_probe_dialog, lv_color_hex(0x000000), 0);
    lv_obj_set_style_bg_opa(entry_probe_dialog, LV_OPA_70, 0);
    lv_obj_set_style_border_width(entry_probe_dialog, 0, 0);
    lv_obj_set_style_pad_all(entry_probe_dialog, 0, 0);
    lv_obj_clear_flag(entry_probe_dialog, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(entry_probe_dialog, LV_OBJ_FLAG_CLICKABLE);

    card = lv_obj_create(entry_probe_dialog);
    lv_obj_set_size(card, card_w, card_h > h - 48 ? h - 48 : card_h);
    lv_obj_center(card);
    lv_obj_set_style_bg_color(card, lv_color_hex(0x101720), 0);
    lv_obj_set_style_bg_opa(card, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(card, lv_color_hex(0x314154), 0);
    lv_obj_set_style_border_width(card, 1, 0);
    lv_obj_set_style_radius(card, 8, 0);
    lv_obj_set_style_pad_all(card, 0, 0);
    lv_obj_clear_flag(card, LV_OBJ_FLAG_SCROLLABLE);

    spinner = lv_spinner_create(card);
    lv_obj_set_size(spinner, 64, 64);
    lv_obj_align(spinner, LV_ALIGN_TOP_MID, 0, 24);
    lv_obj_set_style_arc_color(spinner, lv_color_hex(0x263342),
                               LV_PART_MAIN);
    lv_obj_set_style_arc_color(spinner, lv_color_hex(0x3DA5FF),
                               LV_PART_INDICATOR);

    title = label(card, "Checking nRF52840...", &lv_font_montserrat_20,
                  0xF2F5F8);
    lv_obj_set_width(title, card_w - 48);
    lv_label_set_long_mode(title, LV_LABEL_LONG_DOT);
    lv_obj_set_style_text_align(title, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(title, LV_ALIGN_TOP_MID, 0, 104);

    hint = label(card, "Connect nRF52840 AT firmware and try again.",
                 &lv_font_montserrat_16, 0x9AA4AF);
    lv_obj_set_width(hint, card_w - 48);
    lv_label_set_long_mode(hint, LV_LABEL_LONG_WRAP);
    lv_obj_set_style_text_align(hint, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(hint, LV_ALIGN_TOP_MID, 0, 144);

    if(entry_probe_timer) {
        lv_timer_delete(entry_probe_timer);
    }
    entry_probe_timer = lv_timer_create(entry_probe_timer_cb, 80, NULL);

    if(pthread_create(&thread, NULL, entry_probe_worker,
                      (void *)(intptr_t)page) == 0) {
        pthread_detach(thread);
    } else {
        pthread_mutex_lock(&entry_probe_lock);
        entry_probe_allowed = 0;
        snprintf(entry_probe_title, sizeof(entry_probe_title), "%s",
                 "Hardware not detected");
        snprintf(entry_probe_reason, sizeof(entry_probe_reason), "%s",
                 "Thread failed");
        entry_probe_done = 1;
        pthread_mutex_unlock(&entry_probe_lock);
    }

    touch_trace_log("NAV_ASYNC_PROBE_START page=%s", page_name(page));
    return 1;
}

static int page_entry_allowed(page_id_t page)
{
    const char *title = "Hardware not detected";
    const char *reason = NULL;

    switch(page) {
    case PAGE_NRF52840_DFU:
        return 1;
    case PAGE_CELLULAR:
        if(!ui_hardware_keyboard_base_detected()) {
            reason = "This feature requires nRF9151 extension board.";
        }
        break;
    case PAGE_KEYBOARD_TEST:
        if(!ui_hardware_tca8418_detected()) {
            reason = "This feature requires TCA8418 keyboard controller.";
        }
        break;
    case PAGE_XL9555_TEST:
        if(!ui_hardware_xl9555_detected()) {
            reason = "This feature requires XL9555 GPIO expander.";
        }
        break;
    case PAGE_BATTERY:
        if(!ui_hardware_bq27220_detected()) {
            reason = "This feature requires BQ27220 battery gauge.";
        }
        break;
    case PAGE_BQ25896:
        if(!ui_hardware_bq25896_detected()) {
            reason = "This feature requires BQ25896 charger.";
        }
        break;
    default:
        return 1;
    }

    if(!reason) {
        return 1;
    }

    touch_trace_log("NAV_BLOCKED page=%s reason=%s", page_name(page), reason);
    show_entry_block_dialog(title, reason);
    return 0;
}

static void app_event_cb(lv_event_t *event)
{
    page_id_t page = (page_id_t)(intptr_t)lv_event_get_user_data(event);

    ui_haptic_play_touch();

    if(page == PAGE_SCREENSHOT) {
        trace_ui_action("LVGL_CLICKED_SCREENSHOT", current_page);
        app_take_screenshot();
        return;
    }

    trace_ui_action("LVGL_CLICKED_NAV", page);
    if(start_entry_probe(page)) {
        return;
    }
    if(!page_entry_allowed(page)) {
        return;
    }
    nav_to(page);
}

static void back_event_cb(lv_event_t *event)
{
    (void)event;
    if(ui_status_shade_handle_back()) {
        trace_ui_action("LVGL_CLICKED_BACK_STATUS_SHADE", current_page);
        return;
    }
    if(ui_input_handle_back()) {
        trace_ui_action("LVGL_CLICKED_BACK_INPUT", current_page);
        return;
    }
    if(ui_xiaozhi_handle_back()) {
        trace_ui_action("LVGL_CLICKED_BACK_XIAOZHI_FACE", current_page);
        return;
    }
    if(current_page == PAGE_ONLINE_MUSIC && ui_online_music_handle_back()) return;
    if(current_page == PAGE_HOME_ASSISTANT && ui_home_assistant_handle_back()) {
        return;
    }
    if(current_page == PAGE_PICOCLAW && ui_picoclaw_handle_back()) {
        trace_ui_action("LVGL_CLICKED_BACK_PICOCLAW", current_page);
        return;
    }
    if(current_page == PAGE_CELLULAR && ui_cellular_handle_back()) {
        trace_ui_action("LVGL_CLICKED_BACK_INNER", PAGE_CELLULAR);
        return;
    }
    if(camera_gallery_handle_back()) {
        trace_ui_action("LVGL_CLICKED_BACK_INNER", PAGE_GALLERY);
        return;
    }
    trace_ui_action("LVGL_CLICKED_BACK", page_stack_len > 0 ?
                    page_stack[page_stack_len - 1] : PAGE_HOME);
    nav_back();
}

void app_nav_to_page(page_id_t page)
{
    trace_ui_action("LVGL_CLICKED_NAV", page);
    if(start_entry_probe(page)) {
        return;
    }
    if(!page_entry_allowed(page)) {
        return;
    }
    nav_to(page);
}

void app_nav_to_settings_page(page_id_t page)
{
    settings_subpage_context = 1;
    touch_trace_log("SETTINGS_NAV page=%s current=%s stack_len=%d",
                    page_name(page), page_name(current_page), page_stack_len);
    trace_ui_action("LVGL_CLICKED_SETTINGS_NAV", page);
    if(start_entry_probe(page)) {
        settings_subpage_context = 0;
        return;
    }
    if(!page_entry_allowed(page)) {
        settings_subpage_context = 0;
        return;
    }
    nav_to(page);
}

void app_nav_back(void)
{
    if(ui_status_shade_handle_back()) {
        trace_ui_action("APP_BACK_STATUS_SHADE", current_page);
        return;
    }
    if(ui_input_handle_back()) {
        trace_ui_action("APP_BACK_INPUT", current_page);
        return;
    }
    if(ui_xiaozhi_handle_back()) {
        trace_ui_action("APP_BACK_XIAOZHI_FACE", current_page);
        return;
    }
    if(current_page == PAGE_ONLINE_MUSIC && ui_online_music_handle_back()) return;
    if(current_page == PAGE_HOME_ASSISTANT && ui_home_assistant_handle_back()) {
        return;
    }
    if(current_page == PAGE_PICOCLAW && ui_picoclaw_handle_back()) {
        trace_ui_action("APP_BACK_PICOCLAW", current_page);
        return;
    }
    if(current_page == PAGE_CELLULAR && ui_cellular_handle_back()) {
        trace_ui_action("APP_BACK_INNER", PAGE_CELLULAR);
        return;
    }
    if(camera_gallery_handle_back()) {
        trace_ui_action("APP_BACK_INNER", PAGE_GALLERY);
        return;
    }
    trace_ui_action("LVGL_CLICKED_BACK", page_stack_len > 0 ?
                    page_stack[page_stack_len - 1] : PAGE_HOME);
    nav_back();
}

static void make_click_forwarder(lv_obj_t *obj)
{
    lv_obj_add_flag(obj, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_EVENT_BUBBLE);
}

static lv_obj_t *chip(lv_obj_t *parent, const char *text, uint32_t color)
{
    lv_obj_t *obj = lv_obj_create(parent);
    lv_obj_add_style(obj, &style_chip, 0);
    lv_obj_set_size(obj, LV_SIZE_CONTENT, 30);
    lv_obj_clear_flag(obj, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *txt = label(obj, text, &lv_font_montserrat_16, color);
    lv_obj_center(txt);
    return obj;
}

static lv_obj_t *status_icon_image_item(lv_obj_t *parent, const char *path,
                                         uint32_t color, int scale, lv_obj_t **image_out)
{
    lv_obj_t *item = lv_obj_create(parent);
    lv_obj_t *image;

    lv_obj_set_size(item, STATUS_BAR_ITEM_W, STATUS_BAR_ITEM_H);
    lv_obj_set_style_bg_opa(item, LV_OPA_TRANSP, 0);
    lv_obj_set_style_radius(item, 10, 0);
    lv_obj_set_style_border_width(item, 0, 0);
    lv_obj_set_style_pad_all(item, 0, 0);
    lv_obj_clear_flag(item, LV_OBJ_FLAG_SCROLLABLE);
    image = lv_image_create(item);
    lv_image_set_src(image, path);
    lv_image_set_scale(image, scale);
    lv_obj_set_style_image_recolor(image, lv_color_hex(color), 0);
    lv_obj_set_style_image_recolor_opa(image, LV_OPA_COVER, 0);
    lv_obj_center(image);
    if(image_out) *image_out = image;
    return item;
}

static lv_obj_t *status_proxy_item(lv_obj_t *parent)
{
    lv_obj_t *item = lv_obj_create(parent);

    lv_obj_set_size(item, STATUS_BAR_ITEM_W, STATUS_BAR_ITEM_H);
    lv_obj_set_style_bg_opa(item, LV_OPA_TRANSP, 0);
    lv_obj_set_style_radius(item, 10, 0);
    lv_obj_set_style_border_width(item, 0, 0);
    lv_obj_set_style_pad_all(item, 0, 0);
    lv_obj_clear_flag(item, LV_OBJ_FLAG_SCROLLABLE);
    status_proxy_label = label(item, "P", &lv_font_montserrat_16, 0x25C281);
    lv_obj_center(status_proxy_label);
    return item;
}

static void status_audio_set_obj_visible(lv_obj_t *obj, int visible)
{
    if(!obj || !lv_obj_is_valid(obj)) {
        return;
    }
    if(visible) {
        lv_obj_clear_flag(obj, LV_OBJ_FLAG_HIDDEN);
    } else {
        lv_obj_add_flag(obj, LV_OBJ_FLAG_HIDDEN);
    }
}

static uint32_t status_theme_role(uint32_t color)
{
    if(ui_theme_current() == UI_THEME_CHRISTMAS && color != 0xEF4D5A) return 0xF5A524;
    if(ui_theme_current() == UI_THEME_MINECRAFT && color != 0xEF4D5A) return 0xC5DD9C;
    if(ui_theme_current() == UI_THEME_MARIO && color != 0xEF4D5A) return 0xFFD36C;
    if(ui_theme_current() == UI_THEME_EVA && color != 0xEF4D5A) return 0x25C281;
    if((ui_theme_current() == UI_THEME_IPHONE_GLASS || ui_theme_current() == UI_THEME_LIQUID_GLASS) && color != 0xEF4D5A) return 0xF2F5F8;
    switch(color) {
    case 0x8B949E:
        return 0x8B98A8;
    case 0xEF4D5A:
    case 0xF5A524:
        return color;
    default:
        return 0x25C281;
    }
}

static void status_audio_set_image_color(lv_obj_t *obj, uint32_t color)
{
    if(!obj || !lv_obj_is_valid(obj)) {
        return;
    }
    int saved_theme = ui_theme_render_begin(status_preview_theme);
    lv_obj_set_style_image_recolor(obj, ui_theme_color(status_theme_role(color)), 0);
    lv_obj_set_style_image_recolor_opa(obj, LV_OPA_COVER, 0);
    ui_theme_render_end(saved_theme);
}

static lv_obj_t *status_audio_png_image(lv_obj_t *parent, const char *path)
{
    lv_obj_t *img = lv_image_create(parent);

    lv_image_set_src(img, path);
    lv_obj_center(img);
    lv_obj_clear_flag(img, LV_OBJ_FLAG_SCROLLABLE);
    return img;
}

static lv_obj_t *status_audio_item(lv_obj_t *parent)
{
    lv_obj_t *item = lv_obj_create(parent);

    lv_obj_set_size(item, STATUS_BAR_AUDIO_W, STATUS_BAR_ITEM_H);
    lv_obj_set_style_bg_opa(item, LV_OPA_TRANSP, 0);
    lv_obj_set_style_radius(item, 10, 0);
    lv_obj_set_style_border_width(item, 0, 0);
    lv_obj_set_style_pad_all(item, 0, 0);
    lv_obj_clear_flag(item, LV_OBJ_FLAG_SCROLLABLE);

    status_audio_earphone_img =
        status_audio_png_image(item, STATUS_AUDIO_EARPHONE_ICON);
    status_audio_speaker_img =
        status_audio_png_image(item, STATUS_AUDIO_SPEAKER_ICON);
    status_audio_set_obj_visible(status_audio_speaker_img, 0);

    return item;
}

static lv_obj_t *status_lte_item(lv_obj_t *parent)
{
    const int bar_w = 4;
    const int bar_gap = 3;
    const int x0 = 6;
    const int y_base = 23;
    const int heights[4] = {7, 11, 15, 19};
    lv_obj_t *item = lv_obj_create(parent);

    lv_obj_set_size(item, STATUS_BAR_LTE_W, STATUS_BAR_ITEM_H);
    lv_obj_set_style_bg_opa(item, LV_OPA_TRANSP, 0);
    lv_obj_set_style_radius(item, 10, 0);
    lv_obj_set_style_border_width(item, 0, 0);
    lv_obj_set_style_pad_all(item, 0, 0);
    lv_obj_clear_flag(item, LV_OBJ_FLAG_SCROLLABLE);

    for(int i = 0; i < 4; i++) {
        lv_obj_t *bar = lv_obj_create(item);
        status_lte_bars[i] = bar;
        lv_obj_set_size(bar, bar_w, heights[i]);
        lv_obj_set_pos(bar, x0 + i * (bar_w + bar_gap),
                       y_base - heights[i]);
        lv_obj_set_style_radius(bar, 2, 0);
        lv_obj_set_style_border_width(bar, 0, 0);
        lv_obj_set_style_pad_all(bar, 0, 0);
        lv_obj_set_style_bg_color(bar, lv_color_hex(0x36404A), 0);
        lv_obj_set_style_bg_opa(bar, LV_OPA_COVER, 0);
        lv_obj_clear_flag(bar, LV_OBJ_FLAG_SCROLLABLE);
    }
    status_lte_x_label = label(item, "x", &lv_font_montserrat_14, 0x8B949E);
    lv_obj_align(status_lte_x_label, LV_ALIGN_RIGHT_MID, -1, 1);
    lv_obj_add_flag(status_lte_x_label, LV_OBJ_FLAG_HIDDEN);

    return item;
}

static lv_obj_t *status_battery_item(lv_obj_t *parent)
{
    lv_obj_t *item = lv_obj_create(parent);

    lv_obj_set_size(item, STATUS_BAR_BATTERY_W, STATUS_BAR_ITEM_H);
    lv_obj_set_style_bg_opa(item, LV_OPA_TRANSP, 0);
    lv_obj_set_style_radius(item, 10, 0);
    lv_obj_set_style_border_width(item, 0, 0);
    lv_obj_set_style_pad_all(item, 0, 0);
    lv_obj_clear_flag(item, LV_OBJ_FLAG_SCROLLABLE);

    status_battery_shell_obj = lv_obj_create(item);
    lv_obj_set_pos(status_battery_shell_obj, 12, 7);
    lv_obj_set_size(status_battery_shell_obj, 14, 18);
    lv_obj_set_style_bg_opa(status_battery_shell_obj, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(status_battery_shell_obj, 2, 0);
    lv_obj_set_style_border_color(status_battery_shell_obj,
                                  lv_color_hex(0x8B949E), 0);
    lv_obj_set_style_radius(status_battery_shell_obj, 3, 0);
    lv_obj_set_style_pad_all(status_battery_shell_obj, 0, 0);
    lv_obj_clear_flag(status_battery_shell_obj, LV_OBJ_FLAG_SCROLLABLE);

    status_battery_tip_obj = lv_obj_create(item);
    lv_obj_set_pos(status_battery_tip_obj, 16, 5);
    lv_obj_set_size(status_battery_tip_obj, 6, 2);
    lv_obj_set_style_bg_color(status_battery_tip_obj, lv_color_hex(0x8B949E),
                              0);
    lv_obj_set_style_bg_opa(status_battery_tip_obj, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(status_battery_tip_obj, 0, 0);
    lv_obj_set_style_radius(status_battery_tip_obj, 1, 0);
    lv_obj_set_style_pad_all(status_battery_tip_obj, 0, 0);
    lv_obj_clear_flag(status_battery_tip_obj, LV_OBJ_FLAG_SCROLLABLE);

    status_battery_level_obj = lv_obj_create(item);
    lv_obj_set_size(status_battery_level_obj, 6, 0);
    lv_obj_align(status_battery_level_obj, LV_ALIGN_BOTTOM_LEFT, 16, -9);
    lv_obj_set_style_bg_opa(status_battery_level_obj, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(status_battery_level_obj, 0, 0);
    lv_obj_set_style_radius(status_battery_level_obj, 1, 0);
    lv_obj_clear_flag(status_battery_level_obj, LV_OBJ_FLAG_SCROLLABLE);

    status_battery_percent_label = label(item, "--", &lv_font_montserrat_12,
                                         0x8B949E);
    lv_obj_set_pos(status_battery_percent_label, 37, 7);
    lv_obj_set_width(status_battery_percent_label, STATUS_BAR_BATTERY_W - 39);
    lv_label_set_long_mode(status_battery_percent_label, LV_LABEL_LONG_CLIP);
    lv_obj_set_style_text_align(status_battery_percent_label,
                                LV_TEXT_ALIGN_RIGHT, 0);
    return item;
}

static uint32_t status_gps_color(void)
{
    k230_nrf9151_status_t status;

    if(k230_nrf9151_read_status(&status, 90) != 0 ||
       !status.present || !status.link_ok) {
        return 0x8B949E;
    }
    if(status.gnss_has_fix) {
        return 0x25C281;
    }
    if(status.gnss_running) {
        if(status.last_nmea_ms > 5000UL) {
            return 0xF5A524;
        }
        return 0x3DA5FF;
    }
    return 0xF5A524;
}

static void status_set_label_color(lv_obj_t *obj, uint32_t color)
{
    if(obj && lv_obj_is_valid(obj)) {
        int saved_theme = ui_theme_render_begin(status_preview_theme);
        uint32_t role = status_theme_role(color);
        lv_obj_set_style_text_color(obj, lv_color_hex(role), 0);
        lv_obj_set_style_image_recolor(obj, ui_theme_color(role), 0);
        lv_obj_set_style_image_recolor_opa(obj, LV_OPA_COVER, 0);
        ui_theme_render_end(saved_theme);
    }
}

static uint32_t status_ble_color(void)
{
    nrf52840_status_t nrf_status;
    char state[sizeof(status_ble_state)];

    if(ui_nrf52840_get_status(&nrf_status) == 0 && nrf_status.known) {
        if(nrf_status.mode == NRF52840_MODE_OFF) {
            return 0x8B949E;
        }
        if(nrf_status.phoneapi_connected) {
            return 0x25C281;
        }
        if(nrf_status.at_ok) {
            return 0x3DA5FF;
        }
        return 0x8B949E;
    }
    pthread_mutex_lock(&status_state_lock);
    snprintf(state, sizeof(state), "%s", status_ble_state);
    pthread_mutex_unlock(&status_state_lock);
    if(strcmp(state, "connected") == 0) {
        return 0x25C281;
    }
    if(strcmp(state, "ready") == 0) {
        return 0x3DA5FF;
    }
    return 0x8B949E;
}

static uint32_t status_wifi_color(int wifi_present, int wifi_has_ip)
{
    char state[sizeof(status_wifi_state)];

    pthread_mutex_lock(&status_state_lock);
    snprintf(state, sizeof(state), "%s", status_wifi_state);
    pthread_mutex_unlock(&status_state_lock);
    if(strcmp(state, "off") == 0) {
        return 0x8B949E;
    }
    if(wifi_has_ip || strcmp(state, "connected") == 0) {
        return 0x25C281;
    }
    if(strcmp(state, "scanning") == 0 ||
       strcmp(state, "connecting") == 0) {
        return 0x3DA5FF;
    }
    return wifi_present ? 0xF5A524 : 0x8B949E;
}

static void status_update_audio_route(void)
{
    char output[24];
    int external;
    uint32_t color;

    if(!status_audio_item_obj || !lv_obj_is_valid(status_audio_item_obj)) {
        return;
    }

    output[0] = '\0';
    ui_prefs_get(PREF_AUDIO_OUTPUT, output, sizeof(output), "");
    if(output[0]) {
        external = strcmp(output, AUDIO_OUTPUT_EXTERNAL) == 0;
    } else {
        external = ui_audio_output_is_external();
    }

    color = external ? 0x25C281 : 0x3DA5FF;

    status_audio_set_obj_visible(status_audio_earphone_img, !external);
    status_audio_set_obj_visible(status_audio_speaker_img, external);
    status_audio_set_image_color(status_audio_earphone_img, color);
    status_audio_set_image_color(status_audio_speaker_img, color);
}

static void *status_battery_probe_thread(void *arg)
{
    int soc = -1;
    int available = 0;
    int charging = 0;
    int done = 0;
    int current_ma = 0;

    (void)arg;
    if(ui_hardware_bq27220_detected() &&
       ui_bq27220_get_soc_pct(&soc) == 0) {
        available = 1;
    }
    if(ui_hardware_bq25896_detected()) {
        (void)ui_bq25896_get_charge_state(&charging, &done);
        if(!charging && available &&
           ui_bq27220_get_current_ma(&current_ma) == 0 &&
           current_ma > 20) {
            charging = 1;
        }
    }

    pthread_mutex_lock(&status_hw_lock);
    status_battery_cache_valid = 1;
    status_battery_available_cache = available;
    status_battery_soc_cache = available ? soc : -1;
    status_battery_charging_cache = charging;
    status_battery_charge_done_cache = done;
    status_battery_refresh_busy = 0;
    status_battery_next_refresh_us =
        monotonic_us() + STATUS_BATTERY_REFRESH_US;
    pthread_mutex_unlock(&status_hw_lock);

    return NULL;
}

static void status_schedule_battery_probe(void)
{
    pthread_t thread;
    uint64_t now = monotonic_us();
    int start = 0;

    pthread_mutex_lock(&status_hw_lock);
    if(!status_battery_refresh_busy &&
       (!status_battery_cache_valid ||
        now >= status_battery_next_refresh_us)) {
        status_battery_refresh_busy = 1;
        start = 1;
    }
    pthread_mutex_unlock(&status_hw_lock);

    if(!start) {
        return;
    }
    if(pthread_create(&thread, NULL, status_battery_probe_thread, NULL) == 0) {
        pthread_detach(thread);
        return;
    }

    pthread_mutex_lock(&status_hw_lock);
    status_battery_refresh_busy = 0;
    status_battery_next_refresh_us =
        monotonic_us() + STATUS_BATTERY_REFRESH_US;
    pthread_mutex_unlock(&status_hw_lock);
}

static void status_draw_battery_level(int available, int soc,
                                      int charging, int charge_done)
{
    uint32_t color = available ?
                     (soc <= 15 ? 0xEF4D5A :
                      (soc <= 30 ? 0xF5A524 : 0x25C281)) :
                     0x8B949E;
    char percent[8];

    if(charging || charge_done) {
        color = charge_done ? 0x3DA5FF : 0x25C281;
    }

    status_battery_charging_visual = charging ? 1 : 0;
    if(available) {
        if(soc < 0) {
            soc = 0;
        } else if(soc > 100) {
            soc = 100;
        }
        snprintf(percent, sizeof(percent), charging ? "+%d" : "%d%%", soc);
    } else {
        snprintf(percent, sizeof(percent), charging ? "+" : "--");
    }

    uint32_t role = status_theme_role(color);
    if(status_battery_shell_obj && lv_obj_is_valid(status_battery_shell_obj)) {
        lv_obj_set_local_style_prop(status_battery_shell_obj, LV_STYLE_BORDER_COLOR,
                                    (lv_style_value_t){.color = ui_theme_color(role)}, 0);
    }
    if(status_battery_tip_obj && lv_obj_is_valid(status_battery_tip_obj)) {
        lv_obj_set_style_bg_color(status_battery_tip_obj,
                                  lv_color_hex(role), 0);
    }
    if(status_battery_level_obj && lv_obj_is_valid(status_battery_level_obj)) {
        int height = available ? (soc * 10 + 99) / 100 : 0;
        if(charging && available) {
            if(status_battery_animation_phase % 3U == 0U && height < 10) {
                height++;
            } else if(status_battery_animation_phase % 3U == 2U && height > 1) {
                height--;
            }
        }
        lv_obj_set_height(status_battery_level_obj, height);
        lv_obj_set_style_bg_color(status_battery_level_obj, lv_color_hex(role), 0);
    }
    status_set_label_color(status_battery_percent_label, color);
    if(status_battery_percent_label &&
       lv_obj_is_valid(status_battery_percent_label)) {
        lv_label_set_text(status_battery_percent_label, percent);
    }
}

static void status_update_battery(void)
{
    int cache_valid;
    int available;
    int soc;
    int charging;
    int charge_done;

    status_schedule_battery_probe();

    pthread_mutex_lock(&status_hw_lock);
    cache_valid = status_battery_cache_valid;
    available = status_battery_available_cache;
    soc = status_battery_soc_cache;
    charging = status_battery_charging_cache;
    charge_done = status_battery_charge_done_cache;
    pthread_mutex_unlock(&status_hw_lock);

    status_draw_battery_level(cache_valid && available, soc,
                              cache_valid && charging,
                              cache_valid && charge_done);
}

static void status_battery_animation_tick(lv_timer_t *timer)
{
    (void)timer;
    if(!status_battery_charging_visual) return;
    status_battery_animation_phase =
        (status_battery_animation_phase + 1U) % 6U;
    status_update_battery();
}

static void status_set_lte_bars(int level, uint32_t color, int unknown)
{
    if(level < 0) {
        level = 0;
    }
    if(level > 4) {
        level = 4;
    }

    for(int i = 0; i < 4; i++) {
        uint32_t bar_color = i < level ? status_theme_role(color) : 0x293440;

        if(status_lte_bars[i] && lv_obj_is_valid(status_lte_bars[i])) {
            lv_obj_set_style_bg_color(status_lte_bars[i],
                                      lv_color_hex(bar_color), 0);
        }
    }
    if(status_lte_x_label && lv_obj_is_valid(status_lte_x_label)) {
        if(level <= 0) {
            lv_obj_clear_flag(status_lte_x_label, LV_OBJ_FLAG_HIDDEN);
            lv_label_set_text(status_lte_x_label, unknown ? "?" : "x");
            status_set_label_color(status_lte_x_label, color);
        } else {
            lv_obj_add_flag(status_lte_x_label, LV_OBJ_FLAG_HIDDEN);
        }
    }
}

static int status_group_width_current(void)
{
    int items = 0;
    int width = 0;

    if(ui_theme_status_icon_enabled("volume")) {
        width += STATUS_BAR_AUDIO_W;
        items++;
    }

    if(ui_theme_status_icon_enabled("gnss")) {
        width += STATUS_BAR_ITEM_W;
        items++;
    }
    if(ui_theme_status_icon_enabled("lte")) {
        width += STATUS_BAR_LTE_W;
        items++;
    }

    if(status_wifi_visible && ui_theme_status_icon_enabled("wifi")) {
        width += STATUS_BAR_ITEM_W;
        items++;
    }
    if(ui_theme_status_icon_enabled("bluetooth")) {
        width += STATUS_BAR_ITEM_W;
        items++;
    }
    if(ui_network_proxy_status_enabled()) {
        width += STATUS_BAR_ITEM_W;
        items++;
    }
    if(ui_theme_status_icon_enabled("battery")) {
        width += STATUS_BAR_BATTERY_W;
        items++;
    }
    if(items == 0) {
        return 0;
    }
    return width + STATUS_BAR_ITEM_GAP * (items - 1);
}

static void status_apply_theme_visibility(void)
{
    lv_obj_t *location_item = status_location_label ?
        lv_obj_get_parent(status_location_label) : NULL;
    lv_obj_t *ble_item = status_ble_label ?
        lv_obj_get_parent(status_ble_label) : NULL;
    lv_obj_t *battery_item = status_battery_shell_obj ?
        lv_obj_get_parent(status_battery_shell_obj) : NULL;

    if(time_label) status_audio_set_obj_visible(time_label,
        current_page != PAGE_ONLINE_MUSIC || display_orientation_is_landscape() || status_bar_shade_overlay);
    status_audio_set_obj_visible(status_audio_item_obj,
                                 ui_theme_status_icon_enabled("volume"));
    status_audio_set_obj_visible(location_item,
                                 ui_theme_status_icon_enabled("gnss"));
    status_audio_set_obj_visible(status_lte_item_obj,
                                 ui_theme_status_icon_enabled("lte"));
    status_audio_set_obj_visible(status_wifi_item_obj,
                                 status_wifi_visible &&
                                 ui_theme_status_icon_enabled("wifi"));
    status_audio_set_obj_visible(ble_item,
                                 ui_theme_status_icon_enabled("bluetooth"));
    status_audio_set_obj_visible(status_proxy_item_obj,
                                 ui_network_proxy_status_enabled());
    status_audio_set_obj_visible(battery_item,
                                 ui_theme_status_icon_enabled("battery"));
}

static void status_set_wifi_visible(int visible)
{
    visible = visible ? 1 : 0;
    if(status_wifi_visible == visible) {
        return;
    }

    status_wifi_visible = visible;
    if(status_wifi_item_obj && lv_obj_is_valid(status_wifi_item_obj)) {
        if(visible) {
            lv_obj_clear_flag(status_wifi_item_obj, LV_OBJ_FLAG_HIDDEN);
        } else {
            lv_obj_add_flag(status_wifi_item_obj, LV_OBJ_FLAG_HIDDEN);
        }
    }
    status_bar_relayout();
}

static void status_bar_update(lv_timer_t *timer)
{
    char ip[64];
    int wifi_has_ip;
    int wifi_present;
    int modem_present;
    int lte_level;
    int lte_signal_unknown;
    k230_nrf9151_status_t modem_status;

    (void)timer;

    if(!status_bar_obj || !lv_obj_is_valid(status_bar_obj)) {
        return;
    }

    int saved_theme = ui_theme_render_begin(status_preview_theme);
    ui_network_sync_default_route("status-bar");

    char active_iface[64];
    wifi_has_ip = ui_network_active_ipv4(active_iface,sizeof(active_iface),ip,sizeof(ip)) == 0;
    status_network_ethernet = wifi_has_ip && !strcmp(active_iface,NET_ETH_IFACE);
    wifi_present = wifi_has_ip;
    if(status_wifi_label) {
        if(status_network_ethernet)lv_obj_add_flag(status_wifi_label,LV_OBJ_FLAG_HIDDEN);
        else lv_obj_remove_flag(status_wifi_label,LV_OBJ_FLAG_HIDDEN);
    }
    if(status_wifi_item_obj)lv_obj_invalidate(status_wifi_item_obj);
    status_set_wifi_visible(wifi_has_ip && (status_network_ethernet || !strcmp(active_iface,NET_WIFI_IFACE)));
    status_set_label_color(status_wifi_label,
                           status_wifi_color(wifi_present, wifi_has_ip));

    modem_present =
        k230_nrf9151_read_status(&modem_status, 90) == 0 &&
        modem_status.present && modem_status.link_ok;
    lte_level = modem_present ? ui_cellular_lte_signal_level() : 0;
    lte_signal_unknown = modem_present &&
                         (!modem_status.lte_signal_valid ||
                          modem_status.lte_status_age_s > 90UL ||
                          modem_status.lte_registration_stat < 0 ||
                          modem_status.lte_registration_stat == 0 ||
                          modem_status.lte_registration_stat == 2 ||
                          modem_status.lte_registration_stat == 4 ||
                          strstr(modem_status.lte_status, "deferred") != NULL);
    status_set_lte_bars(lte_level,
                        lte_level > 0 ? 0x25C281 :
                        (!modem_present ? 0x8B949E :
                         (lte_signal_unknown ? 0xF5A524 : 0xEF4D5A)),
                        lte_signal_unknown);

    status_set_label_color(status_location_label,
                           status_gps_color());
    status_set_label_color(status_ble_label, status_ble_color());
    status_set_label_color(status_proxy_label,
                           ui_network_proxy_status_enabled() ? 0x25C281 : 0x8B949E);
    status_update_audio_route();
    status_update_battery();
    ui_theme_render_end(saved_theme);
    status_bar_relayout();
}

static void status_bar_relayout(void)
{
    if(!status_bar_obj || !lv_obj_is_valid(status_bar_obj)) {
        return;
    }
    int saved_theme = ui_theme_render_begin(status_preview_theme);
    const int status_group_w = status_group_width_current();
    status_apply_theme_visibility();
    lv_obj_set_size(status_bar_obj, display_logical_width(), STATUS_BAR_H);
    if(time_label && lv_obj_is_valid(time_label)) {
        int clock_offset = 0;
        if(!display_orientation_is_landscape() && status_group_w > 0) {
            lv_point_t clock_size;
            int group_left = display_logical_width() - STATUS_BAR_SAFE_SIDE - status_group_w;

            lv_text_get_size(&clock_size, lv_label_get_text(time_label),
                             lv_obj_get_style_text_font(time_label, 0),
                             lv_obj_get_style_text_letter_space(time_label, 0), 0,
                             LV_COORD_MAX, LV_TEXT_FLAG_NONE);
            int centered_right = (display_logical_width() + clock_size.x + 1) / 2;
            int available = group_left - STATUS_BAR_ITEM_GAP - centered_right;
            if(available < 0) {
                clock_offset = available;
            }
        }
        lv_obj_align(time_label, LV_ALIGN_CENTER, clock_offset, 0);
    }
    if(status_group_obj && lv_obj_is_valid(status_group_obj)) {
        lv_obj_set_size(status_group_obj, status_group_w, STATUS_BAR_ITEM_H);
        lv_obj_align(status_group_obj, LV_ALIGN_RIGHT_MID,
                     -STATUS_BAR_SAFE_SIDE, 0);
    }
    ui_theme_render_end(saved_theme);
}

void app_set_status_bar_shade_overlay(int active)
{
    lv_obj_t *parent;

    status_bar_shade_overlay = active ? 1 : 0;
    if(!status_bar_obj || !lv_obj_is_valid(status_bar_obj)) {
        return;
    }
    /* The shade lives above the screen on layer_top. Lift the existing bar
     * alongside it, keeping the same clock, icons and theme tracking, then
     * restore the launcher parent after the shade has gone away. */
    parent = status_bar_shade_overlay ? lv_layer_top() : ui_stage_obj;
    if(parent && lv_obj_get_parent(status_bar_obj) != parent) {
        lv_obj_set_parent(status_bar_obj, parent);
        lv_obj_set_pos(status_bar_obj, 0, 0);
    }
    if(!status_bar_shade_overlay && current_page == PAGE_DISPLAY_TEST) {
        lv_obj_add_flag(status_bar_obj, LV_OBJ_FLAG_HIDDEN);
    } else {
        update_time_labels(NULL);
        status_bar_relayout();
        lv_obj_clear_flag(status_bar_obj, LV_OBJ_FLAG_HIDDEN);
        lv_obj_move_foreground(status_bar_obj);
    }
}

static void status_bar_make_passive(lv_obj_t *obj)
{
    /* Hit testing must reach the shade underneath, including when a drag
     * starts over an icon. These status widgets have no click actions. */
    lv_obj_clear_flag(obj, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    for(uint32_t i = 0; i < lv_obj_get_child_count(obj); ++i) {
        status_bar_make_passive(lv_obj_get_child(obj, i));
    }
}

static void create_status_bar(lv_obj_t *scr)
{
    int saved_theme = ui_theme_render_begin(status_preview_theme);
    const int status_group_w = status_group_width_current();
    lv_obj_t *bar = lv_obj_create(scr);
    status_bar_obj = bar;
    ui_theme_set_render_scope(bar, status_preview_theme);
    ui_christmas_status(bar);
    ui_iphone_glass_wallpaper(bar);
    ui_retro_theme_status(bar);
    lv_obj_set_pos(bar, 0, 0);
    lv_obj_set_size(bar, display_logical_width(), STATUS_BAR_H);
    lv_obj_set_style_bg_color(bar, lv_color_hex(0x0B0D10), 0);
    lv_obj_set_style_bg_opa(bar, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(bar, 0, 0);
    lv_obj_set_style_pad_all(bar, 0, 0);
    lv_obj_clear_flag(bar, LV_OBJ_FLAG_SCROLLABLE);

    time_label = label(bar, "--:--", &lv_font_montserrat_20, 0xF2F5F8);
    lv_obj_align(time_label, LV_ALIGN_CENTER, 0, 0);
    if(ui_theme_current() == UI_THEME_MARIO || ui_theme_current() == UI_THEME_MINECRAFT)
        lv_obj_set_local_style_prop(time_label, LV_STYLE_TEXT_COLOR,
            (lv_style_value_t){.color = lv_color_hex(ui_theme_current() == UI_THEME_MARIO ? 0xFFF4CC : 0xEEF0DE)}, 0);

    status_group_obj = lv_obj_create(bar);
    lv_obj_set_size(status_group_obj, status_group_w, STATUS_BAR_ITEM_H);
    lv_obj_set_style_bg_opa(status_group_obj, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(status_group_obj, 0, 0);
    lv_obj_set_style_pad_all(status_group_obj, 0, 0);
    lv_obj_set_style_pad_column(status_group_obj, STATUS_BAR_ITEM_GAP, 0);
    lv_obj_set_flex_flow(status_group_obj, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(status_group_obj, LV_FLEX_ALIGN_START,
                          LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_clear_flag(status_group_obj, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_align(status_group_obj, LV_ALIGN_RIGHT_MID,
                 -STATUS_BAR_SAFE_SIDE, 0);

    status_audio_item_obj = status_audio_item(status_group_obj);
    status_icon_image_item(status_group_obj, STATUS_GPS_ICON,
                           0x8B949E, LV_SCALE_NONE, &status_location_label);
    status_lte_item_obj = status_lte_item(status_group_obj);
    status_wifi_item_obj = status_icon_image_item(status_group_obj, STATUS_WIFI_ICON,
                                                  0x8B949E, (20 * 256) / 96,
                                                  &status_wifi_label);
    lv_obj_add_event_cb(status_wifi_item_obj,status_ethernet_draw,LV_EVENT_DRAW_MAIN,NULL);
    status_icon_image_item(status_group_obj, STATUS_BLUETOOTH_ICON,
                           0x8B949E, LV_SCALE_NONE, &status_ble_label);
    status_proxy_item_obj = status_proxy_item(status_group_obj);
    status_battery_item(status_group_obj);

    status_bar_make_passive(bar);
    update_time_labels(NULL);
    status_bar_update(NULL);
    status_bar_relayout();
    ui_theme_render_end(saved_theme);
}

void app_preview_status_bar_theme(int index)
{
    if(index < 0 || index >= UI_THEME_COUNT) index = -1;
    if(index == status_preview_theme) return;
    status_preview_theme = index;
    if(index == UI_THEME_CUSTOM) ui_theme_render_load_custom();
    if(!status_bar_obj || !lv_obj_is_valid(status_bar_obj)) return;
    /* Reuse the real shared status bar and live hardware state. Rebuild only
     * this subtree so preview-specific chrome, clock and icon visibility all
     * agree while desktop bindings and the committed theme remain untouched. */
    lv_obj_t *parent = lv_obj_get_parent(status_bar_obj);
    lv_obj_delete(status_bar_obj);
    status_bar_obj = NULL;
    create_status_bar(parent);
    lv_obj_move_foreground(status_bar_obj);
}

void app_set_wifi_status(const char *state)
{
    const char *value = state && state[0] ? state : "on";
    int on_main_thread = ui_main_thread_valid &&
                         pthread_equal(pthread_self(), ui_main_thread);

    pthread_mutex_lock(&status_state_lock);
    snprintf(status_wifi_state, sizeof(status_wifi_state), "%s", value);
    if(!on_main_thread) {
        status_bar_update_pending = 1;
    }
    pthread_mutex_unlock(&status_state_lock);
    if(on_main_thread) {
        status_bar_update(NULL);
    } else {
        app_request_fast_refresh();
    }
}

void app_set_ble_status(const char *state)
{
    const char *value = state && state[0] ? state : "offline";
    int on_main_thread = ui_main_thread_valid &&
                         pthread_equal(pthread_self(), ui_main_thread);

    pthread_mutex_lock(&status_state_lock);
    snprintf(status_ble_state, sizeof(status_ble_state), "%s", value);
    if(!on_main_thread) {
        status_bar_update_pending = 1;
    }
    pthread_mutex_unlock(&status_state_lock);
    if(on_main_thread) {
        status_set_label_color(status_ble_label, status_ble_color());
    } else {
        app_request_fast_refresh();
    }
}

void app_refresh_status_bar(void)
{
    if(ui_main_thread_valid && pthread_equal(pthread_self(), ui_main_thread)) {
        status_bar_update(NULL);
        return;
    }
    pthread_mutex_lock(&status_state_lock);
    status_bar_update_pending = 1;
    pthread_mutex_unlock(&status_state_lock);
    app_request_fast_refresh();
}

static lv_obj_t *icon_tile(lv_obj_t *parent, const app_item_t *item,
                           int semantic_index, int x, int y, int w, int h)
{
    lv_obj_t *tile = lv_obj_create(parent);
    int wide_tile = h >= 116;
    int icon_size = !display_orientation_is_landscape() ? 84 : (wide_tile ? 92 : 58);
    int glyph_size = item->page == PAGE_QR_SCANNER ?
                     icon_size * 80 / 100 : icon_size * 128 / 100;
    int icon_y = !display_orientation_is_landscape() ? 16 : (wide_tile ? 8 : 4);
    int name_y = !display_orientation_is_landscape() ? 102 : icon_y + icon_size + (wide_tile ? 10 : 8);
    int name_h = h - name_y - (display_orientation_is_landscape() ? 8 : 0);

    if(name_h < 24) {
        name_h = 24;
    }

    lv_obj_add_style(tile, &style_button, 0);
    lv_obj_add_style(tile, &style_button_pressed, LV_STATE_PRESSED);
    lv_obj_set_pos(tile, x, y);
    lv_obj_set_size(tile, w, h);
    lv_obj_set_style_bg_opa(tile, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(tile, 0, 0);
    if(!display_orientation_is_landscape()) lv_obj_set_style_pad_all(tile, 0, 0);
    lv_obj_set_style_shadow_width(tile, 0, 0);
    lv_obj_clear_flag(tile, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(tile, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_ext_click_area(tile, 6);
    lv_obj_add_event_cb(tile, app_event_cb, LV_EVENT_CLICKED, (void *)(intptr_t)item->page);

    lv_obj_t *icon_box = lv_obj_create(tile);
    lv_obj_add_style(icon_box, &style_icon, 0);
    lv_obj_set_size(icon_box, icon_size, icon_size);
    ui_style_icon_box_for_page(icon_box, semantic_index);
    lv_obj_align(icon_box, LV_ALIGN_TOP_MID, 0, icon_y);
    lv_obj_clear_flag(icon_box, LV_OBJ_FLAG_SCROLLABLE);
    make_click_forwarder(icon_box);

    ui_create_page_icon(icon_box, item->page, item->symbol,
                        wide_tile ? &lv_font_montserrat_36 :
                        &lv_font_montserrat_32,
                        ui_icon_semantic_color(semantic_index), glyph_size);

    lv_obj_t *name = label(tile, ui_tr(item->title),
                           wide_tile ? &lv_font_montserrat_18 :
                           &lv_font_montserrat_16, 0xF2F5F8);
    lv_obj_set_size(name, w - 8, name_h);
    lv_label_set_long_mode(name, LV_LABEL_LONG_DOT);
    lv_obj_set_style_text_align(name, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(name, LV_ALIGN_TOP_MID, 0, name_y);
    make_click_forwarder(name);
    ui_minecraft_grid_label(name);

    return tile;
}

static void set_launcher_chrome(page_id_t page)
{
    status_bar_relayout();
    status_bar_update(NULL);

    if(status_bar_obj) {
        if(page == PAGE_DISPLAY_TEST && !status_bar_shade_overlay) {
            lv_obj_add_flag(status_bar_obj, LV_OBJ_FLAG_HIDDEN);
        } else {
            lv_obj_clear_flag(status_bar_obj, LV_OBJ_FLAG_HIDDEN);
        }
    }
}

static int app_item_requires_keyboard_base(page_id_t page)
{
#if !K230_HIDE_KEYBOARD_BASE_APPS_UNTIL_DETECTED
    (void)page;
    return 0;
#else
    switch(page) {
    case PAGE_BQ25896:
    case PAGE_BATTERY:
    case PAGE_KEYBOARD_TEST:
    case PAGE_XL9555_TEST:
    case PAGE_CELLULAR:
        return 1;
    default:
        return 0;
    }
#endif
}

static int app_item_visible(const app_item_t *item)
{
    if(!item) {
        return 0;
    }
    if(app_item_requires_keyboard_base(item->page) &&
       !ui_extension_keyboard_base_available()) {
        return 0;
    }
    if((item->page == PAGE_LORA || item->page == PAGE_RF_EXPLORER ||
        item->page == PAGE_LORA_FLRC ||
        item->page == PAGE_LORAWAN || item->page == PAGE_MESHTASTIC) &&
       ui_lora_hardware_available() != 1) {
        return 0;
    }
    if(item->page == PAGE_ADSB && !ui_lora_lr2021_available()) {
        return 0;
    }
    return 1;
}

static void create_home_app_grid(lv_obj_t *parent, int cols, int tile_w,
                                 int tile_h, int gap_x, int gap_y)
{
    int visible_index = 0;

    if(cols < 1) {
        cols = 1;
    }

    for(size_t i = 0; i < sizeof(app_items) / sizeof(app_items[0]); i++) {
        int col;
        int row;

        if(!app_item_visible(&app_items[i])) {
            continue;
        }
        col = visible_index % cols;
        row = visible_index / cols;

        icon_tile(parent, &app_items[i], visible_index,
                  col * (tile_w + gap_x),
                  row * (tile_h + gap_y), tile_w, tile_h);
        visible_index++;
    }
}

static void home_summary_create(lv_obj_t *parent, int x, int y, int w,
                                int h, int compact)
{
    lv_obj_t *summary = lv_obj_create(parent);
    lv_obj_t *battery_caption;
    lv_obj_t *battery_track;
    lv_obj_t *ip_caption;
    int battery_y = compact ? 27 : h - 87;
    int track_y = compact ? 55 : h - 44;
    int ip_y = compact ? 64 : h - 30;

    home_summary_portrait = 0;
    home_summary_battery_label = NULL;
    home_summary_ip_label = NULL;
    home_summary_battery_fill = NULL;
    home_summary_weather_icon = NULL;
    home_summary_weather_temperature = NULL;
    home_summary_weather_city = NULL;
    home_summary_battery_icon = NULL;
    home_summary_battery_tip = NULL;
    home_summary_battery_track_width = w;

    lv_obj_set_pos(summary, x, y);
    lv_obj_set_size(summary, w, h);
    lv_obj_set_style_bg_opa(summary, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(summary, 0, 0);
    lv_obj_set_style_pad_all(summary, 0, 0);
    lv_obj_clear_flag(summary, LV_OBJ_FLAG_SCROLLABLE);

    if(!compact) {
        home_summary_weather_icon = ui_weather_icon_create(summary, 112);
        lv_obj_align(home_summary_weather_icon, LV_ALIGN_TOP_MID, 0, 3);
        home_summary_weather_temperature = label(summary, "--",
                                                 &lv_font_montserrat_48,
                                                 0xF2F5F8);
        lv_obj_set_width(home_summary_weather_temperature, w);
        lv_obj_set_style_text_align(home_summary_weather_temperature,
                                    LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_align(home_summary_weather_temperature, LV_ALIGN_TOP_MID, 0, 108);
        home_summary_weather_city = label(summary, "", &lv_font_montserrat_20,
                                          0x8B98A8);
        lv_obj_set_width(home_summary_weather_city, w);
        lv_label_set_long_mode(home_summary_weather_city, LV_LABEL_LONG_DOT);
        lv_obj_set_style_text_align(home_summary_weather_city, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_align(home_summary_weather_city, LV_ALIGN_TOP_MID, 0, 168);
    }

    lv_obj_t *battery_row = lv_obj_create(summary);
    lv_obj_remove_style_all(battery_row);
    lv_obj_set_pos(battery_row, 0, battery_y);
    lv_obj_set_size(battery_row, w, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(battery_row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(battery_row, LV_FLEX_ALIGN_START,
                          LV_FLEX_ALIGN_END, LV_FLEX_ALIGN_START);
    lv_obj_set_style_pad_column(battery_row, 8, 0);
    if(!compact) {
        lv_obj_set_style_pad_column(battery_row, 28, LV_STATE_USER_1);
        ui_christmas_state(battery_row);
        ui_iphone_glass_state(battery_row);
        lv_obj_set_style_pad_column(battery_row, 28, LV_STATE_USER_2);
    }
    lv_obj_clear_flag(battery_row, LV_OBJ_FLAG_SCROLLABLE);

    home_summary_battery_label = label(battery_row, "--%",
                                       compact ? &lv_font_montserrat_18 :
                                       &lv_font_montserrat_28, 0x25C281);

    battery_caption = label(battery_row, "BATTERY",
                            &lv_font_montserrat_12, 0x8B98A8);
    /* These product labels are fixed English in every UI language. */
    lv_label_set_text(battery_caption, "BATTERY");
    lv_obj_set_style_translate_y(battery_caption, compact ? -3 : -6, 0);
    if(compact) {
        home_summary_battery_icon = lv_obj_create(summary);
        lv_obj_set_pos(home_summary_battery_icon, w - 23, battery_y + 5);
        lv_obj_set_size(home_summary_battery_icon, 20, 12);
        lv_obj_set_style_bg_opa(home_summary_battery_icon, LV_OPA_TRANSP, 0);
        lv_obj_set_style_border_width(home_summary_battery_icon, 1, 0);
        lv_obj_set_style_border_color(home_summary_battery_icon, lv_color_hex(0x25C281), 0);
        lv_obj_set_style_radius(home_summary_battery_icon, 3, 0);
        lv_obj_clear_flag(home_summary_battery_icon, LV_OBJ_FLAG_SCROLLABLE);
        home_summary_battery_tip = lv_obj_create(summary);
        lv_obj_set_pos(home_summary_battery_tip, w - 3, battery_y + 8);
        lv_obj_set_size(home_summary_battery_tip, 3, 6);
        lv_obj_set_style_bg_color(home_summary_battery_tip, lv_color_hex(0x25C281), 0);
        lv_obj_set_style_bg_opa(home_summary_battery_tip, LV_OPA_COVER, 0);
        lv_obj_set_style_border_width(home_summary_battery_tip, 0, 0);
        lv_obj_set_style_radius(home_summary_battery_tip, 1, 0);
        lv_obj_clear_flag(home_summary_battery_tip, LV_OBJ_FLAG_SCROLLABLE);
    }

    battery_track = lv_obj_create(summary);
    lv_obj_set_size(battery_track, w, 5);
    lv_obj_set_pos(battery_track, 0, track_y);
    lv_obj_set_style_bg_color(battery_track, lv_color_hex(0x293440), 0);
    lv_obj_set_style_bg_opa(battery_track, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(battery_track, 0, 0);
    lv_obj_set_style_radius(battery_track, LV_RADIUS_CIRCLE, 0);
    lv_obj_clear_flag(battery_track,
                      LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);

    home_summary_battery_fill = lv_obj_create(summary);
    lv_obj_set_size(home_summary_battery_fill, 0, 5);
    lv_obj_set_pos(home_summary_battery_fill, 0, track_y);
    lv_obj_add_flag(home_summary_battery_fill, LV_OBJ_FLAG_HIDDEN);
    lv_obj_set_style_bg_color(home_summary_battery_fill,
                              lv_color_hex(0x25C281), 0);
    lv_obj_set_style_bg_opa(home_summary_battery_fill, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(home_summary_battery_fill, 0, 0);
    lv_obj_set_style_radius(home_summary_battery_fill, LV_RADIUS_CIRCLE, 0);
    lv_obj_clear_flag(home_summary_battery_fill,
                      LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);

    ip_caption = label(summary, "IP ADDRESS",
                       compact ? &lv_font_montserrat_12 : &lv_font_montserrat_14,
                       0x8B98A8);
    lv_label_set_text(ip_caption, "IP ADDRESS");
    lv_obj_align(ip_caption, LV_ALIGN_TOP_LEFT, 0, ip_y);

    home_summary_ip_label = label(summary, "--",
                                   compact ? &lv_font_montserrat_12 : &lv_font_montserrat_16,
                                   0xF2F5F8);
    if(!compact) {
        ui_christmas_font(ip_caption, &lv_font_montserrat_14, &lv_font_montserrat_12);
        ui_iphone_glass_font(ip_caption, &lv_font_montserrat_12);
        ui_christmas_font(home_summary_ip_label, &lv_font_montserrat_16, &lv_font_montserrat_12);
        ui_iphone_glass_font(home_summary_ip_label, &lv_font_montserrat_12);
        lv_obj_set_style_text_font(ip_caption, &lv_font_montserrat_12, LV_STATE_USER_3);
        lv_obj_set_style_text_font(home_summary_ip_label, &lv_font_montserrat_12, LV_STATE_USER_3);
        ui_retro_theme_state(ip_caption);
        ui_retro_theme_state(home_summary_ip_label);
    }
    lv_obj_set_width(home_summary_ip_label, w - (compact ? 68 : 100));
    lv_obj_set_style_text_align(home_summary_ip_label, LV_TEXT_ALIGN_RIGHT, 0);
    lv_label_set_long_mode(home_summary_ip_label, LV_LABEL_LONG_CLIP);
    lv_obj_align(home_summary_ip_label, LV_ALIGN_TOP_RIGHT, 0, ip_y - 1);
    if(compact) {
        /* A separate value line fits long IPv4 addresses with large fonts. */
        lv_obj_set_style_width(home_summary_ip_label, w, LV_STATE_USER_2);
        lv_obj_set_style_translate_y(home_summary_ip_label, 28, LV_STATE_USER_2);
        lv_obj_set_style_height(summary, h + 24, LV_STATE_USER_2);
        ui_iphone_glass_state(summary);
        ui_iphone_glass_state(home_summary_ip_label);
        lv_obj_set_style_width(home_summary_ip_label, w, LV_STATE_USER_3);
        lv_obj_set_style_translate_y(home_summary_ip_label, 24, LV_STATE_USER_3);
        lv_obj_set_style_height(summary, h + 24, LV_STATE_USER_3);
        ui_retro_theme_state(summary);
        ui_retro_theme_state(home_summary_ip_label);
    }
    if(!compact) {
        ui_weather_bind_summary(home_summary_weather_icon,
                                home_summary_weather_temperature,
                                home_summary_weather_city);
    }
}

static void home_summary_refresh(void)
{
    char ip[64];
    int battery_soc = 0;
    bool battery_available = app_get_battery_soc_cached(&battery_soc) == 0;
    int battery_width = 0;

    if(!home_summary_ip_label && !home_summary_battery_label) {
        return;
    }

    char active_iface[64];
    ui_network_active_ipv4(active_iface,sizeof(active_iface),ip,sizeof(ip));

    if(battery_available) {
        battery_width = home_summary_battery_track_width * battery_soc / 100;
    }
    uint32_t color = !battery_available ? 0x8B98A8 :
                     battery_soc <= 15 ? 0xEF4D5A : 0x25C281;
    if(home_summary_battery_label && lv_obj_is_valid(home_summary_battery_label)) {
        char battery_text[12] = "--%";
        if(battery_available) {
            snprintf(battery_text, sizeof(battery_text), "%d%%", battery_soc);
        }
        lv_label_set_text(home_summary_battery_label, battery_text);
        lv_obj_set_style_text_color(home_summary_battery_label, lv_color_hex(color), 0);
    }

    if(home_summary_battery_fill &&
       lv_obj_is_valid(home_summary_battery_fill)) {
        lv_obj_set_width(home_summary_battery_fill, battery_width);
        lv_obj_set_flag(home_summary_battery_fill, LV_OBJ_FLAG_HIDDEN, battery_width == 0);
    }
    if(home_summary_battery_icon && lv_obj_is_valid(home_summary_battery_icon)) {
        lv_obj_set_style_border_color(home_summary_battery_icon, lv_color_hex(color), 0);
    }
    if(home_summary_battery_tip && lv_obj_is_valid(home_summary_battery_tip)) {
        lv_obj_set_style_bg_color(home_summary_battery_tip, lv_color_hex(color), 0);
    }
    if(home_summary_ip_label && lv_obj_is_valid(home_summary_ip_label)) {
        if(home_summary_portrait)
            lv_label_set_text_fmt(home_summary_ip_label, "IP ADDRESS  %s", ip);
        else
            lv_label_set_text(home_summary_ip_label, ip);
    }
}

static void create_home(lv_obj_t *scr)
{
    int logical_w = display_logical_width();
    int logical_h = display_logical_height();
    int landscape = display_orientation_is_landscape();
    int margin = 24;
    int top = STATUS_BAR_H + 16;

    home_temp_value_label = NULL;
    home_power_source_value_label = NULL;
    home_power_draw_value_label = NULL;
    home_eth_title_label = NULL;
    home_eth_value_label = NULL;
    home_temp_badge = NULL;
    home_power_source_badge = NULL;
    home_power_draw_badge = NULL;
    home_eth_badge = NULL;
    home_eth_badge_text_label = NULL;
    home_summary_portrait = 0;
    home_summary_battery_label = NULL;
    home_summary_ip_label = NULL;
    home_summary_battery_fill = NULL;

    if(landscape) {
        int gap = 18;
        int left_w = logical_w / 4;
        int body_h = logical_h - top - margin;
        int grid_x;
        int grid_w;
        int grid_inner_w;
        int tile_w;
        int tile_h = 142;
        int gap_x = 14;
        int gap_y = 0;
        int app_pad = 10;
        int cols;

        if(left_w < 300) {
            left_w = 300;
        }
        if(left_w > 344) {
            left_w = 344;
        }
        if(body_h < 300) {
            body_h = logical_h - top - 8;
        }

        grid_x = margin + left_w + gap;
        grid_w = logical_w - grid_x - margin;
        if(grid_w < 520) {
            grid_w = logical_w - margin * 2;
            grid_x = margin;
            left_w = 0;
        }

        grid_inner_w = grid_w - app_pad * 2;
        if(grid_inner_w < 480) {
            grid_inner_w = grid_w;
            app_pad = 0;
        }

        /* Share three complete rows across skins. Keep row four below the
         * viewport instead of covering its icons with a theme-specific footer. */
        gap_y = (body_h - app_pad * 2 - tile_h * 3) / 2;
        if(gap_y < 0) {
            gap_y = 0;
        }

        cols = grid_inner_w >= 740 ? 5 : 4;
        tile_w = (grid_inner_w - (cols - 1) * gap_x) / cols;
        if(tile_w < 96) {
            tile_w = 96;
        }

        if(left_w > 0) {
            lv_obj_t *dash = panel(scr, margin, top, left_w, body_h);
            lv_obj_set_style_bg_color(dash, lv_color_hex(0x171F28), 0);
            lv_obj_set_style_border_color(dash, lv_color_hex(0x293440), 0);
            lv_obj_set_style_shadow_width(dash, 0, 0);
            lv_obj_set_style_pad_all(dash, 0, 0);
            ui_christmas_radius(dash, 8, 16);
            lv_obj_clear_flag(dash, LV_OBJ_FLAG_SCROLLABLE);

            home_time_label = NULL;
            ui_christmas_dashboard(dash);
            ui_retro_theme_dashboard(dash);
            ui_iphone_glass_surface(dash, 0);

            lv_obj_t *kicker = label(dash, "T-DISPLAY-K230",
                                     &lv_font_montserrat_16, 0x8B98A8);
            lv_obj_align(kicker, LV_ALIGN_TOP_LEFT, 22, 16);
            ui_christmas_font(kicker, &lv_font_montserrat_16, &lv_font_montserrat_12);
            ui_iphone_glass_font(kicker, &lv_font_montserrat_12);
            lv_obj_set_style_text_color(kicker, lv_color_hex(0xF5A524), LV_STATE_USER_1);
            ui_christmas_state(kicker);
            lv_obj_set_style_text_opa(kicker, LV_OPA_TRANSP, LV_STATE_USER_3);
            ui_retro_theme_state(kicker);

            lv_obj_t *name = label(dash, "K230", &lv_font_montserrat_40,
                                   0xF2F5F8);
            lv_obj_align(name, LV_ALIGN_TOP_LEFT, 22, 40);
            ui_christmas_font(name, &lv_font_montserrat_40, &lv_font_montserrat_32);
            ui_iphone_glass_font(name, &lv_font_montserrat_32);
            lv_obj_set_style_text_font(name, &lv_font_montserrat_32, LV_STATE_USER_3);
            lv_obj_set_style_translate_y(name, -13, LV_STATE_USER_3);
            ui_retro_theme_state(name);

            date_label = label(dash, "--", &lv_font_montserrat_20, 0x8B98A8);
            lv_obj_set_width(date_label, left_w - 44);
            lv_label_set_long_mode(date_label, LV_LABEL_LONG_DOT);
            lv_obj_align(date_label, LV_ALIGN_TOP_LEFT, 22, 91);
            lv_obj_set_style_translate_y(date_label, -11, LV_STATE_USER_1);
            ui_christmas_state(date_label);
            ui_christmas_font(date_label, &lv_font_montserrat_20, &lv_font_montserrat_16);
            ui_iphone_glass_font(date_label, &lv_font_montserrat_16);
            lv_obj_set_style_translate_y(date_label, -11, LV_STATE_USER_2);
            lv_obj_set_style_translate_y(date_label, -11, LV_STATE_USER_3);
            lv_obj_set_style_text_font(date_label, &lv_font_montserrat_16, LV_STATE_USER_3);
            ui_retro_theme_state(date_label);

            home_summary_create(dash, 22, 122, left_w - 44, body_h - 130, 0);
            home_summary_refresh();
            ui_minecraft_home_bind(scr, dash, home_summary_weather_icon,
                                   home_summary_weather_temperature, home_summary_weather_city);
        } else {
            home_time_label = NULL;
            date_label = NULL;
        }

        lv_obj_t *apps = scroll_region(scr, grid_x, top, grid_w, body_h);
        lv_obj_set_style_bg_color(apps, lv_color_hex(0x0B0F14), 0);
        lv_obj_set_style_bg_opa(apps, LV_OPA_COVER, 0);
        lv_obj_set_style_radius(apps, 8, 0);
        lv_obj_set_style_pad_all(apps, app_pad, 0);
        ui_christmas_grid(apps);
        ui_retro_theme_grid(apps);
        ui_iphone_glass_grid(apps);
        create_home_app_grid(apps, cols, tile_w, tile_h, gap_x, gap_y);
        home_apply_scroll_restore(apps);
        update_time_labels(NULL);
        /* Resolve the translated date after replacing its placeholder so a
         * first render and a live theme round trip choose the same font. */
        if(date_label) {
            lv_obj_set_style_text_font(date_label, &lv_font_montserrat_16, LV_STATE_USER_3);
            ui_retro_theme_state(date_label);
        }
        home_telemetry_timer = lv_timer_create(home_telemetry_timer_cb,
                                               3000, NULL);
        return;
    }

    top += 24;
    {
        int dash_w = logical_w - margin * 2;
        int dash_h = 156;
        int apps_y = top + dash_h + 8;
        int apps_h = logical_h - apps_y - margin;
        int tile_w = (dash_w - 2 * 12) / 3;
        lv_obj_t *dash = panel(scr, margin, top, dash_w, dash_h);
        lv_obj_set_style_bg_color(dash, lv_color_hex(0x171F28), 0);
        lv_obj_set_style_border_color(dash, lv_color_hex(0x293440), 0);
        lv_obj_set_style_shadow_width(dash, 0, 0);
        lv_obj_set_style_pad_all(dash, 0, 0);
        lv_obj_set_style_radius(dash, 8, 0);
        lv_obj_clear_flag(dash, LV_OBJ_FLAG_SCROLLABLE);
        ui_christmas_dashboard(dash);
        ui_retro_theme_dashboard(dash);
        ui_iphone_glass_surface(dash, 0);
        home_time_label = NULL;
        home_summary_portrait = 1;
        home_summary_battery_icon = home_summary_battery_tip = NULL;

        lv_obj_t *kicker = label(dash, "T-DISPLAY-K230",
                                 &lv_font_montserrat_14, 0x25C281);
        lv_obj_align(kicker, LV_ALIGN_TOP_LEFT, 22, 28);
        lv_obj_t *name = label(dash, "K230", &lv_font_montserrat_36, 0xF2F5F8);
        lv_obj_align(name, LV_ALIGN_TOP_LEFT, 22, 50);

        home_summary_weather_icon = ui_weather_icon_create(dash, 80);
        lv_obj_set_pos(home_summary_weather_icon, dash_w * 40 / 100, 17);
        home_summary_weather_temperature = label(dash, "--", &lv_font_montserrat_32, 0xF2F5F8);
        lv_obj_set_pos(home_summary_weather_temperature, dash_w * 58 / 100, 27);
        home_summary_weather_city = label(dash, "", &lv_font_montserrat_16, 0x25C281);
        lv_obj_set_pos(home_summary_weather_city, dash_w * 58 / 100, 70);
        lv_obj_set_width(home_summary_weather_city, dash_w * 42 / 100 - 22);
        lv_obj_set_height(home_summary_weather_city, lv_obj_get_style_text_font(home_summary_weather_city, 0)->line_height);
        lv_label_set_long_mode(home_summary_weather_city, LV_LABEL_LONG_DOT);

        /* Reserve separate columns: long localized dates cannot cover the IP. */
        date_label = label(dash, "--", &lv_font_montserrat_18, 0xF2F5F8);
        lv_obj_set_width(date_label, dash_w * 39 / 100 - 22);
        lv_obj_set_height(date_label, lv_obj_get_style_text_font(date_label, 0)->line_height);
        lv_label_set_long_mode(date_label, LV_LABEL_LONG_DOT);
        lv_obj_align(date_label, LV_ALIGN_TOP_LEFT, 22, 112);
        home_summary_ip_label = label(dash, "IP ADDRESS  --", &lv_font_montserrat_18, 0xF2F5F8);
        lv_obj_set_width(home_summary_ip_label, dash_w * 61 / 100 - 30);
        lv_obj_set_height(home_summary_ip_label, lv_obj_get_style_text_font(home_summary_ip_label, 0)->line_height);
        lv_label_set_long_mode(home_summary_ip_label, LV_LABEL_LONG_DOT);
        lv_obj_set_style_text_align(home_summary_ip_label, LV_TEXT_ALIGN_RIGHT, 0);
        lv_obj_align(home_summary_ip_label, LV_ALIGN_TOP_RIGHT, -22, 112);
        home_summary_refresh();
        ui_weather_bind_summary(home_summary_weather_icon, home_summary_weather_temperature, home_summary_weather_city);

        lv_obj_t *apps = scroll_region(scr, margin, apps_y, dash_w, apps_h);
        lv_obj_set_style_bg_color(apps, lv_color_hex(0x0B0F14), 0);
        lv_obj_set_style_bg_opa(apps, LV_OPA_COVER, 0);
        lv_obj_set_style_radius(apps, 8, 0);
        lv_obj_set_style_pad_all(apps, 0, 0);
        ui_christmas_grid(apps);
        ui_retro_theme_grid(apps);
        ui_iphone_glass_grid(apps);
        /* Seven complete rows fill the native portrait viewport. Row eight
         * starts beyond the clip, including the glass icon's shadow. */
        int tile_h = 132;
        int gap_y = (apps_h - tile_h * 7) / 6;
        if(gap_y < 0) gap_y = 0;
        create_home_app_grid(apps, 3, tile_w, tile_h, 12, gap_y);
        home_apply_scroll_restore(apps);
    }

    update_time_labels(NULL);
    if(date_label) {
        lv_obj_set_style_text_font(date_label, &lv_font_montserrat_18, LV_STATE_USER_3);
        ui_retro_theme_state(date_label);
    }
    home_telemetry_timer = lv_timer_create(home_telemetry_timer_cb, 3000, NULL);
}

static void create_header(lv_obj_t *scr, const char *title)
{
    int title_x = 108;
    int landscape = display_logical_width() > display_logical_height();

    if(!app_edge_back_enabled()) {
        lv_obj_t *back = lv_obj_create(scr);
        lv_obj_add_style(back, &style_button, 0);
        lv_obj_add_style(back, &style_button_pressed, LV_STATE_PRESSED);
        lv_obj_set_pos(back, 24, 74);
        lv_obj_set_size(back, 64, 54);
        lv_obj_clear_flag(back, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_add_flag(back, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_set_ext_click_area(back, 8);
        lv_obj_add_event_cb(back, back_event_cb, LV_EVENT_CLICKED, NULL);

        lv_obj_t *back_icon = label(back, LV_SYMBOL_LEFT,
                                    &lv_font_montserrat_24, 0xF2F5F8);
        lv_obj_center(back_icon);
        make_click_forwarder(back_icon);
    } else {
        title_x = 24;
    }

    if(!landscape) {
        lv_obj_t *page_title = label(scr, title, &lv_font_montserrat_28,
                                     0xF2F5F8);
        lv_obj_align(page_title, LV_ALIGN_TOP_LEFT, title_x, 82);
    }
}

static void info_row(lv_obj_t *parent, int y, const char *name, const char *value,
                     uint32_t value_color)
{
    lv_obj_t *left = label(parent, name, &lv_font_montserrat_18, 0x9AA4AF);
    lv_obj_align(left, LV_ALIGN_TOP_LEFT, 0, y);

    lv_obj_t *right = label(parent, value, &lv_font_montserrat_20, value_color);
    lv_obj_set_width(right, 260);
    lv_label_set_long_mode(right, LV_LABEL_LONG_DOT);
    lv_obj_set_style_text_align(right, LV_TEXT_ALIGN_RIGHT, 0);
    lv_obj_align(right, LV_ALIGN_TOP_RIGHT, 0, y - 2);
}

static void info_row_with_side_gap(lv_obj_t *parent, int y, const char *name,
                                   const char *value, uint32_t value_color,
                                   int side_gap)
{
    int parent_w = parent ? lv_obj_get_width(parent) : page_body_width();
    int value_w;
    lv_obj_t *left;
    lv_obj_t *right;

    if(parent_w <= 0) {
        parent_w = page_body_width();
    }
    if(side_gap < 0) {
        side_gap = 0;
    }
    value_w = parent_w - side_gap * 2 - 190;
    if(value_w < 260) {
        value_w = 260;
    }

    left = label(parent, name, &lv_font_montserrat_18, 0x9AA4AF);
    lv_obj_align(left, LV_ALIGN_TOP_LEFT, side_gap, y);

    right = label(parent, value, &lv_font_montserrat_20, value_color);
    lv_obj_set_width(right, value_w);
    lv_label_set_long_mode(right, LV_LABEL_LONG_DOT);
    lv_obj_set_style_text_align(right, LV_TEXT_ALIGN_RIGHT, 0);
    lv_obj_align(right, LV_ALIGN_TOP_RIGHT, -side_gap, y - 2);
}

static lv_obj_t *command_button(lv_obj_t *parent, int x, int y, int w, const char *text,
                                uint32_t color)
{
    lv_obj_t *btn = lv_obj_create(parent);
    int fit_w = w == 488 ? ui_fit_width(parent, x, w) : w;

    lv_obj_add_style(btn, &style_button, 0);
    lv_obj_add_style(btn, &style_button_pressed, LV_STATE_PRESSED);
    lv_obj_set_style_bg_color(btn, lv_color_hex(0x202832), 0);
    lv_obj_set_pos(btn, x, y);
    lv_obj_set_size(btn, fit_w, 60);
    lv_obj_clear_flag(btn, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(btn, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_ext_click_area(btn, 6);
    ui_haptic_bind_touch(btn);

    lv_obj_t *lbl = label(btn, text, &lv_font_montserrat_18, color);
    lv_obj_center(lbl);
    make_click_forwarder(lbl);
    return btn;
}

static lv_obj_t *settings_nav_row(lv_obj_t *parent, int y, const char *symbol,
                                  const char *title, const char *subtitle,
                                  uint32_t color, page_id_t page)
{
    lv_obj_t *row = lv_obj_create(parent);
    int row_w = ui_fit_width(parent, 0, 520);

    (void)color;

    lv_obj_add_style(row, &style_button, 0);
    lv_obj_add_style(row, &style_button_pressed, LV_STATE_PRESSED);
    lv_obj_set_pos(row, 0, y);
    lv_obj_set_size(row, row_w, 94);
    lv_obj_clear_flag(row, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(row, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_ext_click_area(row, 6);
    lv_obj_add_event_cb(row, app_event_cb, LV_EVENT_CLICKED,
                        (void *)(intptr_t)page);

    lv_obj_t *icon_box = lv_obj_create(row);
    lv_obj_add_style(icon_box, &style_icon, 0);
    lv_obj_set_size(icon_box, 54, 54);
    lv_obj_align(icon_box, LV_ALIGN_LEFT_MID, 0, 0);
    ui_style_icon_box_for_page(icon_box, (int)page);
    lv_obj_clear_flag(icon_box, LV_OBJ_FLAG_SCROLLABLE);
    make_click_forwarder(icon_box);

    ui_create_page_icon(icon_box, page, symbol, &lv_font_montserrat_22,
                        ui_icon_semantic_color((int)page), 54);

    lv_obj_t *name = label(row, title, &lv_font_montserrat_20, 0xF2F5F8);
    lv_obj_align(name, LV_ALIGN_TOP_LEFT, 76, 14);
    make_click_forwarder(name);

    lv_obj_t *detail = label(row, subtitle, &lv_font_montserrat_16, 0x9AA4AF);
    lv_obj_set_width(detail, row_w > 160 ? row_w - 160 : 360);
    lv_label_set_long_mode(detail, LV_LABEL_LONG_DOT);
    lv_obj_align(detail, LV_ALIGN_TOP_LEFT, 76, 48);
    make_click_forwarder(detail);

    lv_obj_t *arrow = label(row, LV_SYMBOL_RIGHT, &lv_font_montserrat_18, 0x9AA4AF);
    lv_obj_align(arrow, LV_ALIGN_RIGHT_MID, 0, 0);
    make_click_forwarder(arrow);
    return row;
}

static void network_update_page(void)
{
    wifi_ap_info_t aps[NET_MAX_APS];
    int count;
    int selected;
    int scan_busy;
    int connect_busy;
    char status[NET_STATUS_MAX];
    char wifi_state[96];
    char wifi_ip[64];
    char eth_state[96];
    char eth_ip[64];
    uint32_t wifi_color = 0x9AA4AF;
    uint32_t eth_color = 0x9AA4AF;

    if(!network_status_label) {
        return;
    }

    read_iface_state(NET_WIFI_IFACE, wifi_state, sizeof(wifi_state), &wifi_color);
    read_iface_state(NET_ETH_IFACE, eth_state, sizeof(eth_state), &eth_color);
    read_iface_ip(NET_WIFI_IFACE, wifi_ip, sizeof(wifi_ip));
    read_iface_ip(NET_ETH_IFACE, eth_ip, sizeof(eth_ip));

    pthread_mutex_lock(&network_lock);
    memcpy(aps, network_aps, sizeof(aps));
    count = network_ap_count;
    selected = network_selected_ap;
    scan_busy = network_scan_busy;
    connect_busy = network_connect_busy;
    snprintf(status, sizeof(status), "%s", network_status_text);
    network_result_ready = 0;
    pthread_mutex_unlock(&network_lock);

    if(network_wifi_state_label) {
        lv_label_set_text(network_wifi_state_label, wifi_state);
        lv_obj_set_style_text_color(network_wifi_state_label, lv_color_hex(wifi_color), 0);
    }
    if(network_wifi_ip_label) {
        lv_label_set_text(network_wifi_ip_label, wifi_ip);
    }
    if(network_eth_state_label) {
        lv_label_set_text(network_eth_state_label, eth_state);
        lv_obj_set_style_text_color(network_eth_state_label, lv_color_hex(eth_color), 0);
    }
    if(network_eth_ip_label) {
        lv_label_set_text(network_eth_ip_label, eth_ip);
    }
    if(network_status_label) {
        if(scan_busy) {
            lv_label_set_text(network_status_label, "Scanning WiFi...");
        } else if(connect_busy) {
            lv_label_set_text(network_status_label, "Connecting WiFi...");
        } else {
            lv_label_set_text(network_status_label, status);
        }
    }
    if(network_selected_label) {
        lv_label_set_text(network_selected_label,
                          selected >= 0 && selected < count ?
                          aps[selected].ssid : "No network selected");
    }

    for(int i = 0; i < NET_MAX_APS; i++) {
        char meta[128];
        uint32_t row_color;

        if(!network_ap_btn[i] || !network_ap_title[i] || !network_ap_meta[i]) {
            continue;
        }

        if(i < count) {
            lv_obj_clear_flag(network_ap_btn[i], LV_OBJ_FLAG_HIDDEN);
            lv_label_set_text(network_ap_title[i], aps[i].ssid);
            snprintf(meta, sizeof(meta), "%s  %s  %s",
                     aps[i].security[0] ? aps[i].security : "Open",
                     aps[i].quality[0] ? aps[i].quality : "--",
                     aps[i].signal[0] ? aps[i].signal : "");
            lv_label_set_text(network_ap_meta[i], meta);
            row_color = i == selected ? 0x1E3A2F : 0x151B22;
            lv_obj_set_style_bg_color(network_ap_btn[i], lv_color_hex(row_color), 0);
        } else {
            lv_label_set_text(network_ap_title[i], i == 0 ? "No scan results" : "");
            lv_label_set_text(network_ap_meta[i], i == 0 ? "Tap Scan" : "");
            lv_obj_set_style_bg_color(network_ap_btn[i], lv_color_hex(0x151B22), 0);
            if(i > 0) {
                lv_obj_add_flag(network_ap_btn[i], LV_OBJ_FLAG_HIDDEN);
            } else {
                lv_obj_clear_flag(network_ap_btn[i], LV_OBJ_FLAG_HIDDEN);
            }
        }
    }
}

static void network_timer_cb(lv_timer_t *timer)
{
    (void)timer;
    network_update_page();
}

static void wifi_scan_event_cb(lv_event_t *event)
{
    pthread_t thread;
    int start_thread = 0;

    (void)event;

    pthread_mutex_lock(&network_lock);
    if(!network_scan_busy && !network_connect_busy) {
        network_scan_busy = 1;
        network_set_status_locked("Scanning WiFi...");
        start_thread = 1;
    }
    pthread_mutex_unlock(&network_lock);

    if(start_thread) {
        if(pthread_create(&thread, NULL, wifi_scan_thread_cb, NULL) == 0) {
            pthread_detach(thread);
        } else {
            pthread_mutex_lock(&network_lock);
            network_scan_busy = 0;
            network_set_status_locked("Scan thread failed");
            pthread_mutex_unlock(&network_lock);
        }
    }

    network_update_page();
    request_fast_refresh();
}

static void wifi_ap_event_cb(lv_event_t *event)
{
    int index = (int)(intptr_t)lv_event_get_user_data(event);
    int valid = 0;

    pthread_mutex_lock(&network_lock);
    if(index >= 0 && index < network_ap_count) {
        network_selected_ap = index;
        snprintf(network_selected_ssid, sizeof(network_selected_ssid), "%s",
                 network_aps[index].ssid);
        network_set_status_locked("Selected %s", network_selected_ssid);
        valid = 1;
    }
    pthread_mutex_unlock(&network_lock);

    if(valid && network_password_ta) {
        lv_obj_send_event(network_password_ta, LV_EVENT_FOCUSED, NULL);
    }

    network_update_page();
    request_fast_refresh();
}

static void legacy_network_password_submit_cb(const char *password,
                                              void *user_data)
{
    (void)user_data;
    if(network_password_ta && lv_obj_is_valid(network_password_ta)) {
        lv_textarea_set_text(network_password_ta, password ? password : "");
    }
    network_update_page();
    request_fast_refresh();
}

static void wifi_connect_event_cb(lv_event_t *event)
{
    wifi_connect_request_t *req;
    pthread_t thread;
    const char *password = "";

    (void)event;

    req = calloc(1, sizeof(*req));
    if(!req) {
        pthread_mutex_lock(&network_lock);
        network_set_status_locked("No memory for WiFi connect");
        pthread_mutex_unlock(&network_lock);
        return;
    }

    if(network_password_ta) {
        password = lv_textarea_get_text(network_password_ta);
    }

    pthread_mutex_lock(&network_lock);
    if(network_selected_ap < 0 || network_selected_ap >= network_ap_count) {
        network_set_status_locked("Select a WiFi network first");
        pthread_mutex_unlock(&network_lock);
        free(req);
        network_update_page();
        return;
    }
    if(network_scan_busy || network_connect_busy) {
        pthread_mutex_unlock(&network_lock);
        free(req);
        return;
    }

    snprintf(req->ssid, sizeof(req->ssid), "%s", network_aps[network_selected_ap].ssid);
    snprintf(req->password, sizeof(req->password), "%s", password ? password : "");
    network_connect_busy = 1;
    network_set_status_locked("Connecting to %s", req->ssid);
    pthread_mutex_unlock(&network_lock);

    if(pthread_create(&thread, NULL, wifi_connect_thread_cb, req) == 0) {
        pthread_detach(thread);
    } else {
        pthread_mutex_lock(&network_lock);
        network_connect_busy = 0;
        network_set_status_locked("Connect thread failed");
        pthread_mutex_unlock(&network_lock);
        free(req);
    }

    network_update_page();
    request_fast_refresh();
}

static void wifi_password_event_cb(lv_event_t *event)
{
    lv_event_code_t code = lv_event_get_code(event);
    ui_input_dialog_config_t config = {0};
    const char *initial = "";
    int encrypted = 1;

    if(code != LV_EVENT_FOCUSED && code != LV_EVENT_CLICKED) {
        return;
    }

    if(network_password_ta) {
        initial = lv_textarea_get_text(network_password_ta);
    }
    pthread_mutex_lock(&network_lock);
    if(network_selected_ap >= 0 && network_selected_ap < network_ap_count) {
        encrypted = network_aps[network_selected_ap].encrypted;
    }
    pthread_mutex_unlock(&network_lock);

    config.title = "Wi-Fi password";
    config.placeholder = "Password, empty for open WiFi";
    config.initial_text = initial;
    config.password_mode = 1;
    config.max_length = NET_PASS_MAX - 1U;
    config.min_length = encrypted ? 8U : 0U;
    config.min_length_text = "Password must be at least 8 chars";
    config.submit_cb = legacy_network_password_submit_cb;
    config.submit_text = "OK";
    config.cancel_text = "Cancel";
    ui_input_dialog_open(&config);
}

static void display_brightness_event_cb(lv_event_t *event)
{
    lv_obj_t *slider = lv_event_get_target(event);
    int percent = (int)lv_slider_get_value(slider);
    int value = (percent * backlight_max_value + 50) / 100;
    char text[64];

    if(write_backlight_value(value) == 0) {
        char pref_value[24];

        if(backlight_current_value != value) {
            lv_slider_set_value(slider, (backlight_current_value * 100 + backlight_max_value / 2) / backlight_max_value, LV_ANIM_OFF);
        }
        snprintf(pref_value, sizeof(pref_value), "%d", backlight_current_value);
        ui_prefs_set(DISPLAY_BRIGHTNESS_PREF_KEY, pref_value);
        snprintf(text, sizeof(text), "%d%%", (backlight_current_value * 100 + backlight_max_value / 2) / backlight_max_value);
    } else {
        snprintf(text, sizeof(text), "Backlight device missing");
    }

    if(display_brightness_label) {
        lv_label_set_text(display_brightness_label, text);
    }
}

static void display_style_orientation_button(lv_obj_t *btn, int selected,
                                             uint32_t accent)
{
    uint32_t child_count;

    if(!btn) {
        return;
    }

    lv_obj_set_style_bg_color(btn, lv_color_hex(selected ? accent : 0x202832), 0);
    lv_obj_set_style_border_color(btn, lv_color_hex(selected ? accent : 0x2A3037),
                                  0);

    child_count = lv_obj_get_child_count(btn);
    for(uint32_t i = 0; i < child_count; i++) {
        lv_obj_t *child = lv_obj_get_child(btn, i);
        lv_obj_set_style_text_color(child,
                                    lv_color_hex(selected ? 0xFFFFFF : accent),
                                    0);
    }
}

static void display_update_orientation_controls(void)
{
    static const int rotations[4] = {0, 90, 180, 270};

    if(display_orientation_label) {
        char text[32];

        snprintf(text, sizeof(text), "%d deg", display_rotation_degrees);
        lv_label_set_text(display_orientation_label, text);
        lv_obj_set_style_text_color(display_orientation_label,
                                    lv_color_hex(display_orientation_is_landscape() ?
                                                 0x3DA5FF : 0x25C281),
                                    0);
    }

    for(size_t i = 0; i < 4; i++) {
        display_style_orientation_button(display_rotation_btn[i],
                                         display_rotation_degrees == rotations[i],
                                         i == 0 ? 0x25C281 : 0x3DA5FF);
    }
}

static void display_update_font_controls(void)
{
    static const char *const modes[3] = {"small", "medium", "large"};
    const char *mode = ui_font_size_mode();

    if(display_font_label) {
        lv_label_set_text(display_font_label, ui_tr(ui_font_size_label()));
        lv_obj_set_style_text_color(display_font_label,
                                    lv_color_hex(strcmp(mode, "medium") == 0 ?
                                                 0x25C281 : 0x3DA5FF),
                                    0);
    }

    for(size_t i = 0; i < 3; i++) {
        display_style_orientation_button(display_font_btn[i],
                                         strcmp(mode, modes[i]) == 0,
                                         i == 1 ? 0x25C281 : 0x3DA5FF);
    }
}

static const char *page_transition_label_text(void)
{
    if(strcmp(page_transition_effect, "fade") == 0) {
        return "Fade";
    }
    if(strcmp(page_transition_effect, "slide_left") == 0) {
        return "Left";
    }
    if(strcmp(page_transition_effect, "slide_right") == 0) {
        return "Right";
    }
    if(strcmp(page_transition_effect, "slide_up") == 0) {
        return "Up";
    }
    if(strcmp(page_transition_effect, "cover") == 0) {
        return "Cover";
    }
    return "Off";
}

static void display_update_transition_controls(void)
{
    static const char *const modes[PAGE_TRANSITION_MODE_COUNT] = {
        "off", "fade", "slide_left", "slide_right", "slide_up", "cover",
    };

    if(display_transition_label) {
        lv_label_set_text(display_transition_label,
                          ui_tr(page_transition_label_text()));
        lv_obj_set_style_text_color(display_transition_label,
                                    lv_color_hex(page_transition_enabled() ?
                                                 0x3DA5FF : 0x9AA4AF), 0);
    }

    for(size_t i = 0; i < PAGE_TRANSITION_MODE_COUNT; i++) {
        display_style_orientation_button(display_transition_btn[i],
                                         strcmp(page_transition_effect,
                                                modes[i]) == 0,
                                         i == 0 ? 0x9AA4AF : 0x3DA5FF);
    }
}

static void display_update_timeout_controls(void)
{
    static const int timeouts[DISPLAY_TIMEOUT_MODE_COUNT] = {5, 10, 30, 60, 0};

    display_timeout_load_pref();
    if(display_timeout_label) {
        lv_label_set_text(display_timeout_label,
                          ui_tr(display_timeout_label_text(display_timeout_s)));
        lv_obj_set_style_text_color(display_timeout_label,
                                    lv_color_hex(0x25C281), 0);
    }

    for(size_t i = 0; i < DISPLAY_TIMEOUT_MODE_COUNT; i++) {
        display_style_orientation_button(display_timeout_btn[i],
                                         display_timeout_s == timeouts[i],
                                         timeouts[i] == 0 ? 0x9AA4AF : 0x25C281);
    }
    if(display_auto_off_switch && lv_obj_is_valid(display_auto_off_switch)) {
        if(ui_power_manager_auto_off()) {
            lv_obj_add_state(display_auto_off_switch, LV_STATE_CHECKED);
        } else {
            lv_obj_clear_state(display_auto_off_switch, LV_STATE_CHECKED);
        }
    }
}

static void display_timeout_event_cb(lv_event_t *event)
{
    int seconds = (int)(intptr_t)lv_event_get_user_data(event);

    display_timeout_save_pref(seconds);
    display_update_timeout_controls();
    request_fast_refresh();
}

static void display_update_keyboard_auto_rotate_control(void)
{
    if(!display_keyboard_auto_rotate_switch ||
       !lv_obj_is_valid(display_keyboard_auto_rotate_switch)) {
        return;
    }
    if(ui_extension_keyboard_auto_rotate_enabled()) {
        lv_obj_add_state(display_keyboard_auto_rotate_switch, LV_STATE_CHECKED);
    } else {
        lv_obj_clear_state(display_keyboard_auto_rotate_switch,
                           LV_STATE_CHECKED);
    }
}

static void display_keyboard_auto_rotate_event_cb(lv_event_t *event)
{
    lv_obj_t *sw = lv_event_get_target(event);

    ui_extension_keyboard_set_auto_rotate_enabled(
        sw && lv_obj_has_state(sw, LV_STATE_CHECKED));
    display_update_keyboard_auto_rotate_control();
    request_fast_refresh();
}

static void display_transition_event_cb(lv_event_t *event)
{
    const char *mode = (const char *)lv_event_get_user_data(event);

    page_transition_save_pref(mode);
    display_update_transition_controls();
    request_fast_refresh();
}

static void display_font_size_event_cb(lv_event_t *event)
{
    const char *mode = (const char *)lv_event_get_user_data(event);

    if(!mode) {
        return;
    }

    trace_ui_action("LVGL_DISPLAY_FONT_SIZE", PAGE_DISPLAY);
    ui_set_font_size_mode(mode);
    ui_fonts_apply_theme(main_display);
    display_update_font_controls();
    render_page(current_page, LV_SCREEN_LOAD_ANIM_NONE, 0);
}

static void display_orientation_event_cb(lv_event_t *event)
{
    const char *value = (const char *)lv_event_get_user_data(event);
    int old_degrees;
    int degrees;

    if(!value) {
        return;
    }

    trace_ui_action("LVGL_DISPLAY_ORIENTATION", PAGE_DISPLAY);
    old_degrees = display_rotation_degrees;
    degrees = parse_display_rotation_degrees(value);
    set_display_rotation_degrees(degrees);
    save_runtime_display_orientation();
    touch_trace_log("DISPLAY_ROTATION_RUNTIME degrees=%d persistent=on",
                    display_rotation_degrees);

    apply_display_rotation_change(old_degrees, "display-settings");
}

static uint32_t compact_page_color(page_id_t page)
{
    switch(page) {
    case PAGE_CAMERA:
        return 0x3DA5FF;
    case PAGE_SYSTEM:
        return 0x25C281;
    case PAGE_SETTINGS:
        return 0xF5A524;
    case PAGE_HOME:
        return 0x8B5CF6;
    default:
        return 0x22D3EE;
    }
}

static void create_compact_switch_shell(lv_obj_t *scr)
{
    lv_obj_t *body = panel(scr, 24, 154, 520, 300);

    lv_obj_set_style_bg_color(body, lv_color_hex(0x101418), 0);

    compact_accent = lv_obj_create(body);
    lv_obj_set_pos(compact_accent, 0, 0);
    lv_obj_set_size(compact_accent, 8, 300);
    lv_obj_set_style_bg_opa(compact_accent, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(compact_accent, 0, 0);
    lv_obj_set_style_radius(compact_accent, 4, 0);
    lv_obj_clear_flag(compact_accent, LV_OBJ_FLAG_SCROLLABLE);

    compact_title_label = label(body, "Home", &lv_font_montserrat_32, 0xF2F5F8);
    lv_obj_align(compact_title_label, LV_ALIGN_TOP_LEFT, 28, 20);

    compact_state_label = label(body, "Ready", &lv_font_montserrat_24, 0x25C281);
    lv_obj_align(compact_state_label, LV_ALIGN_TOP_LEFT, 28, 82);

    compact_detail_label = label(body, "Compact refresh diagnostic", &lv_font_montserrat_18, 0x9AA4AF);
    lv_obj_set_width(compact_detail_label, 450);
    lv_label_set_long_mode(compact_detail_label, LV_LABEL_LONG_DOT);
    lv_obj_align(compact_detail_label, LV_ALIGN_TOP_LEFT, 28, 134);

    compact_hint_label = label(body, "Use the dock to switch pages", &lv_font_montserrat_18, 0x9AA4AF);
    lv_obj_set_width(compact_hint_label, 450);
    lv_label_set_long_mode(compact_hint_label, LV_LABEL_LONG_DOT);
    lv_obj_align(compact_hint_label, LV_ALIGN_TOP_LEFT, 28, 190);
}

static void render_compact_switch_page(lv_obj_t *scr, page_id_t page)
{
    char detail[96];
    char hint[96];
    const char *state = "Ready";
    uint32_t state_color = 0x25C281;
    uint32_t accent = compact_page_color(page);

    if(!compact_title_label) {
        create_compact_switch_shell(scr);
    }

    switch(page) {
    case PAGE_HOME:
        snprintf(detail, sizeof(detail), "Static shell active");
        snprintf(hint, sizeof(hint), "R58 updates labels only on page switch");
        break;
    case PAGE_CAMERA:
        state = has_video_node() ? "Camera node present" : "Camera node missing";
        state_color = has_video_node() ? 0x25C281 : 0xF5A524;
        snprintf(detail, sizeof(detail), "Sensor: GC2093");
        snprintf(hint, sizeof(hint), "Preview integration remains Stage 2");
        break;
    case PAGE_SYSTEM:
        snprintf(detail, sizeof(detail), "Board: T-Display K230");
        snprintf(hint, sizeof(hint), "Panel: RM69A10 568x1232");
        break;
    case PAGE_SETTINGS:
        state = "Settings shell";
        state_color = 0xF5A524;
        snprintf(detail, sizeof(detail), "Input: %s", find_input_event() ? find_input_event() : "None");
        snprintf(hint, sizeof(hint), "Autostart enabled by init script");
        break;
    default:
        snprintf(detail, sizeof(detail), "%s page placeholder", page_name(page));
        snprintf(hint, sizeof(hint), "Compact switch diagnostic");
        break;
    }

    lv_obj_set_style_bg_color(compact_accent, lv_color_hex(accent), 0);
    lv_label_set_text(compact_title_label, page_name(page));
    lv_label_set_text(compact_state_label, state);
    lv_obj_set_style_text_color(compact_state_label, lv_color_hex(state_color), 0);
    lv_label_set_text(compact_detail_label, detail);
    lv_label_set_text(compact_hint_label, hint);
}

static void r59_set_info(int row, const char *name, const char *value, uint32_t color)
{
    if(row < 0 || row >= 4 || !r59_info_name[row] || !r59_info_value[row]) {
        return;
    }

    lv_label_set_text(r59_info_name[row], name);
    lv_label_set_text(r59_info_value[row], value);
    lv_obj_set_style_text_color(r59_info_value[row], lv_color_hex(color), 0);
}

static lv_obj_t *r59_action_button(lv_obj_t *parent, int x, const char *text, page_id_t page)
{
    lv_obj_t *btn = lv_obj_create(parent);
    lv_obj_add_style(btn, &style_button, 0);
    lv_obj_add_style(btn, &style_button_pressed, LV_STATE_PRESSED);
    lv_obj_set_pos(btn, x, 168);
    lv_obj_set_size(btn, 220, 62);
    lv_obj_clear_flag(btn, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(btn, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_ext_click_area(btn, 6);
    lv_obj_add_event_cb(btn, app_event_cb, LV_EVENT_CLICKED, (void *)(intptr_t)page);

    lv_obj_t *lbl = label(btn, text, &lv_font_montserrat_18, 0xF2F5F8);
    lv_obj_center(lbl);
    make_click_forwarder(lbl);
    return lbl;
}

static void create_r59_persistent_panel(lv_obj_t *scr)
{
    lv_obj_t *hero = panel(scr, 24, 72, 520, 166);
    lv_obj_t *info = panel(scr, 24, 260, 520, 304);
    lv_obj_t *actions = panel(scr, 24, 590, 520, 268);

    lv_obj_set_style_bg_color(hero, lv_color_hex(0x101820), 0);
    lv_obj_set_style_bg_color(info, lv_color_hex(0x101418), 0);
    lv_obj_set_style_bg_color(actions, lv_color_hex(0x101418), 0);

    r59_accent = lv_obj_create(hero);
    lv_obj_set_pos(r59_accent, 0, 0);
    lv_obj_set_size(r59_accent, 10, 166);
    lv_obj_set_style_bg_opa(r59_accent, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(r59_accent, 0, 0);
    lv_obj_set_style_radius(r59_accent, 4, 0);
    lv_obj_clear_flag(r59_accent, LV_OBJ_FLAG_SCROLLABLE);

    r59_title_label = label(hero, "Home", &lv_font_montserrat_32, 0xF2F5F8);
    lv_obj_align(r59_title_label, LV_ALIGN_TOP_LEFT, 30, 22);

    r59_state_label = label(hero, "Ready", &lv_font_montserrat_24, 0x25C281);
    lv_obj_align(r59_state_label, LV_ALIGN_TOP_LEFT, 30, 76);

    r59_detail_label = label(hero, "Persistent panel UI", &lv_font_montserrat_18, 0x9AA4AF);
    lv_obj_set_width(r59_detail_label, 450);
    lv_label_set_long_mode(r59_detail_label, LV_LABEL_LONG_DOT);
    lv_obj_align(r59_detail_label, LV_ALIGN_TOP_LEFT, 30, 118);

    for(int i = 0; i < 4; i++) {
        int y = 18 + i * 64;

        r59_info_name[i] = label(info, "--", &lv_font_montserrat_18, 0x9AA4AF);
        lv_obj_align(r59_info_name[i], LV_ALIGN_TOP_LEFT, 0, y);

        r59_info_value[i] = label(info, "--", &lv_font_montserrat_20, 0xF2F5F8);
        lv_obj_set_width(r59_info_value[i], 280);
        lv_label_set_long_mode(r59_info_value[i], LV_LABEL_LONG_DOT);
        lv_obj_set_style_text_align(r59_info_value[i], LV_TEXT_ALIGN_RIGHT, 0);
        lv_obj_align(r59_info_value[i], LV_ALIGN_TOP_RIGHT, 0, y - 2);
    }

    lv_obj_t *action_title = label(actions, "Quick actions", &lv_font_montserrat_22, 0xF2F5F8);
    lv_obj_align(action_title, LV_ALIGN_TOP_LEFT, 0, 2);

    lv_obj_t *action_detail = label(actions, "Fixed widgets keep page switches below the dirty-region threshold",
                                    &lv_font_montserrat_18, 0x9AA4AF);
    lv_obj_set_width(action_detail, ui_inner_width());
    lv_label_set_long_mode(action_detail, LV_LABEL_LONG_DOT);
    lv_obj_align(action_detail, LV_ALIGN_TOP_LEFT, 0, 44);

    r59_action_label[0] = r59_action_button(actions, 0, "Motion", PAGE_MOTION);
    r59_action_label[1] = r59_action_button(actions, 256, "Touch Test", PAGE_TOUCH_TEST);
}

static void render_r59_persistent_page(lv_obj_t *scr, page_id_t page)
{
    char detail[128];
    const char *state = "Ready";
    uint32_t state_color = 0x25C281;
    uint32_t accent = compact_page_color(page);

    if(!r59_title_label) {
        create_r59_persistent_panel(scr);
    }

    switch(page) {
    case PAGE_HOME:
        snprintf(detail, sizeof(detail), "Small-area navigation active");
        r59_set_info(0, "Camera", has_video_node() ? "Ready" : "No node",
                     has_video_node() ? 0x25C281 : 0xF5A524);
        r59_set_info(1, "Display", "RM69A10 52Hz", 0x3DA5FF);
        r59_set_info(2, "Touch", find_input_event() ? "Online" : "Missing",
                     find_input_event() ? 0x25C281 : 0xF5A524);
        r59_set_info(3, "Mode", "Persistent panels", 0x8B5CF6);
        break;
    case PAGE_CAMERA:
        state = has_video_node() ? "Camera ready" : "Camera missing";
        state_color = has_video_node() ? 0x25C281 : 0xF5A524;
        snprintf(detail, sizeof(detail), "GC2093 bring-up slot");
        r59_set_info(0, "Sensor", "GC2093", 0xF2F5F8);
        r59_set_info(1, "Video node", has_video_node() ? "Present" : "Missing",
                     has_video_node() ? 0x25C281 : 0xF5A524);
        r59_set_info(2, "ISP server", "Pending", 0xF5A524);
        r59_set_info(3, "Preview", "Stage 2", 0x3DA5FF);
        break;
    case PAGE_SYSTEM:
        snprintf(detail, sizeof(detail), "Runtime status");
        r59_set_info(0, "Board", "T-Display K230", 0xF2F5F8);
        r59_set_info(1, "Panel", "568x1232", 0xF2F5F8);
        r59_set_info(2, "Runtime", "Buildroot", 0x3DA5FF);
        r59_set_info(3, "Display path", "DRM direct", 0x25C281);
        break;
    case PAGE_SETTINGS:
        state = "Settings";
        state_color = 0xF5A524;
        snprintf(detail, sizeof(detail), "Device preferences");
        r59_set_info(0, "Orientation", "Portrait", 0x25C281);
        r59_set_info(1, "Autostart", "Enabled", 0x25C281);
        r59_set_info(2, "Input", find_input_event() ? find_input_event() : "None",
                     find_input_event() ? 0xF2F5F8 : 0xF5A524);
        r59_set_info(3, "UI refresh", "Small-area", 0x8B5CF6);
        break;
    case PAGE_APP_STARTUP:
        state = ui_meshtastic_autostart_enabled() ? "Autostart on" :
                                                     "Autostart off";
        state_color = ui_meshtastic_autostart_enabled() ? 0x25C281 :
                                                          0xF5A524;
        snprintf(detail, sizeof(detail), "Startup services");
        r59_set_info(0, "Meshtastic",
                     ui_meshtastic_autostart_enabled() ? "Enabled" :
                                                         "Disabled",
                     state_color);
        r59_set_info(1, "Daemon", "Background capable", 0x3DA5FF);
        r59_set_info(2, "Notifications", "Top banner", 0xA78BFA);
        r59_set_info(3, "Control", "Settings page", 0xF2F5F8);
        break;
    case PAGE_MOTION:
        snprintf(detail, sizeof(detail), "Motion page kept in safe panel mode");
        r59_set_info(0, "Animation", "Small object path", 0x25C281);
        r59_set_info(1, "Full rebuild", "Disabled", 0x25C281);
        r59_set_info(2, "Target", "No tearing", 0x3DA5FF);
        r59_set_info(3, "FPS path", "Next stage", 0xF5A524);
        break;
    case PAGE_TOUCH_TEST:
        snprintf(detail, sizeof(detail), "Touch test entry");
        r59_set_info(0, "Device", find_input_event() ? find_input_event() : "None",
                     find_input_event() ? 0xF2F5F8 : 0xF5A524);
        r59_set_info(1, "Trace", "/tmp/k230_touch_trace.log", 0x3DA5FF);
        r59_set_info(2, "Latency", "Raw logger active", 0x25C281);
        r59_set_info(3, "Canvas", "Use full page later", 0xF5A524);
        break;
    default:
        snprintf(detail, sizeof(detail), "Persistent placeholder");
        r59_set_info(0, "Navigation", "Ready", 0x25C281);
        r59_set_info(1, "Integration", "Next stage", 0xF5A524);
        r59_set_info(2, "UI refresh", "Small-area", 0x8B5CF6);
        r59_set_info(3, "Page", page_name(page), 0xF2F5F8);
        break;
    }

    lv_obj_set_style_bg_color(r59_accent, lv_color_hex(accent), 0);
    lv_label_set_text(r59_title_label, page_name(page));
    lv_label_set_text(r59_state_label, state);
    lv_obj_set_style_text_color(r59_state_label, lv_color_hex(state_color), 0);
    lv_label_set_text(r59_detail_label, detail);

    (void)r59_action_label;
}

static void clear_touch_canvas(void)
{
    touch_sample_count = 0;
    touch_trail_index = 0;
    memset(touch_multi_trail_index, 0, sizeof(touch_multi_trail_index));
    last_touch_draw_us = 0;
    last_touch_draw_x = -1;
    last_touch_draw_y = -1;
    for(size_t i = 0; i < UI_MULTITOUCH_MAX_POINTS; i++) {
        touch_multi_last_x[i] = -1;
        touch_multi_last_y[i] = -1;
    }
    last_touch_label_state = -1;
    last_touch_label_x = -1;
    last_touch_label_y = -1;
    last_touch_label_raw_seq = 0;

    if(touch_marker) {
        lv_obj_add_flag(touch_marker, LV_OBJ_FLAG_HIDDEN);
    }
    for(size_t i = 0; i < TOUCH_TRAIL_POINTS; i++) {
        if(touch_trail[i]) {
            lv_obj_add_flag(touch_trail[i], LV_OBJ_FLAG_HIDDEN);
        }
    }
    for(size_t slot = 0; slot < UI_MULTITOUCH_MAX_POINTS; slot++) {
        if(touch_multi_marker[slot]) {
            lv_obj_add_flag(touch_multi_marker[slot], LV_OBJ_FLAG_HIDDEN);
        }
        for(size_t i = 0; i < TOUCH_MULTI_TRAIL_POINTS; i++) {
            if(touch_multi_trail[slot][i]) {
                lv_obj_add_flag(touch_multi_trail[slot][i], LV_OBJ_FLAG_HIDDEN);
            }
        }
    }

    if(touch_state_label) {
        lv_label_set_text(touch_state_label, "Active: 0/10");
    }
    if(touch_xy_label) {
        lv_label_set_text(touch_xy_label, "p0: --");
    }
    if(touch_count_label) {
        lv_label_set_text(touch_count_label, "samples: 0");
    }
    if(touch_latency_label) {
        lv_label_set_text(touch_latency_label, "raw: --");
    }
    if(touch_mt_status_label) {
        lv_label_set_text(touch_mt_status_label, "mt: --");
    }
    request_fast_refresh();
}

static void touch_clear_event_cb(lv_event_t *event)
{
    (void)event;
    trace_ui_action("LVGL_PRESSED_CLEAR", current_page);
    clear_touch_canvas();
}

static uint32_t touch_slot_color(unsigned slot)
{
    static const uint32_t colors[UI_MULTITOUCH_MAX_POINTS] = {
        0x22D3EE, 0x25C281, 0xF5A524, 0xEF4D5A, 0x8B5CF6,
        0xEC4899, 0xA3E635, 0x38BDF8, 0xFB7185, 0xFACC15
    };

    return colors[slot % UI_MULTITOUCH_MAX_POINTS];
}

static int touch_screen_to_canvas(int32_t x, int32_t y, int32_t *cx, int32_t *cy)
{
    int32_t local_x = x - touch_canvas_x;
    int32_t local_y = y - touch_canvas_y;

    if(local_x < 0 || local_y < 0 ||
       local_x >= touch_canvas_w || local_y >= touch_canvas_h) {
        return 0;
    }

    if(cx) {
        *cx = local_x;
    }
    if(cy) {
        *cy = local_y;
    }
    return 1;
}

static void draw_touch_multi_point(const ui_touch_point_t *point)
{
    unsigned slot;
    int32_t cx;
    int32_t cy;
    lv_obj_t *trail;

    if(!point || !touch_area) {
        return;
    }

    slot = point->slot >= 0 ? (unsigned)point->slot : 0;
    if(slot >= UI_MULTITOUCH_MAX_POINTS ||
       !touch_screen_to_canvas(point->x, point->y, &cx, &cy)) {
        return;
    }

    if(touch_multi_marker[slot]) {
        lv_obj_set_pos(touch_multi_marker[slot], cx - 14, cy - 14);
        lv_obj_clear_flag(touch_multi_marker[slot], LV_OBJ_FLAG_HIDDEN);
        lv_obj_move_foreground(touch_multi_marker[slot]);
    }

    if(point->x == touch_multi_last_x[slot] &&
       point->y == touch_multi_last_y[slot]) {
        return;
    }

    touch_multi_last_x[slot] = point->x;
    touch_multi_last_y[slot] = point->y;
    trail = touch_multi_trail[slot][touch_multi_trail_index[slot] %
                                   TOUCH_MULTI_TRAIL_POINTS];
    touch_multi_trail_index[slot]++;
    if(trail) {
        lv_obj_set_pos(trail, cx - 4, cy - 4);
        lv_obj_clear_flag(trail, LV_OBJ_FLAG_HIDDEN);
    }
}

static void draw_touch_dot(int32_t x, int32_t y, uint32_t color, int radius)
{
    int32_t cx = x - touch_canvas_x;
    int32_t cy = y - touch_canvas_y;
    lv_obj_t *trail;

    (void)color;
    (void)radius;

    if(!touch_area || !touch_marker) {
        return;
    }

    if(cx < 0 || cy < 0 || cx >= touch_canvas_w || cy >= touch_canvas_h) {
        return;
    }

    lv_obj_set_pos(touch_marker, cx - 8, cy - 8);
    lv_obj_clear_flag(touch_marker, LV_OBJ_FLAG_HIDDEN);

    trail = touch_trail[touch_trail_index % TOUCH_TRAIL_POINTS];
    touch_trail_index++;
    if(trail) {
        lv_obj_set_pos(trail, cx - 3, cy - 3);
        lv_obj_clear_flag(trail, LV_OBJ_FLAG_HIDDEN);
    }
    request_fast_refresh();
}

static void touch_sample_timer_cb(lv_timer_t *timer)
{
    ui_touch_point_t points[UI_MULTITOUCH_MAX_POINTS];
    int slot_seen[UI_MULTITOUCH_MAX_POINTS] = { 0 };
    lv_point_t point;
    lv_indev_state_t state;
    char buf[192];
    uint64_t now;
    uint64_t raw_app_us;
    uint64_t raw_lag_us;
    uint32_t raw_seq;
    uint32_t multi_count;
    uint32_t visible_count;
    int active_label_value;
    int state_value;
    int state_changed;

    (void)timer;

    if(!evdev_indev || !touch_area) {
        return;
    }

    lv_indev_get_point(evdev_indev, &point);
    state = lv_indev_get_state(evdev_indev);
    multi_count = ui_multitouch_get_points(points, UI_MULTITOUCH_MAX_POINTS);
    state_value = state == LV_INDEV_STATE_PRESSED ? 1 : 0;
    visible_count = multi_count > 0 ? multi_count : (uint32_t)state_value;
    active_label_value = (int)visible_count;
    state_changed = active_label_value != last_touch_label_state;

    if(touch_state_label && state_changed) {
        snprintf(buf, sizeof(buf), "Active: %lu/10", (unsigned long)visible_count);
        lv_label_set_text(touch_state_label, buf);
        lv_obj_set_style_text_color(touch_state_label,
                                    lv_color_hex(visible_count ? 0x25C281 : 0x9AA4AF),
                                    0);
    }

    if(touch_mt_status_label) {
        char mt_status[192];

        ui_multitouch_get_status(mt_status, sizeof(mt_status));
        lv_label_set_text(touch_mt_status_label, mt_status);
    }

    if(multi_count > 0) {
        ui_touch_point_t *first = &points[0];
        if(touch_xy_label) {
            size_t used = 0;
            uint32_t show_count = multi_count < 4 ? multi_count : 4;

            for(uint32_t i = 0; i < show_count; i++) {
                int written = snprintf(buf + used, sizeof(buf) - used,
                                       "%sp%d:%ld,%ld",
                                       i ? "  " : "",
                                       points[i].slot,
                                       (long)points[i].x,
                                       (long)points[i].y);

                if(written < 0) {
                    break;
                }
                if((size_t)written >= sizeof(buf) - used) {
                    used = sizeof(buf) - 1;
                    break;
                }
                used += (size_t)written;
            }
            if(multi_count > show_count && used < sizeof(buf) - 1) {
                snprintf(buf + used, sizeof(buf) - used, "  +%lu",
                         (unsigned long)(multi_count - show_count));
            }
            lv_label_set_text(touch_xy_label, buf);
            last_touch_label_x = first->x;
            last_touch_label_y = first->y;
        }
    } else if(touch_xy_label &&
              (point.x != last_touch_label_x || point.y != last_touch_label_y ||
               state_changed)) {
        snprintf(buf, sizeof(buf), "p0: %ld,%ld", (long)point.x, (long)point.y);
        lv_label_set_text(touch_xy_label, buf);
        last_touch_label_x = point.x;
        last_touch_label_y = point.y;
    }

    now = monotonic_us();

    pthread_mutex_lock(&touch_state_lock);
    raw_app_us = last_raw_syn_app_us;
    raw_lag_us = last_raw_lag_us;
    raw_seq = last_raw_seq;
    pthread_mutex_unlock(&touch_state_lock);

    if(touch_latency_label && raw_seq != last_touch_label_raw_seq) {
        if(raw_seq && raw_app_us) {
            snprintf(buf, sizeof(buf), "raw #%lu lag %.1fms",
                     (unsigned long)raw_seq, (double)raw_lag_us / 1000.0);
        } else {
            snprintf(buf, sizeof(buf), "raw: --");
        }
        lv_label_set_text(touch_latency_label, buf);
        last_touch_label_raw_seq = raw_seq;
    }

    if(multi_count > 0) {
        for(uint32_t i = 0; i < multi_count && i < UI_MULTITOUCH_MAX_POINTS; i++) {
            int slot = points[i].slot;

            if(slot >= 0 && slot < UI_MULTITOUCH_MAX_POINTS) {
                slot_seen[slot] = 1;
            }
            draw_touch_multi_point(&points[i]);
        }
        for(size_t slot = 0; slot < UI_MULTITOUCH_MAX_POINTS; slot++) {
            if(!slot_seen[slot]) {
                if(touch_multi_marker[slot]) {
                    lv_obj_add_flag(touch_multi_marker[slot], LV_OBJ_FLAG_HIDDEN);
                }
                touch_multi_last_x[slot] = -1;
                touch_multi_last_y[slot] = -1;
            }
        }
        touch_sample_count += multi_count;
        if(touch_count_label) {
            snprintf(buf, sizeof(buf), "samples: %lu  active: %lu",
                     (unsigned long)touch_sample_count,
                     (unsigned long)multi_count);
            lv_label_set_text(touch_count_label, buf);
        }
        request_fast_refresh();
    } else {
        for(size_t slot = 0; slot < UI_MULTITOUCH_MAX_POINTS; slot++) {
            if(touch_multi_marker[slot]) {
                lv_obj_add_flag(touch_multi_marker[slot], LV_OBJ_FLAG_HIDDEN);
            }
            touch_multi_last_x[slot] = -1;
            touch_multi_last_y[slot] = -1;
        }
    }

    if(multi_count == 0 && state == LV_INDEV_STATE_PRESSED &&
       (state_changed || last_touch_draw_us == 0 ||
        now - last_touch_draw_us >= TOUCH_DRAW_INTERVAL_US) &&
       (state_changed || point.x != last_touch_draw_x || point.y != last_touch_draw_y)) {
        touch_sample_count++;
        draw_touch_dot(point.x, point.y, 0x22D3EE, 3);
        last_touch_draw_us = now;
        last_touch_draw_x = point.x;
        last_touch_draw_y = point.y;

        if(touch_count_label) {
            snprintf(buf, sizeof(buf), "samples: %lu", (unsigned long)touch_sample_count);
            lv_label_set_text(touch_count_label, buf);
        }
    }

    last_touch_label_state = active_label_value;
}

static void create_touch_test_page(lv_obj_t *scr)
{
    lv_obj_t *clear_btn;
    lv_obj_t *body;
    int landscape = display_orientation_is_landscape();
    int body_y = page_content_top_y(154);
    int screen_w = display_logical_width();
    int screen_h = display_logical_height();
    int sidebar_w = landscape ? screen_w * 30 / 100 : 520;
    int sidebar_h = landscape ? page_body_height_from(154) : 136;
    int body_inner_w;
    int margin = 24;
    int gap = 20;

    create_header(scr, "Touch Test");

    if(landscape) {
        int min_canvas_w = 360;

        if(sidebar_w < 320) {
            sidebar_w = 320;
        }
        if(sidebar_w > 380) {
            sidebar_w = 380;
        }
        if(screen_w - margin - sidebar_w - gap - margin < min_canvas_w) {
            sidebar_w = screen_w - margin - gap - margin - min_canvas_w;
            if(sidebar_w < 280) {
                sidebar_w = 280;
            }
        }

        touch_canvas_x = margin + sidebar_w + gap;
        touch_canvas_y = body_y;
        touch_canvas_w = screen_w - touch_canvas_x - margin;
        touch_canvas_h = screen_h - touch_canvas_y - margin;
        if(touch_canvas_w < 260) {
            touch_canvas_w = 260;
        }
        if(touch_canvas_h < 220) {
            touch_canvas_h = 220;
        }
    } else {
        touch_canvas_x = TOUCH_CANVAS_X;
        touch_canvas_y = TOUCH_CANVAS_Y;
        touch_canvas_w = TOUCH_CANVAS_W;
        touch_canvas_h = TOUCH_CANVAS_H;
    }

    body = panel(scr, 24, body_y, sidebar_w, sidebar_h);
    body_inner_w = lv_obj_get_width(body) - 32;
    if(body_inner_w < 220) {
        body_inner_w = 220;
    }

    if(landscape) {
        lv_obj_t *device_title = label(body, "Device", &lv_font_montserrat_16,
                                       0x9AA4AF);
        lv_obj_align(device_title, LV_ALIGN_TOP_LEFT, 0, 0);

        lv_obj_t *device_value =
            label(body, find_input_event() ? find_input_event() : "None",
                  &lv_font_montserrat_18,
                  find_input_event() ? 0xF2F5F8 : 0xF5A524);
        lv_obj_set_width(device_value, body_inner_w);
        lv_label_set_long_mode(device_value, LV_LABEL_LONG_DOT);
        lv_obj_align(device_value, LV_ALIGN_TOP_LEFT, 0, 28);

        touch_state_label = label(body, "Active: 0/10", &lv_font_montserrat_20,
                                  0x9AA4AF);
        lv_obj_align(touch_state_label, LV_ALIGN_TOP_LEFT, 0, 78);

        touch_xy_label = label(body, "p0: --", &lv_font_montserrat_20,
                               0xF2F5F8);
        lv_obj_set_width(touch_xy_label, body_inner_w);
        lv_label_set_long_mode(touch_xy_label, LV_LABEL_LONG_DOT);
        lv_obj_align(touch_xy_label, LV_ALIGN_TOP_LEFT, 0, 118);

        touch_count_label = label(body, "samples: 0", &lv_font_montserrat_18,
                                  0x9AA4AF);
        lv_obj_align(touch_count_label, LV_ALIGN_TOP_LEFT, 0, 166);

        touch_latency_label = label(body, "raw: --", &lv_font_montserrat_18,
                                    0x9AA4AF);
        lv_obj_set_width(touch_latency_label, body_inner_w);
        lv_label_set_long_mode(touch_latency_label, LV_LABEL_LONG_DOT);
        lv_obj_align(touch_latency_label, LV_ALIGN_TOP_LEFT, 0, 204);

        touch_mt_status_label = label(body, "mt: --", &lv_font_montserrat_14,
                                      0x64748B);
        lv_obj_set_width(touch_mt_status_label, body_inner_w);
        lv_label_set_long_mode(touch_mt_status_label, LV_LABEL_LONG_DOT);
        lv_obj_align(touch_mt_status_label, LV_ALIGN_TOP_LEFT, 0, 242);

        clear_btn = command_button(body, 0, sidebar_h - 76, body_inner_w,
                                   "Clear", 0x22D3EE);
        lv_obj_add_event_cb(clear_btn, touch_clear_event_cb, LV_EVENT_PRESSED,
                            NULL);
    } else {
        info_row(body, 0, "Device", find_input_event() ? find_input_event() : "None",
                 find_input_event() ? 0xF2F5F8 : 0xF5A524);

        touch_state_label = label(body, "Active: 0/10", &lv_font_montserrat_20,
                                  0x9AA4AF);
        lv_obj_align(touch_state_label, LV_ALIGN_TOP_LEFT, 0, 52);

        touch_xy_label = label(body, "p0: --", &lv_font_montserrat_20,
                               0xF2F5F8);
        lv_obj_set_width(touch_xy_label, 330);
        lv_label_set_long_mode(touch_xy_label, LV_LABEL_LONG_DOT);
        lv_obj_align(touch_xy_label, LV_ALIGN_TOP_LEFT, 150, 52);

        touch_count_label = label(body, "samples: 0", &lv_font_montserrat_18,
                                  0x9AA4AF);
        lv_obj_align(touch_count_label, LV_ALIGN_TOP_LEFT, 0, 92);

        touch_latency_label = label(body, "raw: --", &lv_font_montserrat_18,
                                    0x9AA4AF);
        lv_obj_set_width(touch_latency_label, 210);
        lv_label_set_long_mode(touch_latency_label, LV_LABEL_LONG_DOT);
        lv_obj_align(touch_latency_label, LV_ALIGN_TOP_LEFT, 136, 92);

        touch_mt_status_label = label(body, "mt: --", &lv_font_montserrat_14,
                                      0x64748B);
        lv_obj_set_width(touch_mt_status_label, 336);
        lv_label_set_long_mode(touch_mt_status_label, LV_LABEL_LONG_DOT);
        lv_obj_align(touch_mt_status_label, LV_ALIGN_TOP_LEFT, 0, 116);

        clear_btn = command_button(body, 350, 72, 138, "Clear", 0x22D3EE);
        lv_obj_add_event_cb(clear_btn, touch_clear_event_cb, LV_EVENT_PRESSED,
                            NULL);
    }

    touch_area = lv_obj_create(scr);
    lv_obj_set_pos(touch_area, touch_canvas_x, touch_canvas_y);
    lv_obj_set_size(touch_area, touch_canvas_w, touch_canvas_h);
    lv_obj_set_style_bg_color(touch_area, lv_color_hex(0x0F1318), 0);
    lv_obj_set_style_bg_opa(touch_area, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(touch_area, 1, 0);
    lv_obj_set_style_border_color(touch_area, lv_color_hex(0x2A3037), 0);
    lv_obj_set_style_radius(touch_area, 8, 0);
    lv_obj_set_style_pad_all(touch_area, 0, 0);
    lv_obj_clear_flag(touch_area, LV_OBJ_FLAG_SCROLLABLE);

    for(size_t i = 0; i < TOUCH_TRAIL_POINTS; i++) {
        touch_trail[i] = lv_obj_create(touch_area);
        lv_obj_set_size(touch_trail[i], 6, 6);
        lv_obj_set_style_bg_color(touch_trail[i], lv_color_hex(0x22D3EE), 0);
        lv_obj_set_style_bg_opa(touch_trail[i], LV_OPA_60, 0);
        lv_obj_set_style_border_width(touch_trail[i], 0, 0);
        lv_obj_set_style_radius(touch_trail[i], LV_RADIUS_CIRCLE, 0);
        lv_obj_clear_flag(touch_trail[i], LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_add_flag(touch_trail[i], LV_OBJ_FLAG_HIDDEN);
    }

    touch_marker = lv_obj_create(touch_area);
    lv_obj_set_size(touch_marker, 16, 16);
    lv_obj_set_style_bg_color(touch_marker, lv_color_hex(0xFFFFFF), 0);
    lv_obj_set_style_bg_opa(touch_marker, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(touch_marker, 3, 0);
    lv_obj_set_style_border_color(touch_marker, lv_color_hex(0x22D3EE), 0);
    lv_obj_set_style_radius(touch_marker, LV_RADIUS_CIRCLE, 0);
    lv_obj_clear_flag(touch_marker, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(touch_marker, LV_OBJ_FLAG_HIDDEN);

    for(size_t slot = 0; slot < UI_MULTITOUCH_MAX_POINTS; slot++) {
        uint32_t color = touch_slot_color(slot);

        for(size_t i = 0; i < TOUCH_MULTI_TRAIL_POINTS; i++) {
            touch_multi_trail[slot][i] = lv_obj_create(touch_area);
            lv_obj_set_size(touch_multi_trail[slot][i], 8, 8);
            lv_obj_set_style_bg_color(touch_multi_trail[slot][i], lv_color_hex(color), 0);
            lv_obj_set_style_bg_opa(touch_multi_trail[slot][i], LV_OPA_50, 0);
            lv_obj_set_style_border_width(touch_multi_trail[slot][i], 0, 0);
            lv_obj_set_style_radius(touch_multi_trail[slot][i], LV_RADIUS_CIRCLE, 0);
            lv_obj_clear_flag(touch_multi_trail[slot][i], LV_OBJ_FLAG_SCROLLABLE);
            lv_obj_add_flag(touch_multi_trail[slot][i], LV_OBJ_FLAG_HIDDEN);
        }

        touch_multi_marker[slot] = lv_obj_create(touch_area);
        lv_obj_set_size(touch_multi_marker[slot], 28, 28);
        lv_obj_set_style_bg_color(touch_multi_marker[slot], lv_color_hex(0x0F1318), 0);
        lv_obj_set_style_bg_opa(touch_multi_marker[slot], LV_OPA_90, 0);
        lv_obj_set_style_border_width(touch_multi_marker[slot], 3, 0);
        lv_obj_set_style_border_color(touch_multi_marker[slot], lv_color_hex(color), 0);
        lv_obj_set_style_radius(touch_multi_marker[slot], LV_RADIUS_CIRCLE, 0);
        lv_obj_set_style_pad_all(touch_multi_marker[slot], 0, 0);
        lv_obj_clear_flag(touch_multi_marker[slot], LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_add_flag(touch_multi_marker[slot], LV_OBJ_FLAG_HIDDEN);

        touch_multi_marker_label[slot] = lv_label_create(touch_multi_marker[slot]);
        lv_label_set_text_fmt(touch_multi_marker_label[slot], "%lu",
                              (unsigned long)(slot + 1));
        lv_obj_set_style_text_font(touch_multi_marker_label[slot],
                                   &lv_font_montserrat_14, 0);
        lv_obj_set_style_text_color(touch_multi_marker_label[slot],
                                    lv_color_hex(0xF2F5F8), 0);
        lv_obj_center(touch_multi_marker_label[slot]);
    }

    clear_touch_canvas();
    touch_timer = lv_timer_create(touch_sample_timer_cb, 16, NULL);
}

static void motion_reset_stats(uint64_t now)
{
    motion_start_us = now;
    motion_last_frame_us = 0;
    motion_frame_sum_us = 0;
    motion_frame_min_us = 0;
    motion_frame_max_us = 0;
    motion_last_stats_us = now;
    motion_frame_count = 0;
    motion_frame_dt_count = 0;
    motion_update_count = 0;
}

static void motion_update_stats_label(uint64_t now)
{
    uint64_t window_us = now - motion_last_stats_us;
    uint32_t fps;
    double avg_ms;
    char buf[144];

    if(!motion_rate_label || window_us < 1000000ULL) {
        return;
    }

    fps = (uint32_t)(((uint64_t)motion_frame_count * 1000000ULL +
                      window_us / 2) / window_us);
    avg_ms = motion_frame_dt_count ?
             (double)motion_frame_sum_us / (double)motion_frame_dt_count / 1000.0 : 0.0;

    snprintf(buf, sizeof(buf), "locked %lufps  avg %.1fms  min %.1f  max %.1f  step %lu/s",
             (unsigned long)fps,
             avg_ms,
             (double)motion_frame_min_us / 1000.0,
             (double)motion_frame_max_us / 1000.0,
             (unsigned long)(((uint64_t)motion_update_count * 1000000ULL +
                              window_us / 2) / window_us));
    lv_label_set_text(motion_rate_label, buf);
    touch_trace_log("MOTION_STATS mode=locked fps=%lu avg=%.3fms min=%.3fms max=%.3fms updates=%lu",
                    (unsigned long)fps,
                    avg_ms,
                    (double)motion_frame_min_us / 1000.0,
                    (double)motion_frame_max_us / 1000.0,
                    (unsigned long)(((uint64_t)motion_update_count * 1000000ULL +
                                     window_us / 2) / window_us));

    motion_frame_sum_us = 0;
    motion_frame_min_us = 0;
    motion_frame_max_us = 0;
    motion_frame_count = 0;
    motion_frame_dt_count = 0;
    motion_update_count = 0;
    motion_last_stats_us = now;
}

static void motion_step_frame_locked(uint64_t now)
{
    static const int32_t bar_speed[MOTION_BAR_COUNT] = {1, 1, 1, 2, 2, 2, 3, 3};
    static const int32_t box_speed[MOTION_BOX_COUNT] = {8, 10, 12, 14};

    if(current_page != PAGE_MOTION || !motion_start_us || page_transition_active) {
        return;
    }

    for(size_t i = 0; i < MOTION_BAR_COUNT; i++) {
        if(!motion_bars[i]) {
            continue;
        }

        motion_bar_x[i] += (int32_t)motion_bar_dir[i] * bar_speed[i];
        if(motion_bar_x[i] >= motion_bar_travel[i]) {
            motion_bar_x[i] = motion_bar_travel[i];
            motion_bar_dir[i] = -1;
        } else if(motion_bar_x[i] <= 0) {
            motion_bar_x[i] = 0;
            motion_bar_dir[i] = 1;
        }
        lv_obj_set_x(motion_bars[i], motion_bar_x[i]);
    }

    for(size_t i = 0; i < MOTION_BOX_COUNT; i++) {
        if(!motion_boxes[i]) {
            continue;
        }

        motion_box_angle[i] += box_speed[i];
        if(motion_box_angle[i] >= 3600) {
            motion_box_angle[i] -= 3600;
        }
        lv_obj_set_style_transform_rotation(motion_boxes[i], motion_box_angle[i], 0);
    }

    motion_update_count++;
    motion_update_stats_label(now);
}

static void create_motion_page(lv_obj_t *scr)
{
    static const uint32_t colors[] = {
        0x3DA5FF, 0x25C281, 0xF5A524, 0xEF4D5A, 0x8B5CF6, 0x22D3EE,
        0xEC4899, 0xA3E635
    };
    uint64_t now = monotonic_us();
    int landscape = ui_is_landscape();
    int body_x = landscape ? ui_page_panel_x() : 24;
    int body_y = ui_page_top_y(154);
    int body_w = landscape ? ui_page_panel_width() : 520;
    int body_h = landscape ? ui_screen_height() - body_y - 24 : 780;
    int content_w;
    int content_h;
    int rate_y;
    int bar_start_y;
    int bar_h;
    int bar_gap;
    int box_size;
    int box_y;

    create_header(scr, "Motion");
    motion_reset_stats(now);
    memset(motion_bars, 0, sizeof(motion_bars));
    memset(motion_boxes, 0, sizeof(motion_boxes));
    memset(motion_bar_travel, 0, sizeof(motion_bar_travel));
    memset(motion_bar_x, 0, sizeof(motion_bar_x));
    memset(motion_bar_dir, 0, sizeof(motion_bar_dir));
    memset(motion_box_angle, 0, sizeof(motion_box_angle));

    if(body_h < 360) {
        body_h = 360;
    }

    lv_obj_t *body = panel(scr, body_x, body_y, body_w, body_h);
    lv_obj_set_style_bg_color(body, lv_color_hex(0x101418), 0);
    content_w = ui_safe_content_width(body, body_w - 32);
    content_h = body_h - 32;
    if(content_h < 300) {
        content_h = 300;
    }
    rate_y = landscape ? 32 : 38;
    bar_start_y = landscape ? 74 : 96;
    bar_h = landscape ? 24 : 34;
    box_size = landscape ? 50 : 62;
    box_y = landscape ? content_h - box_size - 12 : 608;
    if(box_y < bar_start_y + (int)MOTION_BAR_COUNT * (bar_h + 4)) {
        box_y = content_h - box_size - 8;
    }
    if(landscape) {
        int available = box_y - bar_start_y - bar_h;

        bar_gap = available / ((int)MOTION_BAR_COUNT - 1);
        if(bar_gap < bar_h + 8) {
            bar_gap = bar_h + 8;
        }
    } else {
        bar_gap = 58;
    }

    lv_obj_t *title = label(body, "LVGL motion pacing", &lv_font_montserrat_22, 0xF2F5F8);
    lv_obj_align(title, LV_ALIGN_TOP_LEFT, 0, 0);

    motion_rate_label = label(body, "locked --fps  avg --ms  min --  max --  step --/s",
                              &lv_font_montserrat_18, 0x9AA4AF);
    lv_obj_align(motion_rate_label, LV_ALIGN_TOP_LEFT, 0, rate_y);
    lv_obj_set_width(motion_rate_label, content_w);
    lv_label_set_long_mode(motion_rate_label, LV_LABEL_LONG_CLIP);

    for(size_t i = 0; i < MOTION_BAR_COUNT; i++) {
        lv_obj_t *bar = lv_obj_create(body);
        int32_t y = bar_start_y + (int32_t)i * bar_gap;
        int32_t w = (landscape ? 64 : 50) + (int32_t)(i % 3) * 16;

        lv_obj_set_pos(bar, 0, y);
        lv_obj_set_size(bar, w, bar_h);
        lv_obj_set_style_bg_color(bar, lv_color_hex(colors[i]), 0);
        lv_obj_set_style_bg_opa(bar, LV_OPA_COVER, 0);
        lv_obj_set_style_radius(bar, 8, 0);
        lv_obj_set_style_border_width(bar, 0, 0);
        lv_obj_clear_flag(bar, LV_OBJ_FLAG_SCROLLABLE);
        motion_bars[i] = bar;
        motion_bar_travel[i] = content_w - w;
        if(motion_bar_travel[i] < 0) {
            motion_bar_travel[i] = 0;
        }
        motion_bar_x[i] = (motion_bar_travel[i] * (int32_t)(i + 1)) /
                          (int32_t)(MOTION_BAR_COUNT + 1);
        motion_bar_dir[i] = (i % 2) ? -1 : 1;
        lv_obj_set_x(bar, motion_bar_x[i]);
    }

    for(size_t i = 0; i < MOTION_BOX_COUNT; i++) {
        lv_obj_t *box = lv_obj_create(body);
        int32_t x;

        if(landscape) {
            x = ((content_w - box_size) * (int32_t)(i + 1)) /
                (int32_t)(MOTION_BOX_COUNT + 1);
        } else {
            x = 38 + (int32_t)i * 116;
        }

        lv_obj_set_pos(box, x, box_y);
        lv_obj_set_size(box, box_size, box_size);
        lv_obj_set_style_bg_color(box, lv_color_hex(colors[(i + 2) % 8]), 0);
        lv_obj_set_style_bg_opa(box, LV_OPA_COVER, 0);
        lv_obj_set_style_radius(box, 8, 0);
        lv_obj_set_style_border_width(box, 0, 0);
        lv_obj_set_style_transform_pivot_x(box, box_size / 2, 0);
        lv_obj_set_style_transform_pivot_y(box, box_size / 2, 0);
        lv_obj_clear_flag(box, LV_OBJ_FLAG_SCROLLABLE);
        motion_boxes[i] = box;
        motion_box_angle[i] = (int32_t)i * 450;
        lv_obj_set_style_transform_rotation(box, motion_box_angle[i], 0);
    }
}

static uint16_t rgb565_from_hex(uint32_t color)
{
    uint8_t r = (uint8_t)((color >> 16) & 0xFF);
    uint8_t g = (uint8_t)((color >> 8) & 0xFF);
    uint8_t b = (uint8_t)(color & 0xFF);

    return (uint16_t)(((r & 0xF8U) << 8) | ((g & 0xFCU) << 3) | (b >> 3));
}

static void camera_fill_placeholder(uint8_t *dst, unsigned width, unsigned height)
{
    uint16_t bg = rgb565_from_hex(0x111820);
    uint16_t grid = rgb565_from_hex(0x1F2A36);
    uint16_t accent = rgb565_from_hex(0x3DA5FF);

    for(unsigned y = 0; y < height; y++) {
        for(unsigned x = 0; x < width; x++) {
            uint16_t color = bg;
            size_t offset = ((size_t)y * width + (size_t)x) * 2U;

            if((x % 72) == 0 || (y % 80) == 0) {
                color = grid;
            }
            if((x > width / 2 - 2 && x < width / 2 + 2) ||
               (y > height / 2 - 2 && y < height / 2 + 2)) {
                color = accent;
            }

            dst[offset + 0] = (uint8_t)(color & 0xFFU);
            dst[offset + 1] = (uint8_t)(color >> 8);
        }
    }
}

static uint8_t camera_clip8(int value)
{
    if(value < 0) {
        return 0;
    }
    if(value > 255) {
        return 255;
    }
    return (uint8_t)value;
}

static void camera_yuv_to_rgb(uint8_t y, uint8_t u, uint8_t v,
                              uint8_t *r, uint8_t *g, uint8_t *b)
{
    int c = (int)y - 16;
    int d = (int)u - 128;
    int e = (int)v - 128;

    if(c < 0) {
        c = 0;
    }

    *r = camera_clip8((298 * c + 409 * e + 128) >> 8);
    *g = camera_clip8((298 * c - 100 * d - 208 * e + 128) >> 8);
    *b = camera_clip8((298 * c + 516 * d + 128) >> 8);
}

static void camera_sample_yuv(const uint8_t *frame, unsigned width, unsigned height,
                              int nv12, unsigned x, unsigned y,
                              uint8_t *r, uint8_t *g, uint8_t *b)
{
    const uint8_t *y_plane = frame;
    const uint8_t *uv_plane = frame + width * height;
    unsigned uv_index;
    uint8_t yy = y_plane[y * width + x];
    uint8_t uu;
    uint8_t vv;

    if(nv12) {
        uv_index = (y / 2) * width + (x & ~1U);
    } else {
        uv_index = y * width + (x & ~1U);
    }

    uu = uv_plane[uv_index + 0];
    vv = uv_plane[uv_index + 1];
    camera_yuv_to_rgb(yy, uu, vv, r, g, b);
}

static void camera_cover_crop(unsigned src_w, unsigned src_h,
                              unsigned dst_w, unsigned dst_h,
                              unsigned *crop_x, unsigned *crop_y,
                              unsigned *crop_w, unsigned *crop_h)
{
    unsigned w = src_w;
    unsigned h = src_h;

    if(src_w == 0 || src_h == 0 || dst_w == 0 || dst_h == 0) {
        if(crop_x) {
            *crop_x = 0;
        }
        if(crop_y) {
            *crop_y = 0;
        }
        if(crop_w) {
            *crop_w = src_w;
        }
        if(crop_h) {
            *crop_h = src_h;
        }
        return;
    }

    if((uint64_t)src_w * dst_h > (uint64_t)src_h * dst_w) {
        w = (unsigned)(((uint64_t)src_h * dst_w) / dst_h);
        if(w < 1U) {
            w = 1U;
        }
    } else {
        h = (unsigned)(((uint64_t)src_w * dst_h) / dst_w);
        if(h < 1U) {
            h = 1U;
        }
    }

    if(crop_x) {
        *crop_x = (src_w - w) / 2U;
    }
    if(crop_y) {
        *crop_y = (src_h - h) / 2U;
    }
    if(crop_w) {
        *crop_w = w;
    }
    if(crop_h) {
        *crop_h = h;
    }
}

static void camera_convert_yuv_to_rgb565_preview(const uint8_t *frame,
                                                 unsigned src_w,
                                                 unsigned src_h,
                                                 int nv12,
                                                 uint8_t *dst,
                                                 unsigned dst_w,
                                                 unsigned dst_h,
                                                 int rotate,
                                                 int flip_h,
                                                 int flip_v)
{
    unsigned base_w = rotate ? src_h : src_w;
    unsigned base_h = rotate ? src_w : src_h;
    unsigned crop_x = 0;
    unsigned crop_y = 0;
    unsigned crop_w = base_w;
    unsigned crop_h = base_h;

    camera_cover_crop(base_w, base_h, dst_w, dst_h, &crop_x, &crop_y,
                      &crop_w, &crop_h);

    for(unsigned y = 0; y < dst_h; y++) {
        unsigned sample_y = flip_v ? (dst_h - 1U - y) : y;
        unsigned base_y = crop_y +
                          (unsigned)(((uint64_t)sample_y * crop_h) / dst_h);
        if(base_y >= base_h) {
            base_y = base_h - 1U;
        }
        for(unsigned x = 0; x < dst_w; x++) {
            uint8_t r;
            uint8_t g;
            uint8_t b;
            uint16_t rgb565;
            size_t offset = ((size_t)y * dst_w + (size_t)x) * 2U;
            unsigned sample_x = flip_h ? (dst_w - 1U - x) : x;
            unsigned base_x = crop_x +
                              (unsigned)(((uint64_t)sample_x * crop_w) / dst_w);
            unsigned src_x;
            unsigned src_y;

            if(base_x >= base_w) {
                base_x = base_w - 1U;
            }
            if(rotate) {
                src_x = base_y;
                src_y = src_h - 1U - base_x;
            } else {
                src_x = base_x;
                src_y = base_y;
            }
            if(src_x >= src_w) {
                src_x = src_w - 1U;
            }
            if(src_y >= src_h) {
                src_y = src_h - 1U;
            }

            camera_sample_yuv(frame, src_w, src_h, nv12, src_x, src_y,
                              &r, &g, &b);
            rgb565 = (uint16_t)(((r & 0xF8U) << 8) |
                                ((g & 0xFCU) << 3) |
                                (b >> 3));
            dst[offset + 0] = (uint8_t)(rgb565 & 0xFFU);
            dst[offset + 1] = (uint8_t)(rgb565 >> 8);
        }
    }
}

static void camera_rgb565_to_rgb(const uint8_t *buf, unsigned width,
                                 unsigned x, unsigned y,
                                 uint8_t *r, uint8_t *g, uint8_t *b)
{
    size_t off = ((size_t)y * width + x) * 2U;
    uint16_t value = (uint16_t)buf[off] | ((uint16_t)buf[off + 1] << 8);

    *r = (uint8_t)(((value >> 11) & 0x1FU) * 255U / 31U);
    *g = (uint8_t)(((value >> 5) & 0x3FU) * 255U / 63U);
    *b = (uint8_t)((value & 0x1FU) * 255U / 31U);
}

static int camera_skin_like_rgb(uint8_t r, uint8_t g, uint8_t b)
{
    int maxc = r > g ? r : g;
    int minc = r < g ? r : g;

    if(b > maxc) {
        maxc = b;
    }
    if(b < minc) {
        minc = b;
    }

    if(r < 72 || g < 38 || b < 22) {
        return 0;
    }
    if(r <= g + 8 || r <= b + 18) {
        return 0;
    }
    if(maxc - minc < 18) {
        return 0;
    }
    if(g > r || b > g + 44) {
        return 0;
    }
    return 1;
}

static void camera_insert_face_box(camera_face_box_t *boxes, int *count,
                                   const camera_face_box_t *candidate)
{
    int pos;

    if(!boxes || !count || !candidate || candidate->w <= 0 || candidate->h <= 0) {
        return;
    }

    pos = *count;
    if(pos < CAMERA_FACE_MAX_BOXES) {
        (*count)++;
    } else if(candidate->score <= boxes[CAMERA_FACE_MAX_BOXES - 1].score) {
        return;
    } else {
        pos = CAMERA_FACE_MAX_BOXES - 1;
    }

    while(pos > 0 && boxes[pos - 1].score < candidate->score) {
        boxes[pos] = boxes[pos - 1];
        pos--;
    }
    boxes[pos] = *candidate;
}

static int camera_detect_faces_rgb565(const uint8_t *buf, unsigned width,
                                      unsigned height,
                                      camera_face_box_t *boxes,
                                      int max_boxes)
{
    uint8_t mask[CAMERA_FACE_GRID_MAX_CELLS];
    uint8_t seen[CAMERA_FACE_GRID_MAX_CELLS];
    uint16_t queue[CAMERA_FACE_GRID_MAX_CELLS];
    unsigned step_x;
    unsigned step_y;
    unsigned grid_w;
    unsigned grid_h;
    int face_count = 0;

    if(!buf || !boxes || max_boxes <= 0 || width == 0 || height == 0) {
        return 0;
    }

    step_x = (width + CAMERA_FACE_GRID_MAX_W - 1U) / CAMERA_FACE_GRID_MAX_W;
    step_y = (height + CAMERA_FACE_GRID_MAX_H - 1U) / CAMERA_FACE_GRID_MAX_H;
    if(step_x == 0) {
        step_x = 1;
    }
    if(step_y == 0) {
        step_y = 1;
    }
    grid_w = (width + step_x - 1U) / step_x;
    grid_h = (height + step_y - 1U) / step_y;
    if(grid_w > CAMERA_FACE_GRID_MAX_W) {
        grid_w = CAMERA_FACE_GRID_MAX_W;
    }
    if(grid_h > CAMERA_FACE_GRID_MAX_H) {
        grid_h = CAMERA_FACE_GRID_MAX_H;
    }

    memset(mask, 0, sizeof(mask));
    memset(seen, 0, sizeof(seen));
    memset(boxes, 0, (size_t)max_boxes * sizeof(boxes[0]));

    for(unsigned gy = 0; gy < grid_h; gy++) {
        for(unsigned gx = 0; gx < grid_w; gx++) {
            unsigned x = gx * step_x + step_x / 2U;
            unsigned y = gy * step_y + step_y / 2U;
            uint8_t r;
            uint8_t g;
            uint8_t b;

            if(x >= width) {
                x = width - 1U;
            }
            if(y >= height) {
                y = height - 1U;
            }
            camera_rgb565_to_rgb(buf, width, x, y, &r, &g, &b);
            if(camera_skin_like_rgb(r, g, b)) {
                mask[gy * grid_w + gx] = 1;
            }
        }
    }

    for(unsigned gy = 0; gy < grid_h; gy++) {
        for(unsigned gx = 0; gx < grid_w; gx++) {
            unsigned idx = gy * grid_w + gx;
            unsigned head = 0;
            unsigned tail = 0;
            unsigned min_x = gx;
            unsigned max_x = gx;
            unsigned min_y = gy;
            unsigned max_y = gy;
            unsigned cells = 0;
            unsigned box_x;
            unsigned box_y;
            unsigned box_w;
            unsigned box_h;
            unsigned pad_x;
            unsigned pad_y;
            camera_face_box_t candidate;

            if(!mask[idx] || seen[idx]) {
                continue;
            }

            seen[idx] = 1;
            queue[tail++] = (uint16_t)idx;
            while(head < tail) {
                unsigned cur = queue[head++];
                unsigned cx = cur % grid_w;
                unsigned cy = cur / grid_w;
                static const int dx[4] = { 1, -1, 0, 0 };
                static const int dy[4] = { 0, 0, 1, -1 };

                cells++;
                if(cx < min_x) {
                    min_x = cx;
                }
                if(cx > max_x) {
                    max_x = cx;
                }
                if(cy < min_y) {
                    min_y = cy;
                }
                if(cy > max_y) {
                    max_y = cy;
                }

                for(unsigned n = 0; n < 4; n++) {
                    int nx = (int)cx + dx[n];
                    int ny = (int)cy + dy[n];
                    unsigned ni;

                    if(nx < 0 || ny < 0 || nx >= (int)grid_w ||
                       ny >= (int)grid_h) {
                        continue;
                    }
                    ni = (unsigned)ny * grid_w + (unsigned)nx;
                    if(mask[ni] && !seen[ni] && tail < CAMERA_FACE_GRID_MAX_CELLS) {
                        seen[ni] = 1;
                        queue[tail++] = (uint16_t)ni;
                    }
                }
            }

            box_x = min_x * step_x;
            box_y = min_y * step_y;
            box_w = (max_x + 1U) * step_x - box_x;
            box_h = (max_y + 1U) * step_y - box_y;
            if(box_x + box_w > width) {
                box_w = width - box_x;
            }
            if(box_y + box_h > height) {
                box_h = height - box_y;
            }

            if(cells < 10 || box_w < width / 12U || box_h < height / 14U ||
               box_w > width * 3U / 4U || box_h > height * 4U / 5U) {
                continue;
            }
            if((uint64_t)box_w * 100U < (uint64_t)box_h * 42U ||
               (uint64_t)box_w * 100U > (uint64_t)box_h * 185U) {
                continue;
            }

            pad_x = box_w / 5U;
            pad_y = box_h / 4U;
            if(pad_x > box_x) {
                pad_x = box_x;
            }
            if(pad_y > box_y) {
                pad_y = box_y;
            }
            box_x -= pad_x;
            box_y -= pad_y;
            box_w += pad_x * 2U;
            box_h += pad_y * 2U;
            if(box_x + box_w > width) {
                box_w = width - box_x;
            }
            if(box_y + box_h > height) {
                box_h = height - box_y;
            }

            candidate.x = (int)box_x;
            candidate.y = (int)box_y;
            candidate.w = (int)box_w;
            candidate.h = (int)box_h;
            candidate.score = (int)(cells * 1000U / (grid_w * grid_h));
            camera_insert_face_box(boxes, &face_count, &candidate);
        }
    }

    return face_count > max_boxes ? max_boxes : face_count;
}

static void camera_put_rgb565(uint8_t *buf, unsigned width, unsigned height,
                              int x, int y, uint16_t color)
{
    size_t off;

    if(!buf || x < 0 || y < 0 || x >= (int)width || y >= (int)height) {
        return;
    }
    off = ((size_t)y * width + (unsigned)x) * 2U;
    buf[off] = (uint8_t)(color & 0xFFU);
    buf[off + 1] = (uint8_t)(color >> 8);
}

static void camera_draw_face_rect(uint8_t *buf, unsigned width, unsigned height,
                                  const camera_face_box_t *box)
{
    uint16_t color = rgb565_from_hex(0x22D3EE);
    int x0;
    int y0;
    int x1;
    int y1;
    int thick = 4;
    int corner;

    if(!buf || !box || box->w <= 0 || box->h <= 0) {
        return;
    }

    x0 = box->x;
    y0 = box->y;
    x1 = box->x + box->w - 1;
    y1 = box->y + box->h - 1;
    if(x0 < 0) {
        x0 = 0;
    }
    if(y0 < 0) {
        y0 = 0;
    }
    if(x1 >= (int)width) {
        x1 = (int)width - 1;
    }
    if(y1 >= (int)height) {
        y1 = (int)height - 1;
    }
    if(x1 <= x0 || y1 <= y0) {
        return;
    }

    corner = box->w < box->h ? box->w / 3 : box->h / 3;
    if(corner < 18) {
        corner = 18;
    }
    if(corner > 72) {
        corner = 72;
    }

    for(int t = 0; t < thick; t++) {
        for(int x = x0; x <= x0 + corner && x <= x1; x++) {
            camera_put_rgb565(buf, width, height, x, y0 + t, color);
            camera_put_rgb565(buf, width, height, x, y1 - t, color);
        }
        for(int x = x1 - corner; x <= x1; x++) {
            camera_put_rgb565(buf, width, height, x, y0 + t, color);
            camera_put_rgb565(buf, width, height, x, y1 - t, color);
        }
        for(int y = y0; y <= y0 + corner && y <= y1; y++) {
            camera_put_rgb565(buf, width, height, x0 + t, y, color);
            camera_put_rgb565(buf, width, height, x1 - t, y, color);
        }
        for(int y = y1 - corner; y <= y1; y++) {
            camera_put_rgb565(buf, width, height, x0 + t, y, color);
            camera_put_rgb565(buf, width, height, x1 - t, y, color);
        }
    }
}

static int camera_detect_face_boxes_backend(const uint8_t *buf, unsigned width,
                                            unsigned height,
                                            camera_face_box_t *boxes,
                                            int max_boxes)
{
#if K230_CAMERA_FACE_KPU
    static int kpu_error_logged;
    int raw_boxes[CAMERA_FACE_MAX_BOXES * 5];
    int kpu_rc;

    kpu_rc = camera_face_detect_rgb565(buf, width, height, raw_boxes,
                                       max_boxes);
    if(kpu_rc >= 0) {
        if(kpu_rc > max_boxes) {
            kpu_rc = max_boxes;
        }
        memset(boxes, 0, (size_t)max_boxes * sizeof(boxes[0]));
        for(int i = 0; i < kpu_rc; i++) {
            boxes[i].x = raw_boxes[i * 5 + 0];
            boxes[i].y = raw_boxes[i * 5 + 1];
            boxes[i].w = raw_boxes[i * 5 + 2];
            boxes[i].h = raw_boxes[i * 5 + 3];
            boxes[i].score = raw_boxes[i * 5 + 4];
        }
        if(kpu_error_logged) {
            touch_trace_log("CAMERA_FACE_KPU_RECOVERED faces=%d", kpu_rc);
            kpu_error_logged = 0;
        }
        return kpu_rc;
    }
    if(!kpu_error_logged) {
        touch_trace_log("CAMERA_FACE_KPU_UNAVAILABLE rc=%d fallback=skin", kpu_rc);
        kpu_error_logged = 1;
    }
#endif

    return camera_detect_faces_rgb565(buf, width, height, boxes, max_boxes);
}

static int camera_overlay_cached_face_boxes(uint8_t *buf, unsigned width,
                                            unsigned height)
{
    camera_face_box_t boxes[CAMERA_FACE_MAX_BOXES];
    int count = 0;

    pthread_mutex_lock(&camera_face_lock);
    if(camera_face_result_w == width && camera_face_result_h == height) {
        count = camera_face_count;
        if(count > CAMERA_FACE_MAX_BOXES) {
            count = CAMERA_FACE_MAX_BOXES;
        }
        memcpy(boxes, camera_face_boxes, (size_t)count * sizeof(boxes[0]));
    }
    pthread_mutex_unlock(&camera_face_lock);

    for(int i = 0; i < count; i++) {
        camera_draw_face_rect(buf, width, height, &boxes[i]);
    }
    return count;
}

static void *camera_face_thread_cb(void *arg)
{
    uint8_t *local_buf;

    (void)arg;

    local_buf = malloc(CAMERA_PREVIEW_VIEW_BYTES);
    if(!local_buf) {
        touch_trace_log("CAMERA_FACE_WORKER_ALLOC_FAILED");
        return NULL;
    }

    while(1) {
        unsigned width;
        unsigned height;
        size_t bytes;
        camera_face_box_t boxes[CAMERA_FACE_MAX_BOXES];
        int count;

        pthread_mutex_lock(&camera_face_lock);
        while(!camera_face_stop && !camera_face_pending) {
            pthread_cond_wait(&camera_face_cond, &camera_face_lock);
        }
        if(camera_face_stop) {
            pthread_mutex_unlock(&camera_face_lock);
            break;
        }

        width = camera_face_request_w;
        height = camera_face_request_h;
        bytes = (size_t)width * height * 2U;
        if(bytes > CAMERA_PREVIEW_VIEW_BYTES) {
            camera_face_pending = 0;
            pthread_mutex_unlock(&camera_face_lock);
            continue;
        }
        memcpy(local_buf, camera_face_request_buf, bytes);
        camera_face_pending = 0;
        camera_face_busy = 1;
        pthread_mutex_unlock(&camera_face_lock);

        count = camera_detect_face_boxes_backend(local_buf, width, height,
                                                 boxes, CAMERA_FACE_MAX_BOXES);
        if(count < 0) {
            count = 0;
        }
        if(count > CAMERA_FACE_MAX_BOXES) {
            count = CAMERA_FACE_MAX_BOXES;
        }

        pthread_mutex_lock(&camera_face_lock);
        camera_face_count = count;
        camera_face_result_w = width;
        camera_face_result_h = height;
        memcpy(camera_face_boxes, boxes, (size_t)count * sizeof(boxes[0]));
        camera_face_busy = 0;
        pthread_mutex_unlock(&camera_face_lock);
    }

    free(local_buf);
    return NULL;
}

static int camera_face_worker_start(void)
{
    int rc;

    pthread_mutex_lock(&camera_face_lock);
    if(camera_face_thread_valid) {
        pthread_mutex_unlock(&camera_face_lock);
        return 0;
    }
    camera_face_stop = 0;
    camera_face_pending = 0;
    camera_face_busy = 0;
    camera_face_count = 0;
    camera_face_result_w = 0;
    camera_face_result_h = 0;
    camera_face_last_submit_us = 0;
    memset(camera_face_boxes, 0, sizeof(camera_face_boxes));
    if(!camera_face_request_buf) {
        camera_face_request_buf = malloc(CAMERA_PREVIEW_VIEW_BYTES);
    }
    if(!camera_face_request_buf) {
        pthread_mutex_unlock(&camera_face_lock);
        touch_trace_log("CAMERA_FACE_REQUEST_ALLOC_FAILED");
        return -1;
    }
    pthread_mutex_unlock(&camera_face_lock);

    rc = pthread_create(&camera_face_thread, NULL, camera_face_thread_cb, NULL);
    if(rc != 0) {
        pthread_mutex_lock(&camera_face_lock);
        free(camera_face_request_buf);
        camera_face_request_buf = NULL;
        pthread_mutex_unlock(&camera_face_lock);
        touch_trace_log("CAMERA_FACE_WORKER_START_FAILED rc=%d", rc);
        return -1;
    }

    pthread_mutex_lock(&camera_face_lock);
    camera_face_thread_valid = 1;
    pthread_mutex_unlock(&camera_face_lock);
    return 0;
}

static void camera_face_worker_stop(void)
{
    pthread_t thread;
    int join_thread = 0;

    pthread_mutex_lock(&camera_face_lock);
    if(camera_face_thread_valid) {
        thread = camera_face_thread;
        camera_face_thread_valid = 0;
        camera_face_stop = 1;
        pthread_cond_signal(&camera_face_cond);
        join_thread = 1;
    }
    pthread_mutex_unlock(&camera_face_lock);

    if(join_thread) {
        pthread_join(thread, NULL);
    }

    pthread_mutex_lock(&camera_face_lock);
    free(camera_face_request_buf);
    camera_face_request_buf = NULL;
    camera_face_pending = 0;
    camera_face_busy = 0;
    camera_face_stop = 0;
    camera_face_count = 0;
    camera_face_result_w = 0;
    camera_face_result_h = 0;
    camera_face_last_submit_us = 0;
    memset(camera_face_boxes, 0, sizeof(camera_face_boxes));
    pthread_mutex_unlock(&camera_face_lock);
}

static void camera_face_submit_frame(const uint8_t *buf, unsigned width,
                                     unsigned height)
{
    uint64_t now;
    size_t bytes;

    if(!buf || width == 0 || height == 0) {
        return;
    }
    bytes = (size_t)width * height * 2U;
    if(bytes > CAMERA_PREVIEW_VIEW_BYTES) {
        return;
    }

    now = monotonic_us();
    pthread_mutex_lock(&camera_face_lock);
    if(!camera_face_request_buf || camera_face_pending || camera_face_busy ||
       (camera_face_last_submit_us &&
        now - camera_face_last_submit_us < CAMERA_FACE_DETECT_INTERVAL_US)) {
        pthread_mutex_unlock(&camera_face_lock);
        return;
    }
    memcpy(camera_face_request_buf, buf, bytes);
    camera_face_request_w = width;
    camera_face_request_h = height;
    camera_face_pending = 1;
    camera_face_last_submit_us = now;
    pthread_cond_signal(&camera_face_cond);
    pthread_mutex_unlock(&camera_face_lock);
}

static int camera_ensure_photo_dir(void)
{
    struct stat st;

    if(stat(CAMERA_PHOTO_DIR, &st) == 0) {
        return S_ISDIR(st.st_mode) ? 0 : -1;
    }

    if(mkdir(CAMERA_PHOTO_DIR, 0755) != 0 && errno != EEXIST) {
        return -1;
    }

    return 0;
}

static int shell_exit_code(int rc)
{
    if(rc == -1) {
        return 127;
    }
    if(WIFEXITED(rc)) {
        return WEXITSTATUS(rc);
    }
    if(WIFSIGNALED(rc)) {
        return 128 + WTERMSIG(rc);
    }
    return 126;
}

static void network_set_status_locked(const char *fmt, ...)
{
    va_list ap;

    va_start(ap, fmt);
    vsnprintf(network_status_text, sizeof(network_status_text), fmt, ap);
    va_end(ap);
    network_result_ready = 1;
}

static void wifi_copy_field(char *dst, size_t len, const char *src)
{
    if(!dst || len == 0) {
        return;
    }

    if(!src) {
        dst[0] = '\0';
        return;
    }

    snprintf(dst, len, "%s", src);
    trim_text(dst);
}

static void wifi_scan_store_ap(wifi_ap_info_t *list, int *count,
                               const wifi_ap_info_t *ap)
{
    if(!list || !count || !ap || *count >= NET_MAX_APS || !ap->ssid[0]) {
        return;
    }

    list[*count] = *ap;
    if(!list[*count].security[0]) {
        snprintf(list[*count].security, sizeof(list[*count].security),
                 ap->encrypted ? "Secured" : "Open");
    }
    (*count)++;
}

static int wifi_scan_collect(wifi_ap_info_t *list, int *count, char *err,
                             size_t err_len)
{
    FILE *fp;
    char line[256];
    wifi_ap_info_t cur;
    int have_cell = 0;
    int rc;

    if(!list || !count) {
        return -1;
    }

    *count = 0;
    memset(&cur, 0, sizeof(cur));

    rc = system("(modprobe 8189fs || modprobe 8733bs) >/tmp/k230_wifi_modprobe.log 2>&1 || true");
    (void)rc;
    if(!path_exists("/sys/class/net/" NET_WIFI_IFACE)) {
        if(err && err_len > 0) {
            snprintf(err, err_len, NET_WIFI_IFACE " missing");
        }
        return -1;
    }

    fp = popen("ifconfig " NET_WIFI_IFACE " up >/dev/null 2>&1; "
               "iwlist " NET_WIFI_IFACE " scan 2>" NET_WIFI_SCAN_LOG, "r");
    if(!fp) {
        if(err && err_len > 0) {
            snprintf(err, err_len, "scan command failed");
        }
        return -1;
    }

    while(fgets(line, sizeof(line), fp)) {
        char *p;

        if(strstr(line, "Cell ") != NULL && strstr(line, "Address:") != NULL) {
            if(have_cell) {
                wifi_scan_store_ap(list, count, &cur);
            }
            memset(&cur, 0, sizeof(cur));
            snprintf(cur.security, sizeof(cur.security), "Open");
            have_cell = 1;
            continue;
        }

        p = strstr(line, "ESSID:");
        if(p) {
            p = strchr(p, '"');
            if(p) {
                char *end;

                p++;
                end = strchr(p, '"');
                if(end) {
                    *end = '\0';
                }
                wifi_copy_field(cur.ssid, sizeof(cur.ssid), p);
            }
            continue;
        }

        p = strstr(line, "Quality=");
        if(p) {
            char *end;

            p += strlen("Quality=");
            end = p;
            while(*end && !isspace((unsigned char)*end)) {
                end++;
            }
            *end = '\0';
            wifi_copy_field(cur.quality, sizeof(cur.quality), p);
        }

        p = strstr(line, "Signal level=");
        if(p) {
            char *end;

            p += strlen("Signal level=");
            end = p;
            while(*end && *end != '\r' && *end != '\n') {
                end++;
            }
            *end = '\0';
            wifi_copy_field(cur.signal, sizeof(cur.signal), p);
        }

        p = strstr(line, "Encryption key:");
        if(p) {
            cur.encrypted = strstr(p, "on") != NULL;
            snprintf(cur.security, sizeof(cur.security), "%s",
                     cur.encrypted ? "Secured" : "Open");
        }

        if(strstr(line, "WPA3")) {
            snprintf(cur.security, sizeof(cur.security), "WPA3");
            cur.encrypted = 1;
        } else if(strstr(line, "WPA2")) {
            snprintf(cur.security, sizeof(cur.security), "WPA2");
            cur.encrypted = 1;
        } else if(strstr(line, "WPA")) {
            snprintf(cur.security, sizeof(cur.security), "WPA");
            cur.encrypted = 1;
        }
    }

    if(have_cell) {
        wifi_scan_store_ap(list, count, &cur);
    }

    rc = shell_exit_code(pclose(fp));
    if(rc != 0 && *count == 0) {
        if(err && err_len > 0) {
            snprintf(err, err_len, "scan failed, rc=%d", rc);
        }
        return -1;
    }

    return 0;
}

static void *wifi_scan_thread_cb(void *arg)
{
    wifi_ap_info_t list[NET_MAX_APS];
    int count = 0;
    char err[96] = "";
    int rc;

    (void)arg;

    rc = wifi_scan_collect(list, &count, err, sizeof(err));

    pthread_mutex_lock(&network_lock);
    if(rc == 0) {
        memcpy(network_aps, list, sizeof(network_aps));
        network_ap_count = count;
        network_selected_ap = count > 0 ? 0 : -1;
        if(network_selected_ap >= 0) {
            snprintf(network_selected_ssid, sizeof(network_selected_ssid), "%s",
                     network_aps[network_selected_ap].ssid);
        } else {
            network_selected_ssid[0] = '\0';
        }
        network_set_status_locked(count > 0 ? "Scan complete: %d networks" :
                                  "Scan complete: no networks", count);
    } else {
        network_ap_count = 0;
        network_selected_ap = -1;
        network_selected_ssid[0] = '\0';
        network_set_status_locked("%s", err[0] ? err : "WiFi scan failed");
    }
    network_scan_busy = 0;
    pthread_mutex_unlock(&network_lock);

    return NULL;
}

static void wifi_write_quoted(FILE *fp, const char *text)
{
    const unsigned char *p = (const unsigned char *)text;

    fputc('"', fp);
    while(p && *p) {
        if(*p == '"' || *p == '\\') {
            fputc('\\', fp);
            fputc(*p, fp);
        } else if(*p >= 32 && *p < 127) {
            fputc(*p, fp);
        }
        p++;
    }
    fputc('"', fp);
}

static int wifi_write_config(const char *ssid, const char *password)
{
    FILE *fp;

    fp = fopen(NET_WIFI_CONF, "w");
    if(!fp) {
        return -1;
    }

    fprintf(fp, "ctrl_interface=/var/run/wpa_supplicant\n");
    fprintf(fp, "ap_scan=1\n\n");
    fprintf(fp, "network={\n");
    fprintf(fp, "    ssid=");
    wifi_write_quoted(fp, ssid);
    fprintf(fp, "\n");
    fprintf(fp, "    scan_ssid=1\n");
    if(password && password[0]) {
        fprintf(fp, "    psk=");
        wifi_write_quoted(fp, password);
        fprintf(fp, "\n");
    } else {
        fprintf(fp, "    key_mgmt=NONE\n");
    }
    fprintf(fp, "}\n");
    fclose(fp);
    chmod(NET_WIFI_CONF, 0600);
    return 0;
}

static void *wifi_connect_thread_cb(void *arg)
{
    wifi_connect_request_t *req = (wifi_connect_request_t *)arg;
    char ip[64];
    int rc;

    if(!req) {
        return NULL;
    }

    if(!path_exists("/sys/class/net/" NET_WIFI_IFACE)) {
        pthread_mutex_lock(&network_lock);
        network_connect_busy = 0;
        network_set_status_locked(NET_WIFI_IFACE " missing");
        pthread_mutex_unlock(&network_lock);
        free(req);
        return NULL;
    }

    if(req->password[0] && strlen(req->password) < 8U) {
        pthread_mutex_lock(&network_lock);
        network_connect_busy = 0;
        network_set_status_locked("Password must be at least 8 chars");
        pthread_mutex_unlock(&network_lock);
        free(req);
        return NULL;
    }

    if(wifi_write_config(req->ssid, req->password) != 0) {
        pthread_mutex_lock(&network_lock);
        network_connect_busy = 0;
        network_set_status_locked("Failed to write WiFi config");
        pthread_mutex_unlock(&network_lock);
        free(req);
        return NULL;
    }

    rc = system("mkdir -p /var/run/wpa_supplicant; "
                "wpa_cli -i " NET_WIFI_IFACE " terminate >/dev/null 2>&1 || true; "
                "ifconfig " NET_WIFI_IFACE " up >" NET_WIFI_CONNECT_LOG " 2>&1 && "
                "wpa_supplicant -B -i " NET_WIFI_IFACE " -D nl80211,wext -c "
                NET_WIFI_CONF " >>" NET_WIFI_CONNECT_LOG " 2>&1 && "
                "sleep 3 && "
                "udhcpc -q -n -t 5 -p /var/run/udhcpc." NET_WIFI_IFACE ".pid -i "
                NET_WIFI_IFACE " >>" NET_WIFI_CONNECT_LOG " 2>&1");
    rc = shell_exit_code(rc);

    pthread_mutex_lock(&network_lock);
    network_connect_busy = 0;
    if(read_iface_ip(NET_WIFI_IFACE, ip, sizeof(ip)) == 0) {
        network_set_status_locked("Connected to %s  %s", req->ssid, ip);
    } else {
        network_set_status_locked("Connect failed, rc=%d", rc);
    }
    pthread_mutex_unlock(&network_lock);

    free(req);
    return NULL;
}

static int camera_read_stored_thumb(const char *path)
{
    FILE *fp;
    size_t total = 0;

    if(!path || !path[0]) {
        return -1;
    }

    fp = fopen(path, "rb");
    if(!fp) {
        return -1;
    }

    while(total < CAMERA_STORED_THUMB_BYTES) {
        size_t n = fread(camera_stored_thumb_buf + total, 1,
                         CAMERA_STORED_THUMB_BYTES - total, fp);
        if(n == 0) {
            break;
        }
        total += n;
    }

    fclose(fp);
    return total == CAMERA_STORED_THUMB_BYTES ? 0 : -1;
}

static int camera_path_has_suffix(const char *path, const char *suffix)
{
    size_t path_len;
    size_t suffix_len;

    if(!path || !suffix) {
        return 0;
    }

    path_len = strlen(path);
    suffix_len = strlen(suffix);
    if(path_len < suffix_len) {
        return 0;
    }

    return strcmp(path + path_len - suffix_len, suffix) == 0;
}

static size_t camera_photo_ext_len(const char *name)
{
    if(camera_path_has_suffix(name, ".ppm") ||
       camera_path_has_suffix(name, ".jpg")) {
        return 4U;
    }
    if(camera_path_has_suffix(name, ".jpeg")) {
        return 5U;
    }
    return 0U;
}

static void camera_fill_rgb565(uint8_t *dst, unsigned width, unsigned height,
                               uint32_t color)
{
    uint16_t rgb565 = rgb565_from_hex(color);

    for(unsigned y = 0; y < height; y++) {
        for(unsigned x = 0; x < width; x++) {
            size_t off = ((size_t)y * width + (size_t)x) * 2U;

            dst[off + 0] = (uint8_t)(rgb565 & 0xFFU);
            dst[off + 1] = (uint8_t)(rgb565 >> 8);
        }
    }
}

static void camera_write_rgb565(uint8_t *dst, unsigned dst_w,
                                unsigned x, unsigned y,
                                unsigned r, unsigned g, unsigned b)
{
    uint16_t rgb565 = (uint16_t)(((r & 0xF8U) << 8) |
                                 ((g & 0xFCU) << 3) |
                                 (b >> 3));
    size_t off = ((size_t)y * dst_w + (size_t)x) * 2U;

    dst[off + 0] = (uint8_t)(rgb565 & 0xFFU);
    dst[off + 1] = (uint8_t)(rgb565 >> 8);
}

static void camera_scale_stored_thumb_cover(uint8_t *dst, unsigned dst_w,
                                            unsigned dst_h)
{
    for(unsigned y = 0; y < dst_h; y++) {
        unsigned src_y = (unsigned)(((uint64_t)y * CAMERA_STORED_THUMB_H) / dst_h);

        if(src_y >= CAMERA_STORED_THUMB_H) {
            src_y = CAMERA_STORED_THUMB_H - 1U;
        }

        for(unsigned x = 0; x < dst_w; x++) {
            unsigned src_x = (unsigned)(((uint64_t)x * CAMERA_STORED_THUMB_W) / dst_w);
            size_t dst_off = ((size_t)y * dst_w + (size_t)x) * 2U;
            size_t src_off;

            if(src_x >= CAMERA_STORED_THUMB_W) {
                src_x = CAMERA_STORED_THUMB_W - 1U;
            }

            src_off = ((size_t)src_y * CAMERA_STORED_THUMB_W + (size_t)src_x) * 2U;
            dst[dst_off + 0] = camera_stored_thumb_buf[src_off + 0];
            dst[dst_off + 1] = camera_stored_thumb_buf[src_off + 1];
        }
    }
}

static void camera_scale_stored_thumb_contain(uint8_t *dst, unsigned dst_w,
                                              unsigned dst_h)
{
    unsigned draw_w = dst_w;
    unsigned draw_h = dst_h;
    unsigned offset_x;
    unsigned offset_y;

    if(dst_w == 0 || dst_h == 0) {
        return;
    }

    camera_fill_rgb565(dst, dst_w, dst_h, 0x05070A);

    if((uint64_t)CAMERA_STORED_THUMB_W * dst_h >
       (uint64_t)CAMERA_STORED_THUMB_H * dst_w) {
        draw_h = (unsigned)(((uint64_t)CAMERA_STORED_THUMB_H * dst_w) /
                            CAMERA_STORED_THUMB_W);
        if(draw_h < 1U) {
            draw_h = 1U;
        }
    } else {
        draw_w = (unsigned)(((uint64_t)CAMERA_STORED_THUMB_W * dst_h) /
                            CAMERA_STORED_THUMB_H);
        if(draw_w < 1U) {
            draw_w = 1U;
        }
    }

    offset_x = (dst_w - draw_w) / 2U;
    offset_y = (dst_h - draw_h) / 2U;

    for(unsigned y = 0; y < draw_h; y++) {
        unsigned src_y = (unsigned)(((uint64_t)y * CAMERA_STORED_THUMB_H) /
                                    draw_h);

        if(src_y >= CAMERA_STORED_THUMB_H) {
            src_y = CAMERA_STORED_THUMB_H - 1U;
        }

        for(unsigned x = 0; x < draw_w; x++) {
            unsigned src_x = (unsigned)(((uint64_t)x * CAMERA_STORED_THUMB_W) /
                                        draw_w);
            size_t dst_off = ((size_t)(offset_y + y) * dst_w +
                              (size_t)(offset_x + x)) * 2U;
            size_t src_off;

            if(src_x >= CAMERA_STORED_THUMB_W) {
                src_x = CAMERA_STORED_THUMB_W - 1U;
            }

            src_off = ((size_t)src_y * CAMERA_STORED_THUMB_W +
                       (size_t)src_x) * 2U;
            dst[dst_off + 0] = camera_stored_thumb_buf[src_off + 0];
            dst[dst_off + 1] = camera_stored_thumb_buf[src_off + 1];
        }
    }
}

typedef struct {
    struct jpeg_error_mgr pub;
    jmp_buf setjmp_buffer;
} camera_jpeg_error_mgr_t;

static void camera_jpeg_error_exit(j_common_ptr cinfo)
{
    camera_jpeg_error_mgr_t *err = (camera_jpeg_error_mgr_t *)cinfo->err;
    longjmp(err->setjmp_buffer, 1);
}

static int camera_save_rgb565_jpeg(const char *path, const uint8_t *src,
                                   unsigned width, unsigned height,
                                   int quality)
{
    FILE *fp = NULL;
    struct jpeg_compress_struct cinfo;
    camera_jpeg_error_mgr_t jerr;
    uint8_t *row = NULL;
    int rc = -1;

    if(!path || !src || width == 0U || height == 0U) {
        return -1;
    }

    fp = fopen(path, "wb");
    if(!fp) {
        return -1;
    }
    row = malloc((size_t)width * 3U);
    if(!row) {
        goto out_close;
    }

    memset(&cinfo, 0, sizeof(cinfo));
    cinfo.err = jpeg_std_error(&jerr.pub);
    jerr.pub.error_exit = camera_jpeg_error_exit;
    if(setjmp(jerr.setjmp_buffer)) {
        jpeg_destroy_compress(&cinfo);
        goto out_close;
    }

    jpeg_create_compress(&cinfo);
    jpeg_stdio_dest(&cinfo, fp);
    cinfo.image_width = width;
    cinfo.image_height = height;
    cinfo.input_components = 3;
    cinfo.in_color_space = JCS_RGB;
    jpeg_set_defaults(&cinfo);
    jpeg_set_quality(&cinfo, quality, TRUE);
    cinfo.optimize_coding = TRUE;
    jpeg_start_compress(&cinfo, TRUE);

    while(cinfo.next_scanline < cinfo.image_height) {
        unsigned y = cinfo.next_scanline;
        JSAMPROW row_pointer[1];

        for(unsigned x = 0; x < width; x++) {
            uint8_t r;
            uint8_t g;
            uint8_t b;

            camera_rgb565_to_rgb(src, width, x, y, &r, &g, &b);
            row[x * 3U + 0U] = r;
            row[x * 3U + 1U] = g;
            row[x * 3U + 2U] = b;
        }
        row_pointer[0] = row;
        jpeg_write_scanlines(&cinfo, row_pointer, 1);
    }

    jpeg_finish_compress(&cinfo);
    jpeg_destroy_compress(&cinfo);
    rc = 0;

out_close:
    free(row);
    if(fclose(fp) != 0) {
        rc = -1;
    }
    if(rc != 0) {
        unlink(path);
    }
    return rc;
}

static int camera_save_rgb565_thumb_contain(const char *path,
                                            const uint8_t *src,
                                            unsigned src_w,
                                            unsigned src_h,
                                            unsigned dst_w,
                                            unsigned dst_h)
{
    FILE *fp;
    unsigned draw_w = dst_w;
    unsigned draw_h = dst_h;
    unsigned offset_x;
    unsigned offset_y;
    uint8_t black[2] = {0, 0};

    if(!path || !src || src_w == 0U || src_h == 0U ||
       dst_w == 0U || dst_h == 0U) {
        return -1;
    }
    fp = fopen(path, "wb");
    if(!fp) {
        return -1;
    }

    if((uint64_t)src_w * dst_h > (uint64_t)src_h * dst_w) {
        draw_h = (unsigned)(((uint64_t)src_h * dst_w) / src_w);
        if(draw_h < 1U) {
            draw_h = 1U;
        }
    } else {
        draw_w = (unsigned)(((uint64_t)src_w * dst_h) / src_h);
        if(draw_w < 1U) {
            draw_w = 1U;
        }
    }
    offset_x = (dst_w - draw_w) / 2U;
    offset_y = (dst_h - draw_h) / 2U;

    for(unsigned y = 0; y < dst_h; y++) {
        for(unsigned x = 0; x < dst_w; x++) {
            const uint8_t *pixel = black;

            if(x >= offset_x && x < offset_x + draw_w &&
               y >= offset_y && y < offset_y + draw_h) {
                unsigned sx = (unsigned)(((uint64_t)(x - offset_x) *
                                           src_w) / draw_w);
                unsigned sy = (unsigned)(((uint64_t)(y - offset_y) *
                                           src_h) / draw_h);

                if(sx >= src_w) {
                    sx = src_w - 1U;
                }
                if(sy >= src_h) {
                    sy = src_h - 1U;
                }
                pixel = src + ((size_t)sy * src_w + sx) * 2U;
            }
            if(fwrite(pixel, 1, 2, fp) != 2) {
                fclose(fp);
                unlink(path);
                return -1;
            }
        }
    }

    if(fclose(fp) != 0) {
        unlink(path);
        return -1;
    }
    return 0;
}

static int camera_decode_png_to_rgb565(const char *path, uint8_t *dst,
                                       unsigned dst_w, unsigned dst_h,
                                       int contain)
{
    FILE *fp = NULL;
    png_structp png = NULL;
    png_infop info = NULL;
    png_bytep image = NULL;
    png_bytep *rows = NULL;
    png_uint_32 png_w = 0;
    png_uint_32 png_h = 0;
    png_size_t rowbytes;
    int color_type;
    int bit_depth;
    unsigned src_w;
    unsigned src_h;
    int rc = -1;

    if(!path || !dst || dst_w == 0 || dst_h == 0) {
        return -1;
    }

    fp = fopen(path, "rb");
    if(!fp) {
        return -1;
    }

    png = png_create_read_struct(PNG_LIBPNG_VER_STRING, NULL, NULL, NULL);
    if(!png) {
        goto out;
    }

    info = png_create_info_struct(png);
    if(!info) {
        goto out;
    }

    if(setjmp(png_jmpbuf(png))) {
        goto out;
    }

    png_init_io(png, fp);
    png_read_info(png, info);
    png_get_IHDR(png, info, &png_w, &png_h, &bit_depth, &color_type,
                 NULL, NULL, NULL);

    if(png_w == 0 || png_h == 0 || png_w > 8192U || png_h > 8192U) {
        goto out;
    }

    if(bit_depth == 16) {
        png_set_strip_16(png);
    }
    if(color_type == PNG_COLOR_TYPE_PALETTE) {
        png_set_palette_to_rgb(png);
    }
    if(color_type == PNG_COLOR_TYPE_GRAY && bit_depth < 8) {
        png_set_expand_gray_1_2_4_to_8(png);
    }
    if(png_get_valid(png, info, PNG_INFO_tRNS)) {
        png_set_tRNS_to_alpha(png);
    }
    if(color_type == PNG_COLOR_TYPE_GRAY ||
       color_type == PNG_COLOR_TYPE_GRAY_ALPHA) {
        png_set_gray_to_rgb(png);
    }
    if(!(color_type & PNG_COLOR_MASK_ALPHA)) {
        png_set_add_alpha(png, 0xFF, PNG_FILLER_AFTER);
    }

    png_read_update_info(png, info);
    rowbytes = png_get_rowbytes(png, info);
    src_w = (unsigned)png_get_image_width(png, info);
    src_h = (unsigned)png_get_image_height(png, info);
    if(src_w == 0 || src_h == 0 || rowbytes < (png_size_t)src_w * 4U) {
        goto out;
    }

    image = malloc((size_t)rowbytes * src_h);
    rows = malloc(sizeof(*rows) * src_h);
    if(!image || !rows) {
        goto out;
    }
    for(unsigned y = 0; y < src_h; y++) {
        rows[y] = image + (size_t)y * rowbytes;
    }
    png_read_image(png, rows);

    if(contain) {
        unsigned draw_w = dst_w;
        unsigned draw_h = dst_h;
        unsigned offset_x;
        unsigned offset_y;

        camera_fill_rgb565(dst, dst_w, dst_h, 0x05070A);

        if((uint64_t)src_w * dst_h > (uint64_t)src_h * dst_w) {
            draw_h = (unsigned)(((uint64_t)src_h * dst_w) / src_w);
            if(draw_h < 1U) {
                draw_h = 1U;
            }
        } else {
            draw_w = (unsigned)(((uint64_t)src_w * dst_h) / src_h);
            if(draw_w < 1U) {
                draw_w = 1U;
            }
        }

        offset_x = (dst_w - draw_w) / 2U;
        offset_y = (dst_h - draw_h) / 2U;

        for(unsigned y = 0; y < draw_h; y++) {
            unsigned src_y = (unsigned)(((uint64_t)y * src_h) / draw_h);

            if(src_y >= src_h) {
                src_y = src_h - 1U;
            }

            for(unsigned x = 0; x < draw_w; x++) {
                unsigned src_x = (unsigned)(((uint64_t)x * src_w) / draw_w);
                const unsigned char *p;
                unsigned a;
                unsigned r;
                unsigned g;
                unsigned b;

                if(src_x >= src_w) {
                    src_x = src_w - 1U;
                }

                p = image + (size_t)src_y * rowbytes + (size_t)src_x * 4U;
                a = p[3];
                r = ((unsigned)p[0] * a) / 255U;
                g = ((unsigned)p[1] * a) / 255U;
                b = ((unsigned)p[2] * a) / 255U;
                camera_write_rgb565(dst, dst_w, offset_x + x, offset_y + y,
                                    r, g, b);
            }
        }
    } else {
        unsigned src_x0 = 0;
        unsigned src_y0 = 0;
        unsigned visible_w = src_w;
        unsigned visible_h = src_h;

        if((uint64_t)src_w * dst_h > (uint64_t)src_h * dst_w) {
            visible_w = (unsigned)(((uint64_t)src_h * dst_w) / dst_h);
            if(visible_w < 1U) {
                visible_w = 1U;
            }
            if(visible_w > src_w) {
                visible_w = src_w;
            }
            src_x0 = (src_w - visible_w) / 2U;
        } else {
            visible_h = (unsigned)(((uint64_t)src_w * dst_h) / dst_w);
            if(visible_h < 1U) {
                visible_h = 1U;
            }
            if(visible_h > src_h) {
                visible_h = src_h;
            }
            src_y0 = (src_h - visible_h) / 2U;
        }

        for(unsigned y = 0; y < dst_h; y++) {
            unsigned src_y = src_y0 +
                             (unsigned)(((uint64_t)y * visible_h) / dst_h);

            if(src_y >= src_h) {
                src_y = src_h - 1U;
            }

            for(unsigned x = 0; x < dst_w; x++) {
                unsigned src_x = src_x0 +
                                 (unsigned)(((uint64_t)x * visible_w) / dst_w);
                const unsigned char *p;
                unsigned a;
                unsigned r;
                unsigned g;
                unsigned b;

                if(src_x >= src_w) {
                    src_x = src_w - 1U;
                }

                p = image + (size_t)src_y * rowbytes + (size_t)src_x * 4U;
                a = p[3];
                r = ((unsigned)p[0] * a) / 255U;
                g = ((unsigned)p[1] * a) / 255U;
                b = ((unsigned)p[2] * a) / 255U;
                camera_write_rgb565(dst, dst_w, x, y, r, g, b);
            }
        }
    }

    rc = 0;

out:
    free(rows);
    free(image);
    if(png || info) {
        png_destroy_read_struct(&png, info ? &info : NULL, NULL);
    }
    if(fp) {
        fclose(fp);
    }
    return rc;
}

static int camera_decode_jpeg_to_rgb565(const char *path, uint8_t *dst,
                                        unsigned dst_w, unsigned dst_h,
                                        int contain)
{
    FILE *fp = NULL;
    struct jpeg_decompress_struct cinfo;
    camera_jpeg_error_mgr_t jerr;
    uint8_t *image = NULL;
    int created = 0;
    int rc = -1;

    if(!path || !dst || dst_w == 0 || dst_h == 0) {
        return -1;
    }

    fp = fopen(path, "rb");
    if(!fp) {
        return -1;
    }

    memset(&cinfo, 0, sizeof(cinfo));
    cinfo.err = jpeg_std_error(&jerr.pub);
    jerr.pub.error_exit = camera_jpeg_error_exit;
    if(setjmp(jerr.setjmp_buffer)) {
        goto out;
    }

    jpeg_create_decompress(&cinfo);
    created = 1;
    jpeg_stdio_src(&cinfo, fp);
    jpeg_read_header(&cinfo, TRUE);
    cinfo.out_color_space = JCS_RGB;
    jpeg_start_decompress(&cinfo);

    if(cinfo.output_width == 0 || cinfo.output_height == 0 ||
       cinfo.output_width > 8192U || cinfo.output_height > 8192U ||
       cinfo.output_components != 3) {
        goto out;
    }

    image = malloc((size_t)cinfo.output_width * cinfo.output_height * 3U);
    if(!image) {
        goto out;
    }
    while(cinfo.output_scanline < cinfo.output_height) {
        JSAMPROW row[1];

        row[0] = image + (size_t)cinfo.output_scanline *
                 cinfo.output_width * 3U;
        jpeg_read_scanlines(&cinfo, row, 1);
    }
    jpeg_finish_decompress(&cinfo);

    if(contain) {
        unsigned src_w = cinfo.output_width;
        unsigned src_h = cinfo.output_height;
        unsigned draw_w = dst_w;
        unsigned draw_h = dst_h;
        unsigned offset_x;
        unsigned offset_y;

        camera_fill_rgb565(dst, dst_w, dst_h, 0x05070A);
        if((uint64_t)src_w * dst_h > (uint64_t)src_h * dst_w) {
            draw_h = (unsigned)(((uint64_t)src_h * dst_w) / src_w);
            if(draw_h < 1U) {
                draw_h = 1U;
            }
        } else {
            draw_w = (unsigned)(((uint64_t)src_w * dst_h) / src_h);
            if(draw_w < 1U) {
                draw_w = 1U;
            }
        }
        offset_x = (dst_w - draw_w) / 2U;
        offset_y = (dst_h - draw_h) / 2U;

        for(unsigned y = 0; y < draw_h; y++) {
            unsigned src_y = (unsigned)(((uint64_t)y * src_h) / draw_h);

            if(src_y >= src_h) {
                src_y = src_h - 1U;
            }
            for(unsigned x = 0; x < draw_w; x++) {
                unsigned src_x = (unsigned)(((uint64_t)x * src_w) / draw_w);
                const uint8_t *p;

                if(src_x >= src_w) {
                    src_x = src_w - 1U;
                }
                p = image + ((size_t)src_y * src_w + src_x) * 3U;
                camera_write_rgb565(dst, dst_w, offset_x + x, offset_y + y,
                                    p[0], p[1], p[2]);
            }
        }
    } else {
        unsigned src_w = cinfo.output_width;
        unsigned src_h = cinfo.output_height;
        unsigned src_x0 = 0;
        unsigned src_y0 = 0;
        unsigned visible_w = src_w;
        unsigned visible_h = src_h;

        if((uint64_t)src_w * dst_h > (uint64_t)src_h * dst_w) {
            visible_w = (unsigned)(((uint64_t)src_h * dst_w) / dst_h);
            if(visible_w < 1U) {
                visible_w = 1U;
            }
            if(visible_w > src_w) {
                visible_w = src_w;
            }
            src_x0 = (src_w - visible_w) / 2U;
        } else {
            visible_h = (unsigned)(((uint64_t)src_w * dst_h) / dst_w);
            if(visible_h < 1U) {
                visible_h = 1U;
            }
            if(visible_h > src_h) {
                visible_h = src_h;
            }
            src_y0 = (src_h - visible_h) / 2U;
        }

        for(unsigned y = 0; y < dst_h; y++) {
            unsigned src_y = src_y0 +
                             (unsigned)(((uint64_t)y * visible_h) / dst_h);

            if(src_y >= src_h) {
                src_y = src_h - 1U;
            }
            for(unsigned x = 0; x < dst_w; x++) {
                unsigned src_x = src_x0 +
                                 (unsigned)(((uint64_t)x * visible_w) / dst_w);
                const uint8_t *p;

                if(src_x >= src_w) {
                    src_x = src_w - 1U;
                }
                p = image + ((size_t)src_y * src_w + src_x) * 3U;
                camera_write_rgb565(dst, dst_w, x, y, p[0], p[1], p[2]);
            }
        }
    }

    rc = 0;

out:
    free(image);
    if(created) {
        jpeg_destroy_decompress(&cinfo);
    }
    if(fp) {
        fclose(fp);
    }
    return rc;
}

static void camera_apply_canvas(lv_obj_t *canvas, lv_obj_t *hint,
                                const char *thumb_path, uint8_t *buf,
                                unsigned width, unsigned height,
                                int contain)
{
    int has_image;
    int is_png;
    int is_jpeg;

    if(!canvas) {
        return;
    }

    is_png = camera_path_has_suffix(thumb_path, ".png");
    is_jpeg = camera_path_has_suffix(thumb_path, ".jpg") ||
              camera_path_has_suffix(thumb_path, ".jpeg");
    has_image = !is_png && !is_jpeg && camera_read_stored_thumb(thumb_path) == 0;
    if(has_image && contain) {
        camera_scale_stored_thumb_contain(buf, width, height);
    } else if(has_image) {
        camera_scale_stored_thumb_cover(buf, width, height);
    } else if(is_jpeg && camera_decode_jpeg_to_rgb565(thumb_path, buf, width,
                                                      height, contain) == 0) {
        has_image = 1;
    } else if(is_png && camera_decode_png_to_rgb565(thumb_path, buf, width,
                                                    height, contain) == 0) {
        has_image = 1;
    } else {
        camera_fill_placeholder(buf, width, height);
    }

    lv_canvas_set_buffer(canvas, buf, width, height, LV_COLOR_FORMAT_RGB565);
    lv_obj_invalidate(canvas);

    if(hint) {
        if(has_image) {
            lv_obj_add_flag(hint, LV_OBJ_FLAG_HIDDEN);
        } else {
            lv_obj_clear_flag(hint, LV_OBJ_FLAG_HIDDEN);
        }
    }
}

static void camera_apply_preview_placeholder(lv_obj_t *canvas, lv_obj_t *hint,
                                             uint8_t *buf, unsigned width,
                                             unsigned height)
{
    if(!canvas || !buf) {
        return;
    }

    camera_fill_placeholder(buf, width, height);
    lv_canvas_set_buffer(canvas, buf, width, height, LV_COLOR_FORMAT_RGB565);
    lv_obj_invalidate(canvas);
    if(hint) {
        lv_label_set_text(hint, "Starting live preview");
        lv_obj_clear_flag(hint, LV_OBJ_FLAG_HIDDEN);
    }
}

static unsigned camera_preview_view_width(void)
{
    int w;

    if(!display_orientation_is_landscape()) {
        return CAMERA_PREVIEW_VIEW_PORTRAIT_W;
    }

    w = display_logical_width() - 24 - 260 - 24 - 20;
    if(w < CAMERA_PREVIEW_VIEW_PORTRAIT_W) {
        w = CAMERA_PREVIEW_VIEW_PORTRAIT_W;
    }
    if(w > CAMERA_PREVIEW_VIEW_MAX_W) {
        w = CAMERA_PREVIEW_VIEW_MAX_W;
    }
    return (unsigned)w;
}

static unsigned camera_preview_view_height(void)
{
    int h;

    if(!display_orientation_is_landscape()) {
        return CAMERA_PREVIEW_VIEW_PORTRAIT_H;
    }

    h = display_logical_height() - page_content_top_y(144);
    if(h < 260) {
        h = 260;
    }
    if(h > CAMERA_PREVIEW_VIEW_MAX_H) {
        h = CAMERA_PREVIEW_VIEW_MAX_H;
    }
    return (unsigned)h;
}

static unsigned camera_gallery_view_width(void)
{
    int w = display_logical_width();

    if(w < 1) {
        w = 1;
    }
    if(w > CAMERA_GALLERY_VIEW_MAX_W) {
        w = CAMERA_GALLERY_VIEW_MAX_W;
    }
    return (unsigned)w;
}

static unsigned camera_gallery_view_height(void)
{
    int h = display_logical_height() - 54;

    if(h < 1) {
        h = 1;
    }
    if(h > CAMERA_GALLERY_VIEW_MAX_H) {
        h = CAMERA_GALLERY_VIEW_MAX_H;
    }
    return (unsigned)h;
}

static int camera_find_latest_capture(char *photo, size_t photo_len,
                                      char *thumb, size_t thumb_len)
{
    DIR *dir = opendir(CAMERA_PHOTO_DIR);
    struct dirent *ent;
    time_t best_time = 0;
    char best_photo[192] = "";
    char best_thumb[192] = "";

    if(!dir) {
        return -1;
    }

    while((ent = readdir(dir)) != NULL) {
        char path[192];
        char thumb_path[192];
        struct stat st;
        size_t len = strlen(ent->d_name);
        size_t ext_len = camera_photo_ext_len(ent->d_name);

        if(ext_len == 0U) {
            continue;
        }

        snprintf(path, sizeof(path), "%s/%s", CAMERA_PHOTO_DIR, ent->d_name);
        if(stat(path, &st) != 0 || !S_ISREG(st.st_mode)) {
            continue;
        }

        snprintf(thumb_path, sizeof(thumb_path), "%s/%.*s.thumb.rgb565",
                 CAMERA_PHOTO_DIR, (int)(len - ext_len), ent->d_name);

        if(st.st_mtime >= best_time) {
            best_time = st.st_mtime;
            snprintf(best_photo, sizeof(best_photo), "%s", path);
            snprintf(best_thumb, sizeof(best_thumb), "%s", thumb_path);
        }
    }

    closedir(dir);

    if(!best_photo[0]) {
        return -1;
    }

    snprintf(photo, photo_len, "%s", best_photo);
    snprintf(thumb, thumb_len, "%s", best_thumb);
    return 0;
}

static void camera_gallery_insert_item(const char *photo, const char *thumb,
                                       time_t mtime)
{
    int insert_at = camera_gallery_count;

    if(!photo || !photo[0] || !thumb || !thumb[0]) {
        return;
    }

    while(insert_at > 0 &&
          camera_gallery_items[insert_at - 1].mtime < mtime) {
        if(insert_at < CAMERA_GALLERY_MAX_ITEMS) {
            camera_gallery_items[insert_at] =
                camera_gallery_items[insert_at - 1];
        }
        insert_at--;
    }

    if(insert_at >= CAMERA_GALLERY_MAX_ITEMS) {
        return;
    }

    snprintf(camera_gallery_items[insert_at].photo,
             sizeof(camera_gallery_items[insert_at].photo), "%s", photo);
    snprintf(camera_gallery_items[insert_at].thumb,
             sizeof(camera_gallery_items[insert_at].thumb), "%s", thumb);
    camera_gallery_items[insert_at].mtime = mtime;
    if(camera_gallery_count < CAMERA_GALLERY_MAX_ITEMS) {
        camera_gallery_count++;
    }
}

static void camera_gallery_scan_dir(const char *dir_path, int screenshot_dir)
{
    DIR *dir = opendir(dir_path);
    struct dirent *ent;

    if(!dir) {
        return;
    }

    while((ent = readdir(dir)) != NULL) {
        char path[192];
        char thumb_path[192];
        struct stat st;
        size_t len;

        len = strlen(ent->d_name);
        if(screenshot_dir) {
            if(len < 5 || strcmp(ent->d_name + len - 4, ".png") != 0) {
                continue;
            }
        } else if(camera_photo_ext_len(ent->d_name) == 0U) {
            continue;
        }

        snprintf(path, sizeof(path), "%s/%s", dir_path, ent->d_name);
        if(stat(path, &st) != 0 || !S_ISREG(st.st_mode)) {
            continue;
        }

        if(screenshot_dir) {
            snprintf(thumb_path, sizeof(thumb_path), "%s", path);
        } else {
            size_t ext_len = camera_photo_ext_len(ent->d_name);
            snprintf(thumb_path, sizeof(thumb_path), "%s/%.*s.thumb.rgb565",
                     dir_path, (int)(len - ext_len), ent->d_name);
        }

        camera_gallery_insert_item(path, thumb_path, st.st_mtime);
    }

    closedir(dir);
}

static void camera_gallery_scan(void)
{
    camera_gallery_count = 0;
    camera_gallery_scan_dir(CAMERA_PHOTO_DIR, 0);
    camera_gallery_scan_dir(SCREENSHOT_DIR, 1);

    if(camera_gallery_count == 0) {
        camera_gallery_selected = 0;
    } else if(camera_gallery_selected >= camera_gallery_count) {
        camera_gallery_selected = camera_gallery_count - 1;
    } else if(camera_gallery_selected < 0) {
        camera_gallery_selected = 0;
    }
}

static void camera_gallery_select(int index)
{
    if(index < 0 || index >= camera_gallery_count) {
        return;
    }

    camera_gallery_selected = index;
    pthread_mutex_lock(&camera_lock);
    snprintf(camera_last_photo_path, sizeof(camera_last_photo_path), "%s",
             camera_gallery_items[index].photo);
    snprintf(camera_last_thumb_path, sizeof(camera_last_thumb_path), "%s",
             camera_gallery_items[index].thumb);
    pthread_mutex_unlock(&camera_lock);
}

static void camera_refresh_latest_from_disk(void)
{
    char photo[192];
    char thumb[192];

    if(camera_find_latest_capture(photo, sizeof(photo), thumb, sizeof(thumb)) == 0) {
        pthread_mutex_lock(&camera_lock);
        snprintf(camera_last_photo_path, sizeof(camera_last_photo_path), "%s", photo);
        snprintf(camera_last_thumb_path, sizeof(camera_last_thumb_path), "%s", thumb);
        pthread_mutex_unlock(&camera_lock);
    }
}

static void camera_set_status(const char *text, int result)
{
    pthread_mutex_lock(&camera_lock);
    snprintf(camera_status_text, sizeof(camera_status_text), "%s", text);
    camera_last_result = result;
    camera_result_ready = 1;
    pthread_mutex_unlock(&camera_lock);
}

static void camera_set_preview_status(const char *text, int result, int active)
{
    pthread_mutex_lock(&camera_lock);
    snprintf(camera_preview_status_text, sizeof(camera_preview_status_text), "%s", text);
    camera_preview_last_result = result;
    camera_preview_active = active;
    camera_result_ready = 1;
    pthread_mutex_unlock(&camera_lock);
}

static int camera_focus_motor_available(void)
{
    return access(CAMERA_FOCUS_SYSFS, W_OK) == 0;
}

static void camera_focus_set_display_status(const char *text, int result,
                                            int busy, int pos,
                                            uint64_t metric,
                                            uint32_t hold_ms)
{
    pthread_mutex_lock(&camera_lock);
    snprintf(camera_focus_status_text, sizeof(camera_focus_status_text), "%s",
             text ? text : "");
    camera_focus_last_result = result;
    camera_focus_display_busy = busy;
    if(pos >= CAMERA_FOCUS_MIN_POS) {
        camera_focus_last_pos = pos;
    }
    if(metric) {
        camera_focus_last_metric = metric;
    }
    camera_focus_status_until_us = hold_ms ?
        monotonic_us() + (uint64_t)hold_ms * 1000ULL : 0;
    if(!busy && camera_focus_marker) {
        camera_focus_marker_until_us =
            monotonic_us() + (uint64_t)(hold_ms ? hold_ms : 900U) * 1000ULL;
    }
    camera_result_ready = 1;
    pthread_mutex_unlock(&camera_lock);
}

static int camera_focus_should_stop(void)
{
    int stop;

    pthread_mutex_lock(&camera_focus_lock);
    stop = camera_focus_stop;
    pthread_mutex_unlock(&camera_focus_lock);
    return stop || camera_preview_stop;
}

static int camera_focus_request_superseded(unsigned int req_seq)
{
    int superseded;

    pthread_mutex_lock(&camera_focus_lock);
    superseded = camera_focus_req_seq != req_seq;
    pthread_mutex_unlock(&camera_focus_lock);
    return superseded;
}

static int camera_focus_scan_should_stop(unsigned int req_seq)
{
    return camera_focus_should_stop() ||
        camera_focus_request_superseded(req_seq);
}

static int camera_focus_write_position(int pos)
{
    char buf[24];
    int fd;
    int len;
    ssize_t written;

    if(pos < CAMERA_FOCUS_MIN_POS) {
        pos = CAMERA_FOCUS_MIN_POS;
    }
    if(pos > CAMERA_FOCUS_MAX_POS) {
        pos = CAMERA_FOCUS_MAX_POS;
    }

    fd = open(CAMERA_FOCUS_SYSFS, O_WRONLY | O_CLOEXEC);
    if(fd < 0) {
        return -errno;
    }
    len = snprintf(buf, sizeof(buf), "%d\n", pos);
    written = write(fd, buf, (size_t)len);
    close(fd);

    if(written != len) {
        return written < 0 ? -errno : -EIO;
    }
    return 0;
}

static int camera_focus_commit_position(int pos)
{
    int approach = pos - CAMERA_FOCUS_APPROACH_DELTA;
    int rc;

    if(approach < CAMERA_FOCUS_MIN_POS) {
        approach = CAMERA_FOCUS_MIN_POS;
    }

    if(approach < pos) {
        rc = camera_focus_write_position(approach);
        if(rc != 0) {
            return rc;
        }
        usleep(CAMERA_FOCUS_APPROACH_SETTLE_US);
    }

    rc = camera_focus_write_position(pos);
    if(rc == 0) {
        touch_trace_log("CAMERA_FOCUS_COMMIT pos=%d approach=%d",
                        pos, approach);
    }
    return rc;
}

static int camera_focus_read_position(int *pos)
{
    char buf[32];
    int fd;
    ssize_t len;
    char *endptr = NULL;
    long value;

    if(!pos) {
        return -EINVAL;
    }

    fd = open(CAMERA_FOCUS_SYSFS, O_RDONLY | O_CLOEXEC);
    if(fd < 0) {
        return -errno;
    }

    len = read(fd, buf, sizeof(buf) - 1U);
    close(fd);
    if(len <= 0) {
        return len < 0 ? -errno : -EIO;
    }
    buf[len] = '\0';

    errno = 0;
    value = strtol(buf, &endptr, 10);
    if(errno != 0 || endptr == buf) {
        return -EINVAL;
    }

    if(value < CAMERA_FOCUS_MIN_POS) {
        value = CAMERA_FOCUS_MIN_POS;
    }
    if(value > CAMERA_FOCUS_MAX_POS) {
        value = CAMERA_FOCUS_MAX_POS;
    }

    *pos = (int)value;
    return 0;
}

static int camera_focus_set_power_control(const char *mode)
{
    int fd;
    int rc = 0;
    ssize_t written;
    size_t len;

    if(!mode) {
        return -EINVAL;
    }

    fd = open(CAMERA_FOCUS_POWER_CONTROL, O_WRONLY | O_CLOEXEC);
    if(fd < 0) {
        return -errno;
    }

    len = strlen(mode);
    written = write(fd, mode, len);
    if(written != (ssize_t)len) {
        rc = written < 0 ? -errno : -EIO;
    } else {
        written = write(fd, "\n", 1);
        if(written != 1) {
            rc = written < 0 ? -errno : -EIO;
        }
    }
    close(fd);

    if(rc == 0) {
        touch_trace_log("CAMERA_FOCUS_POWER mode=%s", mode);
    } else {
        touch_trace_log("CAMERA_FOCUS_POWER_FAILED mode=%s rc=%d",
                        mode, rc);
    }
    return rc;
}

static int camera_focus_afm_read_u32(int fd, uint32_t id, uint32_t *value)
{
    struct v4l2_ext_control ctrl;
    struct v4l2_ext_controls ctrls;
    uint32_t tmp = 0;

    if(fd < 0 || !value) {
        return -EINVAL;
    }

    memset(&ctrl, 0, sizeof(ctrl));
    memset(&ctrls, 0, sizeof(ctrls));
    ctrl.id = id;
    ctrl.size = sizeof(tmp);
    ctrl.p_u32 = &tmp;
    ctrls.which = V4L2_CTRL_WHICH_CUR_VAL;
    ctrls.count = 1;
    ctrls.controls = &ctrl;

    if(ioctl(fd, VIDIOC_G_EXT_CTRLS, &ctrls) != 0) {
        return -errno;
    }

    *value = tmp;
    return 0;
}

static int camera_focus_afm_set_enable(int fd)
{
    struct v4l2_ext_control ctrl;
    struct v4l2_ext_controls ctrls;
    uint32_t enable = 1;

    if(fd < 0) {
        return -EINVAL;
    }

    memset(&ctrl, 0, sizeof(ctrl));
    memset(&ctrls, 0, sizeof(ctrls));
    ctrl.id = CAMERA_FOCUS_AFM_ENABLE;
    ctrl.size = sizeof(enable);
    ctrl.p_u32 = &enable;
    ctrls.which = V4L2_CTRL_WHICH_CUR_VAL;
    ctrls.count = 1;
    ctrls.controls = &ctrl;

    if(ioctl(fd, VIDIOC_S_EXT_CTRLS, &ctrls) != 0) {
        return -errno;
    }

    return 0;
}

static void camera_focus_afm_close(void)
{
    if(camera_focus_afm_fd >= 0) {
        close(camera_focus_afm_fd);
        camera_focus_afm_fd = -1;
        camera_focus_afm_node[0] = '\0';
    }
}

static int camera_focus_afm_open(void)
{
    static const char *nodes[] = {
        "/dev/video1",
        "/dev/video2",
        "/dev/video3",
    };
    uint32_t sharp = 0;

    if(camera_focus_afm_fd >= 0) {
        return camera_focus_afm_fd;
    }

    for(size_t i = 0; i < sizeof(nodes) / sizeof(nodes[0]); i++) {
        int fd = open(nodes[i], O_RDWR | O_CLOEXEC);
        if(fd < 0) {
            continue;
        }

        (void)camera_focus_afm_set_enable(fd);
        if(camera_focus_afm_read_u32(fd,
                                     CAMERA_FOCUS_AFM_WIN_A_SHARPNESS,
                                     &sharp) == 0) {
            camera_focus_afm_fd = fd;
            snprintf(camera_focus_afm_node, sizeof(camera_focus_afm_node),
                     "%s", nodes[i]);
            touch_trace_log("CAMERA_FOCUS_AFM_OPEN node=%s sharp=%u",
                            camera_focus_afm_node, sharp);
            camera_focus_afm_warned = 0;
            return camera_focus_afm_fd;
        }

        close(fd);
    }

    if(!camera_focus_afm_warned) {
        touch_trace_log("CAMERA_FOCUS_AFM_UNAVAILABLE");
        camera_focus_afm_warned = 1;
    }
    return -ENODEV;
}

static int camera_focus_read_afm_metric(uint64_t *metric,
                                        uint32_t *luminance,
                                        uint32_t *pixel_count)
{
    uint32_t sharp_a = 0;
    uint32_t sharp_b = 0;
    uint32_t sharp_c = 0;
    uint32_t lum_a = 0;
    uint32_t pix_a = 0;
    int fd;
    int rc;

    if(!metric) {
        return -EINVAL;
    }

    fd = camera_focus_afm_open();
    if(fd < 0) {
        return fd;
    }

    rc = camera_focus_afm_read_u32(fd, CAMERA_FOCUS_AFM_WIN_A_SHARPNESS,
                                   &sharp_a);
    if(rc != 0) {
        touch_trace_log("CAMERA_FOCUS_AFM_READ_FAILED node=%s rc=%d",
                        camera_focus_afm_node, rc);
        camera_focus_afm_close();
        return rc;
    }
    (void)camera_focus_afm_read_u32(fd, CAMERA_FOCUS_AFM_WIN_B_SHARPNESS,
                                    &sharp_b);
    (void)camera_focus_afm_read_u32(fd, CAMERA_FOCUS_AFM_WIN_C_SHARPNESS,
                                    &sharp_c);
    (void)camera_focus_afm_read_u32(fd, CAMERA_FOCUS_AFM_WIN_A_LUMINANCE,
                                    &lum_a);
    (void)camera_focus_afm_read_u32(fd, CAMERA_FOCUS_AFM_WIN_A_PIXEL_CNT,
                                    &pix_a);

    *metric = (uint64_t)sharp_a + (uint64_t)sharp_b + (uint64_t)sharp_c;
    if(luminance) {
        *luminance = lum_a;
    }
    if(pixel_count) {
        *pixel_count = pix_a;
    }

    return *metric > 0 ? 0 : -EAGAIN;
}

static void camera_focus_sort_u64(uint64_t *values, unsigned count)
{
    if(!values || count < 2U) {
        return;
    }

    for(unsigned i = 1; i < count; i++) {
        uint64_t value = values[i];
        unsigned j = i;

        while(j > 0U && values[j - 1U] > value) {
            values[j] = values[j - 1U];
            j--;
        }
        values[j] = value;
    }
}

static int camera_focus_copy_latest_frame(uint8_t *dst, unsigned *width,
                                          unsigned *height,
                                          uint32_t *frame_count)
{
    unsigned w;
    unsigned h;
    size_t bytes;

    if(!dst || !width || !height || !frame_count) {
        return -EINVAL;
    }

    pthread_mutex_lock(&camera_lock);
    w = camera_capture_frame_w;
    h = camera_capture_frame_h;
    if(!camera_capture_frame_valid || w == 0U || h == 0U ||
       (size_t)w * h * 2U > CAMERA_PREVIEW_VIEW_BYTES) {
        pthread_mutex_unlock(&camera_lock);
        return -EAGAIN;
    }
    bytes = (size_t)w * h * 2U;
    memcpy(dst, camera_capture_frame_buf, bytes);
    *width = w;
    *height = h;
    *frame_count = camera_preview_frame_count;
    pthread_mutex_unlock(&camera_lock);
    return 0;
}

static int camera_focus_wait_new_frame(uint32_t *frame_count,
                                       uint64_t timeout_us,
                                       unsigned int req_seq)
{
    uint64_t deadline = monotonic_us() + timeout_us;

    if(!frame_count) {
        return -EINVAL;
    }

    while(!camera_focus_scan_should_stop(req_seq)) {
        int ready = 0;

        pthread_mutex_lock(&camera_lock);
        if(camera_capture_frame_valid &&
           camera_preview_frame_count != *frame_count) {
            *frame_count = camera_preview_frame_count;
            ready = 1;
        }
        pthread_mutex_unlock(&camera_lock);

        if(ready) {
            return 0;
        }
        if(monotonic_us() >= deadline) {
            return -ETIMEDOUT;
        }
        usleep(10000);
    }

    return -ECANCELED;
}

static uint8_t camera_focus_luma565(uint16_t px)
{
    uint8_t r = (uint8_t)(((px >> 11) & 0x1F) << 3);
    uint8_t g = (uint8_t)(((px >> 5) & 0x3F) << 2);
    uint8_t b = (uint8_t)((px & 0x1F) << 3);

    return (uint8_t)(((uint16_t)r * 77U + (uint16_t)g * 150U +
                      (uint16_t)b * 29U) >> 8);
}

static void camera_focus_normalize_roi(unsigned req_x, unsigned req_y,
                                       unsigned width, unsigned height,
                                       unsigned *roi_x, unsigned *roi_y,
                                       unsigned *roi_w, unsigned *roi_h)
{
    unsigned min_side;
    unsigned rw;
    unsigned rh;
    int x0;
    int y0;

    if(width == 0U || height == 0U) {
        *roi_x = 0;
        *roi_y = 0;
        *roi_w = 0;
        *roi_h = 0;
        return;
    }

    if(req_x >= width) {
        req_x = width / 2U;
    }
    if(req_y >= height) {
        req_y = height / 2U;
    }

    min_side = width < height ? width : height;
    rw = min_side / 2U;
    rh = min_side / 2U;
    if(rw < 150U) {
        rw = width < 150U ? width : 150U;
    }
    if(rh < 150U) {
        rh = height < 150U ? height : 150U;
    }
    if(rw > width) {
        rw = width;
    }
    if(rh > height) {
        rh = height;
    }

    x0 = (int)req_x - (int)rw / 2;
    y0 = (int)req_y - (int)rh / 2;
    if(x0 < 0) {
        x0 = 0;
    }
    if(y0 < 0) {
        y0 = 0;
    }
    if((unsigned)x0 + rw > width) {
        x0 = (int)width - (int)rw;
    }
    if((unsigned)y0 + rh > height) {
        y0 = (int)height - (int)rh;
    }
    if(x0 < 0) {
        x0 = 0;
    }
    if(y0 < 0) {
        y0 = 0;
    }

    *roi_x = (unsigned)x0;
    *roi_y = (unsigned)y0;
    *roi_w = rw;
    *roi_h = rh;
}

static uint64_t camera_focus_sharpness_score(const uint8_t *buf,
                                             unsigned width, unsigned height,
                                             unsigned roi_x, unsigned roi_y,
                                             unsigned roi_w, unsigned roi_h)
{
    const uint16_t *pixels = (const uint16_t *)buf;
    uint64_t score = 0;
    uint64_t samples = 0;
    unsigned x_start;
    unsigned y_start;
    unsigned x_end;
    unsigned y_end;

    if(!buf || width < 3U || height < 3U || roi_w < 3U || roi_h < 3U) {
        return 0;
    }

    x_start = roi_x > 1U ? roi_x : 1U;
    y_start = roi_y > 1U ? roi_y : 1U;
    x_end = roi_x + roi_w;
    y_end = roi_y + roi_h;
    if(x_end > width - 1U) {
        x_end = width - 1U;
    }
    if(y_end > height - 1U) {
        y_end = height - 1U;
    }
    if(x_end <= x_start || y_end <= y_start) {
        return 0;
    }

    for(unsigned y = y_start; y < y_end; y += 2U) {
        for(unsigned x = x_start; x < x_end; x += 2U) {
            uint8_t left = camera_focus_luma565(pixels[y * width + x - 1U]);
            uint8_t right = camera_focus_luma565(pixels[y * width + x + 1U]);
            uint8_t up = camera_focus_luma565(pixels[(y - 1U) * width + x]);
            uint8_t down = camera_focus_luma565(pixels[(y + 1U) * width + x]);
            int gx = (int)right - (int)left;
            int gy = (int)down - (int)up;

            score += (uint64_t)(gx * gx + gy * gy);
            samples++;
        }
    }

    return samples ? score / samples : 0;
}

static int camera_focus_measure_position(int pos, uint8_t *sample_buf,
                                         unsigned req_x, unsigned req_y,
                                         uint64_t *metric,
                                         unsigned *roi_x, unsigned *roi_y,
                                         unsigned *roi_w, unsigned *roi_h,
                                         uint32_t *frame_count,
                                         unsigned int req_seq)
{
    unsigned width = 0;
    unsigned height = 0;
    uint64_t metric_samples[CAMERA_FOCUS_SAMPLE_FRAMES];
    uint64_t afm_metric_samples[CAMERA_FOCUS_SAMPLE_FRAMES];
    unsigned metric_count = 0;
    unsigned afm_metric_count = 0;
    int rc;

    if(!sample_buf || !metric || !roi_x || !roi_y || !roi_w || !roi_h ||
       !frame_count) {
        return -EINVAL;
    }
    if(camera_focus_scan_should_stop(req_seq)) {
        return -ECANCELED;
    }

    if(camera_focus_copy_latest_frame(sample_buf, &width, &height,
                                      frame_count) != 0) {
        rc = camera_focus_wait_new_frame(frame_count,
                                         CAMERA_FOCUS_FRAME_WAIT_US,
                                         req_seq);
        if(rc != 0) {
            return rc;
        }
        (void)camera_focus_copy_latest_frame(sample_buf, &width, &height,
                                             frame_count);
    }

    if(camera_focus_scan_should_stop(req_seq)) {
        return -ECANCELED;
    }
    rc = camera_focus_write_position(pos);
    if(rc != 0) {
        return rc;
    }
    usleep(CAMERA_FOCUS_SETTLE_US);

    for(int i = 0; i < CAMERA_FOCUS_DISCARD_FRAMES; i++) {
        rc = camera_focus_wait_new_frame(frame_count,
                                         CAMERA_FOCUS_FRAME_WAIT_US,
                                         req_seq);
        if(rc != 0) {
            return rc;
        }
    }

    for(int i = 0; i < CAMERA_FOCUS_SAMPLE_FRAMES; i++) {
        uint64_t afm_metric = 0;
        uint64_t frame_metric;
        uint32_t afm_luminance = 0;
        uint32_t afm_pixels = 0;

        rc = camera_focus_wait_new_frame(frame_count,
                                         CAMERA_FOCUS_FRAME_WAIT_US,
                                         req_seq);
        if(rc != 0) {
            return rc;
        }

        rc = camera_focus_read_afm_metric(&afm_metric, &afm_luminance,
                                          &afm_pixels);
        if(rc == 0) {
            if(afm_metric_count < CAMERA_FOCUS_SAMPLE_FRAMES) {
                afm_metric_samples[afm_metric_count++] = afm_metric;
            }
            if(width > 0U && height > 0U) {
                camera_focus_normalize_roi(req_x, req_y, width, height,
                                           roi_x, roi_y, roi_w, roi_h);
            }
            touch_trace_log("CAMERA_FOCUS_AFM_SAMPLE pos=%d metric=%llu "
                            "lum=%u pixels=%u",
                            pos, (unsigned long long)afm_metric,
                            afm_luminance, afm_pixels);
            continue;
        }

        rc = camera_focus_copy_latest_frame(sample_buf, &width, &height,
                                            frame_count);
        if(rc != 0) {
            return rc;
        }

        camera_focus_normalize_roi(req_x, req_y, width, height,
                                   roi_x, roi_y, roi_w, roi_h);
        frame_metric = camera_focus_sharpness_score(sample_buf, width, height,
                                                    *roi_x, *roi_y, *roi_w,
                                                    *roi_h);
        if(metric_count < CAMERA_FOCUS_SAMPLE_FRAMES) {
            metric_samples[metric_count++] = frame_metric;
        }
    }

    if(afm_metric_count > 0U) {
        uint64_t min_metric;
        uint64_t med_metric;
        uint64_t max_metric;
        unsigned spread_pct = 0;

        camera_focus_sort_u64(afm_metric_samples, afm_metric_count);
        min_metric = afm_metric_samples[0];
        med_metric = afm_metric_count == 2U ?
            afm_metric_samples[0] :
            afm_metric_samples[afm_metric_count / 2U];
        max_metric = afm_metric_samples[afm_metric_count - 1U];
        if(max_metric > 0ULL) {
            spread_pct = (unsigned)(((max_metric - min_metric) * 100ULL) /
                                    max_metric);
        }

        *metric = med_metric;
        touch_trace_log("CAMERA_FOCUS_AFM_AGG pos=%d count=%u min=%llu "
                        "med=%llu max=%llu spread=%u score=%llu",
                        pos, afm_metric_count,
                        (unsigned long long)min_metric,
                        (unsigned long long)med_metric,
                        (unsigned long long)max_metric,
                        spread_pct,
                        (unsigned long long)*metric);
        return *metric > 0ULL ? 0 : -EAGAIN;
    }

    if(metric_count > 0U) {
        uint64_t min_metric;
        uint64_t med_metric;
        uint64_t max_metric;
        unsigned spread_pct = 0;

        camera_focus_sort_u64(metric_samples, metric_count);
        min_metric = metric_samples[0];
        med_metric = metric_count == 2U ?
            metric_samples[0] :
            metric_samples[metric_count / 2U];
        max_metric = metric_samples[metric_count - 1U];
        if(max_metric > 0ULL) {
            spread_pct = (unsigned)(((max_metric - min_metric) * 100ULL) /
                                    max_metric);
        }
        *metric = med_metric;
        touch_trace_log("CAMERA_FOCUS_FRAME_AGG pos=%d count=%u min=%llu "
                        "med=%llu max=%llu spread=%u score=%llu",
                        pos, metric_count,
                        (unsigned long long)min_metric,
                        (unsigned long long)med_metric,
                        (unsigned long long)max_metric,
                        spread_pct,
                        (unsigned long long)*metric);
        return *metric > 0ULL ? 0 : -EAGAIN;
    }

    *metric = 0;
    return -EAGAIN;
}

struct camera_focus_candidate {
    int pos;
    uint64_t metric;
    unsigned roi_x;
    unsigned roi_y;
    unsigned roi_w;
    unsigned roi_h;
};

static void camera_focus_candidate_add(struct camera_focus_candidate *candidates,
                                       unsigned *candidate_count,
                                       int pos, uint64_t metric,
                                       unsigned roi_x, unsigned roi_y,
                                       unsigned roi_w, unsigned roi_h)
{
    if(!candidates || !candidate_count || metric == 0ULL) {
        return;
    }

    for(unsigned i = 0; i < *candidate_count; i++) {
        if(candidates[i].pos == pos) {
            if(metric > candidates[i].metric) {
                candidates[i].metric = metric;
                candidates[i].roi_x = roi_x;
                candidates[i].roi_y = roi_y;
                candidates[i].roi_w = roi_w;
                candidates[i].roi_h = roi_h;
            }
            return;
        }
    }

    if(*candidate_count >= CAMERA_FOCUS_MAX_CANDIDATES) {
        unsigned weakest = 0;

        for(unsigned i = 1; i < *candidate_count; i++) {
            if(candidates[i].metric < candidates[weakest].metric) {
                weakest = i;
            }
        }
        if(metric <= candidates[weakest].metric) {
            return;
        }
        candidates[weakest].pos = pos;
        candidates[weakest].metric = metric;
        candidates[weakest].roi_x = roi_x;
        candidates[weakest].roi_y = roi_y;
        candidates[weakest].roi_w = roi_w;
        candidates[weakest].roi_h = roi_h;
        return;
    }

    candidates[*candidate_count].pos = pos;
    candidates[*candidate_count].metric = metric;
    candidates[*candidate_count].roi_x = roi_x;
    candidates[*candidate_count].roi_y = roi_y;
    candidates[*candidate_count].roi_w = roi_w;
    candidates[*candidate_count].roi_h = roi_h;
    (*candidate_count)++;
}

static void camera_focus_candidate_sort(struct camera_focus_candidate *candidates,
                                        unsigned candidate_count)
{
    if(!candidates || candidate_count < 2U) {
        return;
    }

    for(unsigned i = 1; i < candidate_count; i++) {
        struct camera_focus_candidate value = candidates[i];
        unsigned j = i;

        while(j > 0U && candidates[j - 1U].metric < value.metric) {
            candidates[j] = candidates[j - 1U];
            j--;
        }
        candidates[j] = value;
    }
}

static int camera_focus_verify_candidate(struct camera_focus_candidate *candidate,
                                         uint8_t *sample_buf,
                                         unsigned req_x, unsigned req_y,
                                         uint32_t *frame_count,
                                         unsigned int req_seq,
                                         uint64_t *verified_metric)
{
    uint64_t metric = 0;
    unsigned roi_x = 0;
    unsigned roi_y = 0;
    unsigned roi_w = 0;
    unsigned roi_h = 0;
    uint64_t threshold;
    int rc;

    if(!candidate || !sample_buf || !frame_count || !verified_metric) {
        return -EINVAL;
    }

    rc = camera_focus_commit_position(candidate->pos);
    if(rc != 0) {
        return rc;
    }

    rc = camera_focus_measure_position(candidate->pos, sample_buf, req_x, req_y,
                                       &metric, &roi_x, &roi_y, &roi_w, &roi_h,
                                       frame_count, req_seq);
    if(rc != 0) {
        touch_trace_log("CAMERA_FOCUS_VERIFY_FAILED pos=%d rc=%d",
                        candidate->pos, rc);
        return rc;
    }

    threshold = (candidate->metric * CAMERA_FOCUS_VERIFY_RATIO_PCT) / 100ULL;
    *verified_metric = metric;
    touch_trace_log("CAMERA_FOCUS_VERIFY pos=%d expected=%llu verify=%llu "
                    "threshold=%llu",
                    candidate->pos,
                    (unsigned long long)candidate->metric,
                    (unsigned long long)metric,
                    (unsigned long long)threshold);

    if(metric < threshold) {
        return -ERANGE;
    }

    candidate->metric = metric;
    candidate->roi_x = roi_x;
    candidate->roi_y = roi_y;
    candidate->roi_w = roi_w;
    candidate->roi_h = roi_h;
    return 0;
}

static int camera_focus_run_scan(unsigned req_x, unsigned req_y,
                                 unsigned int req_seq,
                                 int full_scan,
                                 int *best_pos, uint64_t *best_metric,
                                 unsigned *best_roi_x, unsigned *best_roi_y,
                                 unsigned *best_roi_w, unsigned *best_roi_h)
{
    uint8_t *sample_buf;
    uint32_t frame_count = 0;
    int best = -1;
    uint64_t best_score = 0;
    unsigned roi_x = 0;
    unsigned roi_y = 0;
    unsigned roi_w = 0;
    unsigned roi_h = 0;
    struct camera_focus_candidate candidates[CAMERA_FOCUS_MAX_CANDIDATES];
    unsigned candidate_count = 0;
    unsigned verify_tries = 0;
    int current = -1;
    int rc = -EIO;
    uint64_t scan_started_us = monotonic_us();

    sample_buf = malloc(CAMERA_PREVIEW_VIEW_BYTES);
    if(!sample_buf) {
        return -ENOMEM;
    }

    if(camera_focus_read_position(&current) != 0) {
        current = camera_focus_last_pos >= CAMERA_FOCUS_MIN_POS ?
            camera_focus_last_pos :
            (CAMERA_FOCUS_MIN_POS + CAMERA_FOCUS_MAX_POS) / 2;
    }

    for(int pass = 0; pass < 2 && !camera_focus_scan_should_stop(req_seq);
        pass++) {
        int start;
        int end;
        int step;
        int last_sampled = -1;
        int pass_best = -1;
        uint64_t pass_best_score = 0;
        unsigned pass_roi_x = 0;
        unsigned pass_roi_y = 0;
        unsigned pass_roi_w = 0;
        unsigned pass_roi_h = 0;

        if(pass == 0) {
            if(full_scan) {
                start = CAMERA_FOCUS_MIN_POS;
                end = CAMERA_FOCUS_MAX_POS;
                step = CAMERA_FOCUS_COARSE_STEP;
            } else {
                start = current - CAMERA_FOCUS_TAP_RADIUS;
                end = current + CAMERA_FOCUS_TAP_RADIUS;
                step = CAMERA_FOCUS_TAP_COARSE_STEP;
                if(start < CAMERA_FOCUS_MIN_POS) {
                    start = CAMERA_FOCUS_MIN_POS;
                }
                if(end > CAMERA_FOCUS_MAX_POS) {
                    end = CAMERA_FOCUS_MAX_POS;
                }
            }
        } else {
            if(best < 0) {
                break;
            }
            start = best - CAMERA_FOCUS_FINE_RADIUS;
            end = best + CAMERA_FOCUS_FINE_RADIUS;
            step = CAMERA_FOCUS_FINE_STEP;
            if(start < CAMERA_FOCUS_MIN_POS) {
                start = CAMERA_FOCUS_MIN_POS;
            }
            if(end > CAMERA_FOCUS_MAX_POS) {
                end = CAMERA_FOCUS_MAX_POS;
            }
        }

        for(int pos = start; pos <= end &&
            !camera_focus_scan_should_stop(req_seq);
            pos += step) {
            uint64_t metric = 0;
            unsigned mx = 0;
            unsigned my = 0;
            unsigned mw = 0;
            unsigned mh = 0;

            rc = camera_focus_measure_position(pos, sample_buf, req_x, req_y,
                                               &metric, &mx, &my, &mw, &mh,
                                               &frame_count, req_seq);
            if(rc != 0) {
                if(rc == -ECANCELED) {
                    break;
                }
                touch_trace_log("CAMERA_FOCUS_SAMPLE_FAILED pass=%d pos=%d "
                                "rc=%d",
                                pass, pos, rc);
                continue;
            }
            last_sampled = pos;
            camera_focus_candidate_add(candidates, &candidate_count,
                                       pos, metric, mx, my, mw, mh);
            touch_trace_log("CAMERA_FOCUS_SAMPLE pass=%d full=%d pos=%d "
                            "metric=%llu roi=%u,%u,%u,%u",
                            pass, full_scan, pos,
                            (unsigned long long)metric, mx, my, mw, mh);
            if(pass_best < 0 || metric > pass_best_score) {
                pass_best = pos;
                pass_best_score = metric;
                pass_roi_x = mx;
                pass_roi_y = my;
                pass_roi_w = mw;
                pass_roi_h = mh;
            }
        }

        if(pass == 0 && full_scan &&
           last_sampled != CAMERA_FOCUS_MAX_POS &&
           !camera_focus_scan_should_stop(req_seq)) {
            uint64_t metric = 0;
            unsigned mx = 0;
            unsigned my = 0;
            unsigned mw = 0;
            unsigned mh = 0;

            rc = camera_focus_measure_position(CAMERA_FOCUS_MAX_POS,
                                               sample_buf, req_x, req_y,
                                               &metric, &mx, &my, &mw, &mh,
                                               &frame_count, req_seq);
            if(rc == 0) {
                camera_focus_candidate_add(candidates, &candidate_count,
                                           CAMERA_FOCUS_MAX_POS, metric,
                                           mx, my, mw, mh);
                touch_trace_log("CAMERA_FOCUS_SAMPLE pass=%d full=%d pos=%d "
                                "metric=%llu roi=%u,%u,%u,%u",
                                pass, full_scan, CAMERA_FOCUS_MAX_POS,
                                (unsigned long long)metric,
                                mx, my, mw, mh);
                if(pass_best < 0 || metric > pass_best_score) {
                    pass_best = CAMERA_FOCUS_MAX_POS;
                    pass_best_score = metric;
                    pass_roi_x = mx;
                    pass_roi_y = my;
                    pass_roi_w = mw;
                    pass_roi_h = mh;
                }
            } else if(rc != -ECANCELED) {
                touch_trace_log("CAMERA_FOCUS_SAMPLE_FAILED pass=%d pos=%d rc=%d",
                pass, CAMERA_FOCUS_MAX_POS, rc);
            }
        }

        if(pass_best >= 0) {
            best = pass_best;
            best_score = pass_best_score;
            roi_x = pass_roi_x;
            roi_y = pass_roi_y;
            roi_w = pass_roi_w;
            roi_h = pass_roi_h;
            touch_trace_log("CAMERA_FOCUS_PASS_BEST pass=%d full=%d pos=%d "
                            "metric=%llu",
                            pass, full_scan, best,
                            (unsigned long long)best_score);
        } else if(pass == 0) {
            break;
        }
    }

    if(best >= 0 && !camera_focus_scan_should_stop(req_seq)) {
        int selected = -1;
        int fallback = -1;
        uint64_t fallback_metric = 0;
        unsigned tries = 0;

        camera_focus_candidate_sort(candidates, candidate_count);
        for(unsigned i = 0; i < candidate_count &&
            tries < CAMERA_FOCUS_VERIFY_TRIES &&
            !camera_focus_scan_should_stop(req_seq); i++) {
            uint64_t verified_metric = 0;

            rc = camera_focus_verify_candidate(&candidates[i], sample_buf,
                                               req_x, req_y, &frame_count,
                                               req_seq, &verified_metric);
            tries++;
            verify_tries = tries;
            if(rc == 0) {
                selected = (int)i;
                break;
            }
            if(rc == -ECANCELED) {
                break;
            }
            if(verified_metric > fallback_metric) {
                fallback = (int)i;
                fallback_metric = verified_metric;
            }
        }

        if(selected < 0 && fallback >= 0 &&
           !camera_focus_scan_should_stop(req_seq)) {
            rc = camera_focus_commit_position(candidates[fallback].pos);
            if(rc == 0) {
                usleep(CAMERA_FOCUS_SETTLE_US);
                selected = fallback;
                candidates[selected].metric = fallback_metric;
                touch_trace_log("CAMERA_FOCUS_VERIFY_FALLBACK pos=%d "
                                "metric=%llu",
                                candidates[selected].pos,
                                (unsigned long long)fallback_metric);
            }
        }

        if(selected >= 0 && rc == 0) {
            best = candidates[selected].pos;
            best_score = candidates[selected].metric;
            roi_x = candidates[selected].roi_x;
            roi_y = candidates[selected].roi_y;
            roi_w = candidates[selected].roi_w;
            roi_h = candidates[selected].roi_h;

            *best_pos = best;
            *best_metric = best_score;
            *best_roi_x = roi_x;
            *best_roi_y = roi_y;
            *best_roi_w = roi_w;
            *best_roi_h = roi_h;
        } else if(rc == 0) {
            rc = -EIO;
        }
    }

    touch_trace_log("CAMERA_FOCUS_SCAN_TIMING seq=%u full=%d elapsed_ms=%llu "
                    "candidates=%u verifies=%u rc=%d",
                    req_seq, full_scan,
                    (unsigned long long)((monotonic_us() - scan_started_us) /
                                         1000ULL),
                    candidate_count, verify_tries, rc);
    free(sample_buf);
    return (best >= 0 && !camera_focus_scan_should_stop(req_seq)) ?
        rc : -ECANCELED;
}

static void *camera_focus_thread_cb(void *arg)
{
    (void)arg;

    while(1) {
        unsigned req_x;
        unsigned req_y;
        unsigned int req_seq;
        int best = -1;
        uint64_t metric = 0;
        unsigned roi_x = 0;
        unsigned roi_y = 0;
        unsigned roi_w = 0;
        unsigned roi_h = 0;
        int rc;

        pthread_mutex_lock(&camera_focus_lock);
        while(!camera_focus_stop && !camera_focus_pending) {
            pthread_cond_wait(&camera_focus_cond, &camera_focus_lock);
        }
        if(camera_focus_stop) {
            pthread_mutex_unlock(&camera_focus_lock);
            break;
        }
        req_x = camera_focus_req_x;
        req_y = camera_focus_req_y;
        int full_scan = camera_focus_req_full_scan;
        req_seq = camera_focus_req_seq;
        camera_focus_pending = 0;
        camera_focus_busy = 1;
        pthread_mutex_unlock(&camera_focus_lock);

        camera_focus_set_display_status("Focusing...", -1, 1, -1, 0, 0);
        rc = camera_focus_run_scan(req_x, req_y, req_seq, full_scan,
                                   &best, &metric,
                                   &roi_x, &roi_y, &roi_w, &roi_h);

        pthread_mutex_lock(&camera_focus_lock);
        camera_focus_busy = 0;
        pthread_mutex_unlock(&camera_focus_lock);

        if(rc == 0) {
            char text[128];

            snprintf(text, sizeof(text), "Focused  pos %d", best);
            camera_focus_set_display_status(text, 0, 0, best, metric, 1100);
            touch_trace_log("CAMERA_FOCUS_DONE seq=%u full=%d pos=%d metric=%llu "
                            "roi=%u,%u,%u,%u",
                            req_seq, full_scan, best,
                            (unsigned long long)metric,
                            roi_x, roi_y, roi_w, roi_h);
        } else if(rc == -ECANCELED) {
            unsigned int latest_seq;

            pthread_mutex_lock(&camera_focus_lock);
            latest_seq = camera_focus_req_seq;
            pthread_mutex_unlock(&camera_focus_lock);
            if(latest_seq != req_seq) {
                touch_trace_log("CAMERA_FOCUS_SUPERSEDED seq=%u latest=%u",
                                req_seq, latest_seq);
            }
        } else {
            char text[128];

            snprintf(text, sizeof(text), "Focus failed  %d", rc);
            camera_focus_set_display_status(text, 1, 0, -1, 0, 1500);
            touch_trace_log("CAMERA_FOCUS_FAILED seq=%u rc=%d", req_seq, rc);
        }
    }

    return NULL;
}

static int camera_focus_worker_start(void)
{
    int rc;

    if(!camera_focus_motor_available()) {
        touch_trace_log("CAMERA_FOCUS_MOTOR_MISSING path=%s",
                        CAMERA_FOCUS_SYSFS);
        return -1;
    }
    (void)camera_focus_set_power_control("on");

    pthread_mutex_lock(&camera_focus_lock);
    if(camera_focus_thread_valid) {
        pthread_mutex_unlock(&camera_focus_lock);
        return 0;
    }
    camera_focus_stop = 0;
    camera_focus_pending = 0;
    camera_focus_busy = 0;
    pthread_mutex_unlock(&camera_focus_lock);

    rc = pthread_create(&camera_focus_thread, NULL,
                        camera_focus_thread_cb, NULL);
    if(rc != 0) {
        touch_trace_log("CAMERA_FOCUS_WORKER_START_FAILED rc=%d", rc);
        (void)camera_focus_set_power_control("auto");
        return -1;
    }

    pthread_mutex_lock(&camera_focus_lock);
    camera_focus_thread_valid = 1;
    pthread_mutex_unlock(&camera_focus_lock);
    touch_trace_log("CAMERA_FOCUS_WORKER_START");
    return 0;
}

static void camera_focus_worker_stop(void)
{
    pthread_t thread;
    int join_thread = 0;

    pthread_mutex_lock(&camera_focus_lock);
    if(camera_focus_thread_valid) {
        thread = camera_focus_thread;
        camera_focus_thread_valid = 0;
        camera_focus_stop = 1;
        pthread_cond_signal(&camera_focus_cond);
        join_thread = 1;
    }
    pthread_mutex_unlock(&camera_focus_lock);

    if(join_thread) {
        pthread_join(thread, NULL);
        touch_trace_log("CAMERA_FOCUS_WORKER_STOP");
    }
    camera_focus_afm_close();
    (void)camera_focus_set_power_control("auto");

    pthread_mutex_lock(&camera_focus_lock);
    camera_focus_stop = 0;
    camera_focus_pending = 0;
    camera_focus_busy = 0;
    pthread_mutex_unlock(&camera_focus_lock);

    camera_focus_set_display_status("", -1, 0, -1, 0, 0);
}

static int camera_focus_request_at(unsigned x, unsigned y,
                                   int visible_feedback,
                                   int full_scan,
                                   const char *reason)
{
    int ready;

    if(!camera_focus_motor_available()) {
        if(visible_feedback) {
            camera_focus_set_display_status("Focus motor missing", 1, 0,
                                            -1, 0, 1500);
        }
        return -1;
    }

    pthread_mutex_lock(&camera_focus_lock);
    ready = camera_focus_thread_valid && !camera_focus_stop;
    if(ready) {
        camera_focus_req_x = x;
        camera_focus_req_y = y;
        camera_focus_req_full_scan = full_scan ? 1 : 0;
        camera_focus_req_seq++;
        camera_focus_pending = 1;
        pthread_cond_signal(&camera_focus_cond);
    }
    pthread_mutex_unlock(&camera_focus_lock);

    if(!ready) {
        if(visible_feedback) {
            camera_focus_set_display_status("Focus not ready", 1, 0,
                                            -1, 0, 1500);
        }
        return -1;
    }

    camera_focus_set_display_status("Focusing...", -1, 1, -1, 0, 0);
    touch_trace_log("CAMERA_FOCUS_REQUEST reason=%s full=%d x=%u y=%u",
                    reason ? reason : "manual", full_scan ? 1 : 0, x, y);
    return 0;
}

static void camera_capture_flash_done_cb(lv_anim_t *anim)
{
    lv_obj_t *obj = anim ? (lv_obj_t *)anim->var : NULL;

    if(obj && lv_obj_is_valid(obj)) {
        lv_obj_add_flag(obj, LV_OBJ_FLAG_HIDDEN);
        lv_obj_set_style_opa(obj, LV_OPA_TRANSP, 0);
    }
}

static void camera_capture_flash_start(void)
{
    lv_anim_t anim;

    if(!camera_capture_flash_obj ||
       !lv_obj_is_valid(camera_capture_flash_obj)) {
        return;
    }

    lv_anim_delete(camera_capture_flash_obj, set_opa_anim_cb);
    lv_obj_clear_flag(camera_capture_flash_obj, LV_OBJ_FLAG_HIDDEN);
    lv_obj_move_foreground(camera_capture_flash_obj);
    lv_obj_set_style_opa(camera_capture_flash_obj, LV_OPA_70, 0);

    lv_anim_init(&anim);
    lv_anim_set_var(&anim, camera_capture_flash_obj);
    lv_anim_set_exec_cb(&anim, set_opa_anim_cb);
    lv_anim_set_values(&anim, LV_OPA_70, LV_OPA_TRANSP);
    lv_anim_set_duration(&anim, 170);
    lv_anim_set_path_cb(&anim, lv_anim_path_ease_out);
    lv_anim_set_completed_cb(&anim, camera_capture_flash_done_cb);
    lv_anim_start(&anim);
}

static void camera_capture_toast_hide(void)
{
    if(camera_capture_toast_obj &&
       lv_obj_is_valid(camera_capture_toast_obj)) {
        lv_obj_add_flag(camera_capture_toast_obj, LV_OBJ_FLAG_HIDDEN);
    }
    camera_capture_toast_until = 0;
}

static void camera_capture_toast_show(const char *text, uint32_t color,
                                      uint32_t duration_ms)
{
    if(!camera_capture_toast_obj ||
       !lv_obj_is_valid(camera_capture_toast_obj) ||
       !camera_capture_toast_label ||
       !lv_obj_is_valid(camera_capture_toast_label)) {
        return;
    }

    lv_label_set_text(camera_capture_toast_label, text ? text : "");
    lv_obj_set_style_text_color(camera_capture_toast_label,
                                lv_color_hex(color), 0);
    lv_obj_clear_flag(camera_capture_toast_obj, LV_OBJ_FLAG_HIDDEN);
    lv_obj_move_foreground(camera_capture_toast_obj);
    lv_obj_center(camera_capture_toast_label);
    lv_obj_align(camera_capture_toast_obj, LV_ALIGN_CENTER, 0, 0);
    camera_capture_toast_until = duration_ms ? lv_tick_get() + duration_ms : 0;
}

static void camera_capture_toast_update(int busy, int result, int feedback_seq)
{
    if(busy) {
        camera_capture_toast_show("Saving...", 0xF5A524, 0);
        return;
    }

    if(feedback_seq != camera_capture_feedback_seen_seq) {
        camera_capture_feedback_seen_seq = feedback_seq;
        camera_capture_toast_show(result == 0 ? LV_SYMBOL_OK "  Saved" :
                                               LV_SYMBOL_WARNING "  Failed",
                                  result == 0 ? 0x25C281 : 0xEF4D5A, 900);
    }

    if(camera_capture_toast_until &&
       (int32_t)(lv_tick_get() - camera_capture_toast_until) >= 0) {
        camera_capture_toast_hide();
    }
}

static int camera_isp_media_server_running(void)
{
    return shell_exit_code(system("pidof isp_media_server >/dev/null 2>&1")) == 0;
}

static void camera_ensure_isp_media_server(int force_restart)
{
    int rc;

    if(!force_restart && camera_isp_media_server_running()) {
        return;
    }

    touch_trace_log("CAMERA_ISP_SERVER_%s",
                    force_restart ? "RESTART" : "START");
    rc = system(force_restart ?
                "killall -q isp_media_server >/dev/null 2>&1; "
                "ISP_MEDIA_SENSOR_DRIVER=/usr/lib/libvvcam.so "
                "/usr/bin/isp_media_server >/tmp/isp.out.log 2>/tmp/isp.err.log &" :
                "ISP_MEDIA_SENSOR_DRIVER=/usr/lib/libvvcam.so "
                "/usr/bin/isp_media_server >/tmp/isp.out.log 2>/tmp/isp.err.log &");
    if(shell_exit_code(rc) != 0) {
        touch_trace_log("CAMERA_ISP_SERVER_CMD_FAILED rc=%d", shell_exit_code(rc));
    }
}

static int camera_probe_capture_formats(unsigned device, uint32_t expected_format)
{
    char path[32];
    int fd;
    int supported = 0;
    struct v4l2_fmtdesc desc;

    snprintf(path, sizeof(path), "/dev/video%u", device);
    fd = open(path, O_RDWR | O_NONBLOCK);
    if(fd < 0) {
        return -errno;
    }

    memset(&desc, 0, sizeof(desc));
    desc.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
    while(ioctl(fd, VIDIOC_ENUM_FMT, &desc) == 0) {
        if(desc.pixelformat == expected_format) {
            supported = 1;
            break;
        }
        desc.index++;
    }

    close(fd);
    return supported ? 0 : -ENODEV;
}

static int camera_prepare_capture_format(unsigned device, unsigned width,
                                         unsigned height, uint32_t pixfmt)
{
    char path[32];
    int fd;
    int saved_errno;
    struct v4l2_capability cap;
    struct v4l2_format fmt;

    snprintf(path, sizeof(path), "/dev/video%u", device);
    fd = open(path, O_RDWR | O_NONBLOCK);
    if(fd < 0) {
        saved_errno = errno;
        touch_trace_log("CAMERA_PREP_OPEN_FAILED dev=%s errno=%d",
                        path, saved_errno);
        return -saved_errno;
    }

    memset(&cap, 0, sizeof(cap));
    if(ioctl(fd, VIDIOC_QUERYCAP, &cap) != 0) {
        saved_errno = errno;
        close(fd);
        touch_trace_log("CAMERA_PREP_QUERYCAP_FAILED dev=%s errno=%d",
                        path, saved_errno);
        return -saved_errno;
    }

    memset(&fmt, 0, sizeof(fmt));
    fmt.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
    fmt.fmt.pix.pixelformat = pixfmt;
    fmt.fmt.pix.width = width;
    fmt.fmt.pix.height = height;
    fmt.fmt.pix.field = V4L2_FIELD_NONE;

    if(ioctl(fd, VIDIOC_S_FMT, &fmt) != 0) {
        saved_errno = errno;
        close(fd);
        touch_trace_log("CAMERA_PREP_S_FMT_FAILED dev=%s errno=%d",
                        path, saved_errno);
        return -saved_errno;
    }

    memset(&fmt, 0, sizeof(fmt));
    fmt.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
    if(ioctl(fd, VIDIOC_G_FMT, &fmt) == 0) {
        touch_trace_log("CAMERA_PREP_READY dev=%s fmt=%c%c%c%c %ux%u",
                        path,
                        (int)(fmt.fmt.pix.pixelformat & 0xff),
                        (int)((fmt.fmt.pix.pixelformat >> 8) & 0xff),
                        (int)((fmt.fmt.pix.pixelformat >> 16) & 0xff),
                        (int)((fmt.fmt.pix.pixelformat >> 24) & 0xff),
                        fmt.fmt.pix.width, fmt.fmt.pix.height);
    } else {
        saved_errno = errno;
        touch_trace_log("CAMERA_PREP_G_FMT_AFTER_S_FMT_FAILED dev=%s errno=%d",
                        path, saved_errno);
    }

    close(fd);
    return 0;
}

static int camera_prepare_capture_pipeline(unsigned device, unsigned width,
                                           unsigned height, uint32_t pixfmt)
{
    int rc = -ENODEV;

    for(int attempt = 0; attempt < 8; attempt++) {
        if(camera_preview_stop) {
            touch_trace_log("CAMERA_PREP_CANCELLED attempt=%d", attempt + 1);
            return -ECANCELED;
        }
        if(attempt == 0) {
            camera_ensure_isp_media_server(0);
        } else if(attempt == 3) {
            camera_ensure_isp_media_server(1);
        }

        rc = camera_probe_capture_formats(device, pixfmt);
        if(rc == 0) {
            rc = camera_prepare_capture_format(device, width, height, pixfmt);
            if(rc == 0) {
                if(camera_preview_stop) {
                    touch_trace_log("CAMERA_PREP_CANCELLED attempt=%d",
                                    attempt + 1);
                    return -ECANCELED;
                }
                return 0;
            }
        }

        touch_trace_log("CAMERA_PREP_WAIT attempt=%d rc=%d", attempt + 1, rc);
        usleep(250000);
    }

    return rc;
}

static void *camera_preview_thread_cb(void *arg)
{
    struct v4l2_drm_context ctx;
    uint8_t *local_buf;
    int started = 0;
    int type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
    uint64_t last_frame_us = 0;
    uint32_t last_layout_key = 0;

    (void)arg;

    local_buf = malloc(CAMERA_PREVIEW_VIEW_BYTES);
    if(!local_buf) {
        camera_set_preview_status("Preview buffer allocation failed", 1, 0);
        return NULL;
    }
    memset(&ctx, 0, sizeof(ctx));
    v4l2_drm_default_context(&ctx);
    ctx.device = CAMERA_CAPTURE_DEVICE;
    ctx.width = CAMERA_PREVIEW_W;
    ctx.height = CAMERA_PREVIEW_H;
    ctx.video_format = V4L2_PIX_FMT_NV16;
    ctx.display = false;
    ctx.buffer_num = 4;

    if(camera_prepare_capture_pipeline(CAMERA_CAPTURE_DEVICE, CAMERA_PREVIEW_W,
                                       CAMERA_PREVIEW_H,
                                       V4L2_PIX_FMT_NV16) != 0) {
        camera_set_preview_status(camera_preview_stop ? "Preview stopped" :
                                  "Camera pipeline unavailable", 1, 0);
        free(local_buf);
        return NULL;
    }

    if(camera_preview_stop) {
        touch_trace_log("CAMERA_SETUP_CANCELLED before=v4l2_drm_setup");
        camera_set_preview_status("Preview stopped", 0, 0);
        free(local_buf);
        return NULL;
    }

    if(v4l2_drm_setup(&ctx, 1, NULL) != 0) {
        camera_set_preview_status("Preview setup failed", 1, 0);
        free(local_buf);
        return NULL;
    }

    if(v4l2_drm_start(&ctx) != 0) {
        camera_set_preview_status("Preview stream failed", 1, 0);
        v4l2_drm_stop(&ctx);
        free(local_buf);
        return NULL;
    }

    started = 1;
    camera_face_worker_start();
    camera_focus_worker_start();
    camera_set_preview_status("Live preview starting", 0, 1);

    while(!camera_preview_stop) {
        int ret;
        uint64_t now;
        unsigned view_w = camera_preview_view_width();
        unsigned view_h = camera_preview_view_height();
        size_t view_bytes = (size_t)view_w * view_h * 2U;

        memset(&ctx.vbuffer, 0, sizeof(ctx.vbuffer));
        ctx.vbuffer.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
        ctx.vbuffer.memory = V4L2_MEMORY_MMAP;

        ret = v4l2_drm_dump(&ctx, 250);
        if(ret < 0) {
            if(errno == EAGAIN || errno == EINTR) {
                continue;
            }
            camera_set_preview_status("Preview frame error", errno, 0);
            break;
        }
        if(ctx.vbuffer.length == 0 && ctx.vbuffer.bytesused == 0) {
            continue;
        }

        if(ctx.vbuffer.index < ctx.buffer_num && ctx.buffers[ctx.vbuffer.index].mmap) {
            int landscape = display_orientation_is_landscape();
            int rotate_preview = !landscape;
            int flip_h = camera_preview_flip_h ? 1 : 0;
            int flip_v = camera_preview_flip_v ? 1 : 0;
            int detected_faces;
            int request_startup_focus = 0;
            int startup_full_scan = 1;
            int startup_reference_pos = -1;
            uint32_t layout_key = ((uint32_t)view_w << 16) ^
                                  ((uint32_t)view_h << 1) ^
                                  (uint32_t)(rotate_preview ? 1 : 0) ^
                                  (uint32_t)(flip_h ? 0x10000000U : 0U) ^
                                  (uint32_t)(flip_v ? 0x20000000U : 0U) ^
                                  (uint32_t)(landscape ? 0x40000000U : 0U);

            if(landscape) {
                flip_v = !flip_v;
            }

            if(layout_key != last_layout_key) {
                touch_trace_log("CAMERA_PREVIEW_LAYOUT src=%ux%u view=%ux%u "
                                "mode=%s crop=cover flip_h=%d flip_v=%d",
                                CAMERA_PREVIEW_W, CAMERA_PREVIEW_H,
                                view_w, view_h,
                                rotate_preview ? "rotate90" : "native",
                                flip_h, flip_v);
                last_layout_key = layout_key;
            }
            camera_convert_yuv_to_rgb565_preview(
                (const uint8_t *)ctx.buffers[ctx.vbuffer.index].mmap,
                CAMERA_PREVIEW_W, CAMERA_PREVIEW_H, 0,
                local_buf, view_w, view_h, rotate_preview, flip_h, flip_v);
            pthread_mutex_lock(&camera_lock);
            memcpy(camera_capture_frame_buf, local_buf, view_bytes);
            camera_capture_frame_w = view_w;
            camera_capture_frame_h = view_h;
            camera_capture_frame_valid = 1;
            pthread_mutex_unlock(&camera_lock);

            camera_face_submit_frame(local_buf, view_w, view_h);
            detected_faces = camera_overlay_cached_face_boxes(local_buf, view_w,
                                                              view_h);

            pthread_mutex_lock(&camera_lock);
            memcpy(camera_preview_frame_buf, local_buf, view_bytes);
            camera_preview_frame_ready = 1;
            camera_preview_have_frame = 1;
            camera_preview_active = 1;
            camera_preview_last_result = 0;
            camera_preview_frame_count++;
            if(!camera_focus_startup_requested &&
               camera_preview_frame_count >= 6U) {
                camera_focus_startup_requested = 1;
                request_startup_focus = 1;
            }
            snprintf(camera_preview_status_text, sizeof(camera_preview_status_text),
                     "Live preview  %ux%u  Faces %d", view_w, view_h,
                     detected_faces);
            pthread_mutex_unlock(&camera_lock);

            if(request_startup_focus) {
                pthread_mutex_lock(&camera_lock);
                startup_reference_pos = camera_focus_last_pos;
                startup_full_scan = startup_reference_pos < CAMERA_FOCUS_MIN_POS;
                pthread_mutex_unlock(&camera_lock);
                touch_trace_log("CAMERA_FOCUS_STARTUP full=%d reference_pos=%d",
                                startup_full_scan,
                                startup_reference_pos);
                camera_focus_request_at(view_w / 2U, view_h / 2U, 0,
                                        startup_full_scan, "startup");
            }
        }

        v4l2_drm_dump_release(&ctx);

        now = monotonic_us();
        if(last_frame_us && now - last_frame_us < CAMERA_PREVIEW_INTERVAL_US) {
            usleep((useconds_t)(CAMERA_PREVIEW_INTERVAL_US - (now - last_frame_us)));
        }
        last_frame_us = monotonic_us();
    }

    if(started) {
        camera_focus_worker_stop();
        ioctl(ctx.video_fd, VIDIOC_STREAMOFF, &type);
    }
    v4l2_drm_stop(&ctx);
    camera_face_worker_stop();
    free(local_buf);

    pthread_mutex_lock(&camera_lock);
    camera_preview_active = 0;
    if(camera_preview_stop) {
        snprintf(camera_preview_status_text, sizeof(camera_preview_status_text),
                 "Preview stopped");
    }
    camera_result_ready = 1;
    pthread_mutex_unlock(&camera_lock);

    return NULL;
}

static void camera_stop_preview(void)
{
    pthread_t thread;
    int join_thread = 0;

    pthread_mutex_lock(&camera_preview_thread_lock);
    if(camera_preview_thread_valid) {
        camera_preview_stop = 1;
        thread = camera_preview_thread;
        camera_preview_thread_valid = 0;
        join_thread = 1;
    }
    pthread_mutex_unlock(&camera_preview_thread_lock);

    if(join_thread) {
        pthread_join(thread, NULL);
    }
}

static void camera_start_preview(void)
{
    pthread_mutex_lock(&camera_preview_thread_lock);
    if(camera_preview_thread_valid) {
        pthread_mutex_unlock(&camera_preview_thread_lock);
        return;
    }

    camera_preview_stop = 0;
    pthread_mutex_lock(&camera_lock);
    camera_preview_frame_ready = 0;
    camera_preview_have_frame = 0;
    camera_preview_active = 0;
    camera_preview_last_result = -1;
    camera_preview_frame_count = 0;
    camera_capture_frame_valid = 0;
    camera_capture_frame_w = 0;
    camera_capture_frame_h = 0;
    camera_focus_startup_requested = 0;
    camera_focus_display_busy = 0;
    camera_focus_status_text[0] = '\0';
    camera_focus_status_until_us = 0;
    camera_focus_marker_until_us = 0;
    snprintf(camera_preview_status_text, sizeof(camera_preview_status_text),
             "Starting live preview");
    camera_result_ready = 1;
    pthread_mutex_unlock(&camera_lock);

    if(pthread_create(&camera_preview_thread, NULL, camera_preview_thread_cb, NULL) == 0) {
        camera_preview_thread_valid = 1;
        touch_trace_log("CAMERA_PREVIEW_START");
    } else {
        camera_set_preview_status("Preview thread failed", 1, 0);
    }

    pthread_mutex_unlock(&camera_preview_thread_lock);
}

static void camera_update_visible_state(void)
{
    char status[128];
    char preview_status[128];
    char focus_status[128];
    char photo[192];
    char thumb[192];
    int result;
    int busy;
    int focus_busy;
    int preview_active;
    int preview_have_frame;
    int preview_frame_ready;
    int preview_result;
    int feedback_seq;
    const char *base;
    uint64_t now_us = monotonic_us();
    uint64_t focus_until_us;
    uint64_t marker_until_us;
    int focus_status_active;
    unsigned preview_w = camera_preview_view_width();
    unsigned preview_h = camera_preview_view_height();
    size_t preview_bytes = (size_t)preview_w * preview_h * 2U;

    pthread_mutex_lock(&camera_lock);
    snprintf(status, sizeof(status), "%s", camera_status_text);
    snprintf(preview_status, sizeof(preview_status), "%s", camera_preview_status_text);
    snprintf(focus_status, sizeof(focus_status), "%s", camera_focus_status_text);
    snprintf(photo, sizeof(photo), "%s", camera_last_photo_path);
    snprintf(thumb, sizeof(thumb), "%s", camera_last_thumb_path);
    result = camera_last_result;
    busy = camera_busy;
    focus_busy = camera_focus_display_busy;
    preview_active = camera_preview_active;
    preview_have_frame = camera_preview_have_frame;
    preview_frame_ready = camera_preview_frame_ready;
    preview_result = camera_preview_last_result;
    feedback_seq = camera_capture_feedback_seq;
    focus_until_us = camera_focus_status_until_us;
    marker_until_us = camera_focus_marker_until_us;
    if(preview_frame_ready) {
        memcpy(camera_preview_buf, camera_preview_frame_buf, preview_bytes);
        camera_preview_frame_ready = 0;
    }
    camera_result_ready = 0;
    pthread_mutex_unlock(&camera_lock);

    focus_status_active = focus_status[0] &&
        (focus_busy || focus_until_us == 0 ||
         (now_us < focus_until_us));

    if(camera_status_label) {
        lv_label_set_text(camera_status_label,
                          busy ? "Capturing..." :
                          (focus_status_active ? focus_status :
                           (preview_active || preview_have_frame ?
                            preview_status : status)));
        lv_obj_set_style_text_color(camera_status_label,
                                    lv_color_hex(busy ? 0xF5A524 :
                                                 (focus_status_active ?
                                                  (focus_busy ? 0xF5A524 :
                                                   camera_focus_last_result == 0 ?
                                                   0x25C281 : 0xEF4D5A) :
                                                 (preview_active || preview_have_frame ?
                                                  (preview_result == 0 ? 0x25C281 : 0xEF4D5A) :
                                                  (result == 0 ? 0x25C281 :
                                                   result < 0 ? 0x9AA4AF : 0xEF4D5A)))),
                                    0);
    }
    if(camera_focus_marker && lv_obj_is_valid(camera_focus_marker) &&
       marker_until_us && now_us >= marker_until_us) {
        lv_obj_add_flag(camera_focus_marker, LV_OBJ_FLAG_HIDDEN);
        pthread_mutex_lock(&camera_lock);
        camera_focus_marker_until_us = 0;
        pthread_mutex_unlock(&camera_lock);
    }
    camera_capture_toast_update(busy, result, feedback_seq);

    if(camera_meta_label) {
        lv_label_set_text(camera_meta_label,
                          has_video_node() ? "/dev/video1  640x360  NV16" :
                                             "camera node missing");
        lv_obj_set_style_text_color(camera_meta_label,
                                    lv_color_hex(has_video_node() ? 0xF2F5F8 : 0xF5A524),
                                    0);
    }

    if(camera_last_label) {
        base = strrchr(photo, '/');
        lv_label_set_text(camera_last_label,
                          photo[0] ? (base ? base + 1 : photo) : "No captured photo");
    }

    if(camera_preview_canvas) {
        if(preview_frame_ready || preview_have_frame) {
            lv_canvas_set_buffer(camera_preview_canvas, camera_preview_buf,
                                 preview_w, preview_h,
                                 LV_COLOR_FORMAT_RGB565);
            lv_obj_invalidate(camera_preview_canvas);
            if(camera_preview_hint_label) {
                lv_obj_add_flag(camera_preview_hint_label, LV_OBJ_FLAG_HIDDEN);
            }
        } else {
            camera_apply_preview_placeholder(camera_preview_canvas,
                                             camera_preview_hint_label,
                                             camera_preview_buf, preview_w,
                                             preview_h);
        }
    }
    if(camera_gallery_canvas) {
        unsigned gallery_w = camera_gallery_view_width();
        unsigned gallery_h = camera_gallery_view_height();
        const char *gallery_image = thumb;

        if(camera_gallery_view_open &&
           (camera_path_has_suffix(photo, ".jpg") ||
            camera_path_has_suffix(photo, ".jpeg") ||
            camera_path_has_suffix(photo, ".png"))) {
            gallery_image = photo;
        }

        camera_apply_canvas(camera_gallery_canvas, camera_gallery_hint_label,
                            gallery_image, camera_gallery_buf, gallery_w,
                            gallery_h, 1);
    }
}

static void camera_timer_cb(lv_timer_t *timer)
{
    int refresh;

    (void)timer;

    pthread_mutex_lock(&camera_lock);
    refresh = camera_result_ready || camera_busy || camera_preview_frame_ready ||
              camera_preview_active;
    pthread_mutex_unlock(&camera_lock);

    if(refresh) {
        camera_update_visible_state();
    }
}

static void camera_make_capture_paths(char *photo, size_t photo_len,
                                      char *thumb, size_t thumb_len)
{
    time_t now = time(NULL);
    struct tm tm_now;
    char stamp[32];

    localtime_r(&now, &tm_now);
    strftime(stamp, sizeof(stamp), "%Y%m%d_%H%M%S", &tm_now);
    snprintf(photo, photo_len, "%s/IMG_%s.jpg", CAMERA_PHOTO_DIR, stamp);
    snprintf(thumb, thumb_len, "%s/IMG_%s.thumb.rgb565", CAMERA_PHOTO_DIR, stamp);
}

static int camera_copy_latest_capture_frame(uint8_t **frame,
                                            unsigned *width,
                                            unsigned *height)
{
    if(!frame || !width || !height) {
        return -1;
    }
    *frame = NULL;
    *width = 0;
    *height = 0;

    for(unsigned attempt = 0; attempt < 24U; attempt++) {
        unsigned w;
        unsigned h;
        size_t bytes;
        uint8_t *copy;

        pthread_mutex_lock(&camera_lock);
        w = camera_capture_frame_w;
        h = camera_capture_frame_h;
        if(!camera_capture_frame_valid || w == 0U || h == 0U ||
           (size_t)w * h * 2U > CAMERA_PREVIEW_VIEW_BYTES) {
            pthread_mutex_unlock(&camera_lock);
            usleep(50000);
            continue;
        }
        bytes = (size_t)w * h * 2U;
        copy = malloc(bytes);
        if(!copy) {
            pthread_mutex_unlock(&camera_lock);
            return -1;
        }
        memcpy(copy, camera_capture_frame_buf, bytes);
        pthread_mutex_unlock(&camera_lock);

        *frame = copy;
        *width = w;
        *height = h;
        return 0;
    }
    return -1;
}

static void *camera_capture_thread_cb(void *arg)
{
    char photo[192];
    char thumb[192];
    char photo_tmp[224];
    char thumb_tmp[224];
    uint8_t *frame = NULL;
    unsigned frame_w = 0;
    unsigned frame_h = 0;
    uint64_t start_us;
    uint64_t elapsed_ms;
    int code = 1;

    (void)arg;
    start_us = monotonic_us();

    if(camera_ensure_photo_dir() != 0) {
        camera_set_status("Photo directory error", 1);
        pthread_mutex_lock(&camera_lock);
        camera_busy = 0;
        pthread_mutex_unlock(&camera_lock);
        return NULL;
    }

    camera_make_capture_paths(photo, sizeof(photo), thumb, sizeof(thumb));
    snprintf(photo_tmp, sizeof(photo_tmp), "%s.tmp", photo);
    snprintf(thumb_tmp, sizeof(thumb_tmp), "%s.tmp", thumb);
    unlink(photo_tmp);
    unlink(thumb_tmp);

    if(camera_copy_latest_capture_frame(&frame, &frame_w, &frame_h) != 0) {
        code = 2;
    } else if(camera_save_rgb565_jpeg(photo_tmp, frame, frame_w, frame_h,
                                      88) != 0) {
        code = 3;
    } else if(camera_save_rgb565_thumb_contain(thumb_tmp, frame, frame_w,
                                               frame_h,
                                               CAMERA_STORED_THUMB_W,
                                               CAMERA_STORED_THUMB_H) != 0) {
        code = 4;
    } else if(rename(photo_tmp, photo) != 0) {
        code = 5;
    } else if(rename(thumb_tmp, thumb) != 0) {
        unlink(photo);
        code = 5;
    } else {
        code = 0;
    }
    free(frame);
    if(code != 0) {
        unlink(photo_tmp);
        unlink(thumb_tmp);
    }
    elapsed_ms = (monotonic_us() - start_us) / 1000ULL;
    touch_trace_log("CAMERA_CAPTURE_SAVE result=%d path=%s frame=%ux%u elapsed=%llums",
                    code, photo, frame_w, frame_h,
                    (unsigned long long)elapsed_ms);

    pthread_mutex_lock(&camera_lock);
    if(code == 0) {
        snprintf(camera_last_photo_path, sizeof(camera_last_photo_path), "%s", photo);
        snprintf(camera_last_thumb_path, sizeof(camera_last_thumb_path), "%s", thumb);
        snprintf(camera_status_text, sizeof(camera_status_text),
                 "Saved JPEG to /root/photos");
        camera_last_result = 0;
    } else {
        snprintf(camera_status_text, sizeof(camera_status_text),
                 code == 2 ? "Preview frame not ready" :
                             "JPEG capture failed");
        camera_last_result = code;
    }
    camera_capture_feedback_seq++;
    camera_busy = 0;
    camera_result_ready = 1;
    pthread_mutex_unlock(&camera_lock);

    return NULL;
}

static void camera_capture_event_cb(lv_event_t *event)
{
    pthread_t thread;
    int busy;

    (void)event;

    pthread_mutex_lock(&camera_lock);
    busy = camera_busy;
    if(!busy) {
        camera_busy = 1;
        camera_result_ready = 1;
        snprintf(camera_status_text, sizeof(camera_status_text), "Capturing...");
        camera_last_result = -1;
    }
    pthread_mutex_unlock(&camera_lock);

    if(busy) {
        camera_capture_toast_show("Saving...", 0xF5A524, 0);
        camera_update_visible_state();
        return;
    }

    camera_capture_flash_start();
    camera_capture_toast_show("Saving...", 0xF5A524, 0);
    touch_trace_log("CAMERA_CAPTURE_START");
    if(pthread_create(&thread, NULL, camera_capture_thread_cb, NULL) != 0) {
        camera_set_status("Capture thread error", 1);
        pthread_mutex_lock(&camera_lock);
        camera_busy = 0;
        pthread_mutex_unlock(&camera_lock);
        return;
    }

    pthread_detach(thread);
    camera_update_visible_state();
}

static void camera_restart_isp_event_cb(lv_event_t *event)
{
    int rc;
    int code;

    (void)event;

    camera_stop_preview();
    rc = system("killall isp_media_server >/dev/null 2>&1; "
                "ISP_MEDIA_SENSOR_DRIVER=/usr/lib/libvvcam.so "
                "/usr/bin/isp_media_server >/tmp/isp.out.log 2>/tmp/isp.err.log &");
    code = shell_exit_code(rc);
    if(code == 0) {
        camera_set_status("ISP restart requested", 0);
    } else {
        camera_set_status("ISP restart command failed", code);
    }
    if(current_page == PAGE_CAMERA) {
        camera_start_preview();
    }
    camera_update_visible_state();
}

static void camera_status_event_cb(lv_event_t *event)
{
    (void)event;

    if(has_video_node()) {
        camera_set_status("Camera node present", 0);
    } else {
        camera_set_status("Camera node missing", 1);
    }
    camera_update_visible_state();
}

static void camera_gallery_event_cb(lv_event_t *event)
{
    (void)event;
    camera_gallery_view_open = 0;
    nav_to(PAGE_GALLERY);
}

static void camera_gallery_thumb_event_cb(lv_event_t *event)
{
    int index = (int)(intptr_t)lv_event_get_user_data(event);

    camera_gallery_select(index);
    camera_gallery_view_open = 1;
    render_page(PAGE_GALLERY, LV_SCREEN_LOAD_ANIM_NONE, 0);
}

static void camera_gallery_grid_event_cb(lv_event_t *event)
{
    (void)event;
    camera_gallery_view_open = 0;
    render_page(PAGE_GALLERY, LV_SCREEN_LOAD_ANIM_NONE, 0);
}

static void camera_gallery_swipe_event_cb(lv_event_t *event)
{
    lv_event_code_t code = lv_event_get_code(event);
    lv_point_t point;

    if(!evdev_indev || camera_gallery_count <= 1) {
        return;
    }

    lv_indev_get_point(evdev_indev, &point);
    if(code == LV_EVENT_PRESSED) {
        camera_gallery_press_x = point.x;
        camera_gallery_press_y = point.y;
    } else if(code == LV_EVENT_RELEASED || code == LV_EVENT_PRESS_LOST) {
        int32_t dx = point.x - camera_gallery_press_x;
        int32_t dy = point.y - camera_gallery_press_y;

        if(dx > 80 && llabs((long long)dy) < 80 && camera_gallery_selected > 0) {
            camera_gallery_select(camera_gallery_selected - 1);
            render_page(PAGE_GALLERY, LV_SCREEN_LOAD_ANIM_NONE, 0);
        } else if(dx < -80 && llabs((long long)dy) < 80 &&
                  camera_gallery_selected + 1 < camera_gallery_count) {
            camera_gallery_select(camera_gallery_selected + 1);
            render_page(PAGE_GALLERY, LV_SCREEN_LOAD_ANIM_NONE, 0);
        }
    }
}

static void camera_delete_photo_event_cb(lv_event_t *event)
{
    char photo[192];
    char thumb[192];

    (void)event;

    pthread_mutex_lock(&camera_lock);
    snprintf(photo, sizeof(photo), "%s", camera_last_photo_path);
    snprintf(thumb, sizeof(thumb), "%s", camera_last_thumb_path);
    pthread_mutex_unlock(&camera_lock);

    if(photo[0]) {
        unlink(photo);
    }
    if(thumb[0] && strcmp(thumb, photo) != 0) {
        unlink(thumb);
    }

    camera_gallery_scan();
    pthread_mutex_lock(&camera_lock);
    if(camera_gallery_count > 0) {
        if(camera_gallery_selected >= camera_gallery_count) {
            camera_gallery_selected = camera_gallery_count - 1;
        }
        snprintf(camera_last_photo_path, sizeof(camera_last_photo_path), "%s",
                 camera_gallery_items[camera_gallery_selected].photo);
        snprintf(camera_last_thumb_path, sizeof(camera_last_thumb_path), "%s",
                 camera_gallery_items[camera_gallery_selected].thumb);
        snprintf(camera_status_text, sizeof(camera_status_text), "Deleted photo");
        camera_last_result = 0;
    } else {
        camera_last_photo_path[0] = '\0';
        camera_last_thumb_path[0] = '\0';
        snprintf(camera_status_text, sizeof(camera_status_text), "No photo");
        camera_last_result = -1;
        camera_gallery_view_open = 0;
    }
    camera_result_ready = 1;
    pthread_mutex_unlock(&camera_lock);

    camera_update_visible_state();
}

static lv_obj_t *camera_icon_button(lv_obj_t *parent, int x, int y, int size,
                                    const char *symbol, uint32_t color)
{
    lv_obj_t *btn = lv_obj_create(parent);
    lv_obj_add_style(btn, &style_button, 0);
    lv_obj_add_style(btn, &style_button_pressed, LV_STATE_PRESSED);
    lv_obj_set_pos(btn, x, y);
    lv_obj_set_size(btn, size, size);
    lv_obj_set_style_radius(btn, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(btn, lv_color_hex(0x161C24), 0);
    lv_obj_clear_flag(btn, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(btn, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_ext_click_area(btn, 8);

    lv_obj_t *icon = label(btn, symbol, &lv_font_montserrat_28, color);
    lv_obj_center(icon);
    make_click_forwarder(icon);
    return btn;
}

static lv_obj_t *camera_fixed_region(lv_obj_t *parent, int x, int y, int w,
                                     int h)
{
    lv_obj_t *obj = lv_obj_create(parent);

    lv_obj_set_pos(obj, x, y);
    lv_obj_set_size(obj, w, h);
    lv_obj_set_style_bg_opa(obj, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(obj, 0, 0);
    lv_obj_set_style_pad_all(obj, 0, 0);
    lv_obj_set_scrollbar_mode(obj, LV_SCROLLBAR_MODE_OFF);
    lv_obj_clear_flag(obj, LV_OBJ_FLAG_SCROLLABLE);
    return obj;
}

static void camera_update_flip_buttons(void)
{
    if(camera_flip_h_btn && lv_obj_is_valid(camera_flip_h_btn)) {
        lv_obj_set_style_bg_color(camera_flip_h_btn,
                                  lv_color_hex(camera_preview_flip_h ?
                                               0x1E7D5B : 0x161C24), 0);
        lv_obj_set_style_border_color(camera_flip_h_btn,
                                      lv_color_hex(camera_preview_flip_h ?
                                                   0x25C281 : 0x263442), 0);
    }
    if(camera_flip_v_btn && lv_obj_is_valid(camera_flip_v_btn)) {
        lv_obj_set_style_bg_color(camera_flip_v_btn,
                                  lv_color_hex(camera_preview_flip_v ?
                                               0x1E7D5B : 0x161C24), 0);
        lv_obj_set_style_border_color(camera_flip_v_btn,
                                      lv_color_hex(camera_preview_flip_v ?
                                                   0x25C281 : 0x263442), 0);
    }
}

static void camera_flip_h_event_cb(lv_event_t *event)
{
    (void)event;

    camera_preview_flip_h = !camera_preview_flip_h;
    touch_trace_log("CAMERA_PREVIEW_FLIP_H enabled=%d", camera_preview_flip_h);
    camera_update_flip_buttons();
    request_fast_refresh();
}

static void camera_flip_v_event_cb(lv_event_t *event)
{
    (void)event;

    camera_preview_flip_v = !camera_preview_flip_v;
    touch_trace_log("CAMERA_PREVIEW_FLIP_V enabled=%d", camera_preview_flip_v);
    camera_update_flip_buttons();
    request_fast_refresh();
}

static void camera_focus_show_marker_ui(unsigned x, unsigned y)
{
    int size = CAMERA_FOCUS_MARKER_SIZE;
    int px = (int)x - size / 2;
    int py = (int)y - size / 2;
    unsigned preview_w = camera_preview_view_width();
    unsigned preview_h = camera_preview_view_height();

    if(!camera_focus_marker || !lv_obj_is_valid(camera_focus_marker)) {
        return;
    }

    if(px < 0) {
        px = 0;
    }
    if(py < 0) {
        py = 0;
    }
    if(px + size > (int)preview_w) {
        px = (int)preview_w - size;
    }
    if(py + size > (int)preview_h) {
        py = (int)preview_h - size;
    }
    if(px < 0) {
        px = 0;
    }
    if(py < 0) {
        py = 0;
    }

    lv_obj_set_pos(camera_focus_marker, px, py);
    lv_obj_clear_flag(camera_focus_marker, LV_OBJ_FLAG_HIDDEN);
    lv_obj_move_foreground(camera_focus_marker);
}

static void camera_focus_event_cb(lv_event_t *event)
{
    lv_area_t area;
    lv_point_t point;
    int x;
    int y;
    unsigned preview_w = camera_preview_view_width();
    unsigned preview_h = camera_preview_view_height();

    if(lv_event_get_code(event) != LV_EVENT_CLICKED ||
       !camera_preview_canvas ||
       !lv_obj_is_valid(camera_preview_canvas) ||
       !evdev_indev) {
        return;
    }

    lv_indev_get_point(evdev_indev, &point);
    lv_obj_get_coords(camera_preview_canvas, &area);
    x = point.x - area.x1;
    y = point.y - area.y1;
    if(x < 0) {
        x = 0;
    }
    if(y < 0) {
        y = 0;
    }
    if(x >= (int)preview_w) {
        x = (int)preview_w - 1;
    }
    if(y >= (int)preview_h) {
        y = (int)preview_h - 1;
    }

    camera_focus_show_marker_ui((unsigned)x, (unsigned)y);
    pthread_mutex_lock(&camera_lock);
    camera_focus_marker_until_us = 0;
    pthread_mutex_unlock(&camera_lock);
    camera_focus_request_at((unsigned)x, (unsigned)y, 1, 0, "tap");
    camera_update_visible_state();
}

static void camera_rtsp_notice_close_cb(lv_event_t *event)
{
    (void)event;

    if(camera_rtsp_notice_overlay &&
       lv_obj_is_valid(camera_rtsp_notice_overlay)) {
        lv_obj_delete(camera_rtsp_notice_overlay);
    }
    camera_rtsp_notice_overlay = NULL;
    nav_back();
}

static void camera_show_rtsp_blocked_notice(void)
{
    int w = display_logical_width();
    int h = display_logical_height();
    int panel_w = w > 760 ? 500 : w - 72;
    int panel_h = 232;
    lv_obj_t *card;
    lv_obj_t *title;
    lv_obj_t *detail;
    lv_obj_t *ok_btn;

    if(camera_rtsp_notice_overlay &&
       lv_obj_is_valid(camera_rtsp_notice_overlay)) {
        return;
    }
    if(panel_w > w - 48) {
        panel_w = w - 48;
    }
    if(panel_w < 300) {
        panel_w = w - 24;
    }
    if(panel_h > h - 48) {
        panel_h = h - 48;
    }

    camera_rtsp_notice_overlay = lv_obj_create(lv_layer_top());
    ui_set_fullscreen(camera_rtsp_notice_overlay);
    lv_obj_set_style_bg_color(camera_rtsp_notice_overlay, lv_color_hex(0x000000), 0);
    lv_obj_set_style_bg_opa(camera_rtsp_notice_overlay, LV_OPA_70, 0);
    lv_obj_set_style_border_width(camera_rtsp_notice_overlay, 0, 0);
    lv_obj_set_style_pad_all(camera_rtsp_notice_overlay, 0, 0);
    lv_obj_clear_flag(camera_rtsp_notice_overlay, LV_OBJ_FLAG_SCROLLABLE);

    card = panel(camera_rtsp_notice_overlay, (w - panel_w) / 2,
                 (h - panel_h) / 2, panel_w, panel_h);
    lv_obj_set_style_bg_color(card, lv_color_hex(0x101720), 0);
    lv_obj_set_style_border_color(card, lv_color_hex(0x314154), 0);
    lv_obj_set_style_pad_all(card, 24, 0);

    title = label(card, "RTSP is streaming", &lv_font_montserrat_24, 0xF2F5F8);
    lv_obj_align(title, LV_ALIGN_TOP_LEFT, 0, 0);

    detail = label(card, "Stop RTSP streaming before using Camera.",
                   &lv_font_montserrat_18, 0x9AA4AF);
    lv_obj_set_width(detail, panel_w - 48);
    lv_label_set_long_mode(detail, LV_LABEL_LONG_WRAP);
    lv_obj_align(detail, LV_ALIGN_TOP_LEFT, 0, 48);

    ok_btn = command_button(card, (panel_w - 176) / 2, panel_h - 92,
                            176, "OK", 0x25C281);
    lv_obj_add_event_cb(ok_btn, camera_rtsp_notice_close_cb,
                        LV_EVENT_CLICKED, NULL);
}

static void create_camera_page(lv_obj_t *scr)
{
    lv_obj_t *body;
    lv_obj_t *viewfinder;
    lv_obj_t *controls;
    lv_obj_t *capture_btn;
    lv_obj_t *gallery_btn;
    lv_obj_t *mode;
    unsigned preview_w = camera_preview_view_width();
    unsigned preview_h = camera_preview_view_height();
    int landscape = display_orientation_is_landscape();
    int body_y = page_content_top_y(144);
    int rtsp_active;

    create_header(scr, "Camera");
    camera_refresh_latest_from_disk();
    camera_capture_feedback_seen_seq = camera_capture_feedback_seq;
    camera_capture_toast_until = 0;

    body = camera_fixed_region(scr, 0, body_y, display_logical_width(),
                               page_body_height_from(144) + 24);

    viewfinder = panel(body, 24, 0, (int)preview_w, (int)preview_h);
    lv_obj_set_style_bg_color(viewfinder, lv_color_hex(0x05070A), 0);
    lv_obj_set_style_pad_all(viewfinder, 0, 0);

    mode = chip(viewfinder, "GC2093  1x  Auto", 0xF2F5F8);
    lv_obj_align(mode, LV_ALIGN_TOP_MID, 0, 16);

    camera_preview_canvas = lv_canvas_create(viewfinder);
    lv_obj_set_pos(camera_preview_canvas, 0, 0);
    lv_obj_set_size(camera_preview_canvas, (int)preview_w, (int)preview_h);
    lv_obj_set_style_radius(camera_preview_canvas, 8, 0);
    lv_obj_set_style_clip_corner(camera_preview_canvas, true, 0);
    lv_obj_add_flag(camera_preview_canvas, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(camera_preview_canvas, camera_focus_event_cb,
                        LV_EVENT_CLICKED, NULL);

    camera_focus_marker = lv_obj_create(viewfinder);
    lv_obj_set_size(camera_focus_marker, CAMERA_FOCUS_MARKER_SIZE,
                    CAMERA_FOCUS_MARKER_SIZE);
    lv_obj_set_style_bg_opa(camera_focus_marker, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_color(camera_focus_marker,
                                  lv_color_hex(0x25C281), 0);
    lv_obj_set_style_border_width(camera_focus_marker, 3, 0);
    lv_obj_set_style_radius(camera_focus_marker, 14, 0);
    lv_obj_set_style_pad_all(camera_focus_marker, 0, 0);
    lv_obj_add_flag(camera_focus_marker, LV_OBJ_FLAG_HIDDEN);
    lv_obj_clear_flag(camera_focus_marker, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_clear_flag(camera_focus_marker, LV_OBJ_FLAG_CLICKABLE);

    camera_preview_hint_label = label(viewfinder, "Starting live preview",
                                      &lv_font_montserrat_22, 0xF2F5F8);
    lv_obj_center(camera_preview_hint_label);

    camera_status_label = label(viewfinder, "Live preview", &lv_font_montserrat_18,
                                0x25C281);
    lv_obj_set_width(camera_status_label, (int)preview_w - 32);
    lv_label_set_long_mode(camera_status_label, LV_LABEL_LONG_DOT);
    lv_obj_align(camera_status_label, LV_ALIGN_BOTTOM_LEFT, 16, -50);

    camera_meta_label = label(viewfinder, "/dev/video1  640x360  NV16",
                              &lv_font_montserrat_16, 0xF2F5F8);
    lv_obj_set_width(camera_meta_label, (int)preview_w - 32);
    lv_label_set_long_mode(camera_meta_label, LV_LABEL_LONG_DOT);
    lv_obj_align(camera_meta_label, LV_ALIGN_BOTTOM_LEFT, 16, -24);

    camera_capture_flash_obj = lv_obj_create(viewfinder);
    lv_obj_set_pos(camera_capture_flash_obj, 0, 0);
    lv_obj_set_size(camera_capture_flash_obj, (int)preview_w, (int)preview_h);
    lv_obj_set_style_radius(camera_capture_flash_obj, 8, 0);
    lv_obj_set_style_bg_color(camera_capture_flash_obj, lv_color_hex(0xFFFFFF), 0);
    lv_obj_set_style_bg_opa(camera_capture_flash_obj, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(camera_capture_flash_obj, 0, 0);
    lv_obj_set_style_pad_all(camera_capture_flash_obj, 0, 0);
    lv_obj_set_style_opa(camera_capture_flash_obj, LV_OPA_TRANSP, 0);
    lv_obj_add_flag(camera_capture_flash_obj, LV_OBJ_FLAG_HIDDEN);
    lv_obj_clear_flag(camera_capture_flash_obj, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_clear_flag(camera_capture_flash_obj, LV_OBJ_FLAG_CLICKABLE);

    camera_capture_toast_obj = lv_obj_create(viewfinder);
    lv_obj_set_size(camera_capture_toast_obj,
                    (int)(preview_w > 380U ? 320U : preview_w - 64U), 64);
    lv_obj_set_style_radius(camera_capture_toast_obj, 18, 0);
    lv_obj_set_style_bg_color(camera_capture_toast_obj, lv_color_hex(0x0B1118), 0);
    lv_obj_set_style_bg_opa(camera_capture_toast_obj, LV_OPA_90, 0);
    lv_obj_set_style_border_color(camera_capture_toast_obj, lv_color_hex(0x263241), 0);
    lv_obj_set_style_border_width(camera_capture_toast_obj, 1, 0);
    lv_obj_set_style_pad_all(camera_capture_toast_obj, 0, 0);
    lv_obj_add_flag(camera_capture_toast_obj, LV_OBJ_FLAG_HIDDEN);
    lv_obj_clear_flag(camera_capture_toast_obj, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_clear_flag(camera_capture_toast_obj, LV_OBJ_FLAG_CLICKABLE);

    camera_capture_toast_label = label(camera_capture_toast_obj, "Saving...",
                                       &lv_font_montserrat_22, 0xF5A524);
    lv_obj_set_width(camera_capture_toast_label,
                     (int)(preview_w > 380U ? 288U : preview_w - 96U));
    lv_label_set_long_mode(camera_capture_toast_label, LV_LABEL_LONG_DOT);
    lv_obj_center(camera_capture_toast_label);

    controls = panel(body, landscape ? 24 + (int)preview_w + 20 : 24,
                     landscape ? 0 : 910,
                     landscape ? 260 : 520,
                     landscape ? (int)preview_h : 154);
    lv_obj_set_style_bg_color(controls, lv_color_hex(0x101418), 0);
    lv_obj_set_style_pad_all(controls, 0, 0);

    gallery_btn = camera_icon_button(controls, landscape ? 96 : 22,
                                     landscape ? 36 : 43, 68, LV_SYMBOL_IMAGE,
                                     0xEC4899);
    lv_obj_add_event_cb(gallery_btn, camera_gallery_event_cb, LV_EVENT_CLICKED, NULL);

    capture_btn = camera_icon_button(controls, landscape ? 68 : 198,
                                     landscape ? ((int)preview_h - 132) / 2 : 15,
                                     landscape ? 132 : 124, LV_SYMBOL_OK, 0xFFFFFF);
    lv_obj_set_style_bg_color(capture_btn, lv_color_hex(0xFFFFFF), 0);
    lv_obj_set_style_border_color(capture_btn, lv_color_hex(0x3DA5FF), 0);
    lv_obj_set_style_border_width(capture_btn, 8, 0);
    lv_obj_add_event_cb(capture_btn, camera_capture_event_cb, LV_EVENT_CLICKED, NULL);

    camera_flip_h_btn = camera_icon_button(controls, landscape ? 42 : 350,
                                           landscape ? (int)preview_h - 142 : 48,
                                           58, "H", 0x22D3EE);
    lv_obj_add_event_cb(camera_flip_h_btn, camera_flip_h_event_cb,
                        LV_EVENT_CLICKED, NULL);
    camera_flip_v_btn = camera_icon_button(controls, landscape ? 160 : 432,
                                           landscape ? (int)preview_h - 142 : 48,
                                           58, "V", 0x22D3EE);
    lv_obj_add_event_cb(camera_flip_v_btn, camera_flip_v_event_cb,
                        LV_EVENT_CLICKED, NULL);
    camera_update_flip_buttons();

    camera_timer = lv_timer_create(camera_timer_cb, 50, NULL);
    rtsp_active = ui_rtsp_is_active();
    if(rtsp_active) {
        camera_set_preview_status("RTSP stream active", 1, 0);
        camera_set_status("Stop RTSP before opening Camera", 1);
        camera_show_rtsp_blocked_notice();
    } else {
        camera_start_preview();
    }
    camera_update_visible_state();
}

static void create_gallery_page(lv_obj_t *scr)
{
    lv_obj_t *body;
    lv_obj_t *delete_btn;
    lv_obj_t *grid_btn;
    unsigned gallery_w = camera_gallery_view_width();
    unsigned gallery_h = camera_gallery_view_height();

    camera_gallery_scan();
    if(camera_gallery_count > 0) {
        camera_gallery_select(camera_gallery_selected);
    } else {
        camera_gallery_view_open = 0;
    }

    body = lv_obj_create(scr);
    lv_obj_set_pos(body, 0, 54);
    lv_obj_set_size(body, (int)gallery_w, (int)gallery_h);
    lv_obj_set_style_bg_color(body, lv_color_hex(0x05070A), 0);
    lv_obj_set_style_bg_opa(body, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(body, 0, 0);
    lv_obj_set_style_pad_all(body, 0, 0);
    lv_obj_set_scrollbar_mode(body, LV_SCROLLBAR_MODE_AUTO);

    if(!camera_gallery_view_open) {
        int cols = ((int)gallery_w - 48) / 188;

        if(cols < 2) {
            cols = 2;
        }
        lv_obj_add_flag(body, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_set_scroll_dir(body, LV_DIR_VER);

        if(camera_gallery_count == 0) {
            camera_gallery_hint_label = label(body, "No photos",
                                              &lv_font_montserrat_24,
                                              0xF2F5F8);
            lv_obj_align(camera_gallery_hint_label, LV_ALIGN_CENTER, 0, -40);
        }

        for(int i = 0; i < camera_gallery_count; i++) {
            int col = i % cols;
            int row = i / cols;
            int x = 24 + col * 188;
            int y = 36 + row * 164;
            lv_obj_t *tile = panel(body, x, y, 168, 150);
            lv_obj_t *canvas;
            lv_obj_t *caption;
            const char *base = strrchr(camera_gallery_items[i].photo, '/');

            lv_obj_set_style_pad_all(tile, 4, 0);
            lv_obj_add_flag(tile, LV_OBJ_FLAG_CLICKABLE);
            lv_obj_add_event_cb(tile, camera_gallery_thumb_event_cb,
                                LV_EVENT_CLICKED, (void *)(intptr_t)i);

            canvas = lv_canvas_create(tile);
            lv_obj_set_pos(canvas, 0, 0);
            lv_obj_set_size(canvas, CAMERA_GALLERY_THUMB_W,
                            CAMERA_GALLERY_THUMB_H);
            lv_obj_add_flag(canvas, LV_OBJ_FLAG_CLICKABLE |
                            LV_OBJ_FLAG_EVENT_BUBBLE);
            camera_apply_canvas(canvas, NULL, camera_gallery_items[i].thumb,
                                camera_gallery_thumb_buf[i],
                                CAMERA_GALLERY_THUMB_W,
                                CAMERA_GALLERY_THUMB_H, 0);

            caption = label(tile, base ? base + 1 : camera_gallery_items[i].photo,
                            &lv_font_montserrat_14, 0xD3DAE3);
            lv_obj_set_width(caption, 156);
            lv_label_set_long_mode(caption, LV_LABEL_LONG_DOT);
            lv_obj_align(caption, LV_ALIGN_BOTTOM_MID, 0, -2);
            make_click_forwarder(caption);
        }
    } else {
        lv_obj_clear_flag(body, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_add_flag(body, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_event_cb(body, camera_gallery_swipe_event_cb,
                            LV_EVENT_PRESSED, NULL);
        lv_obj_add_event_cb(body, camera_gallery_swipe_event_cb,
                            LV_EVENT_RELEASED, NULL);
        lv_obj_add_event_cb(body, camera_gallery_swipe_event_cb,
                            LV_EVENT_PRESS_LOST, NULL);

        camera_gallery_canvas = lv_canvas_create(body);
        lv_obj_set_pos(camera_gallery_canvas, 0, 0);
        lv_obj_set_size(camera_gallery_canvas, (int)gallery_w, (int)gallery_h);
        lv_obj_set_style_radius(camera_gallery_canvas, 0, 0);
        lv_obj_set_style_clip_corner(camera_gallery_canvas, true, 0);
        lv_obj_add_flag(camera_gallery_canvas, LV_OBJ_FLAG_CLICKABLE |
                        LV_OBJ_FLAG_EVENT_BUBBLE);

        camera_gallery_hint_label = label(body, "No photo yet",
                                          &lv_font_montserrat_24, 0xF2F5F8);
        lv_obj_align(camera_gallery_hint_label, LV_ALIGN_CENTER, 0, -40);

        camera_last_label = label(body, "No captured photo",
                                  &lv_font_montserrat_18, 0x9AA4AF);
        lv_obj_align(camera_last_label, LV_ALIGN_BOTTOM_MID, 0, -68);
        lv_obj_set_width(camera_last_label, (int)gallery_w - 40);
        lv_label_set_long_mode(camera_last_label, LV_LABEL_LONG_DOT);
        lv_obj_set_style_text_align(camera_last_label, LV_TEXT_ALIGN_CENTER, 0);

        grid_btn = command_button(body, 24, (int)gallery_h - 76, 144, "Grid",
                                  0x3DA5FF);
        lv_obj_add_event_cb(grid_btn, camera_gallery_grid_event_cb,
                            LV_EVENT_CLICKED, NULL);
        delete_btn = command_button(body, (int)gallery_w - 188 - 24,
                                    (int)gallery_h - 76, 188, "Delete",
                                    0xEF4D5A);
        lv_obj_add_event_cb(delete_btn, camera_delete_photo_event_cb,
                            LV_EVENT_CLICKED, NULL);
    }

    create_header(scr, "Gallery");

    camera_update_visible_state();
}

static void cleanup_page_state(void)
{
    ui_minecraft_home_leave();
    camera_stop_preview();
    ui_online_music_cleanup();
    ui_aquarium_cleanup();
    ui_network_proxy_cleanup();
    ui_file_manager_cleanup();
    ui_audio_cleanup();
    /* RF Explorer owns the shared LoRa HAL from a cancellable worker.  Stop
     * it before the other radio pages run their unconditional HAL cleanup;
     * otherwise lorawan/flrc cleanup can free the Module while the scanner is
     * still issuing SPI transfers during a page switch. */
    ui_rf_explorer_cleanup();
    ui_lorawan_cleanup();
    ui_adsb_cleanup();
    ui_halow_cleanup();
    ui_lora_flrc_cleanup();
    ui_lora_cleanup();
    ui_meshtastic_cleanup();
    ui_qr_scanner_cleanup();
    ui_nes_cleanup();
    ui_gameboy_cleanup();
    ui_mic_spectrum_cleanup();
    ui_hardware_cleanup();
    ui_i2s_test_cleanup();
    ui_i2c_scan_cleanup();
    ui_display_test_cleanup();
    ui_hdmi_test_cleanup();
    ui_usb_storage_cleanup();
    ui_time_settings_cleanup();
    ui_ai_demo_cleanup();
    ui_ai_apps_cleanup();
    ui_xiaozhi_cleanup();
    ui_picoclaw_cleanup();
    ui_home_assistant_cleanup();
    ui_backup_cleanup();
    ui_rtsp_cleanup();
    ui_video_player_cleanup();
    ui_ble_cleanup();
    ui_nrf52840_dfu_cleanup();
    ui_nrf9151_mtp_upgrade_cleanup();
    ui_cellular_cleanup();
    ui_usb_modem_cleanup();
    ui_terminal_cleanup();
    if(camera_rtsp_notice_overlay &&
       lv_obj_is_valid(camera_rtsp_notice_overlay)) {
        lv_obj_delete(camera_rtsp_notice_overlay);
    }
    camera_rtsp_notice_overlay = NULL;
    ui_input_dialog_close_active();
    ui_wifi_cleanup();
    ui_wifi_iperf_cleanup();
    ui_ethernet_cleanup();
    if(touch_timer) {
        lv_timer_delete(touch_timer);
        touch_timer = NULL;
    }
    if(camera_timer) {
        lv_timer_delete(camera_timer);
        camera_timer = NULL;
    }
    if(network_timer) {
        lv_timer_delete(network_timer);
        network_timer = NULL;
    }
    if(home_telemetry_timer) {
        lv_timer_delete(home_telemetry_timer);
        home_telemetry_timer = NULL;
    }
    transition_old_page = NULL;
    page_transition_active = 0;
    home_time_label = NULL;
    date_label = NULL;
    home_temp_value_label = NULL;
    home_power_source_value_label = NULL;
    home_power_draw_value_label = NULL;
    home_eth_title_label = NULL;
    home_eth_value_label = NULL;
    home_temp_badge = NULL;
    home_power_source_badge = NULL;
    home_power_draw_badge = NULL;
    home_eth_badge = NULL;
    home_eth_badge_text_label = NULL;
    home_summary_portrait = 0;
    home_summary_battery_label = NULL;
    home_summary_ip_label = NULL;
    home_summary_battery_fill = NULL;
    home_apps_scroll = NULL;
    home_telemetry_last_us = 0;
    touch_area = NULL;
    touch_marker = NULL;
    for(size_t i = 0; i < TOUCH_TRAIL_POINTS; i++) {
        touch_trail[i] = NULL;
    }
    for(size_t slot = 0; slot < UI_MULTITOUCH_MAX_POINTS; slot++) {
        touch_multi_marker[slot] = NULL;
        touch_multi_marker_label[slot] = NULL;
        for(size_t i = 0; i < TOUCH_MULTI_TRAIL_POINTS; i++) {
            touch_multi_trail[slot][i] = NULL;
        }
    }
    touch_state_label = NULL;
    touch_xy_label = NULL;
    touch_count_label = NULL;
    touch_latency_label = NULL;
    touch_mt_status_label = NULL;
    motion_rate_label = NULL;
    camera_preview_canvas = NULL;
    camera_preview_hint_label = NULL;
    camera_status_label = NULL;
    camera_meta_label = NULL;
    camera_last_label = NULL;
    camera_capture_flash_obj = NULL;
    camera_capture_toast_obj = NULL;
    camera_capture_toast_label = NULL;
    camera_capture_toast_until = 0;
    camera_gallery_canvas = NULL;
    camera_gallery_hint_label = NULL;
    camera_flip_h_btn = NULL;
    camera_flip_v_btn = NULL;
    camera_focus_marker = NULL;
    network_wifi_state_label = NULL;
    network_wifi_ip_label = NULL;
    network_eth_state_label = NULL;
    network_eth_ip_label = NULL;
    network_status_label = NULL;
    network_selected_label = NULL;
    network_password_ta = NULL;
    display_brightness_label = NULL;
    display_backlight_label = NULL;
    display_orientation_label = NULL;
    display_font_label = NULL;
    display_transition_label = NULL;
    display_timeout_label = NULL;
    display_auto_off_switch = NULL;
    display_keyboard_auto_rotate_switch = NULL;
    memset(display_rotation_btn, 0, sizeof(display_rotation_btn));
    memset(display_font_btn, 0, sizeof(display_font_btn));
    memset(display_transition_btn, 0, sizeof(display_transition_btn));
    memset(display_timeout_btn, 0, sizeof(display_timeout_btn));
    memset(network_ap_btn, 0, sizeof(network_ap_btn));
    memset(network_ap_title, 0, sizeof(network_ap_title));
    memset(network_ap_meta, 0, sizeof(network_ap_meta));
    memset(motion_bars, 0, sizeof(motion_bars));
    memset(motion_boxes, 0, sizeof(motion_boxes));
    memset(motion_bar_travel, 0, sizeof(motion_bar_travel));
    motion_start_us = 0;
    motion_last_frame_us = 0;
    motion_frame_sum_us = 0;
    motion_frame_min_us = 0;
    motion_frame_max_us = 0;
    motion_last_stats_us = 0;
    motion_frame_count = 0;
    motion_frame_dt_count = 0;
    motion_update_count = 0;
}

static void create_network_page(lv_obj_t *scr)
{
    lv_obj_t *body;
    lv_obj_t *summary;
    lv_obj_t *ethernet;
    lv_obj_t *wifi_list;
    lv_obj_t *connect;
    lv_obj_t *btn;
    int body_y = page_content_top_y(144);

    create_header(scr, "Network");

    body = scroll_region(scr, 0, body_y, display_logical_width(),
                         page_body_height_from(144) + 24);

    summary = panel(body, 24, 0, 520, 184);
    lv_obj_set_style_bg_color(summary, lv_color_hex(0x101820), 0);

    lv_obj_t *title = label(summary, "Wi-Fi", &lv_font_montserrat_24, 0xF2F5F8);
    lv_obj_align(title, LV_ALIGN_TOP_LEFT, 0, 0);

    network_wifi_state_label = label(summary, "--", &lv_font_montserrat_20, 0x9AA4AF);
    lv_obj_set_width(network_wifi_state_label, 342);
    lv_label_set_long_mode(network_wifi_state_label, LV_LABEL_LONG_DOT);
    lv_obj_align(network_wifi_state_label, LV_ALIGN_TOP_LEFT, 0, 42);

    network_wifi_ip_label = label(summary, "--", &lv_font_montserrat_16, 0x9AA4AF);
    lv_obj_align(network_wifi_ip_label, LV_ALIGN_TOP_LEFT, 0, 76);

    network_status_label = label(summary, "Tap Scan to search WiFi",
                                 &lv_font_montserrat_16, 0xF5A524);
    lv_obj_set_width(network_status_label, ui_inner_width());
    lv_label_set_long_mode(network_status_label, LV_LABEL_LONG_DOT);
    lv_obj_align(network_status_label, LV_ALIGN_TOP_LEFT, 0, 120);

    btn = command_button(summary, 360, 22, 128, "Scan", 0x3DA5FF);
    lv_obj_add_event_cb(btn, wifi_scan_event_cb, LV_EVENT_CLICKED, NULL);

    ethernet = panel(body, 24, 204, 520, 138);
    lv_obj_set_style_bg_color(ethernet, lv_color_hex(0x101418), 0);

    lv_obj_t *eth_title = label(ethernet, "Ethernet", &lv_font_montserrat_22,
                                0xF2F5F8);
    lv_obj_align(eth_title, LV_ALIGN_TOP_LEFT, 0, 0);

    network_eth_state_label = label(ethernet, "--", &lv_font_montserrat_20, 0x9AA4AF);
    lv_obj_set_width(network_eth_state_label, ui_inner_width());
    lv_label_set_long_mode(network_eth_state_label, LV_LABEL_LONG_DOT);
    lv_obj_align(network_eth_state_label, LV_ALIGN_TOP_LEFT, 0, 42);

    network_eth_ip_label = label(ethernet, "--", &lv_font_montserrat_16, 0x9AA4AF);
    lv_obj_align(network_eth_ip_label, LV_ALIGN_TOP_LEFT, 0, 78);

    wifi_list = panel(body, 24, 362, 520, 394);
    lv_obj_set_style_bg_color(wifi_list, lv_color_hex(0x101418), 0);

    lv_obj_t *list_title = label(wifi_list, "Available networks",
                                 &lv_font_montserrat_22, 0xF2F5F8);
    lv_obj_align(list_title, LV_ALIGN_TOP_LEFT, 0, 0);

    for(int i = 0; i < NET_MAX_APS; i++) {
        network_ap_btn[i] = lv_obj_create(wifi_list);
        lv_obj_add_style(network_ap_btn[i], &style_button, 0);
        lv_obj_add_style(network_ap_btn[i], &style_button_pressed, LV_STATE_PRESSED);
        lv_obj_set_pos(network_ap_btn[i], 0, 42 + i * 56);
        lv_obj_set_size(network_ap_btn[i], ui_fit_width(lv_obj_get_parent(network_ap_btn[i]), 0, 488), 50);
        lv_obj_clear_flag(network_ap_btn[i], LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_add_flag(network_ap_btn[i], LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_event_cb(network_ap_btn[i], wifi_ap_event_cb, LV_EVENT_CLICKED,
                            (void *)(intptr_t)i);

        network_ap_title[i] = label(network_ap_btn[i], i == 0 ? "No scan results" : "",
                                    &lv_font_montserrat_18, 0xF2F5F8);
        lv_obj_set_width(network_ap_title[i], 250);
        lv_label_set_long_mode(network_ap_title[i], LV_LABEL_LONG_DOT);
        lv_obj_align(network_ap_title[i], LV_ALIGN_LEFT_MID, 0, -9);
        make_click_forwarder(network_ap_title[i]);

        network_ap_meta[i] = label(network_ap_btn[i], i == 0 ? "Tap Scan" : "",
                                   &lv_font_montserrat_14, 0x9AA4AF);
        lv_obj_set_width(network_ap_meta[i], 250);
        lv_label_set_long_mode(network_ap_meta[i], LV_LABEL_LONG_DOT);
        lv_obj_align(network_ap_meta[i], LV_ALIGN_LEFT_MID, 0, 12);
        make_click_forwarder(network_ap_meta[i]);

        if(i > 0) {
            lv_obj_add_flag(network_ap_btn[i], LV_OBJ_FLAG_HIDDEN);
        }
    }

    connect = panel(body, 24, 776, 520, 282);
    lv_obj_set_style_bg_color(connect, lv_color_hex(0x101820), 0);

    lv_obj_t *connect_title = label(connect, "Connect", &lv_font_montserrat_22,
                                    0xF2F5F8);
    lv_obj_align(connect_title, LV_ALIGN_TOP_LEFT, 0, 0);

    network_selected_label = label(connect, "No network selected",
                                   &lv_font_montserrat_18, 0x25C281);
    lv_obj_set_width(network_selected_label, ui_inner_width());
    lv_label_set_long_mode(network_selected_label, LV_LABEL_LONG_DOT);
    lv_obj_align(network_selected_label, LV_ALIGN_TOP_LEFT, 0, 38);

    network_password_ta = lv_textarea_create(connect);
    lv_obj_set_pos(network_password_ta, 0, 78);
    lv_obj_set_size(network_password_ta, ui_fit_width(lv_obj_get_parent(network_password_ta), 0, 488), 56);
    lv_textarea_set_one_line(network_password_ta, true);
    lv_textarea_set_password_mode(network_password_ta, true);
    lv_textarea_set_placeholder_text(network_password_ta, "Password, empty for open WiFi");
    lv_obj_set_style_text_font(network_password_ta,
                               ui_font_for_text("input", &lv_font_montserrat_18),
                               0);
    lv_obj_set_style_bg_color(network_password_ta, lv_color_hex(0x1A222C), 0);
    lv_obj_set_style_text_color(network_password_ta, lv_color_hex(0xF2F5F8), 0);
    lv_obj_add_event_cb(network_password_ta, wifi_password_event_cb, LV_EVENT_FOCUSED,
                        NULL);
    lv_obj_add_event_cb(network_password_ta, wifi_password_event_cb, LV_EVENT_CLICKED,
                        NULL);

    btn = command_button(connect, 150, 164, 188, "Connect", 0x25C281);
    lv_obj_add_event_cb(btn, wifi_connect_event_cb, LV_EVENT_CLICKED, NULL);

    network_timer = lv_timer_create(network_timer_cb, 1000, NULL);
    network_update_page();
}

static void v4_capacity(lv_obj_t *card, uint64_t total, uint64_t available)
{
    if(available > total) available = total;
    lv_obj_t *bar = lv_bar_create(card); lv_obj_set_pos(bar, 0, 48);
    lv_obj_set_size(bar, lv_obj_get_width(card) - 42, 34);
    lv_bar_set_range(bar, 0, 1000);
    lv_bar_set_value(bar, total ? (total - available) * 1000 / total : 0, LV_ANIM_OFF);
    lv_obj_set_style_bg_color(bar, lv_color_hex(0x25303A), LV_PART_MAIN);
    lv_obj_set_style_bg_color(bar, lv_color_hex(0x3DA5FF), LV_PART_INDICATOR);
    char text[160];
    if(total) snprintf(text, sizeof(text), "%s: %llu MB    %s: %llu MB\n%s: %llu MB", ui_tr("Used"), (unsigned long long)((total-available)/1024), ui_tr("Available"), (unsigned long long)(available/1024), ui_tr("Total"), (unsigned long long)(total/1024));
    else snprintf(text, sizeof(text), "%s", ui_tr("Unknown"));
    v4_text(card, text, 100, &lv_font_montserrat_18, 0x9AA4AF);
}

static void create_system_page(lv_obj_t *scr)
{
    char kernel[80], cpu[160]; unsigned long total = 0, avail = 0;
    struct statvfs vfs;
    ui_create_header(scr, "System"); lv_obj_t *body = v4_body(scr);
    int w = v4_left_width(50), h = 206;
    lv_obj_t *memory = v4_card(body, 24, 8, w, h, "Memory");
    lv_obj_t *storage = v4_card(body, ui_is_landscape() ? w + 40 : 24, ui_is_landscape() ? 8 : 230, w, h, "Storage");
    read_mem_totals(&total, &avail);
    v4_capacity(memory, total, avail);
    if(statvfs("/", &vfs) == 0 && vfs.f_frsize > 0)
        v4_capacity(storage, (uint64_t)vfs.f_blocks * vfs.f_frsize / 1024, (uint64_t)vfs.f_bavail * vfs.f_frsize / 1024);
    else v4_capacity(storage, 0, 0);
    int y = ui_is_landscape() ? 230 : 452;
    lv_obj_t *sys = v4_card(body, 24, y, w, ui_is_landscape() ? 352 : 294, "System information");
    lv_obj_t *hw = v4_card(body, ui_is_landscape() ? w + 40 : 24, ui_is_landscape() ? y : y + 310, w, 352, "Device interfaces");
    read_kernel_release(kernel, sizeof(kernel)); read_cpu_summary(cpu, sizeof(cpu));
    v4_value(sys, 44, "Board", "T-Display K230"); v4_value(sys, 114, "Kernel", kernel); v4_value(sys, 184, "CPU", cpu);
    v4_value(hw, 44, "Input", find_input_event() ? find_input_event() : ui_tr("None"));
    v4_value(hw, 114, "Camera", ui_tr(has_video_node() ? "Ready" : "Missing"));
    v4_value(hw, 184, "Display", "/dev/dri/card0"); v4_value(hw, 254, "Photos", CAMERA_PHOTO_DIR);
}

static void create_storage_expand_page(lv_obj_t *scr)
{
    int body_y = page_content_top_y(154);
    int side_gap = display_orientation_is_landscape() ? 44 : 0;

    create_header(scr, "Storage");
    lv_obj_t *body = lv_obj_create(scr);
    lv_obj_remove_style_all(body);
    lv_obj_set_pos(body, 24, body_y);
    lv_obj_set_size(body, page_body_width(), page_body_height_from(154));
    lv_obj_set_style_bg_opa(body, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(body, 0, 0);
    lv_obj_set_style_pad_all(body, 0, 0);
    lv_obj_clear_flag(body, LV_OBJ_FLAG_SCROLLABLE);

    storage_expand_create_card(body, 0, side_gap);
}

static void create_display_page(lv_obj_t *scr)
{
    lv_obj_t *body, *brightness, *panel_card, *slider;
    int has_backlight = find_backlight_device() == 0;
    char text[96];
    ui_create_header(scr, "Display"); body = v4_body(scr);
    v4_pair(body, 40, 300, &brightness, &panel_card);
    /* Portrait uses the second card for the lower half of the body. Derive
     * its height from the active viewport so its background reaches the
     * bottom. Landscape retains the existing 50/50 pair height. */
    if(!ui_is_landscape()) {
        int fill_h = v4_height() - 300 - 24;
        if(fill_h > lv_obj_get_height(panel_card)) {
            lv_obj_set_height(panel_card, fill_h);
            lv_obj_update_layout(panel_card);
        }
    }
    int content_w = lv_obj_get_width(panel_card) - 42;
    int button_gap = 14, button_w = (content_w - button_gap * 3) / 4;
    display_backlight_label = v4_text(brightness, "Brightness", 0, &lv_font_montserrat_24, 0xF2F5F8);
    int pct = has_backlight ? (backlight_current_value * 100 + backlight_max_value / 2) / backlight_max_value : 0;
    snprintf(text, sizeof(text), "%d%%", pct);
    display_brightness_label = v4_text(brightness, has_backlight ? text : ui_tr("Backlight device missing"), 64, &lv_font_montserrat_48, 0x25C281);
    slider = lv_slider_create(brightness); lv_obj_set_pos(slider, 10, 158);
    v4_slider(slider, lv_obj_get_width(brightness) - 62);
    lv_slider_set_range(slider, 0, 100); lv_slider_set_value(slider, pct, LV_ANIM_OFF);
    lv_obj_add_event_cb(slider, display_brightness_event_cb, LV_EVENT_VALUE_CHANGED, NULL);
    if(!has_backlight) lv_obj_add_state(slider, LV_STATE_DISABLED);
    v4_text(panel_card, ui_tr("Panel information"), 0, &lv_font_montserrat_24, 0xF2F5F8);
    v4_value(panel_card, 48, "Panel", "RM69A10 AMOLED");
    v4_value(panel_card, 118, "Resolution", "568 x 1232 / RGB565 / 16bpp");
    v4_value(panel_card, 188, "Panel refresh", "RM69A10 tuned");
    label(panel_card, ui_tr("DRM Rotation"), &lv_font_montserrat_22, 0xF2F5F8);
    lv_obj_align(lv_obj_get_child(panel_card, lv_obj_get_child_count(panel_card) - 1),
                 LV_ALIGN_TOP_LEFT, 0, 300);

    snprintf(text, sizeof(text), "%d deg", display_rotation_degrees);
    display_orientation_label = label(panel_card, text, &lv_font_montserrat_18,
                                      display_orientation_is_landscape() ?
                                      0x3DA5FF : 0x25C281);
    lv_obj_align(display_orientation_label, LV_ALIGN_TOP_LEFT, 0, 338);

    display_rotation_btn[0] = command_button(panel_card, 0, 398, button_w, "0",
                                             0x25C281);
    lv_obj_add_event_cb(display_rotation_btn[0], display_orientation_event_cb,
                        LV_EVENT_CLICKED, (void *)"0");
    display_rotation_btn[1] = command_button(panel_card, button_w + button_gap, 398,
                                             button_w, "90",
                                             0x3DA5FF);
    lv_obj_add_event_cb(display_rotation_btn[1], display_orientation_event_cb,
                        LV_EVENT_CLICKED, (void *)"90");
    display_rotation_btn[2] = command_button(panel_card,
                                             (button_w + button_gap) * 2, 398,
                                             button_w, "180",
                                             0x3DA5FF);
    lv_obj_add_event_cb(display_rotation_btn[2], display_orientation_event_cb,
                        LV_EVENT_CLICKED, (void *)"180");
    display_rotation_btn[3] = command_button(panel_card,
                                             (button_w + button_gap) * 3, 398,
                                             button_w, "270",
                                             0x3DA5FF);
    lv_obj_add_event_cb(display_rotation_btn[3], display_orientation_event_cb,
                        LV_EVENT_CLICKED, (void *)"270");
    display_update_orientation_controls();

    label(panel_card, ui_tr("Keyboard auto landscape"), &lv_font_montserrat_22, 0xF2F5F8);
    lv_obj_align(lv_obj_get_child(panel_card, lv_obj_get_child_count(panel_card) - 1),
                 LV_ALIGN_TOP_LEFT, 0, 480);

    label(panel_card, ui_tr("Rotate to 270 deg when the extension keyboard is detected"),
          &lv_font_montserrat_16, 0x9AA4AF);
    lv_obj_set_width(lv_obj_get_child(panel_card, lv_obj_get_child_count(panel_card) - 1),
                     content_w > 120 ? content_w - 120 : content_w);
    lv_label_set_long_mode(lv_obj_get_child(panel_card,
                           lv_obj_get_child_count(panel_card) - 1),
                           LV_LABEL_LONG_WRAP);
    lv_obj_align(lv_obj_get_child(panel_card, lv_obj_get_child_count(panel_card) - 1),
                 LV_ALIGN_TOP_LEFT, 0, 518);

    display_keyboard_auto_rotate_switch = lv_switch_create(panel_card);
    lv_obj_set_size(display_keyboard_auto_rotate_switch, 72, 38);
    lv_obj_align(display_keyboard_auto_rotate_switch, LV_ALIGN_TOP_RIGHT, 0,
                 500);
    lv_obj_add_event_cb(display_keyboard_auto_rotate_switch,
                        display_keyboard_auto_rotate_event_cb,
                        LV_EVENT_VALUE_CHANGED, NULL);
    display_update_keyboard_auto_rotate_control();

    label(panel_card, ui_tr("Font size"), &lv_font_montserrat_22, 0xF2F5F8);
    lv_obj_align(lv_obj_get_child(panel_card, lv_obj_get_child_count(panel_card) - 1),
                 LV_ALIGN_TOP_LEFT, 0, 600);

    display_font_label = label(panel_card, ui_font_size_label(),
                               &lv_font_montserrat_18, 0x25C281);
    lv_obj_align(display_font_label, LV_ALIGN_TOP_LEFT, 0, 638);

    button_w = (content_w - button_gap * 2) / 3;
    display_font_btn[0] = command_button(panel_card, 0, 698, button_w, ui_tr("Small"),
                                         0x3DA5FF);
    lv_obj_add_event_cb(display_font_btn[0], display_font_size_event_cb,
                        LV_EVENT_CLICKED, (void *)"small");
    display_font_btn[1] = command_button(panel_card, button_w + button_gap, 698,
                                         button_w, ui_tr("Medium"), 0x25C281);
    lv_obj_add_event_cb(display_font_btn[1], display_font_size_event_cb,
                        LV_EVENT_CLICKED, (void *)"medium");
    display_font_btn[2] = command_button(panel_card,
                                         (button_w + button_gap) * 2, 698,
                                         button_w, ui_tr("Large"), 0x3DA5FF);
    lv_obj_add_event_cb(display_font_btn[2], display_font_size_event_cb,
                        LV_EVENT_CLICKED, (void *)"large");
    display_update_font_controls();

    label(panel_card, ui_tr("Page transition"), &lv_font_montserrat_22, 0xF2F5F8);
    lv_obj_align(lv_obj_get_child(panel_card, lv_obj_get_child_count(panel_card) - 1),
                 LV_ALIGN_TOP_LEFT, 0, 780);

    display_transition_label = label(panel_card, page_transition_label_text(),
                                     &lv_font_montserrat_18, 0x9AA4AF);
    lv_obj_align(display_transition_label, LV_ALIGN_TOP_LEFT, 0, 818);

    button_w = (content_w - button_gap * 2) / 3;
    display_transition_btn[0] = command_button(panel_card, 0, 858, button_w, ui_tr("Off"),
                                               0x9AA4AF);
    lv_obj_add_event_cb(display_transition_btn[0],
                        display_transition_event_cb, LV_EVENT_CLICKED,
                        (void *)"off");
    display_transition_btn[1] = command_button(panel_card, button_w + button_gap,
                                               858, button_w, ui_tr("Fade"),
                                               0x3DA5FF);
    lv_obj_add_event_cb(display_transition_btn[1],
                        display_transition_event_cb, LV_EVENT_CLICKED,
                        (void *)"fade");
    display_transition_btn[2] = command_button(panel_card,
                                               (button_w + button_gap) * 2,
                                               858, button_w, ui_tr("Left"),
                                               0x3DA5FF);
    lv_obj_add_event_cb(display_transition_btn[2],
                        display_transition_event_cb, LV_EVENT_CLICKED,
                        (void *)"slide_left");
    display_transition_btn[3] = command_button(panel_card, 0, 930, button_w, ui_tr("Right"),
                                               0x3DA5FF);
    lv_obj_add_event_cb(display_transition_btn[3],
                        display_transition_event_cb, LV_EVENT_CLICKED,
                        (void *)"slide_right");
    display_transition_btn[4] = command_button(panel_card, button_w + button_gap,
                                               930, button_w, ui_tr("Up"),
                                               0x3DA5FF);
    lv_obj_add_event_cb(display_transition_btn[4],
                        display_transition_event_cb, LV_EVENT_CLICKED,
                        (void *)"slide_up");
    display_transition_btn[5] = command_button(panel_card,
                                               (button_w + button_gap) * 2,
                                               930, button_w, ui_tr("Cover"),
                                               0x3DA5FF);
    lv_obj_add_event_cb(display_transition_btn[5],
                        display_transition_event_cb, LV_EVENT_CLICKED,
                        (void *)"cover");
    display_update_transition_controls();

    label(panel_card, ui_tr("Screen lock"), &lv_font_montserrat_22, 0xF2F5F8);
    lv_obj_align(lv_obj_get_child(panel_card, lv_obj_get_child_count(panel_card) - 1),
                 LV_ALIGN_TOP_LEFT, 0, 1010);
    label(panel_card, ui_tr("Automatically turn off screen"), &lv_font_montserrat_16,
          0x9AA4AF);
    lv_obj_align(lv_obj_get_child(panel_card, lv_obj_get_child_count(panel_card) - 1),
                 LV_ALIGN_TOP_LEFT, 0, 1038);
    display_auto_off_switch = lv_switch_create(panel_card);
    lv_obj_set_size(display_auto_off_switch, 72, 38);
    lv_obj_align(display_auto_off_switch, LV_ALIGN_TOP_RIGHT, 0, 1030);
    lv_obj_add_event_cb(display_auto_off_switch, display_auto_off_event_cb,
                        LV_EVENT_VALUE_CHANGED, NULL);
    label(panel_card, ui_tr("Lock-screen clock after idle"), &lv_font_montserrat_16,
          0x9AA4AF);
    lv_obj_align(lv_obj_get_child(panel_card, lv_obj_get_child_count(panel_card) - 1),
                 LV_ALIGN_TOP_LEFT, 0, 1062);

    label(panel_card, ui_tr("Screen timeout"), &lv_font_montserrat_22, 0xF2F5F8);
    lv_obj_align(lv_obj_get_child(panel_card, lv_obj_get_child_count(panel_card) - 1),
                 LV_ALIGN_TOP_LEFT, 0, 1100);

    display_timeout_load_pref();
    display_timeout_label = label(panel_card,
                                  ui_tr(display_timeout_label_text(display_timeout_s)),
                                  &lv_font_montserrat_18, 0x25C281);
    lv_obj_align(display_timeout_label, LV_ALIGN_TOP_LEFT, 0, 1138);

    button_w = (content_w - button_gap * 2) / 3;
    display_timeout_btn[0] = command_button(panel_card, 0, 1190, button_w,
                                            ui_tr("5 sec"), 0x25C281);
    lv_obj_add_event_cb(display_timeout_btn[0], display_timeout_event_cb,
                        LV_EVENT_CLICKED, (void *)(intptr_t)5);
    display_timeout_btn[1] = command_button(panel_card, button_w + button_gap,
                                            1190, button_w, ui_tr("10 sec"),
                                            0x25C281);
    lv_obj_add_event_cb(display_timeout_btn[1], display_timeout_event_cb,
                        LV_EVENT_CLICKED, (void *)(intptr_t)10);
    display_timeout_btn[2] = command_button(panel_card,
                                            (button_w + button_gap) * 2,
                                            1190, button_w, ui_tr("30 sec"),
                                            0x25C281);
    lv_obj_add_event_cb(display_timeout_btn[2], display_timeout_event_cb,
                        LV_EVENT_CLICKED, (void *)(intptr_t)30);
    display_timeout_btn[3] = command_button(panel_card, 0, 1256, button_w,
                                            ui_tr("60 sec"), 0x25C281);
    lv_obj_add_event_cb(display_timeout_btn[3], display_timeout_event_cb,
                        LV_EVENT_CLICKED, (void *)(intptr_t)60);
    display_timeout_btn[4] = command_button(panel_card, button_w + button_gap,
                                            1256, button_w, ui_tr("Never"),
                                            0x9AA4AF);
    lv_obj_add_event_cb(display_timeout_btn[4], display_timeout_event_cb,
                        LV_EVENT_CLICKED, (void *)(intptr_t)0);
    display_update_timeout_controls();
}

static void create_settings_page(lv_obj_t *scr)
{
    int body_y = page_content_top_y(154);

    create_header(scr, "Settings");
    lv_obj_t *body = panel(scr, 24, body_y, 520, page_body_height_from(154));
    lv_obj_set_style_bg_color(body, lv_color_hex(0x101418), 0);

    settings_nav_row(body, 0, "NET", "Network & internet",
                     "WiFi scan, password connect, Ethernet", 0x25C281,
                     PAGE_NETWORK);
    settings_nav_row(body, 112, LV_SYMBOL_EYE_OPEN, "Display",
                     "Backlight, orientation and panel status", 0x8B5CF6,
                     PAGE_DISPLAY);
    settings_nav_row(body, 224, "A", "Language",
                     "English and Chinese UI text", 0x22D3EE,
                     PAGE_LANGUAGE);
    settings_nav_row(body, 336, LV_SYMBOL_REFRESH, "Date & time",
                     "NTP server and time zone", 0xEC4899,
                     PAGE_TIME);
    settings_nav_row(body, 448, "SD", "Expand storage",
                     "Use full SD card capacity for apps and media.",
                     0x25C281, PAGE_STORAGE_EXPAND);
    settings_nav_row(body, 560, LV_SYMBOL_LIST, "System",
                     "Kernel, CPU, memory, storage", 0xF5A524,
                     PAGE_SYSTEM);
    settings_nav_row(body, 672, LV_SYMBOL_WARNING, "About phone",
                     "Buildroot version and device identity", 0x3DA5FF,
                     PAGE_ABOUT);
}

static void create_about_page(lv_obj_t *scr)
{
    char os[96], kernel[80], eth[96], wifi[96]; uint32_t color;
    ui_create_header(scr, "About");
    lv_obj_t *body = v4_body(scr), *device, *software;
    v4_pair(body, 50, 500, &device, &software);
    read_os_pretty(os, sizeof(os)); read_kernel_release(kernel, sizeof(kernel));
    read_iface_state(NET_ETH_IFACE, eth, sizeof(eth), &color);
    read_iface_state(NET_WIFI_IFACE, wifi, sizeof(wifi), &color);
    v4_text(device, "Device information", 0, &lv_font_montserrat_24, 0xF2F5F8);
    v4_value(device, 48, "Device", "LILYGO T-Display K230");
    v4_value(device, 118, "Board", "kendryte k230 canmv v3");
    v4_value(device, 188, "Panel", "RM69A10 568 x 1232");
    v4_value(device, 258, "Touch", "GT9895");
    v4_value(device, 328, "Camera", has_video_node() ? "GC2093" : ui_tr("Missing"));
    v4_value(device, 398, "Ethernet", ui_tr(eth));
    v4_value(device, 468, "Wi-Fi", ui_tr(wifi));
    v4_text(software, "Software and build", 0, &lv_font_montserrat_24, 0xF2F5F8);
    v4_value(software, 48, "Software version", K230_PHONE_UI_VERSION);
    v4_value(software, 118, "Source revision", K230_PHONE_UI_GIT_DESCRIBE);
    v4_value(software, 188, "Build date/time", K230_PHONE_UI_BUILD_TIME);
    v4_value(software, 258, "OS", os);
    v4_value(software, 328, "Kernel", kernel);
}

static void create_placeholder_page(lv_obj_t *scr, const char *title, const char *state,
                                    uint32_t color)
{
    int body_y = page_content_top_y(154);

    create_header(scr, title);

    lv_obj_t *body = panel(scr, 24, body_y, 520, 330);
    lv_obj_t *big = label(body, state, &lv_font_montserrat_32, color);
    lv_obj_align(big, LV_ALIGN_TOP_LEFT, 0, 20);

    lv_obj_t *sub = label(body, "Stage 1 launcher shell", &lv_font_montserrat_18, 0x9AA4AF);
    lv_obj_align(sub, LV_ALIGN_TOP_LEFT, 0, 82);

    info_row(body, 160, "Navigation", "Ready", 0x25C281);
    info_row(body, 214, "Integration", "Next stage", 0xF5A524);
}

static void reboot_diag_shell_snapshot(const char *tag)
{
    char cmd[768];
    int rc;

    snprintf(cmd, sizeof(cmd),
             "{ echo; echo '[reboot-diag] tag=%s'; date; "
             "printf '[reboot-diag] uptime='; cat /proc/uptime; "
             "echo '[reboot-diag] i2c-dev:'; ls -l /dev/i2c-* 2>/dev/null; "
             "if command -v i2cdetect >/dev/null 2>&1; then "
             "for d in /dev/i2c-*; do n=${d##*-}; "
             "echo \"[reboot-diag] i2cdetect bus=$n\"; i2cdetect -y \"$n\"; "
             "done; else echo '[reboot-diag] i2cdetect missing'; fi; } "
             ">> " REBOOT_DIAG_LOG " 2>&1",
             tag ? tag : "unknown");
    rc = system(cmd);
    touch_trace_log("REBOOT_SHELL_SNAPSHOT tag=%s rc=%d",
                    tag ? tag : "unknown", rc);
}

static void reboot_timer_cb(lv_timer_t *timer)
{
    int rc;

    (void)timer;

    touch_trace_log("REBOOT_EXECUTE");
    ui_hardware_reboot_diag_dump("reboot-timer-before-command");
    reboot_diag_shell_snapshot("reboot-timer-before-command");
    rc = system("(sync; reboot -f || reboot) >/tmp/k230_reboot.log 2>&1 &");
    touch_trace_log("REBOOT_COMMAND rc=%d", rc);
}

static void reboot_confirm_event_cb(lv_event_t *event)
{
    lv_timer_t *timer;

    (void)event;

    if(reboot_confirm_started) {
        return;
    }
    reboot_confirm_started = 1;
    touch_trace_log("REBOOT_CONFIRM");
    ui_hardware_reboot_diag_dump("reboot-confirm");

    if(reboot_confirm_btn && lv_obj_is_valid(reboot_confirm_btn)) {
        lv_obj_add_state(reboot_confirm_btn, LV_STATE_DISABLED);
    }
    if(reboot_status_label && lv_obj_is_valid(reboot_status_label)) {
        lv_label_set_text(reboot_status_label, ui_tr("Rebooting..."));
        lv_obj_set_style_text_color(reboot_status_label,
                                    lv_color_hex(0xF5A524), 0);
    }
    request_fast_refresh();

    timer = lv_timer_create(reboot_timer_cb, 250, NULL);
    if(timer) {
        lv_timer_set_repeat_count(timer, 1);
    }
}

static void reboot_cancel_event_cb(lv_event_t *event)
{
    (void)event;

    if(reboot_confirm_started) {
        return;
    }
    app_nav_back();
}

static void create_reboot_page(lv_obj_t *scr)
{
    int body_y = ui_page_top_y(144);
    int body_w = ui_page_panel_width();
    int body_h = ui_body_height(body_y) - 42;
    int landscape = display_orientation_is_landscape();
    int card_h = body_h;
    int icon_size = landscape ? 82 : 96;
    int content_x;
    int content_y;
    int content_w;
    int button_y;
    int button_gap = 18;
    int button_w;
    lv_obj_t *page_body;

    reboot_status_label = NULL;
    reboot_confirm_btn = NULL;
    reboot_confirm_started = 0;

    if(card_h < 330) {
        card_h = 330;
    }

    create_header(scr, "Reboot");

    page_body = ui_page_body(scr, 144);
    lv_obj_set_scrollbar_mode(page_body, LV_SCROLLBAR_MODE_OFF);
    lv_obj_t *body = panel(page_body, ui_page_panel_x(), 18, body_w, card_h);
    lv_obj_set_style_bg_color(body, lv_color_hex(0x111820), 0);
    lv_obj_set_scrollbar_mode(body, LV_SCROLLBAR_MODE_OFF);

    lv_obj_t *icon_box = lv_obj_create(body);
    lv_obj_set_size(icon_box, icon_size, icon_size);
    lv_obj_set_style_radius(icon_box, 8, 0);
    lv_obj_set_style_bg_color(icon_box, lv_color_hex(0x2A171C), 0);
    lv_obj_set_style_bg_opa(icon_box, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(icon_box, 1, 0);
    lv_obj_set_style_border_color(icon_box, lv_color_hex(0x7F1D1D), 0);
    lv_obj_clear_flag(icon_box, LV_OBJ_FLAG_SCROLLABLE);

    if(landscape) {
        lv_obj_align(icon_box, LV_ALIGN_TOP_LEFT, 24, 24);
        content_x = 24 + icon_size + 28;
        content_y = 24;
        content_w = body_w - content_x - 24;
    } else {
        lv_obj_align(icon_box, LV_ALIGN_TOP_MID, 0, 24);
        content_x = 20;
        content_y = 144;
        content_w = body_w - 40;
    }

    lv_obj_t *icon = label(icon_box, LV_SYMBOL_POWER, &lv_font_montserrat_32,
                           0xEF4D5A);
    lv_obj_center(icon);

    lv_obj_t *title = label(body, "Reboot device", &lv_font_montserrat_28,
                            0xF2F5F8);
    lv_obj_set_pos(title, content_x, content_y);
    lv_obj_set_width(title, content_w);
    lv_label_set_long_mode(title, LV_LABEL_LONG_DOT);

    lv_obj_t *detail = label(body, "Restart the K230 now?",
                             &lv_font_montserrat_20, 0xCBD5E1);
    lv_obj_set_pos(detail, content_x, content_y + 54);
    lv_obj_set_width(detail, content_w);
    lv_label_set_long_mode(detail, LV_LABEL_LONG_WRAP);

    lv_obj_t *hint = label(body,
                           "The launcher will close and Linux will reboot.",
                           &lv_font_montserrat_16, 0x9AA4AF);
    lv_obj_set_pos(hint, content_x, content_y + 98);
    lv_obj_set_width(hint, content_w);
    lv_label_set_long_mode(hint, LV_LABEL_LONG_WRAP);

    reboot_status_label = label(body, "", &lv_font_montserrat_18,
                                0x25C281);
    lv_obj_set_pos(reboot_status_label, content_x, content_y + 160);
    lv_obj_set_width(reboot_status_label, content_w);
    lv_label_set_long_mode(reboot_status_label, LV_LABEL_LONG_DOT);

    button_y = landscape ? content_y + 214 : content_y + 252;
    if(button_y > card_h - 88) {
        button_y = card_h - 88;
    }
    button_w = landscape ? 180 : 204;
    if(button_w * 2 + button_gap > body_w - 48) {
        button_w = (body_w - 48 - button_gap) / 2;
    }
    {
        int buttons_total = button_w * 2 + button_gap;
        int button_x = (body_w - buttons_total) / 2;

        if(button_x < 24) {
            button_x = 24;
        }

        lv_obj_t *cancel = command_button(body, button_x, button_y,
                                          button_w, "Cancel", 0xCBD5E1);
        lv_obj_add_event_cb(cancel, reboot_cancel_event_cb, LV_EVENT_CLICKED,
                            NULL);
        reboot_confirm_btn = command_button(body,
                                            button_x + button_w + button_gap,
                                            button_y, button_w, "Reboot",
                                            0xEF4D5A);
    }
    lv_obj_add_event_cb(reboot_confirm_btn, reboot_confirm_event_cb,
                        LV_EVENT_CLICKED, NULL);
}

static void screenshot_log(const char *fmt, ...)
{
    FILE *fp;
    va_list ap;

    fp = fopen(SCREENSHOT_LOG, "a");
    if(!fp) {
        return;
    }

    va_start(ap, fmt);
    vfprintf(fp, fmt, ap);
    va_end(ap);
    fputc('\n', fp);
    fclose(fp);
}

static void screenshot_toast_delete_cb(lv_timer_t *timer)
{
    (void)timer;

    if(screenshot_toast_obj && lv_obj_is_valid(screenshot_toast_obj)) {
        lv_obj_delete_async(screenshot_toast_obj);
    }
    screenshot_toast_obj = NULL;
}

static void screenshot_show_toast(const char *title, const char *detail,
                                  uint32_t color)
{
    lv_obj_t *box;
    lv_obj_t *title_label;
    lv_obj_t *detail_label;
    lv_timer_t *timer;
    int w = display_logical_width();
    int h = display_logical_height();
    int box_w = display_orientation_is_landscape() ? 460 : 496;
    int box_h = 122;
    int x;
    int y;

    if(box_w > w - 48) {
        box_w = w - 48;
    }
    x = (w - box_w) / 2;
    y = h - box_h - (display_orientation_is_landscape() ? 28 : 64);
    if(y < 72) {
        y = 72;
    }

    if(screenshot_toast_obj && lv_obj_is_valid(screenshot_toast_obj)) {
        lv_obj_delete(screenshot_toast_obj);
    }

    box = lv_obj_create(lv_layer_top());
    screenshot_toast_obj = box;
    lv_obj_set_pos(box, x, y);
    lv_obj_set_size(box, box_w, box_h);
    lv_obj_set_style_bg_color(box, lv_color_hex(0x101820), 0);
    lv_obj_set_style_bg_opa(box, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(box, 8, 0);
    lv_obj_set_style_border_width(box, 1, 0);
    lv_obj_set_style_border_color(box, lv_color_hex(color), 0);
    lv_obj_set_style_shadow_width(box, 18, 0);
    lv_obj_set_style_shadow_color(box, lv_color_hex(0x000000), 0);
    lv_obj_set_style_shadow_opa(box, LV_OPA_40, 0);
    lv_obj_set_style_pad_all(box, 16, 0);
    lv_obj_clear_flag(box, LV_OBJ_FLAG_SCROLLABLE);

    title_label = label(box, title, &lv_font_montserrat_20, color);
    lv_obj_set_width(title_label, box_w - 32);
    lv_label_set_long_mode(title_label, LV_LABEL_LONG_DOT);
    lv_obj_align(title_label, LV_ALIGN_TOP_LEFT, 0, 0);

    detail_label = label(box, detail, &lv_font_montserrat_16, 0xCBD5E1);
    lv_obj_set_width(detail_label, box_w - 32);
    lv_label_set_long_mode(detail_label, LV_LABEL_LONG_DOT);
    lv_obj_align(detail_label, LV_ALIGN_TOP_LEFT, 0, 42);

    lv_obj_move_foreground(box);
    start_opa_anim(box, LV_OPA_TRANSP, LV_OPA_COVER, 0, 120);

    timer = lv_timer_create(screenshot_toast_delete_cb, 2200, NULL);
    if(timer) {
        lv_timer_set_repeat_count(timer, 1);
    }
}

static int screenshot_make_path(char *path, size_t len)
{
    time_t now;
    struct tm tm_now;
    char stamp[32];
    char candidate[256];

    if(!path || len == 0) {
        return -1;
    }

    if(mkdir(SCREENSHOT_DIR, 0755) != 0 && errno != EEXIST) {
        snprintf(path, len, "%s", SCREENSHOT_DIR);
        return -1;
    }

    now = time(NULL);
    localtime_r(&now, &tm_now);
    strftime(stamp, sizeof(stamp), "%Y%m%d_%H%M%S", &tm_now);
    snprintf(candidate, sizeof(candidate), SCREENSHOT_DIR "/screenshot_%s.png", stamp);
    if(access(candidate, F_OK) != 0) {
        snprintf(path, len, "%s", candidate);
        return 0;
    }

    for(int i = 1; i < 100; i++) {
        snprintf(candidate, sizeof(candidate), SCREENSHOT_DIR "/screenshot_%s_%02d.png",
                 stamp, i);
        if(access(candidate, F_OK) != 0) {
            snprintf(path, len, "%s", candidate);
            return 0;
        }
    }

    snprintf(path, len, SCREENSHOT_DIR "/screenshot_%s_last.png", stamp);
    return 0;
}

static int screenshot_buf_to_rgb24(const lv_draw_buf_t *buf, uint8_t *rgb,
                                   int w, int h, int *unsupported_cf)
{
    lv_color_format_t cf;
    int stride;

    if(!buf || !buf->data || !rgb || w <= 0 || h <= 0) {
        return -1;
    }

    cf = (lv_color_format_t)buf->header.cf;
    stride = buf->header.stride;
    if(stride <= 0) {
        int bpp = (int)LV_COLOR_FORMAT_GET_SIZE(cf);
        stride = bpp > 0 ? w * bpp : 0;
    }

    if(unsupported_cf) {
        *unsupported_cf = 0;
    }

    if(cf == LV_COLOR_FORMAT_RGB565 ||
       cf == LV_COLOR_FORMAT_RGB565_SWAPPED) {
        for(int y = 0; y < h; y++) {
            const uint8_t *src = buf->data + (size_t)y * (size_t)stride;
            uint8_t *dst = rgb + (size_t)y * (size_t)w * 3U;

            for(int x = 0; x < w; x++) {
                uint16_t px;

                if(cf == LV_COLOR_FORMAT_RGB565_SWAPPED) {
                    px = ((uint16_t)src[x * 2] << 8) |
                         (uint16_t)src[x * 2 + 1];
                } else {
                    px = (uint16_t)src[x * 2] |
                         ((uint16_t)src[x * 2 + 1] << 8);
                }

                dst[x * 3] = (uint8_t)((((px >> 11) & 0x1FU) * 255U) / 31U);
                dst[x * 3 + 1] = (uint8_t)((((px >> 5) & 0x3FU) * 255U) / 63U);
                dst[x * 3 + 2] = (uint8_t)(((px & 0x1FU) * 255U) / 31U);
            }
        }
        return 0;
    }

    if(cf == LV_COLOR_FORMAT_XRGB8888 ||
       cf == LV_COLOR_FORMAT_ARGB8888 ||
       cf == LV_COLOR_FORMAT_ARGB8888_PREMULTIPLIED) {
        for(int y = 0; y < h; y++) {
            const uint8_t *src = buf->data + (size_t)y * (size_t)stride;
            uint8_t *dst = rgb + (size_t)y * (size_t)w * 3U;

            for(int x = 0; x < w; x++) {
                const uint8_t *p = src + x * 4;

                dst[x * 3] = p[2];
                dst[x * 3 + 1] = p[1];
                dst[x * 3 + 2] = p[0];
            }
        }
        return 0;
    }

    if(cf == LV_COLOR_FORMAT_RGB888) {
        for(int y = 0; y < h; y++) {
            memcpy(rgb + (size_t)y * (size_t)w * 3U,
                   buf->data + (size_t)y * (size_t)stride,
                   (size_t)w * 3U);
        }
        return 0;
    }

    if(unsupported_cf) {
        *unsupported_cf = (int)cf;
    }
    return -2;
}

static int screenshot_save_current_frame(char *path, size_t path_len,
                                         char *error, size_t error_len)
{
    lv_draw_buf_t *buf;
    uint8_t *rgb;
    int w;
    int h;
    int unsupported_cf = 0;
    unsigned png_error;

    if(error && error_len > 0) {
        error[0] = '\0';
    }

    if(!main_display) {
        snprintf(error, error_len, "display not ready");
        return -1;
    }

    if(screenshot_make_path(path, path_len) != 0) {
        snprintf(error, error_len, "mkdir %s failed: %s",
                 SCREENSHOT_DIR, strerror(errno));
        return -1;
    }

    if(app_screen) {
        lv_obj_invalidate(app_screen);
    }
    lv_refr_now(main_display);

    buf = lv_display_get_buf_active(main_display);
    if(!buf || !buf->data) {
        snprintf(error, error_len, "active draw buffer unavailable");
        return -1;
    }

    w = buf->header.w ? (int)buf->header.w :
        (int)lv_display_get_horizontal_resolution(main_display);
    h = buf->header.h ? (int)buf->header.h :
        (int)lv_display_get_vertical_resolution(main_display);
    if(w <= 0 || h <= 0) {
        snprintf(error, error_len, "invalid frame size %dx%d", w, h);
        return -1;
    }

    rgb = malloc((size_t)w * (size_t)h * 3U);
    if(!rgb) {
        snprintf(error, error_len, "allocate %dx%d RGB failed", w, h);
        return -1;
    }

    if(screenshot_buf_to_rgb24(buf, rgb, w, h, &unsupported_cf) != 0) {
        snprintf(error, error_len, "unsupported color format %d",
                 unsupported_cf);
        free(rgb);
        return -1;
    }

    png_error = lodepng_encode24_file(path, rgb, (unsigned)w, (unsigned)h);
    free(rgb);
    if(png_error) {
        snprintf(error, error_len, "png encode failed %u: %s", png_error,
                 lodepng_error_text(png_error));
        unlink(path);
        return -1;
    }

    screenshot_log("saved path=%s size=%dx%d rotation=%d", path, w, h,
                   display_rotation_degrees);
    return 0;
}

static void screenshot_async_cb(void *user_data)
{
    char path[192];
    char error[192];
    const char *shown_path;

    (void)user_data;

    if(screenshot_save_current_frame(path, sizeof(path), error,
                                     sizeof(error)) == 0) {
        shown_path = strncmp(path, "/root/", 6) == 0 ? path + 6 : path;
        screenshot_show_toast("Screenshot saved", shown_path, 0x25C281);
        ui_status_shade_note_screenshot(1, shown_path);
        touch_trace_log("SCREENSHOT_SAVED path=%s", path);
    } else {
        screenshot_show_toast("Screenshot failed", error[0] ? error : "Unknown",
                              0xEF4D5A);
        screenshot_log("failed error=%s", error[0] ? error : "Unknown");
        touch_trace_log("SCREENSHOT_FAILED error=%s",
                        error[0] ? error : "Unknown");
    }
}

void app_take_screenshot(void)
{
    app_note_user_activity();
    lv_async_call(screenshot_async_cb, NULL);
}

static void render_page(page_id_t page, lv_screen_load_anim_t anim_type,
                        uint32_t anim_ms)
{
    lv_obj_t *old_scr = lv_screen_active();
    lv_obj_t *scr;
    lv_obj_t *old_page_root = NULL;
    int root_transition = 0;
    int leaving_lora_radio;
    int entering_lora_radio;
    const char *previous_page_name;
    int32_t root_from_x = 0;
    int32_t root_from_y = 0;
    uint64_t start_us = monotonic_us();

    (void)anim_ms;

    if((page == PAGE_LORA || page == PAGE_ADSB ||
        page == PAGE_RF_EXPLORER || page == PAGE_LORA_FLRC ||
        page == PAGE_LORAWAN || page == PAGE_MESHTASTIC) &&
       ui_lora_hardware_available() != 1) {
        page = PAGE_HOME;
    }
    if(page == PAGE_ADSB && !ui_lora_lr2021_available()) {
        page = PAGE_HOME;
    }

    if(app_item_requires_keyboard_base(page) &&
       !ui_extension_keyboard_base_available()) {
        page = PAGE_HOME;
    }
    previous_page_name = page_name(current_page);
    leaving_lora_radio = page_uses_lora_radio(current_page);
    entering_lora_radio = page_uses_lora_radio(page);

    touch_trace_log("RENDER_BEGIN page=%s previous=%s", page_name(page),
                    previous_page_name);

    if(!app_screen) {
        app_screen = lv_obj_create(NULL);
        style_fullscreen_root(app_screen);
        lv_screen_load(app_screen);
        if(old_scr && old_scr != app_screen) {
            lv_obj_delete_async(old_scr);
        }

        page_root = create_page_root(0);
        create_status_bar(ensure_ui_stage());
    } else if(!page_root) {
        page_root = create_page_root(0);
        lv_obj_move_background(page_root);
    }

    root_transition = app_screen && page_root && page != current_page &&
                      page_transition_root_offset(&root_from_x, &root_from_y);
    if(root_transition) {
        old_page_root = page_root;
    }

    if(entering_lora_radio) {
        touch_trace_log("RADIO_OWNER_ENTER owner=%s previous=%s",
                        page_name(page), previous_page_name);
        ui_meshtastic_pause_for_radio_owner(page_name(page));
    }
    if(current_page == PAGE_NRF52840_DFU && page != PAGE_NRF52840_DFU) {
        ui_nrf52840_dfu_leave();
    }
    cleanup_page_state();
    if(root_transition) {
        page_root = create_page_root(root_from_x);
        lv_obj_set_y(page_root, root_from_y);
        lv_obj_move_foreground(page_root);
        if(status_bar_obj) {
            lv_obj_move_foreground(status_bar_obj);
        }
    }
    current_page = page;
    set_launcher_chrome(page);
    ui_status_shade_force_close();

    scr = page_root;

#if K230_R59_PERSISTENT_PANEL_UI
    render_r59_persistent_page(scr, page);
    touch_trace_log("PAGE_CONTENT_SWAP page=%s mode=persistent-panel-r59",
                    page_name(page));
#elif K230_R58_COMPACT_SWITCH_TEST
    render_compact_switch_page(scr, page);
    touch_trace_log("PAGE_CONTENT_SWAP page=%s mode=compact-label-only-r58",
                    page_name(page));
#else
    lv_obj_clean(scr);
    /* HA owns its panel background; other pages retain the stage wallpaper. */
    lv_obj_set_style_bg_opa(scr, page == PAGE_HOME_ASSISTANT ? LV_OPA_COVER : LV_OPA_TRANSP, 0);

    switch(page) {
    case PAGE_HOME:
        create_home(scr);
        break;
    case PAGE_CAMERA:
        create_camera_page(scr);
        break;
    case PAGE_QR_SCANNER:
        ui_qr_scanner_create(scr);
        break;
    case PAGE_NETWORK:
        ui_wifi_create(scr);
        break;
    case PAGE_WIFI:
        ui_wifi_create(scr);
        break;
    case PAGE_WIFI_IPERF:
        ui_wifi_iperf_create(scr);
        break;
    case PAGE_ETHERNET:
        ui_ethernet_create(scr);
        break;
    case PAGE_BLE:
        ui_ble_create(scr);
        break;
    case PAGE_NRF52840_DFU:
        ui_nrf52840_dfu_create(scr);
        break;
    case PAGE_NRF9151_MTP_UPGRADE:
        ui_nrf9151_mtp_upgrade_create(scr);
        break;
    case PAGE_ONLINE_MUSIC:
        ui_online_music_create(scr);
        break;
    case PAGE_AQUARIUM:
        ui_aquarium_create(scr);
        break;
    case PAGE_NETWORK_PROXY:
        ui_network_proxy_create(scr);
        break;
    case PAGE_FILE_MANAGER:
        ui_file_manager_create(scr);
        break;
    case PAGE_MUSIC:
        ui_music_create(scr);
        break;
    case PAGE_VIDEO:
        ui_video_player_create(scr);
        break;
    case PAGE_NET_RADIO:
        ui_net_radio_create(scr);
        break;
    case PAGE_RECORDER:
        ui_recorder_create(scr);
        break;
    case PAGE_MIC_FFT:
        ui_mic_spectrum_create(scr);
        break;
    case PAGE_LORA:
        ui_lora_create(scr);
        break;
    case PAGE_ADSB:
        ui_adsb_create(scr);
        break;
    case PAGE_RF_EXPLORER:
        ui_rf_explorer_create(scr);
        break;
    case PAGE_MESHTASTIC:
        ui_meshtastic_create(scr);
        break;
    case PAGE_LORA_FLRC:
        ui_lora_flrc_create(scr);
        break;
    case PAGE_HALOW:
        ui_halow_create(scr);
        break;
    case PAGE_LORAWAN:
        ui_lorawan_create(scr);
        break;
    case PAGE_NES:
        ui_nes_create(scr);
        break;
    case PAGE_GAMEBOY:
        ui_gameboy_create(scr);
        break;
    case PAGE_WEATHER:
        ui_weather_create(scr);
        break;
    case PAGE_BACKUP:
        ui_backup_create(scr);
        break;
    case PAGE_SYSTEM:
        create_system_page(scr);
        break;
    case PAGE_STORAGE_EXPAND:
        create_storage_expand_page(scr);
        break;
    case PAGE_SETTINGS:
        ui_settings_create(scr);
        break;
    case PAGE_REBOOT:
        create_reboot_page(scr);
        break;
    case PAGE_DISPLAY:
        create_display_page(scr);
        break;
    case PAGE_DISPLAY_TEST:
        ui_display_test_create(scr);
        break;
    case PAGE_LANGUAGE:
        ui_language_create(scr);
        break;
    case PAGE_TIME:
        ui_time_settings_create(scr);
        break;
    case PAGE_AUDIO_SETTINGS:
        ui_audio_settings_create(scr);
        break;
    case PAGE_AUDIO_OUTPUT:
        ui_audio_output_create(scr);
        break;
    case PAGE_NOTIFICATION_SETTINGS:
        ui_notification_settings_create(scr);
        break;
    case PAGE_HAPTIC:
        ui_haptic_settings_create(scr);
        break;
    case PAGE_APP_STARTUP:
        ui_startup_settings_create(scr);
        break;
    case PAGE_I2S_TEST:
        ui_i2s_test_create(scr);
        break;
    case PAGE_I2C_SCAN:
        ui_i2c_scan_create(scr);
        break;
    case PAGE_HDMI_TEST:
        ui_hdmi_test_create(scr);
        break;
    case PAGE_FAN:
        ui_fan_create(scr);
        break;
    case PAGE_SENSORS:
        ui_sensors_create(scr);
        break;
    case PAGE_BQ25896:
        ui_bq25896_create(scr);
        break;
    case PAGE_BATTERY:
        ui_battery_monitor_create(scr);
        break;
    case PAGE_KEYBOARD_SETTINGS:
        ui_keyboard_settings_create(scr);
        break;
    case PAGE_KEYBOARD_HOTKEYS:
        ui_keyboard_hotkeys_create(scr);
        break;
    case PAGE_KEYBOARD_HOTKEY_ACTION:
        ui_keyboard_hotkey_action_create(scr);
        break;
    case PAGE_KEYBOARD_TEST:
        ui_keyboard_test_create(scr);
        break;
    case PAGE_BUTTON_TEST:
        ui_button_test_create(scr);
        break;
    case PAGE_INT0_TEST:
        ui_int0_test_create(scr);
        break;
    case PAGE_XL9555_TEST:
        ui_xl9555_led_create(scr);
        break;
    case PAGE_CELLULAR:
        ui_cellular_create(scr);
        break;
    case PAGE_USB_MODEM:
        ui_usb_modem_create(scr);
        break;
    case PAGE_ABOUT:
        create_about_page(scr);
        break;
    case PAGE_AI:
        ui_ai_demo_create(scr);
        break;
    case PAGE_AI_RPS:
        ui_ai_rps_create(scr);
        break;
    case PAGE_XIAOZHI:
        ui_xiaozhi_create(scr);
        break;
    case PAGE_HOME_ASSISTANT:
        ui_home_assistant_create(scr);
        break;
    case PAGE_PICOCLAW:
        ui_picoclaw_create(scr);
        break;
    case PAGE_RTSP:
        ui_rtsp_create(scr);
        break;
    case PAGE_FILES:
        ui_usb_storage_create(scr);
        break;
    case PAGE_TERMINAL:
        ui_terminal_create(scr);
        break;
    case PAGE_GALLERY:
        create_gallery_page(scr);
        break;
    case PAGE_SCREENSHOT:
        create_placeholder_page(scr, "Screenshot", "Tap the home icon or press FN+LILYGO", 0x22C55E);
        break;
    case PAGE_TOUCH_TEST:
        create_touch_test_page(scr);
        break;
    case PAGE_MOTION:
        create_motion_page(scr);
        break;
    case PAGE_LOGS:
        create_placeholder_page(scr, "Logs", "Status slot", 0x60A5FA);
        break;
    }

    update_time_labels(NULL);

    /* Home icon boxes are created after the startup theme hook runs.  On a
     * cold portrait start that left the first frame with default image scale
     * and without the skin outline until a later theme change rebuilt them.
     * Re-apply the resolved theme after the page content exists so the first
     * frame uses the same icon geometry and border resources as a skin switch.
     */
    if(page == PAGE_HOME) {
        ui_icons_apply_theme();
        lv_obj_update_layout(scr);
        lv_obj_invalidate(scr);
        lv_obj_invalidate(lv_layer_top());
        touch_trace_log("HOME_ICON_THEME_NORMALIZE theme=%d rotation=%d "
                        "logical=%dx%d",
                        ui_theme_current(), display_rotation_degrees,
                        display_logical_width(), display_logical_height());
    }

    touch_trace_log("PAGE_CONTENT_SWAP page=%s mode=static-shell-no-slide-r57",
                    page_name(page));
    if(root_transition) {
        start_page_move_anim(scr, old_page_root, root_from_x, root_from_y,
                             PAGE_TRANSITION_ANIM_MS);
    } else {
        animate_page_enter(scr, anim_type);
    }
#endif

    touch_trace_log("RENDER_END page=%s duration=%.3fms", page_name(page),
                    (double)(monotonic_us() - start_us) / 1000.0);
    if(leaving_lora_radio && !entering_lora_radio) {
        if(page == PAGE_MESHTASTIC) {
            touch_trace_log("RADIO_OWNER_EXIT owner=%s resume=foreground",
                            previous_page_name);
            ui_meshtastic_release_radio_owner_foreground();
        } else {
            touch_trace_log("RADIO_OWNER_EXIT owner=%s resume=background",
                            previous_page_name);
            ui_meshtastic_resume_after_radio_owner();
        }
    }
    request_fast_refresh();
}

#if K230_PAGE_SMOKE_TEST
static size_t page_smoke_test_index;
static int page_smoke_test_return_home;
static unsigned int page_smoke_test_cycle = 1;
static unsigned int page_smoke_test_cycles = 1;
static uint32_t page_smoke_test_interval_ms = 700;

static void cellular_flow_test_timer_cb(lv_timer_t *timer)
{
    int result = ui_cellular_flow_test_poll();

    if(result == 0) {
        return;
    }
    touch_trace_log("CELLULAR_FLOW_TEST_%s",
                    result > 0 ? "PASS" : "FAIL");
    lv_timer_delete(timer);
    render_page(PAGE_HOME, LV_SCREEN_LOAD_ANIM_NONE, 0);
    app_exit_code = result > 0 ? 0 : 1;
    running = 0;
}

static void page_smoke_test_timer_cb(lv_timer_t *timer)
{
    while(page_smoke_test_index <
          sizeof(app_items) / sizeof(app_items[0]) &&
          !app_item_visible(&app_items[page_smoke_test_index])) {
        touch_trace_log("PAGE_SMOKE_SKIP app=%s page=%s reason=hidden",
                        app_items[page_smoke_test_index].title,
                        page_name(app_items[page_smoke_test_index].page));
        page_smoke_test_index++;
    }

    if(page_smoke_test_index >=
       sizeof(app_items) / sizeof(app_items[0])) {
        touch_trace_log("PAGE_SMOKE_CYCLE_COMPLETE cycle=%u apps=%zu",
                        page_smoke_test_cycle,
                        sizeof(app_items) / sizeof(app_items[0]));
        render_page(PAGE_HOME, LV_SCREEN_LOAD_ANIM_NONE, 0);
        if(page_smoke_test_cycle < page_smoke_test_cycles) {
            page_smoke_test_cycle++;
            page_smoke_test_index = 0;
            page_smoke_test_return_home = 0;
            return;
        }
        touch_trace_log("PAGE_SMOKE_COMPLETE cycles=%u apps=%zu",
                        page_smoke_test_cycles,
                        sizeof(app_items) / sizeof(app_items[0]));
        lv_timer_delete(timer);
        running = 0;
        return;
    }

    if(!page_smoke_test_return_home) {
        const app_item_t *item = &app_items[page_smoke_test_index];

        touch_trace_log("PAGE_SMOKE_ENTER cycle=%u index=%zu app=%s page=%s",
                        page_smoke_test_cycle, page_smoke_test_index, item->title,
                        page_name(item->page));
        render_page(item->page, LV_SCREEN_LOAD_ANIM_NONE, 0);
        page_smoke_test_return_home = 1;
    } else {
        const app_item_t *item = &app_items[page_smoke_test_index];

        touch_trace_log("PAGE_SMOKE_LEAVE cycle=%u index=%zu app=%s page=%s",
                        page_smoke_test_cycle, page_smoke_test_index, item->title,
                        page_name(item->page));
        render_page(PAGE_HOME, LV_SCREEN_LOAD_ANIM_NONE, 0);
        page_smoke_test_return_home = 0;
        page_smoke_test_index++;
    }
}
#endif

#if K230_PAGE_SMOKE_TEST
/* Fullswitch-only native capture: exercise real-time animation with the same
 * RGB buffer/PNG encoder as the Launcher screenshot action, without a toast. */
/* Test executable only: navigation uses the same real pages and lifecycle.
 * Screenshots are requested with the existing Screenshot/SIGUSR1 action. */
static void layout_v4_test_navigation(lv_timer_t *timer)
{
    ui_online_music_test_tick();
    ui_hardware_test_tick();
    ui_input_test_tick();
    ui_backup_test_tick();
    (void)timer;
    FILE *fp = fopen("/tmp/k230_layout_v4_command", "r");
    if(!fp) return;
    int index = -1, theme = -1, rotation = -1, action = 0, language = -1;
    int n = fscanf(fp, "%d %d %d %d %d", &index, &theme, &rotation, &action, &language); fclose(fp);
    unlink("/tmp/k230_layout_v4_command");
    static const page_id_t pages[] = {PAGE_WIFI, PAGE_RTSP, PAGE_ABOUT, PAGE_DISPLAY,
        PAGE_BATTERY, PAGE_SYSTEM, PAGE_BLE, PAGE_ETHERNET, PAGE_SENSORS,
        PAGE_WEATHER, PAGE_NOTIFICATION_SETTINGS, PAGE_AUDIO_SETTINGS,
        PAGE_HOME, PAGE_SETTINGS, PAGE_HOME_ASSISTANT, PAGE_ONLINE_MUSIC, PAGE_MUSIC, PAGE_BACKUP};
    if(n < 2 || index < 0 || index >= (int)(sizeof(pages)/sizeof(pages[0]))) return;
    if(n >= 5 && language >= 0 && language < 3) {
        static const char *languages[] = {"zh", "en", "ja"};
        ui_i18n_set_language(languages[language]);
    }
    if(theme >= 0 && theme < UI_THEME_COUNT) ui_theme_apply(theme);
    if(n >= 3 && (rotation == 0 || rotation == 90 || rotation == 180 || rotation == 270) && rotation != display_rotation_degrees) app_set_display_rotation_degrees(rotation);
    if(action == 0 || !app_current_page_is(pages[index])) app_nav_to_settings_page(pages[index]);
    if(index == 0 && action) ui_wifi_test_action(action);
    if(index == 12 && home_apps_scroll) {
        if(action == 1) lv_obj_scroll_to_y(home_apps_scroll, 0, LV_ANIM_OFF);
        if(action == 2) lv_obj_scroll_by(home_apps_scroll, 0, -display_logical_height() / 2, LV_ANIM_OFF);
        if(action == 3) {
            lv_area_t grid;
            int visible = 0, partial = 0;
            lv_obj_update_layout(home_apps_scroll);
            lv_obj_get_coords(home_apps_scroll, &grid);
            for(uint32_t i = 0; i < lv_obj_get_child_count(home_apps_scroll); i++) {
                lv_area_t tile;
                lv_obj_get_coords(lv_obj_get_child(home_apps_scroll, i), &tile);
                if(tile.y1 >= grid.y1 && tile.y2 <= grid.y2) visible++;
                else if(tile.y1 <= grid.y2 && tile.y2 >= grid.y1) partial++;
            }
            touch_trace_log("PORTRAIT_HOME_CHECK visible=%d partial=%d rotation=%d theme=%d",
                            visible, partial, display_rotation_degrees, ui_theme_current());
        }
    }
    app_note_user_activity();
    touch_trace_log("LAYOUT_V4_NAV index=%d page=%s theme=%d rotation=%d", index, page_name(pages[index]), ui_theme_current(), display_rotation_degrees);
}

static uint32_t minecraft_capture_start;
static unsigned minecraft_capture_frame;
static void minecraft_ui_capture(lv_timer_t *timer)
{
    char path[256],error[160];
    uint32_t elapsed=lv_tick_get()-minecraft_capture_start;
    int rc=screenshot_save_current_frame(path,sizeof(path),error,sizeof(error));
    touch_trace_log("MINECRAFT_CAPTURE frame=%u elapsed=%u result=%d path=%s",
                    minecraft_capture_frame++,elapsed,rc,rc==0?path:error);
    if(elapsed>=18000) {lv_timer_delete(timer);touch_trace_log("MINECRAFT_CAPTURE_COMPLETE");}
}
static void ha_ui_smoke_capture(lv_timer_t *timer)
{
    (void)timer;
    app_take_screenshot();
}
#endif

int main(int argc, char **argv)
{
    if(argc == 2 && !strcmp(argv[1], "--online-music-stream")) return om_stream_worker();
    lv_display_t *disp;
    char *drm_path;
    const char *input_dev;
    uint64_t last_loop_start_us = 0;

    ui_main_thread = pthread_self();
    ui_main_thread_valid = 1;

    app_start_us = monotonic_us();
    unlink(TOUCH_TRACE_PATH);
    unlink(EDGE_BACK_LOG_PATH);
    signal(SIGINT, sig_handler);
    signal(SIGTERM, sig_handler);
    signal(SIGUSR1, screenshot_signal_handler);
    setenv("K230_LVGL_DRM_STAGING", "1", 0);
    touch_trace_verbose = getenv("K230_TOUCH_TRACE_VERBOSE") &&
                          strcmp(getenv("K230_TOUCH_TRACE_VERBOSE"), "0") != 0;
    touch_trace_log("APP_START trace_log=%s", TOUCH_TRACE_PATH);
    touch_trace_log("TRACE_VERBOSE %s", touch_trace_verbose ? "on" : "off");
    ui_hdmi_test_restore_one_shot_boot();
#if K230_R59_PERSISTENT_PANEL_UI
    touch_trace_log("PAGE_SWAP persistent-panel-r59");
#elif K230_R58_COMPACT_SWITCH_TEST
    touch_trace_log("PAGE_SWAP compact-label-only-r58");
#else
    touch_trace_log("PAGE_SWAP static-shell-no-slide-r57");
#endif

    lv_init();
#if LV_USE_FFMPEG
    lv_ffmpeg_init();
#endif
    ui_theme_init();
    ui_fonts_init();
    ui_i18n_init();
    ui_weather_init();
    om_init();
    ui_status_shade_init();
    ui_time_settings_apply_startup();
    ui_nrf52840_manager_startup();
    ui_hardware_startup();
    ui_haptic_init();
    ui_audio_apply_startup_defaults();
    storage_expand_finish_pending_startup();
    ui_hardware_reboot_diag_dump("app-start-after-hardware-startup");
    apply_display_brightness_pref();
    ui_power_manager_init(power_manager_refresh_cb, power_manager_trace_cb,
                          NULL);
    ui_hardware_set_screen_toggle_cb(hardware_screen_toggle_cb, NULL);
    ui_cellular_startup();
    ui_ethernet_apply_startup();
    init_styles();
    ui_theme_set_global_style_hook(app_apply_theme_styles);
    app_apply_theme_styles(ui_theme_current());
    load_runtime_display_orientation();
    page_transition_load_pref();
    edge_back_load_pref();
    edge_back_log("INIT enabled=%d log=%s", edge_back_enabled,
                  EDGE_BACK_LOG_PATH);

    disp = lv_linux_drm_create();
    if(!disp) {
        fprintf(stderr, "failed to create DRM display\n");
        return 1;
    }
#if LV_USE_SYSMON && LV_USE_PERF_MONITOR
    lv_sysmon_hide_performance(disp);
#endif
    lv_display_add_event_cb(disp, display_trace_event_cb, LV_EVENT_REFR_START, NULL);
    lv_display_add_event_cb(disp, display_trace_event_cb, LV_EVENT_RENDER_START, NULL);
    lv_display_add_event_cb(disp, display_trace_event_cb, LV_EVENT_RENDER_READY, NULL);
    lv_display_add_event_cb(disp, display_trace_event_cb, LV_EVENT_FLUSH_START, NULL);
    lv_display_add_event_cb(disp, display_trace_event_cb, LV_EVENT_FLUSH_FINISH, NULL);
    lv_display_add_event_cb(disp, display_trace_event_cb, LV_EVENT_FLUSH_WAIT_START, NULL);
    lv_display_add_event_cb(disp, display_trace_event_cb, LV_EVENT_FLUSH_WAIT_FINISH, NULL);
    ui_fonts_apply_theme(disp);
    apply_display_timing(disp);

    drm_path = lv_linux_drm_find_device_path();
    if(!drm_path) {
        fprintf(stderr, "no DRM device found\n");
        return 1;
    }

    lv_linux_drm_set_rotation(disp, display_drm_rotation_from_orientation());
    lv_linux_drm_set_file(disp, drm_path, -1);
    lv_free(drm_path);
    main_display = disp;
    apply_display_orientation(disp);
    show_rotation_startup_cover(disp);

    if(ui_meshtastic_is_running()) {
        ui_lora_confirm_hardware_available("running Meshtastic daemon");
        touch_trace_log("LORA_STARTUP_PROBE skipped=meshtastic-running");
    } else {
        touch_trace_log("LORA_STARTUP_PROBE begin=before-ui");
        (void)ui_lora_startup_probe();
        touch_trace_log("LORA_STARTUP_PROBE end=available=%d",
                        ui_lora_hardware_available());
    }

    input_dev = find_input_event();
    if(input_dev) {
        touch_trace_log("INPUT_DEVICE %s", input_dev);
        start_touch_trace(input_dev);
        ui_multitouch_start(input_dev);
        evdev_indev = lv_evdev_create(LV_INDEV_TYPE_POINTER, input_dev);
        if(evdev_indev) {
            evdev_original_read_cb = lv_indev_get_read_cb(evdev_indev);
            lv_indev_set_read_cb(evdev_indev, evdev_guarded_read_cb);
        }
        apply_touch_transform();
    } else {
        fprintf(stderr, "no input event device found; touch disabled\n");
        touch_trace_log("INPUT_DEVICE none");
    }
    ui_extension_keyboard_register_indev();
    start_power_key_monitor();

    render_page(getenv("K230_ONLINE_MUSIC_RESUME_UI") ? PAGE_ONLINE_MUSIC : PAGE_HOME, LV_SCREEN_LOAD_ANIM_NONE, 0);
    screen_lock_create();
    screen_lock_set_visible(ui_power_manager_locked());
    unsetenv("K230_ONLINE_MUSIC_RESUME_UI");
    lv_timer_create(update_time_labels, 1000, NULL);
    lv_timer_create(status_bar_update, 3000, NULL);
    lv_timer_create(status_battery_animation_tick, 500, NULL);
    ui_wifi_autoconnect_start();
#if K230_PAGE_SMOKE_TEST
    if(getenv("K230_LAYOUT_V4_TEST")) {
        lv_timer_create(layout_v4_test_navigation, 200, NULL);
    } else if(getenv("K230_MINECRAFT_UI_TEST")) {
        ui_theme_apply(UI_THEME_MINECRAFT);
        minecraft_capture_start=lv_tick_get();minecraft_capture_frame=0;
        lv_timer_create(minecraft_ui_capture,120,NULL);
    } else if(getenv("K230_HA_UI_TEST")) {
        app_nav_to_page(PAGE_HOME_ASSISTANT);
        if(strcmp(getenv("K230_HA_UI_TEST"), "server") == 0) ui_home_assistant_show_server();
        touch_trace_log("HA_UI_TEST page=%s", getenv("K230_HA_UI_TEST"));
        lv_timer_t *capture = lv_timer_create(ha_ui_smoke_capture, 2500, NULL);
        if(capture) lv_timer_set_repeat_count(capture, 1);
    } else if(getenv("K230_CELLULAR_FLOW_TEST") &&
       strcmp(getenv("K230_CELLULAR_FLOW_TEST"), "0") != 0) {
        touch_trace_log("CELLULAR_FLOW_TEST_START");
        render_page(PAGE_CELLULAR, LV_SCREEN_LOAD_ANIM_NONE, 0);
        ui_cellular_flow_test_start();
        lv_timer_create(cellular_flow_test_timer_cb, 250, NULL);
    } else if(getenv("K230_PAGE_SMOKE_TEST") &&
       strcmp(getenv("K230_PAGE_SMOKE_TEST"), "0") != 0) {
        const char *cycles_text = getenv("K230_PAGE_SMOKE_CYCLES");
        const char *interval_text = getenv("K230_PAGE_SMOKE_INTERVAL_MS");
        long value;

        if(cycles_text && cycles_text[0]) {
            value = strtol(cycles_text, NULL, 10);
            if(value >= 1 && value <= 100) {
                page_smoke_test_cycles = (unsigned int)value;
            }
        }
        if(interval_text && interval_text[0]) {
            value = strtol(interval_text, NULL, 10);
            if(value >= 50 && value <= 5000) {
                page_smoke_test_interval_ms = (uint32_t)value;
            }
        }
        touch_trace_log("PAGE_SMOKE_START cycles=%u apps=%zu interval_ms=%u",
                        page_smoke_test_cycles,
                        sizeof(app_items) / sizeof(app_items[0]),
                        page_smoke_test_interval_ms);
        lv_timer_create(page_smoke_test_timer_cb,
                        page_smoke_test_interval_ms, NULL);
    }
#endif

    while(running) {
        uint64_t loop_start_us = monotonic_us();
        uint64_t handler_us;
        uint32_t wait_ms;

        if(last_loop_start_us && loop_start_us - last_loop_start_us > 100000ULL) {
            touch_trace_log("HANDLER_GAP gap=%.3fms page=%s",
                            (double)(loop_start_us - last_loop_start_us) / 1000.0,
                            page_name(current_page));
        }

        if(screenshot_requested) {
            screenshot_requested = 0;
            app_take_screenshot();
        }
        edge_back_update_raw_hint();
        edge_back_consume_raw_pending();
        ui_status_shade_poll();
        low_battery_shutdown_visual_poll();
        power_key_shutdown_visual_poll();
        display_idle_poll();
        if(fast_refresh_pending) {
            int update_status = 0;

            fast_refresh_pending = 0;
            pthread_mutex_lock(&status_state_lock);
            if(status_bar_update_pending) {
                status_bar_update_pending = 0;
                update_status = 1;
            }
            pthread_mutex_unlock(&status_state_lock);
            if(update_status) {
                status_bar_update(NULL);
            }
            request_fast_refresh();
        }
        ui_weather_poll();
        wait_ms = lv_timer_handler();
        {
            int lora_probe_state = ui_lora_hardware_available();

            if(lora_probe_state >= 0 &&
               lora_probe_state != lora_home_probe_state) {
                lora_home_probe_state = lora_probe_state;
                if(current_page == PAGE_HOME || current_page == PAGE_APP_STARTUP) {
                    render_page(current_page, LV_SCREEN_LOAD_ANIM_NONE, 0);
                }
                if(lora_probe_state == 1) {
                    ui_meshtastic_startup();
                }
            }
        }
        handler_us = monotonic_us() - loop_start_us;
        if(handler_us > TOUCH_TRACE_SLOW_US) {
            touch_trace_log("HANDLER_SLOW duration=%.3fms page=%s",
                            (double)handler_us / 1000.0, page_name(current_page));
        }
        last_loop_start_us = loop_start_us;

        if(wait_ms == LV_NO_TIMER_READY || wait_ms > 5) {
            wait_ms = 5;
        } else if(wait_ms == 0) {
            wait_ms = 1;
        }
        usleep(wait_ms * 1000U);
    }

    stop_power_key_monitor();
    ui_status_shade_shutdown();
    ui_hardware_set_screen_toggle_cb(NULL, NULL);
    ui_power_manager_shutdown();
    touch_trace_running = 0;
    ui_multitouch_stop();
    ui_hardware_reboot_diag_dump("app-stop-before-hardware-shutdown");
    ui_haptic_shutdown();
    ui_hardware_shutdown();
    ui_nrf52840_manager_shutdown();
    ui_hardware_reboot_diag_dump("app-stop-after-hardware-shutdown");
    touch_trace_log("APP_STOP");
    return app_exit_code;
}
