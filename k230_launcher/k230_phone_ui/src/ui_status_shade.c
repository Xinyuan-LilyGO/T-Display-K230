/* Pull-down status shade: notification center (top-left pull), control
 * center (top-right pull), swipe up or tap outside to dismiss. Gesture
 * detection runs on the touch trace thread and only the top strip starts a
 * pull; claimed drags suppress LVGL touch so drags/cancels never click
 * through to the page below. All hardware state reads and actions go
 * through the existing managers and a small worker thread, never blocking
 * the LVGL thread. */
#include "ui_status_shade.h"

#include "ui_audio.h"
#include "ui_iphone_glass.h"
#include "ui_ble.h"
#include "ui_common.h"
#include "ui_haptic.h"
#include "ui_hardware.h"
#include "ui_i18n.h"
#include "ui_nrf9151_manager.h"
#include "ui_prefs.h"
#include "ui_status_model.h"
#include "ui_theme.h"
#include "ui_shade_skins.h"
#include "ui_skin_picker.h"
#include "ui_power_manager.h"
#include "ui_wifi.h"

#include <errno.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#define SHADE_PREF_KEY "ui.status_shade"
#define SHADE_TOP_GESTURE_H 54
#define SHADE_CLAIM_PX 26
#define SHADE_ABANDON_DX 30
#define SHADE_ABANDON_UP_PX 22
/* Sanity cap for movement between two touch samples (~38ms apart on this
 * panel): real drags stay far below this; out-of-range panel noise (single
 * samples jumping hundreds of pixels, e.g. y=2183 in a 2400x1060 raw range)
 * aborts the gesture instead of yanking the sheet open. */
#define SHADE_MAX_EVENT_DELTA_PX 120
/* A tracked-but-unclaimed press must claim quickly; stranded noise presses
 * must not hold gesture ownership (and starve edge-back) forever. */
#define SHADE_TRACK_TIMEOUT_US 500000ULL
#define SHADE_SUPPRESS_CLAIM_US 400000ULL
#define SHADE_SUPPRESS_RELEASE_US 250000ULL
#define SHADE_OPEN_ANIM_MS 220
#define SHADE_CLOSE_ANIM_MS 180
#define SHADE_REFRESH_MS 1000
#define SHADE_TOAST_MS 2600
#define SHADE_CLOSE_DRAG_MIN_PX 60

typedef enum {
    SHADE_KIND_NONE = 0,
    SHADE_KIND_NOTIFICATIONS = 1,
    SHADE_KIND_CONTROLS = 2,
} shade_kind_t;

typedef enum {
    SHADE_TOGGLE_WIFI = 0,
    SHADE_TOGGLE_BLE,
    SHADE_TOGGLE_LTE,
    SHADE_TOGGLE_GNSS,
    SHADE_TOGGLE_ROTATE,
    SHADE_TOGGLE_MUTE,
    SHADE_TOGGLE_COUNT,
} shade_toggle_t;

typedef enum {
    SHADE_OP_NONE = 0,
    SHADE_OP_WIFI,
    SHADE_OP_BLE,
    SHADE_OP_LTE,
    SHADE_OP_GNSS,
    SHADE_OP_VOLUME,
} shade_op_t;

typedef struct {
    int tracking;
    int claimed;
    int kind;
    int32_t start_x;
    int32_t start_y;
    int32_t last_x;
    int32_t last_y;
    int release_pending;
    uint64_t tracking_start_us;
    uint64_t suppress_until_us;
} shade_gesture_t;

typedef struct {
    int op;
    int value;
    int rc;
    char error[96];
} shade_result_t;

static pthread_mutex_t gesture_lock = PTHREAD_MUTEX_INITIALIZER;
static shade_gesture_t gesture;
static int shade_enabled = 1;
static int shade_open_kind;
static int shade_sheet_kind;
static int shade_animating;
static lv_obj_t *shade_sheet;
static lv_obj_t *shade_scrim;
static lv_timer_t *shade_refresh_timer;
static lv_anim_t shade_slide_anim;
static int32_t shade_drag_press_y;
static int32_t shade_drag_press_sheet_y;
static int32_t shade_drag_last_y;
static int shade_drag_active;
static int shade_drag_moved;

/* worker thread */
#define SHADE_WORKER_QUEUE_MAX 4
static pthread_t shade_worker_thread;
static int shade_worker_running;
static pthread_mutex_t worker_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t worker_cond = PTHREAD_COND_INITIALIZER;
static int worker_op_queue[SHADE_WORKER_QUEUE_MAX];
static int worker_value_queue[SHADE_WORKER_QUEUE_MAX];
static int worker_queue_count;
static int worker_result_ready;
static shade_result_t worker_result;

/* control panel widgets */
static lv_obj_t *toggle_card[SHADE_TOGGLE_COUNT];
static lv_obj_t *toggle_status[SHADE_TOGGLE_COUNT];
static lv_obj_t *brightness_slider;
static lv_obj_t *brightness_value_label;
static lv_obj_t *volume_slider;
static lv_obj_t *volume_value_label;
static int shade_muted;
static int shade_mute_saved_volume;
static int toggle_busy[SHADE_TOGGLE_COUNT];

/* notification panel widgets */
static lv_obj_t *notif_list;
static lv_obj_t *notif_art;
static lv_obj_t *notif_count_label;
static lv_obj_t *notif_time_label;
static unsigned notif_displayed_generation;

/* skin picker */
static lv_obj_t *skin_overlay;
static int skin_overlay_open;
static int shade_theme_pending;
void ui_status_shade_theme_changed(void) { shade_theme_pending = 1; }

/* toast */
static lv_obj_t *shade_toast;
static lv_timer_t *shade_toast_timer;

static void shade_build_notifications(void);
static void shade_build_controls(void);
static void shade_refresh_notifications(void);
static void shade_refresh_controls(void);
static void shade_refresh_content(void);
static void shade_apply_worker_result(const shade_result_t *result);
static void shade_refresh_timer_cb(lv_timer_t *timer);
static void shade_animate_close(void);
static void shade_animate_open(int32_t from_y);
static void shade_skin_picker_open(void);
static void shade_clear_event_cb(lv_event_t *event);

static int shade_sheet_height(void)
{
    int h = app_display_logical_height();

    return h > 0 ? h : 568;
}

static int shade_sheet_width(void)
{
    int w = app_display_logical_width();

    return w > 0 ? w : 1232;
}

static int shade_is_landscape(void)
{
    return app_display_logical_width() >= app_display_logical_height();
}

/* ---------------- prefs / lifecycle ---------------- */

void ui_status_shade_init(void)
{
    char value[24];

    if(ui_prefs_get(SHADE_PREF_KEY, value, sizeof(value), "1") == 0) {
        shade_enabled = strcmp(value, "0") != 0;
    }
}

int ui_status_shade_enabled(void)
{
    return shade_enabled;
}

void ui_status_shade_shutdown(void)
{
    ui_status_shade_force_close();
    pthread_mutex_lock(&worker_lock);
    shade_worker_running = 0;
    pthread_cond_signal(&worker_cond);
    pthread_mutex_unlock(&worker_lock);
}

/* ---------------- raw touch gesture (touch trace thread) ---------------- */

int ui_status_shade_gesture_active(void)
{
    int active;

    pthread_mutex_lock(&gesture_lock);
    active = gesture.tracking || gesture.claimed;
    pthread_mutex_unlock(&gesture_lock);
    return active;
}

int ui_status_shade_touch_blocked(void)
{
    uint64_t now = ui_monotonic_us();
    int blocked;

    pthread_mutex_lock(&gesture_lock);
    blocked = gesture.suppress_until_us != 0 && now < gesture.suppress_until_us;
    pthread_mutex_unlock(&gesture_lock);
    return blocked;
}

int ui_status_shade_is_open(void)
{
    return shade_open_kind != SHADE_KIND_NONE || shade_animating;
}

int ui_status_shade_raw_touch(int pressed, int32_t x, int32_t y)
{
    uint64_t now = ui_monotonic_us();
    int32_t dy;
    int32_t dx;
    int owned;

    pthread_mutex_lock(&gesture_lock);
    if(!shade_enabled) {
        if(!pressed) {
            gesture.tracking = 0;
            gesture.claimed = 0;
        }
        pthread_mutex_unlock(&gesture_lock);
        return 0;
    }

    if(pressed && !gesture.tracking && !gesture.claimed) {
        /* Only presses starting in the top strip can begin a pull. */
        if(shade_open_kind == SHADE_KIND_NONE && !shade_animating &&
           y >= 0 && y <= SHADE_TOP_GESTURE_H && x >= 0 &&
           x < shade_sheet_width()) {
            gesture.tracking = 1;
            gesture.kind = x < shade_sheet_width() / 2 ?
                           SHADE_KIND_NOTIFICATIONS : SHADE_KIND_CONTROLS;
            gesture.start_x = x;
            gesture.start_y = y;
            gesture.last_x = x;
            gesture.last_y = y;
            gesture.tracking_start_us = now;
        }
    } else if(pressed && gesture.tracking) {
        if(!gesture.claimed &&
           now - gesture.tracking_start_us > SHADE_TRACK_TIMEOUT_US) {
            /* Stranded press (panel noise or a lost sequence): give the
             * gesture back to the page and edge-back. */
            gesture.tracking = 0;
            pthread_mutex_unlock(&gesture_lock);
            return 0;
        }
        int32_t ev_dx = x - gesture.last_x;
        int32_t ev_dy = y - gesture.last_y;

        if(ev_dx < 0) {
            ev_dx = -ev_dx;
        }
        if(ev_dy < 0) {
            ev_dy = -ev_dy;
        }
        gesture.last_x = x;
        gesture.last_y = y;
        if(ev_dx > SHADE_MAX_EVENT_DELTA_PX ||
           ev_dy > SHADE_MAX_EVENT_DELTA_PX) {
            /* Noise sample: the panel reported a jump no finger can make.
             * Abort the pull; if it was already claimed, make the LVGL side
             * close the sheet instead of opening it. */
            if(gesture.claimed) {
                gesture.last_y = gesture.start_y;
                gesture.release_pending = 1;
                gesture.suppress_until_us =
                    now + SHADE_SUPPRESS_RELEASE_US;
            }
            gesture.tracking = 0;
            gesture.claimed = 0;
            pthread_mutex_unlock(&gesture_lock);
            return 0;
        }
        if(!gesture.claimed) {
            dy = y - gesture.start_y;
            dx = x - gesture.start_x;
            if(dx < 0) {
                dx = -dx;
            }
            if(dy >= SHADE_CLAIM_PX && dy >= dx) {
                gesture.claimed = 1;
                gesture.suppress_until_us = now + SHADE_SUPPRESS_CLAIM_US;
            } else if(dx > SHADE_ABANDON_DX && dx > dy) {
                /* Horizontal move wins: leave the sequence to the page
                 * or the edge-back gesture. */
                gesture.tracking = 0;
            } else if(dy < -SHADE_ABANDON_UP_PX) {
                gesture.tracking = 0;
            }
        } else {
            /* Keep the LVGL suppression active for the whole claimed drag
             * so the panel can never be pressed mid-drag by the sequence
             * that started on the page below. */
            gesture.suppress_until_us = now + SHADE_SUPPRESS_CLAIM_US;
        }
    } else if(!pressed && (gesture.tracking || gesture.claimed)) {
        if(gesture.claimed) {
            gesture.release_pending = 1;
            gesture.suppress_until_us = now + SHADE_SUPPRESS_RELEASE_US;
        }
        gesture.tracking = 0;
        gesture.claimed = 0;
    }

    owned = gesture.tracking || gesture.claimed;
    pthread_mutex_unlock(&gesture_lock);
    return owned;
}

/* ---------------- worker thread (hardware actions) ---------------- */

static void shade_enqueue_op(int op, int value)
{
    pthread_mutex_lock(&worker_lock);
    if(op == SHADE_OP_VOLUME) {
        /* Coalesce slider drags into the newest queued volume write so the
         * queue cannot fill up with stale intermediate values. */
        int i;

        for(i = worker_queue_count - 1; i >= 0; --i) {
            if(worker_op_queue[i] == SHADE_OP_VOLUME) {
                worker_value_queue[i] = value;
                pthread_mutex_unlock(&worker_lock);
                return;
            }
        }
    }
    if(worker_queue_count >= SHADE_WORKER_QUEUE_MAX) {
        pthread_mutex_unlock(&worker_lock);
        return;
    }
    worker_op_queue[worker_queue_count] = op;
    worker_value_queue[worker_queue_count] = value;
    worker_queue_count++;
    pthread_cond_signal(&worker_cond);
    pthread_mutex_unlock(&worker_lock);
}

static void shade_finish_op(int op, int value, int rc, const char *error)
{
    pthread_mutex_lock(&worker_lock);
    worker_result.op = op;
    worker_result.value = value;
    worker_result.rc = rc;
    snprintf(worker_result.error, sizeof(worker_result.error), "%s",
             error && error[0] ? error : (rc == 0 ? "" : "Failed"));
    worker_result_ready = 1;
    pthread_mutex_unlock(&worker_lock);
}

static void *shade_worker_main(void *arg)
{
    (void)arg;

    pthread_mutex_lock(&worker_lock);
    while(shade_worker_running) {
        int op;
        int value;

        if(worker_queue_count == 0) {
            pthread_cond_wait(&worker_cond, &worker_lock);
            continue;
        }
        op = worker_op_queue[0];
        value = worker_value_queue[0];
        memmove(worker_op_queue, worker_op_queue + 1,
                (worker_queue_count - 1) * sizeof(worker_op_queue[0]));
        memmove(worker_value_queue, worker_value_queue + 1,
                (worker_queue_count - 1) * sizeof(worker_value_queue[0]));
        worker_queue_count--;
        pthread_mutex_unlock(&worker_lock);
        switch(op) {
        case SHADE_OP_WIFI: {
            int rc = ui_wifi_quick_set(value);

            shade_finish_op(op, value, rc,
                             rc == 0 ? "" : strerror(errno));
            break;
        }
        case SHADE_OP_BLE: {
            int rc = ui_ble_quick_set(value);

            shade_finish_op(op, value, rc,
                             rc == 0 ? "" : strerror(errno));
            break;
        }
        case SHADE_OP_LTE: {
            int rc = k230_nrf9151_set_lte_enabled(value);

            shade_finish_op(op, value, rc,
                             rc == 0 ? "" : strerror(errno));
            break;
        }
        case SHADE_OP_GNSS: {
            int rc = value ?
                     k230_nrf9151_start_gnss_monitor_for(
                         UI_STATUS_SHADE_GNSS_OWNER) :
                     k230_nrf9151_stop_gnss_monitor_for(
                         UI_STATUS_SHADE_GNSS_OWNER);

            shade_finish_op(op, value, rc,
                             rc == 0 ? "" : strerror(errno));
            break;
        }
        case SHADE_OP_VOLUME: {
            int rc = ui_audio_quick_set_volume(value);

            shade_finish_op(op, value, rc,
                             rc == 0 ? "" : strerror(errno));
            break;
        }
        default:
            shade_finish_op(op, value, -1, "Unknown action");
            break;
        }
        pthread_mutex_lock(&worker_lock);
    }
    pthread_mutex_unlock(&worker_lock);
    return NULL;
}

static void shade_worker_start(void)
{
    if(shade_worker_running) {
        return;
    }
    shade_worker_running = 1;
    if(pthread_create(&shade_worker_thread, NULL, shade_worker_main, NULL) != 0) {
        shade_worker_running = 0;
        return;
    }
    pthread_detach(shade_worker_thread);
}

/* ---------------- time / formatting helpers ---------------- */

static void shade_format_age(time_t ts, char *buf, size_t len)
{
    time_t now = time(NULL);
    long dt = (long)(now > ts ? now - ts : 0);

    if(dt < 60) {
        snprintf(buf, len, "%s", ui_tr("Now"));
    } else if(dt < 3600) {
        snprintf(buf, len, "%ld %s", dt / 60, ui_tr("min ago"));
    } else if(dt < 86400) {
        snprintf(buf, len, "%ld %s", dt / 3600, ui_tr("h ago"));
    } else {
        snprintf(buf, len, "%ld %s", dt / 86400, ui_tr("d ago"));
    }
}

static void shade_format_unread(unsigned count, char *buf, size_t len)
{
    if(ui_i18n_is_chinese()) {
        snprintf(buf, len, "%u 条新通知", count);
    } else if(ui_i18n_is_japanese()) {
        snprintf(buf, len, "%u 件の新着通知", count);
    } else {
        snprintf(buf, len, count == 1 ? "1 new notification" :
                 "%u new notifications", count);
    }
}

static void shade_format_date(char *buf, size_t len)
{
    time_t now = time(NULL);
    struct tm tm_now;
    static const char *week_en[] = {"Sun", "Mon", "Tue", "Wed", "Thu",
                                    "Fri", "Sat"};
    static const char *week_cn[] = {"日", "一", "二", "三", "四", "五", "六"};
    static const char *week_ja[] = {"日", "月", "火", "水", "木", "金", "土"};

    localtime_r(&now, &tm_now);
    if(ui_i18n_is_chinese()) {
        snprintf(buf, len, "%d月%d日  星期%s", tm_now.tm_mon + 1,
                 tm_now.tm_mday, week_cn[tm_now.tm_wday]);
    } else if(ui_i18n_is_japanese()) {
        snprintf(buf, len, "%d月%d日  %s曜日", tm_now.tm_mon + 1,
                 tm_now.tm_mday, week_ja[tm_now.tm_wday]);
    } else {
        snprintf(buf, len, "%s %d/%d", week_en[tm_now.tm_wday],
                 tm_now.tm_mon + 1, tm_now.tm_mday);
    }
}

static void shade_format_time(char *buf, size_t len)
{
    time_t now = time(NULL);
    struct tm tm_now;

    localtime_r(&now, &tm_now);
    snprintf(buf, len, "%02d:%02d", tm_now.tm_hour, tm_now.tm_min);
}

/* ---------------- toast ---------------- */

static void shade_toast_close(void)
{
    if(shade_toast_timer) {
        lv_timer_delete(shade_toast_timer);
        shade_toast_timer = NULL;
    }
    if(shade_toast && lv_obj_is_valid(shade_toast)) {
        lv_obj_delete(shade_toast);
    }
    shade_toast = NULL;
}

static void shade_toast_timer_cb(lv_timer_t *timer)
{
    (void)timer;
    shade_toast_close();
}

static void shade_show_toast(const char *text)
{
    lv_obj_t *parent;
    lv_obj_t *toast;

    shade_toast_close();
    parent = shade_sheet && lv_obj_is_valid(shade_sheet) ?
             shade_sheet : lv_layer_top();
    toast = lv_label_create(parent);
    shade_toast = toast;
    lv_label_set_text(toast, ui_tr(text));
    lv_obj_set_style_bg_color(toast, lv_color_hex(0x26323F), 0);
    lv_obj_set_style_bg_opa(toast, LV_OPA_COVER, 0);
    lv_obj_set_style_text_color(toast, lv_color_hex(0xF2F5F8), 0);
    lv_obj_set_style_radius(toast, 10, 0);
    lv_obj_set_style_pad_all(toast, 14, 0);
    lv_obj_align(toast, LV_ALIGN_BOTTOM_MID, 0, -24);
    lv_obj_move_foreground(toast);
    shade_toast_timer = lv_timer_create(shade_toast_timer_cb, SHADE_TOAST_MS,
                                        NULL);
}

/* ---------------- sheet open/close ---------------- */

static void shade_sheet_set_y(lv_obj_t *obj, int32_t y)
{
    int min_y = -shade_sheet_height();

    if(y > 0) {
        y = 0;
    }
    if(y < min_y) {
        y = min_y;
    }
    lv_obj_set_y(obj, y);
    if(shade_scrim && lv_obj_is_valid(shade_scrim)) {
        int32_t progress = (y - min_y) * 100 / (min_y ? -min_y : 1);

        lv_obj_set_style_bg_opa(shade_scrim, (lv_opa_t)(90 * progress / 100),
                                0);
    }
}

static void shade_slide_anim_exec(void *var, int32_t value)
{
    shade_sheet_set_y((lv_obj_t *)var, value);
}

static void shade_close_anim_ready(lv_anim_t *anim)
{
    (void)anim;
    ui_status_shade_force_close();
}

static void shade_animate_close(void)
{
    if(!shade_sheet || !lv_obj_is_valid(shade_sheet)) {
        shade_close_anim_ready(&shade_slide_anim);
        return;
    }
    shade_animating = 1;
    lv_anim_init(&shade_slide_anim);
    lv_anim_set_var(&shade_slide_anim, shade_sheet);
    lv_anim_set_values(&shade_slide_anim, lv_obj_get_y(shade_sheet),
                       -shade_sheet_height());
    lv_anim_set_time(&shade_slide_anim, SHADE_CLOSE_ANIM_MS);
    lv_anim_set_path_cb(&shade_slide_anim, lv_anim_path_ease_in);
    lv_anim_set_exec_cb(&shade_slide_anim, shade_slide_anim_exec);
    lv_anim_set_ready_cb(&shade_slide_anim, shade_close_anim_ready);
    lv_anim_set_user_data(&shade_slide_anim, shade_scrim);
    lv_anim_start(&shade_slide_anim);
}

static void shade_open_anim_ready(lv_anim_t *anim)
{
    (void)anim;
    shade_animating = 0;
    if(shade_sheet && lv_obj_is_valid(shade_sheet)) {
        lv_obj_set_y(shade_sheet, 0);
    }
}

static void shade_animate_open(int32_t from_y)
{
    shade_animating = 1;
    lv_anim_init(&shade_slide_anim);
    lv_anim_set_var(&shade_slide_anim, shade_sheet);
    lv_anim_set_values(&shade_slide_anim, from_y, 0);
    lv_anim_set_time(&shade_slide_anim, SHADE_OPEN_ANIM_MS);
    lv_anim_set_path_cb(&shade_slide_anim, lv_anim_path_ease_out);
    lv_anim_set_exec_cb(&shade_slide_anim, shade_slide_anim_exec);
    lv_anim_set_ready_cb(&shade_slide_anim, shade_open_anim_ready);
    lv_anim_start(&shade_slide_anim);
}

void ui_status_shade_force_close(void)
{
    if(shade_refresh_timer) {
        lv_timer_delete(shade_refresh_timer);
        shade_refresh_timer = NULL;
    }
    skin_overlay_open = 0;
    skin_overlay = NULL;
    shade_toast_close();
    if(shade_sheet && lv_obj_is_valid(shade_sheet)) {
        lv_anim_delete(shade_sheet, NULL);
    }
    shade_animating = 0;
    shade_open_kind = SHADE_KIND_NONE;
    shade_sheet_kind = SHADE_KIND_NONE;
    if(shade_scrim && lv_obj_is_valid(shade_scrim)) {
        lv_obj_delete(shade_scrim);
    }
    shade_scrim = NULL;
    if(shade_sheet && lv_obj_is_valid(shade_sheet)) {
        lv_obj_delete(shade_sheet);
    }
    shade_sheet = NULL;
    /* Both animated and forced close must forget every deleted widget:
     * LVGL can reuse their addresses for a different panel on the next pull. */
    memset(toggle_card, 0, sizeof(toggle_card));
    memset(toggle_status, 0, sizeof(toggle_status));
    notif_list = NULL;
    notif_art = NULL;
    notif_count_label = NULL;
    notif_time_label = NULL;
    brightness_slider = NULL;
    brightness_value_label = NULL;
    volume_slider = NULL;
    volume_value_label = NULL;
    shade_drag_active = 0;
    shade_drag_moved = 0;
    pthread_mutex_lock(&gesture_lock);
    gesture.tracking = 0;
    gesture.claimed = 0;
    gesture.release_pending = 0;
    pthread_mutex_unlock(&gesture_lock);
    app_set_status_bar_shade_overlay(0);
    ui_notification_mark_read();
}

int ui_status_shade_handle_back(void)
{
    if(skin_overlay_open) {
        if(skin_overlay && lv_obj_is_valid(skin_overlay)) {
            lv_obj_delete(skin_overlay);
        }
        skin_overlay = NULL;
        skin_overlay_open = 0;
        return 1;
    }
    if(shade_open_kind != SHADE_KIND_NONE || shade_animating ||
       shade_sheet) {
        shade_animate_close();
        return 1;
    }
    return 0;
}

/* ---------------- gesture -> panel driving (LVGL thread) ---------------- */

static void shade_consume_gesture(void)
{
    int claimed;
    int kind;
    int32_t start_y;
    int32_t last_y;
    int release_pending;

    pthread_mutex_lock(&gesture_lock);
    claimed = gesture.claimed;
    kind = gesture.kind;
    start_y = gesture.start_y;
    last_y = gesture.last_y;
    release_pending = gesture.release_pending;
    if(release_pending) {
        gesture.release_pending = 0;
    }
    pthread_mutex_unlock(&gesture_lock);

    if(shade_open_kind == SHADE_KIND_NONE && claimed && !shade_sheet) {
        if(kind == SHADE_KIND_NOTIFICATIONS) {
            shade_build_notifications();
        } else if(kind == SHADE_KIND_CONTROLS) {
            shade_build_controls();
        }
    }

    if(claimed && shade_sheet && lv_obj_is_valid(shade_sheet)) {
        int32_t offset = last_y - start_y;
        int32_t y = -shade_sheet_height() + offset;

        shade_animating = 0;
        shade_sheet_set_y(shade_sheet, y);
    }

    if(release_pending && shade_sheet && lv_obj_is_valid(shade_sheet)) {
        int32_t offset = last_y - start_y;
        int32_t threshold = shade_sheet_height() / 5;

        if(threshold < 80) {
            threshold = 80;
        }
        if(threshold > 200) {
            threshold = 200;
        }
        if(offset >= threshold) {
            shade_open_kind = kind;
            shade_refresh_content();
            shade_animate_open(lv_obj_get_y(shade_sheet));
        } else {
            shade_animate_close();
        }
    }
}

void ui_status_shade_poll(void)
{
    /* Screen-off and shutdown fade discard a draft on the LVGL thread. */
    if(skin_overlay_open && ui_power_manager_touch_blocked())
        ui_status_shade_force_close();
    /* Keep the active picker alive until Done has released its input target.
     * Theme colors update immediately; geometry is rebuilt after dismissal. */
    if(shade_theme_pending && !skin_overlay_open && !shade_animating) {
        shade_theme_pending=0;
        if(shade_sheet) {
            int kind=shade_sheet_kind;
            ui_status_shade_force_close();
            if(kind==SHADE_KIND_CONTROLS) shade_build_controls();
            else shade_build_notifications();
            shade_open_kind=kind;lv_obj_set_y(shade_sheet,0);
        }
    }

    shade_consume_gesture();

    /* worker results */
    pthread_mutex_lock(&worker_lock);
    if(worker_result_ready) {
        shade_result_t result = worker_result;

        worker_result_ready = 0;
        pthread_mutex_unlock(&worker_lock);
        shade_apply_worker_result(&result);
    } else {
        pthread_mutex_unlock(&worker_lock);
    }

    if(shade_open_kind != SHADE_KIND_NONE && !shade_animating &&
       shade_refresh_timer == NULL && shade_sheet &&
       lv_obj_is_valid(shade_sheet)) {
        shade_refresh_timer = lv_timer_create(shade_refresh_timer_cb,
                                               SHADE_REFRESH_MS, NULL);
    }
}

/* ---------------- shared sheet chrome ---------------- */

static lv_obj_t *shade_label(lv_obj_t *parent, const char *text,
                             const lv_font_t *font, uint32_t color)
{
    lv_obj_t *label=ui_label(parent, text, font, color);
    if(ui_shade_skin_active()) {
        int mc=ui_theme_current()==UI_THEME_MINECRAFT;
        int muted=color==0x8B98A8;
        ui_shade_skin_text(label, ui_shade_skin_featured()?ui_shade_skin_ink(muted):shade_sheet_kind==SHADE_KIND_CONTROLS && mc ?
                          (muted?0xC6CEB6:0xFFFBE5) : mc?0x233B2C:muted?0x385979:0x193A60);
    }
    return label;
}

static lv_obj_t *shade_clock_create(lv_obj_t *parent)
{
    char text[24];

    /* Populate before the first frame rather than waiting for the refresh
     * timer, which only starts after the opening animation completes. */
    shade_format_time(text, sizeof(text));
    notif_time_label = shade_label(parent, text, &lv_font_montserrat_36,
                                   0xF2F5F8);
    return notif_time_label;
}

static int shade_close_drag_px(void)
{
    int t = shade_sheet_height() / 6;

    return t < SHADE_CLOSE_DRAG_MIN_PX ? SHADE_CLOSE_DRAG_MIN_PX : t;
}

static void shade_sheet_drag_event_cb(lv_event_t *event)
{
    lv_event_code_t code = lv_event_get_code(event);
    lv_indev_t *indev = lv_indev_active();
    lv_point_t point;

    /* Only direct presses on the sheet background drive the panel drag;
     * presses on child controls (toggles, sliders, rows) bubble up with a
     * different target and keep their own interaction. */
    if(lv_event_get_target(event) != shade_sheet ||
       !shade_sheet || !lv_obj_is_valid(shade_sheet) || !indev) {
        return;
    }

    if(code == LV_EVENT_PRESSED) {
        if(shade_animating) {
            /* Stop any running open/close animation so the sheet follows
             * the finger instead of fighting the anim exec callback. */
            lv_anim_delete(shade_sheet, NULL);
            shade_animating = 0;
        }
        lv_indev_get_point(indev, &point);
        shade_drag_press_y = point.y;
        shade_drag_press_sheet_y = lv_obj_get_y(shade_sheet);
        shade_drag_last_y = point.y;
        shade_drag_active = 1;
        shade_drag_moved = 0;
    } else if(code == LV_EVENT_PRESSING && shade_drag_active) {
        int32_t dy;
        int32_t step;

        lv_indev_get_point(indev, &point);
        /* Ignore noise samples that jump further than a finger can move
         * between two touch reports. */
        step = point.y - shade_drag_last_y;
        if(step < -SHADE_MAX_EVENT_DELTA_PX ||
           step > SHADE_MAX_EVENT_DELTA_PX) {
            shade_drag_last_y = point.y;
            return;
        }
        shade_drag_last_y = point.y;
        dy = point.y - shade_drag_press_y;
        if(dy < -10 || dy > 10) {
            shade_drag_moved = 1;
        }
        shade_sheet_set_y(shade_sheet, shade_drag_press_sheet_y + dy);
    } else if(code == LV_EVENT_RELEASED || code == LV_EVENT_PRESS_LOST) {
        if(shade_drag_active) {
            shade_drag_active = 0;
            if(!shade_drag_moved) {
                /* Tap on the panel background: same as tapping the scrim,
                 * dismiss the panel. */
                shade_animate_close();
            } else if(lv_obj_get_y(shade_sheet) < -shade_close_drag_px()) {
                shade_animate_close();
            } else {
                shade_animate_open(lv_obj_get_y(shade_sheet));
            }
        }
    }
}

static void shade_scrim_event_cb(lv_event_t *event)
{
    if(lv_event_get_code(event) == LV_EVENT_CLICKED) {
        shade_animate_close();
    }
}

static void shade_make_scrim(void)
{
    lv_obj_t *scrim = lv_obj_create(lv_layer_top());

    lv_obj_set_pos(scrim, 0, 0);
    lv_obj_set_size(scrim, shade_sheet_width(), shade_sheet_height());
    ui_theme_set_bg_fixed(scrim, lv_color_hex(0x000000), 0);
    lv_obj_set_style_bg_opa(scrim, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(scrim, 0, 0);
    lv_obj_set_style_pad_all(scrim, 0, 0);
    lv_obj_clear_flag(scrim, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(scrim, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(scrim, shade_scrim_event_cb, LV_EVENT_CLICKED, NULL);
    lv_obj_move_background(scrim);
    shade_scrim = scrim;
}

static void shade_liquid_pane_draw(lv_event_t *event)
{
    if(ui_theme_current() != UI_THEME_LIQUID_GLASS) return;
    lv_obj_t *sheet=lv_event_get_target(event);lv_area_t a;
    lv_obj_get_coords(sheet,&a);a.x1+=15;a.x2-=15;a.y1+=62;a.y2-=16;
    lv_draw_rect_dsc_t d;lv_draw_rect_dsc_init(&d);
    d.radius=30;d.bg_color=lv_color_hex(0x0C2330);d.bg_opa=220;
    d.border_width=1;d.border_color=lv_color_hex(0x9BDDEC);d.border_opa=85;
    lv_draw_rect(lv_event_get_layer(event),&d,&a);
    a.x1+=4;a.y1+=4;a.x2-=4;a.y2-=4;
    d.bg_opa=0;d.border_width=2;d.border_opa=25;d.radius=27;
    lv_draw_rect(lv_event_get_layer(event),&d,&a);
}

static lv_obj_t *shade_sheet_begin(void)
{
    lv_obj_t *sheet = lv_obj_create(lv_layer_top());

    shade_sheet = sheet;
    lv_obj_set_pos(sheet, 0, -shade_sheet_height());
    lv_obj_set_size(sheet, shade_sheet_width(), shade_sheet_height());
    lv_obj_set_style_bg_color(sheet, lv_color_hex(0x0B0F14), 0);
    lv_obj_set_style_bg_opa(sheet, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(sheet, 0, 0);
    lv_obj_set_style_pad_all(sheet, 0, 0);
    lv_obj_clear_flag(sheet, LV_OBJ_FLAG_SCROLLABLE);
    /* Clickable so presses on empty panel areas land on the sheet and drive
     * the swipe-up-to-dismiss drag; child controls keep their own behavior
     * because hit-testing picks the deepest clickable object. */
    lv_obj_add_flag(sheet, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(sheet, shade_sheet_drag_event_cb, LV_EVENT_PRESSED,
                        NULL);
    lv_obj_add_event_cb(sheet, shade_sheet_drag_event_cb, LV_EVENT_PRESSING,
                        NULL);
    lv_obj_add_event_cb(sheet, shade_sheet_drag_event_cb, LV_EVENT_RELEASED,
                        NULL);
    lv_obj_add_event_cb(sheet, shade_sheet_drag_event_cb, LV_EVENT_PRESS_LOST,
                        NULL);

    if(ui_theme_current() == UI_THEME_LIQUID_GLASS) {
        ui_iphone_glass_wallpaper(sheet);
        lv_obj_add_event_cb(sheet, shade_liquid_pane_draw, LV_EVENT_DRAW_MAIN, NULL);
    }
    shade_make_scrim();
    /* Fixed screen chrome, above both sheet and scrim, from the first pull
     * frame through the last closing frame. No duplicate strip in the sheet. */
    app_set_status_bar_shade_overlay(1);
    return sheet;
}

/* ---------------- notification center ---------------- */

static page_id_t shade_notification_target(const char *source)
{
    if(strncmp(source, "Meshtastic", 10) == 0) {
        return PAGE_MESHTASTIC;
    }
    if(strncmp(source, "Screenshot", 10) == 0) {
        return PAGE_GALLERY;
    }
    if(strncmp(source, "Bluetooth", 9) == 0) {
        return PAGE_BLE;
    }
    return PAGE_HOME;
}

static void notif_row_event_cb(lv_event_t *event)
{
    page_id_t target;

    if(lv_event_get_code(event) != LV_EVENT_CLICKED) {
        return;
    }
    target = (page_id_t)(intptr_t)lv_event_get_user_data(event);
    ui_haptic_play_touch();
    ui_status_shade_force_close();
    if(target != PAGE_HOME) {
        app_nav_to_page(target);
    }
}

static const char *shade_notification_hint(const char *source)
{
    if(strncmp(source, "Meshtastic", 10) == 0) {
        return ui_tr("New message - tap to view");
    }
    if(strncmp(source, "Screenshot", 10) == 0) {
        return ui_tr("Tap to view screenshot");
    }
    if(strncmp(source, "Bluetooth", 9) == 0) {
        return ui_tr("Tap to view Bluetooth");
    }
    return "";
}

static lv_obj_t *notif_row(lv_obj_t *parent, const ui_notification_t *n,
                           int y, int w, int h)
{
    lv_obj_t *row = lv_obj_create(parent);
    lv_obj_t *dot;
    lv_obj_t *source;
    lv_obj_t *time_label;
    lv_obj_t *body;
    lv_obj_t *hint;
    page_id_t target = shade_notification_target(n->source);
    char age[48];

    lv_obj_set_pos(row, 0, y);
    lv_obj_set_size(row, w, h);
    lv_obj_set_style_bg_color(row, lv_color_hex(0x19222C), 0);
    lv_obj_set_style_bg_opa(row, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(row, 16, 0);
    lv_obj_set_style_border_width(row, 0, 0);
    lv_obj_set_style_pad_all(row, 0, 0);
    lv_obj_clear_flag(row, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(row, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(row, notif_row_event_cb, LV_EVENT_CLICKED,
                        (void *)(intptr_t)target);

    dot = lv_obj_create(row);
    lv_obj_set_size(dot, 10, 10);
    lv_obj_set_pos(dot, 18, 20);
    lv_obj_set_style_radius(dot, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(dot, lv_color_hex(0x25C281), 0);
    lv_obj_set_style_bg_opa(dot, n->unread ? LV_OPA_COVER : LV_OPA_30, 0);
    lv_obj_set_style_border_width(dot, 0, 0);
    lv_obj_set_style_pad_all(dot, 0, 0);
    lv_obj_clear_flag(dot, LV_OBJ_FLAG_SCROLLABLE);

    source = shade_label(row, n->source, &lv_font_montserrat_18, 0xF2F5F8);
    lv_obj_set_pos(source, 40, 8);

    shade_format_age(n->timestamp, age, sizeof(age));
    time_label = shade_label(row, age, &lv_font_montserrat_14, 0x8B98A8);
    lv_obj_align(time_label, LV_ALIGN_TOP_RIGHT, -18, 12);

    body = shade_label(row, n->text, &lv_font_montserrat_16, 0xC0CCD9);
    lv_label_set_long_mode(body, LV_LABEL_LONG_WRAP);
    lv_obj_set_width(body, w - 56);
    lv_obj_set_pos(body, 40, 42);
    lv_obj_set_style_max_height(body, h - 84, 0);

    hint = shade_label(row, shade_notification_hint(n->source),
                       &lv_font_montserrat_14, 0x8B98A8);
    lv_obj_set_pos(hint, 40, h - 30);
    if(ui_shade_skin_active()) {
        ui_shade_skin_surface(row,UI_SHADE_CARD);
        lv_obj_set_style_radius(dot,0,0);
        ui_theme_set_bg_fixed(dot,lv_color_hex(ui_theme_current()==UI_THEME_MINECRAFT?0x638D43:0xE48C20),0);
        ui_shade_skin_text(time_label,ui_theme_current()==UI_THEME_MINECRAFT?0x5E6048:0x5B4C29);
        ui_shade_skin_text(body,ui_theme_current()==UI_THEME_MINECRAFT?0x294332:0x5B4C29);
        ui_shade_skin_text(hint,ui_theme_current()==UI_THEME_MINECRAFT?0x5E6048:0x69552F);
        if(ui_shade_skin_featured()) {
            ui_shade_skin_text(body,ui_shade_skin_ink(1));ui_shade_skin_text(time_label,ui_shade_skin_ink(1));
            ui_shade_skin_text(hint,ui_shade_skin_accent(1));ui_theme_set_bg_fixed(dot,lv_color_hex(ui_shade_skin_accent(1)),0);
            /* Every stored byte may wrap; let long content grow the row and
             * scroll, rather than clipping it to the reference's short card. */
            lv_obj_set_style_max_height(body,LV_COORD_MAX,0);lv_obj_update_layout(body);
            h=LV_MAX(h,lv_obj_get_height(body)+84);lv_obj_set_height(row,h);lv_obj_set_y(hint,h-30);
        }
    }
    if(ui_theme_current()==UI_THEME_LIQUID_GLASS) {
        ui_iphone_glass_surface(row,0);
        lv_obj_set_pos(source,100,10);lv_obj_set_pos(body,100,36);
        lv_obj_set_width(body,w-230);lv_obj_set_style_max_height(body,h-40,0);
        lv_obj_set_pos(hint,100,h-28);
        lv_obj_set_size(dot,58,58);lv_obj_set_pos(dot,20,22);
        ui_iphone_glass_surface(dot,1);
        lv_obj_t *glyph=shade_label(dot, target==PAGE_GALLERY ? LV_SYMBOL_IMAGE :
                                   target==PAGE_BLE ? LV_SYMBOL_BLUETOOTH : LV_SYMBOL_BELL,
                                   &lv_font_montserrat_24,0x25C281);
        lv_obj_center(glyph);
    }

    return row;
}

static void shade_refresh_notifications(void)
{
    ui_notification_t records[UI_NOTIFICATION_CAPACITY];
    unsigned generation = 0;
    size_t count;
    size_t i;
    unsigned unread;
    int landscape = shade_is_landscape();
    int w;
    int row_h;
    int gap;
    int list_y;

    if(!notif_list || !lv_obj_is_valid(notif_list)) {
        return;
    }
    count = ui_notification_snapshot(records, UI_NOTIFICATION_CAPACITY,
                                     &generation);
    if(generation == notif_displayed_generation &&
       notif_displayed_generation != 0) {
        return;
    }
    notif_displayed_generation = generation;
    unread = ui_notification_unread();

    if(notif_count_label && lv_obj_is_valid(notif_count_label)) {
        char text[64];

        shade_format_unread(unread, text, sizeof(text));
        lv_label_set_text(notif_count_label, text);
    }

    lv_obj_clean(notif_list);
    if(notif_art)lv_obj_remove_flag(notif_art,LV_OBJ_FLAG_HIDDEN);

    if(count == 0) {
        lv_obj_t *empty = shade_label(notif_list, "No new notifications",
                                      &lv_font_montserrat_18, 0x8B98A8);
        lv_obj_t *sub = shade_label(notif_list,
                                    "Notifications appear here",
                                    &lv_font_montserrat_14, 0x8B98A8);

        lv_obj_align(empty, LV_ALIGN_CENTER, 0, -12);
        lv_obj_align(sub, LV_ALIGN_CENTER, 0, 18);
        return;
    }

    lv_obj_update_layout(notif_list);
    w = lv_obj_get_width(notif_list);
    row_h = landscape ? (ui_theme_current()==UI_THEME_LIQUID_GLASS ? 104 : 122) : 148;
    gap = 14;
    list_y = 0;

    for(i = 0; i < count; ++i) {
        lv_obj_t *row=notif_row(notif_list, &records[i], list_y, w, row_h);
        lv_obj_update_layout(row);
        list_y += lv_obj_get_height(row) + gap;
    }
    if(notif_art) {
        /* Decoration yields the entire right column to longer/more rows. */
        int content_bottom=lv_obj_get_y(notif_list)+list_y-gap;
        lv_obj_set_flag(notif_art,LV_OBJ_FLAG_HIDDEN,content_bottom>lv_obj_get_y(notif_art)-18);
    }
}

static void shade_build_notifications(void)
{
    lv_obj_t *sheet = shade_sheet_begin();
    lv_obj_t *label;
    lv_obj_t *clear_button=NULL;
    int landscape = shade_is_landscape();
    int w = shade_sheet_width();
    int h = shade_sheet_height();

    shade_sheet_kind = SHADE_KIND_NOTIFICATIONS;
    if(ui_shade_skin_active()) ui_shade_skin_sheet(sheet,0);
    if(landscape && ui_theme_current()==UI_THEME_LIQUID_GLASS) {
        label=shade_label(sheet,"Notification center",&lv_font_montserrat_24,0xF2F5F8);
        lv_obj_set_pos(label,38,90);
        char date[48];shade_format_date(date,sizeof(date));
        label=shade_label(sheet,date,&lv_font_montserrat_14,0x8B98A8);
        lv_obj_set_pos(label,38,134);
        lv_obj_t *clear=lv_obj_create(sheet);lv_obj_set_pos(clear,w-152,98);
        lv_obj_set_size(clear,108,42);lv_obj_set_style_pad_all(clear,0,0);
        lv_obj_clear_flag(clear,LV_OBJ_FLAG_SCROLLABLE);ui_iphone_glass_surface(clear,0);
        lv_obj_add_event_cb(clear,shade_clear_event_cb,LV_EVENT_CLICKED,NULL);
        label=shade_label(clear,"Clear",&lv_font_montserrat_14,0xF2F5F8);
        lv_obj_set_width(label,100);lv_label_set_long_mode(label,LV_LABEL_LONG_DOT);lv_obj_center(label);
        notif_list=lv_obj_create(sheet);lv_obj_set_pos(notif_list,38,172);
        lv_obj_set_size(notif_list,w-76,h-204);lv_obj_set_style_bg_opa(notif_list,0,0);
        lv_obj_set_style_border_width(notif_list,0,0);lv_obj_set_style_pad_all(notif_list,0,0);
        lv_obj_set_scroll_dir(notif_list,LV_DIR_VER);
        notif_displayed_generation=0;shade_refresh_notifications();return;
    }
    if(landscape) {
        label = shade_clock_create(sheet);
        lv_obj_set_pos(label, 36, 92);

        label = shade_label(sheet, "", &lv_font_montserrat_14, 0x8B98A8);
        lv_obj_set_pos(label, 40, 152);
        {
            char date[48];

            shade_format_date(date, sizeof(date));
            lv_label_set_text(label, date);
        }

        label = shade_label(sheet, "Notification center",
                            &lv_font_montserrat_20, 0xF2F5F8);
        lv_obj_set_pos(label, 36, 232);

        label = shade_label(sheet, "", &lv_font_montserrat_16, 0x8B98A8);
        notif_count_label = label;
        lv_obj_set_pos(label, 36, 282);

        label = shade_label(sheet, "Messages & device updates",
                            &lv_font_montserrat_14, 0x8B98A8);
        lv_obj_set_pos(label, 36, 326);

        {
            lv_obj_t *clear = lv_obj_create(sheet);
            clear_button=clear;

            lv_obj_set_pos(clear, 36, h - 88);
            lv_obj_set_size(clear, 314, 54);
            lv_obj_set_style_bg_color(clear, lv_color_hex(0x1B2631), 0);
            lv_obj_set_style_bg_opa(clear, LV_OPA_COVER, 0);
            lv_obj_set_style_radius(clear, 14, 0);
            lv_obj_set_style_border_width(clear, 0, 0);
            lv_obj_set_style_pad_all(clear, 0, 0);
            lv_obj_clear_flag(clear, LV_OBJ_FLAG_SCROLLABLE);
            lv_obj_add_flag(clear, LV_OBJ_FLAG_CLICKABLE);
            lv_obj_add_event_cb(clear, shade_clear_event_cb, LV_EVENT_CLICKED,
                                NULL);
            label = shade_label(clear, "Clear notifications",
                                &lv_font_montserrat_16, 0xF2F5F8);
            lv_obj_center(label);
        }

        notif_list = lv_obj_create(sheet);
        lv_obj_set_pos(notif_list, 380, 84);
        lv_obj_set_size(notif_list, 816, h - 108);
        lv_obj_set_style_bg_opa(notif_list, LV_OPA_TRANSP, 0);
        lv_obj_set_style_border_width(notif_list, 0, 0);
        lv_obj_set_style_pad_all(notif_list, 0, 0);
        lv_obj_add_flag(notif_list, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_set_scroll_dir(notif_list, LV_DIR_VER);
        lv_obj_set_scrollbar_mode(notif_list, LV_SCROLLBAR_MODE_AUTO);
    } else {
        label = shade_clock_create(sheet);
        lv_obj_set_pos(label, 32, 104);

        label = shade_label(sheet, "", &lv_font_montserrat_14, 0x8B98A8);
        lv_obj_set_pos(label, 36, 162);
        {
            char date[48];

            shade_format_date(date, sizeof(date));
            lv_label_set_text(label, date);
        }

        label = shade_label(sheet, "Notifications", &lv_font_montserrat_24,
                            0xF2F5F8);
        lv_obj_set_pos(label, 32, 232);

        label = shade_label(sheet, "", &lv_font_montserrat_16, 0x8B98A8);
        notif_count_label = label;
        lv_obj_set_pos(label, 32, 288);

        {
            lv_obj_t *clear = lv_obj_create(sheet);
            clear_button=clear;

            lv_obj_set_pos(clear, w - 132, 232);
            lv_obj_set_size(clear, 104, 44);
            lv_obj_set_style_bg_color(clear, lv_color_hex(0x1B2631), 0);
            lv_obj_set_style_bg_opa(clear, LV_OPA_COVER, 0);
            lv_obj_set_style_radius(clear, 14, 0);
            lv_obj_set_style_border_width(clear, 0, 0);
            lv_obj_set_style_pad_all(clear, 0, 0);
            lv_obj_clear_flag(clear, LV_OBJ_FLAG_SCROLLABLE);
            lv_obj_add_flag(clear, LV_OBJ_FLAG_CLICKABLE);
            lv_obj_add_event_cb(clear, shade_clear_event_cb, LV_EVENT_CLICKED,
                                NULL);
            label = shade_label(clear, "Clear", &lv_font_montserrat_16,
                                0xF2F5F8);
            lv_obj_center(label);
        }

        notif_list = lv_obj_create(sheet);
        lv_obj_set_pos(notif_list, 28, 340);
        lv_obj_set_size(notif_list, w - 56, h - 360);
        lv_obj_set_style_bg_opa(notif_list, LV_OPA_TRANSP, 0);
        lv_obj_set_style_border_width(notif_list, 0, 0);
        lv_obj_set_style_pad_all(notif_list, 0, 0);
        lv_obj_add_flag(notif_list, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_set_scroll_dir(notif_list, LV_DIR_VER);
        lv_obj_set_scrollbar_mode(notif_list, LV_SCROLLBAR_MODE_AUTO);
    }

    if(ui_shade_skin_active()) {
        /* Preserve the existing clock, summary, clear and scroll hierarchy. */
        notif_art=ui_shade_skin_art(sheet,0);
        if(notif_art)lv_obj_move_to_index(notif_art,0);
        ui_shade_skin_surface(clear_button,UI_SHADE_BUTTON);
        if(ui_theme_current()==UI_THEME_MINECRAFT || ui_shade_skin_featured())
            ui_shade_skin_text(lv_obj_get_child(clear_button,0),ui_shade_skin_featured()?ui_shade_skin_ink(0):0xFFFBE5);
        if(landscape) {
            lv_obj_set_width(notif_list,w-416);
            lv_obj_set_height(notif_list,h-112);
        }
    }
    notif_displayed_generation = 0;
    shade_refresh_notifications();
}

static void shade_clear_event_cb(lv_event_t *event)
{
    (void)event;
    ui_haptic_play_touch();
    ui_notification_clear();
    notif_displayed_generation = 0;
    shade_refresh_notifications();
}

/* ---------------- control center ---------------- */

static void shade_toggle_busy(shade_toggle_t toggle, int busy)
{
    toggle_busy[toggle] = busy;
    if(toggle_card[toggle] && lv_obj_is_valid(toggle_card[toggle])) {
        if(busy) {
            lv_obj_add_state(toggle_card[toggle], LV_STATE_DISABLED);
        } else {
            lv_obj_clear_state(toggle_card[toggle], LV_STATE_DISABLED);
        }
    }
}

static void shade_toggle_event_cb(lv_event_t *event)
{
    shade_toggle_t toggle =
        (shade_toggle_t)(intptr_t)lv_event_get_user_data(event);
    int degrees;
    int target;

    if(lv_event_get_code(event) != LV_EVENT_CLICKED) {
        return;
    }
    if(toggle_busy[toggle]) {
        return;
    }
    ui_haptic_play_touch();

    switch(toggle) {
    case SHADE_TOGGLE_WIFI: {
        int busy = 0;
        int enabled = ui_wifi_quick_state(&busy);

        if(!ui_path_exists("/sys/class/net/" NET_WIFI_IFACE)) {
            shade_show_toast("No hardware");
            return;
        }
        if(busy) {
            shade_show_toast("Working...");
            return;
        }
        shade_toggle_busy(toggle, 1);
        shade_worker_start();
        shade_enqueue_op(SHADE_OP_WIFI, !enabled);
        break;
    }
    case SHADE_TOGGLE_BLE: {
        int enabled = ui_ble_quick_state();

        if(!ui_ble_quick_present()) {
            shade_show_toast("No hardware");
            return;
        }
        shade_toggle_busy(toggle, 1);
        shade_worker_start();
        shade_enqueue_op(SHADE_OP_BLE, !enabled);
        break;
    }
    case SHADE_TOGGLE_LTE: {
        int enabled = k230_nrf9151_lte_enabled();

        if(!k230_nrf9151_uart_present()) {
            shade_show_toast("No hardware");
            return;
        }
        shade_toggle_busy(toggle, 1);
        shade_worker_start();
        shade_enqueue_op(SHADE_OP_LTE, !enabled);
        break;
    }
    case SHADE_TOGGLE_GNSS: {
        int active = k230_nrf9151_gnss_owner_active(
            UI_STATUS_SHADE_GNSS_OWNER);

        if(!k230_nrf9151_uart_present()) {
            shade_show_toast("No hardware");
            return;
        }
        shade_toggle_busy(toggle, 1);
        shade_worker_start();
        shade_enqueue_op(SHADE_OP_GNSS, !active);
        break;
    }
    case SHADE_TOGGLE_ROTATE:
        degrees = app_display_rotation_degrees();
        target = (degrees == 90 || degrees == 270) ? 0 : 90;
        app_set_display_rotation_degrees(target);
        break;
    case SHADE_TOGGLE_MUTE:
        if(shade_muted) {
            shade_muted = 0;
            shade_worker_start();
            shade_enqueue_op(SHADE_OP_VOLUME, shade_mute_saved_volume);
        } else {
            shade_muted = 1;
            shade_mute_saved_volume = ui_audio_get_volume_value();
            shade_worker_start();
            shade_enqueue_op(SHADE_OP_VOLUME, 0);
        }
        shade_refresh_controls();
        break;
    default:
        break;
    }
}

static void shade_toggle_long_press_cb(lv_event_t *event)
{
    shade_toggle_t toggle =
        (shade_toggle_t)(intptr_t)lv_event_get_user_data(event);
    page_id_t target = PAGE_HOME;

    switch(toggle) {
    case SHADE_TOGGLE_WIFI:
        target = PAGE_WIFI;
        break;
    case SHADE_TOGGLE_BLE:
        target = PAGE_BLE;
        break;
    case SHADE_TOGGLE_LTE:
    case SHADE_TOGGLE_GNSS:
        target = PAGE_CELLULAR;
        break;
    case SHADE_TOGGLE_ROTATE:
        target = PAGE_DISPLAY;
        break;
    case SHADE_TOGGLE_MUTE:
        target = PAGE_AUDIO_SETTINGS;
        break;
    default:
        return;
    }
    ui_haptic_play_touch();
    ui_status_shade_force_close();
    app_nav_to_page(target);
}

static const char *shade_toggle_symbol(shade_toggle_t toggle)
{
    switch(toggle) {
    case SHADE_TOGGLE_WIFI:
        return LV_SYMBOL_WIFI;
    case SHADE_TOGGLE_BLE:
        return LV_SYMBOL_BLUETOOTH;
    case SHADE_TOGGLE_LTE:
        return "LTE";
    case SHADE_TOGGLE_GNSS:
        return LV_SYMBOL_GPS;
    case SHADE_TOGGLE_ROTATE:
        return LV_SYMBOL_REFRESH;
    case SHADE_TOGGLE_MUTE:
        return LV_SYMBOL_MUTE;
    default:
        return "";
    }
}

static const char *shade_toggle_title(shade_toggle_t toggle)
{
    switch(toggle) {
    case SHADE_TOGGLE_WIFI:
        return ui_tr("Wi-Fi");
    case SHADE_TOGGLE_BLE:
        return ui_tr("Bluetooth");
    case SHADE_TOGGLE_LTE:
        return "LTE";
    case SHADE_TOGGLE_GNSS:
        return ui_tr("GNSS");
    case SHADE_TOGGLE_ROTATE:
        return ui_tr("Screen rotation");
    case SHADE_TOGGLE_MUTE:
        return ui_tr("Mute");
    default:
        return "";
    }
}

static lv_obj_t *shade_toggle_card_create(lv_obj_t *parent, shade_toggle_t t,
                                          int x, int y, int w, int h)
{
    lv_obj_t *card = lv_obj_create(parent);
    lv_obj_t *icon;
    lv_obj_t *name;
    lv_obj_t *status;

    lv_obj_set_pos(card, x, y);
    lv_obj_set_size(card, w, h);
    lv_obj_set_style_bg_color(card, lv_color_hex(0x171F28), 0);
    lv_obj_set_style_bg_opa(card, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(card, 24, 0);
    lv_obj_set_style_border_width(card, 0, 0);
    lv_obj_set_style_pad_all(card, 0, 0);
    lv_obj_clear_flag(card, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(card, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(card, shade_toggle_event_cb, LV_EVENT_CLICKED,
                        (void *)(intptr_t)t);
    lv_obj_add_event_cb(card, shade_toggle_long_press_cb,
                        LV_EVENT_LONG_PRESSED, (void *)(intptr_t)t);

    icon = shade_label(card, shade_toggle_symbol(t), &lv_font_montserrat_24,
                       0x25C281);
    lv_obj_set_pos(icon, 20, 16);

    name = shade_label(card, shade_toggle_title(t), &lv_font_montserrat_18,
                       0xF2F5F8);
    lv_obj_set_pos(name, 20, h - 78);

    status = shade_label(card, "", &lv_font_montserrat_14, 0x8B98A8);
    lv_obj_set_pos(status, 20, h - 46);
    lv_obj_set_width(status, w - 40);
    lv_label_set_long_mode(status, LV_LABEL_LONG_DOT);

    if(ui_theme_current() == UI_THEME_LIQUID_GLASS) ui_iphone_glass_surface(card, 0);
    if(ui_shade_skin_active()) {
        ui_shade_skin_surface(card,UI_SHADE_TOGGLE);
        ui_shade_skin_text(icon,ui_shade_skin_featured()?ui_shade_skin_accent(1):ui_theme_current()==UI_THEME_MINECRAFT?0xB4D879:0x577F4B);
        lv_obj_set_pos(icon,20,16);lv_obj_set_pos(name,20,48);lv_obj_set_pos(status,20,82);
    }
    toggle_card[t] = card;
    toggle_status[t] = status;
    return card;
}

static void shade_slider_value_event_cb(lv_event_t *event)
{
    lv_obj_t *slider = lv_event_get_target(event);
    int value = (int)lv_slider_get_value(slider);

    if(slider == brightness_slider) {
        app_set_backlight_value(value);
    } else if(slider == volume_slider) {
        int max_value = ui_audio_get_volume_max();
        int raw = max_value > 0 ? value * max_value / 100 : value;

        shade_muted = 0;
        shade_worker_start();
        shade_enqueue_op(SHADE_OP_VOLUME, raw);
    }
}

/* The slider retains LVGL's input/range/event handling. Drawing clips a full
 * capsule to the measured percentage, so even a 1% fill follows its bottom
 * arc and the fill boundary stays horizontal at every value. */
static void shade_capsule_draw(lv_event_t *event)
{
    lv_obj_t *slider = lv_event_get_target(event);
    int brightness = (int)(intptr_t)lv_event_get_user_data(event);
    int percent = lv_slider_get_value(slider);
    int liquid = ui_theme_current() == UI_THEME_LIQUID_GLASS;
    if(ui_shade_skin_active()) {ui_shade_skin_capsule(event,brightness,percent);return;}
    lv_layer_t *layer = lv_event_get_layer(event);
    lv_area_t a, clip = layer->_clip_area, fill;
    lv_obj_get_coords(slider, &a);
    lv_color_t track = ui_theme_color(0x2B3642);
    lv_color_t accent = ui_theme_color(0x25C281);
    lv_color_t border = ui_theme_color(0xC0CCD9);
    if(liquid) accent = lv_color_hex(brightness ? 0x74E2D7 : 0x72D7EE);
    lv_draw_rect_dsc_t d;
    lv_draw_rect_dsc_init(&d);
    d.radius = LV_RADIUS_CIRCLE;
    d.bg_color = track;
    d.bg_opa = LV_OPA_COVER;
    d.border_color = border; d.border_width = 1; d.border_opa = 120;
    d.shadow_color = lv_color_hex(0x000000); d.shadow_opa = 55;
    d.shadow_width = 12; d.shadow_offset_y = 5;
    lv_draw_rect(layer, &d, &a);
    fill = a;
    fill.y1 = a.y2 + 1 - lv_area_get_height(&a) * percent / 100;
    fill.x1 = LV_MAX(fill.x1,clip.x1);fill.x2 = LV_MIN(fill.x2,clip.x2);
    fill.y1 = LV_MAX(fill.y1,clip.y1);fill.y2 = LV_MIN(fill.y2,clip.y2);
    if(percent > 0 && fill.x1 <= fill.x2 && fill.y1 <= fill.y2) {
        layer->_clip_area = fill;
        lv_color_t colors[] = {accent, lv_color_mix(track, accent, 65)};
        lv_grad_init_stops(&d.bg_grad, colors, NULL, NULL, 2);
        d.bg_grad.dir = LV_GRAD_DIR_VER;
        d.bg_color = accent; d.border_width = 0; d.shadow_width = 0;
        lv_draw_rect(layer, &d, &a);
    }
    layer->_clip_area = clip;
    lv_draw_rect_dsc_init(&d);
    d.radius = LV_RADIUS_CIRCLE; d.bg_opa = LV_OPA_TRANSP;
    d.border_color = border; d.border_width = 1; d.border_opa = 140;
    lv_draw_rect(layer, &d, &a);
    lv_area_t inset = {a.x1+2,a.y1+2,a.x2-2,a.y2-2};
    d.border_width = 2; d.border_opa = 25;
    lv_draw_rect(layer, &d, &inset);
    /* Contrast is derived from the actual fill under the embedded icon. */
    lv_color_t under = percent >= 32 ? lv_color_mix(track, accent, 65) : track;
    int luminance = under.red * 299 + under.green * 587 + under.blue * 114;
    lv_color_t ink = luminance > 135000 ? lv_color_hex(0x103E4F) :
                                        lv_color_hex(0xEFFAFF);
    int cx=(a.x1+a.x2)/2, cy=a.y2-58;
    lv_draw_line_dsc_t line; lv_draw_line_dsc_init(&line);
    line.color=ink; line.width=5; line.round_start=line.round_end=1;
    if(brightness) {
        lv_draw_rect_dsc_init(&d); d.radius=LV_RADIUS_CIRCLE;
        d.bg_color=ink; d.bg_opa=LV_OPA_COVER;
        lv_area_t sun={cx-11,cy-11,cx+11,cy+11}; lv_draw_rect(layer,&d,&sun);
        static const int8_t rays[8][4]={{0,-20,0,-18},{14,-14,13,-13},{20,0,18,0},{14,14,13,13},
                                      {0,20,0,18},{-14,14,-13,13},{-20,0,-18,0},{-14,-14,-13,-13}};
        for(int i=0;i<8;i++) {
            line.p1.x=cx+rays[i][0];line.p1.y=cy+rays[i][1];
            line.p2.x=cx+rays[i][2];line.p2.y=cy+rays[i][3];lv_draw_line(layer,&line);
        }
    } else {
        lv_draw_label_dsc_t label;lv_draw_label_dsc_init(&label);
        label.color=ink;label.font=&lv_font_montserrat_40;
        label.text=percent==0?LV_SYMBOL_MUTE:LV_SYMBOL_VOLUME_MAX;
        label.align=LV_TEXT_ALIGN_CENTER;
        lv_area_t icon={a.x1,cy-22,a.x2,cy+25};lv_draw_label(layer,&label,&icon);
    }
}

static lv_obj_t *shade_slider_card_create(lv_obj_t *parent, const char *title,
                                          int x, int y, int w, int h,
                                          int is_brightness)
{
    (void)title;
    lv_obj_t *slider = lv_slider_create(parent);
    lv_obj_set_pos(slider, x, y);lv_obj_set_size(slider, w, h);
    lv_slider_set_range(slider, is_brightness ? 8 : 0, 100);
    lv_obj_set_style_pad_all(slider, 0, LV_PART_MAIN);
    lv_obj_set_style_border_width(slider, 0, LV_PART_MAIN);
    lv_obj_set_style_radius(slider, LV_RADIUS_CIRCLE, LV_PART_MAIN);
    lv_obj_set_style_bg_opa(slider, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_style_bg_opa(slider, LV_OPA_TRANSP, LV_PART_INDICATOR);
    lv_obj_set_style_bg_opa(slider, LV_OPA_TRANSP, LV_PART_KNOB);
    lv_obj_set_style_shadow_width(slider, 0, LV_PART_KNOB);
    lv_obj_set_style_pad_all(slider, 0, LV_PART_KNOB);
    lv_obj_add_event_cb(slider, shade_capsule_draw, LV_EVENT_DRAW_MAIN,
                       (void *)(intptr_t)is_brightness);
    lv_obj_add_event_cb(slider, shade_slider_value_event_cb, LV_EVENT_VALUE_CHANGED, NULL);
    if(is_brightness) brightness_slider = slider;
    else volume_slider = slider;
    return slider;
}

static void shade_settings_event_cb(lv_event_t *event)
{
    (void)event;
    ui_haptic_play_touch();
    ui_status_shade_force_close();
    app_nav_to_page(PAGE_SETTINGS);
}

static void shade_skin_button_event_cb(lv_event_t *event)
{
    (void)event;
    ui_haptic_play_touch();
    shade_skin_picker_open();
}

/* ---------------- skin picker ---------------- */

static void shade_skin_committed(void)
{
    skin_overlay = NULL;
    skin_overlay_open = 0;
    /* Commit returns to the selected desktop even when opened over an app. */
    ui_status_shade_force_close();
    app_nav_to_page(PAGE_HOME);
}

static void shade_skin_picker_open(void)
{
    if(!shade_sheet || !lv_obj_is_valid(shade_sheet)) return;
    skin_overlay = ui_skin_picker_open(shade_sheet, shade_sheet_width(),
                                       shade_sheet_height(), shade_skin_committed);
    skin_overlay_open = skin_overlay != NULL;
    app_set_status_bar_shade_overlay(1);
}

/* ---------------- control status refresh ---------------- */

static void shade_set_toggle_active(shade_toggle_t toggle, int active)
{
    lv_obj_t *card = toggle_card[toggle];

    if(!card || !lv_obj_is_valid(card)) {
        return;
    }
    if(ui_theme_current() == UI_THEME_LIQUID_GLASS) {
        lv_obj_set_style_bg_opa(card, active ? 70 : 20, LV_STATE_USER_2);
    }
    if(ui_shade_skin_active()) {
        lv_obj_set_state(card,LV_STATE_USER_1,active);
        if(ui_shade_skin_featured())ui_shade_skin_text(lv_obj_get_child(card,0),ui_shade_skin_accent(active));
        lv_obj_invalidate(card);return;
    }
    if(active) {
        lv_obj_set_style_bg_color(card, lv_color_hex(0x203B32), 0);
    } else {
        lv_obj_set_style_bg_color(card, lv_color_hex(0x171F28), 0);
    }
}

static void shade_set_toggle_available(shade_toggle_t toggle, int available)
{
    lv_obj_t *card = toggle_card[toggle];

    if(!card || !lv_obj_is_valid(card)) {
        return;
    }
    if(!available) {
        lv_obj_add_state(card, LV_STATE_DISABLED);
    } else if(!toggle_busy[toggle]) {
        lv_obj_clear_state(card, LV_STATE_DISABLED);
    }
}

static void shade_set_toggle_status(shade_toggle_t toggle, const char *text,
                                    uint32_t color)
{
    if(toggle_status[toggle] && lv_obj_is_valid(toggle_status[toggle])) {
        lv_label_set_text(toggle_status[toggle], text);
        if(ui_shade_skin_active())
            ui_shade_skin_text(toggle_status[toggle],ui_shade_skin_featured()?
                (lv_obj_has_state(toggle_card[toggle],LV_STATE_USER_1)?ui_shade_skin_accent(1):ui_shade_skin_ink(1)):ui_theme_current()==UI_THEME_MINECRAFT?
                (lv_obj_has_state(toggle_card[toggle],LV_STATE_USER_1)?0xB4D879:0xC6CEB6):0x46683D);
        else lv_obj_set_style_text_color(toggle_status[toggle],lv_color_hex(color),0);
    }
}

static void shade_refresh_controls(void)
{
    int busy;
    int enabled;
    int i;

    if(!shade_sheet || !lv_obj_is_valid(shade_sheet) ||
       shade_sheet_kind != SHADE_KIND_CONTROLS) {
        return;
    }

    /* Wi-Fi */
    enabled = ui_wifi_quick_state(&busy);
    if(!ui_path_exists("/sys/class/net/" NET_WIFI_IFACE)) {
        shade_set_toggle_available(SHADE_TOGGLE_WIFI, 0);
        shade_set_toggle_active(SHADE_TOGGLE_WIFI, 0);
        shade_set_toggle_status(SHADE_TOGGLE_WIFI, ui_tr("No hardware"),
                                0xEF4D5A);
    } else {
        shade_set_toggle_available(SHADE_TOGGLE_WIFI, 1);
        if(busy) {
            shade_set_toggle_active(SHADE_TOGGLE_WIFI, enabled);
            shade_set_toggle_status(SHADE_TOGGLE_WIFI, ui_tr("Working..."),
                                    0xF5A524);
        } else {
            shade_set_toggle_active(SHADE_TOGGLE_WIFI, enabled);
            shade_set_toggle_status(SHADE_TOGGLE_WIFI,
                                    enabled ? ui_tr("On") : ui_tr("Off"),
                                    enabled ? 0x25C281 : 0x8B98A8);
        }
    }

    /* Bluetooth */
    enabled = ui_ble_quick_state();
    if(!ui_ble_quick_present()) {
        shade_set_toggle_available(SHADE_TOGGLE_BLE, 0);
        shade_set_toggle_active(SHADE_TOGGLE_BLE, 0);
        shade_set_toggle_status(SHADE_TOGGLE_BLE, ui_tr("No hardware"),
                                0xEF4D5A);
    } else {
        shade_set_toggle_available(SHADE_TOGGLE_BLE, 1);
        shade_set_toggle_active(SHADE_TOGGLE_BLE, enabled);
        shade_set_toggle_status(SHADE_TOGGLE_BLE,
                                enabled ? ui_tr("On") : ui_tr("Off"),
                                enabled ? 0x25C281 : 0x8B98A8);
    }

    /* LTE */
    enabled = k230_nrf9151_lte_enabled();
    if(!k230_nrf9151_uart_present()) {
        shade_set_toggle_available(SHADE_TOGGLE_LTE, 0);
        shade_set_toggle_active(SHADE_TOGGLE_LTE, 0);
        shade_set_toggle_status(SHADE_TOGGLE_LTE, ui_tr("No hardware"),
                                0xEF4D5A);
    } else {
        shade_set_toggle_available(SHADE_TOGGLE_LTE, 1);
        if(!enabled) {
            shade_set_toggle_active(SHADE_TOGGLE_LTE, 0);
            shade_set_toggle_status(SHADE_TOGGLE_LTE, ui_tr("Off"),
                                    0x8B98A8);
        } else {
            k230_nrf9151_status_t status;

            shade_set_toggle_active(SHADE_TOGGLE_LTE, 1);
            if(k230_nrf9151_read_status(&status, 30) == 0 &&
               status.lte_registered) {
                char text[80];

                if(status.lte_signal_valid) {
                    snprintf(text, sizeof(text), "%s %d%%",
                             ui_tr("Connected"),
                             status.lte_signal_level);
                } else {
                    snprintf(text, sizeof(text), "%s", ui_tr("Connected"));
                }
                shade_set_toggle_status(SHADE_TOGGLE_LTE, text, 0x25C281);
            } else {
                shade_set_toggle_status(SHADE_TOGGLE_LTE, ui_tr("Searching"),
                                        0xF5A524);
            }
        }
    }

    /* GNSS */
    if(!k230_nrf9151_uart_present()) {
        shade_set_toggle_available(SHADE_TOGGLE_GNSS, 0);
        shade_set_toggle_active(SHADE_TOGGLE_GNSS, 0);
        shade_set_toggle_status(SHADE_TOGGLE_GNSS, ui_tr("No hardware"),
                                0xEF4D5A);
    } else {
        int own = k230_nrf9151_gnss_owner_active(UI_STATUS_SHADE_GNSS_OWNER);

        shade_set_toggle_available(SHADE_TOGGLE_GNSS, 1);
        k230_nrf9151_status_t status;
        int running = 0;
        int has_fix = 0;

        if(k230_nrf9151_read_status(&status, 30) == 0) {
            running = status.gnss_running;
            has_fix = status.gnss_has_fix;
        }
        shade_set_toggle_active(SHADE_TOGGLE_GNSS, own);
        if(own && has_fix) {
            shade_set_toggle_status(SHADE_TOGGLE_GNSS, ui_tr("Located"),
                                    0x25C281);
        } else if(own && running) {
            shade_set_toggle_status(SHADE_TOGGLE_GNSS, ui_tr("Searching"),
                                    0xF5A524);
        } else if(running) {
            shade_set_toggle_status(SHADE_TOGGLE_GNSS,
                                    ui_tr("In use by another app"),
                                    0x3DA5FF);
        } else {
            shade_set_toggle_status(SHADE_TOGGLE_GNSS, ui_tr("Off"),
                                    0x8B98A8);
        }
    }

    /* Rotation */
    {
        int degrees = app_display_rotation_degrees();
        int landscape = degrees == 90 || degrees == 270;

        shade_set_toggle_active(SHADE_TOGGLE_ROTATE, landscape);
        shade_set_toggle_status(SHADE_TOGGLE_ROTATE,
                                landscape ? ui_tr("Landscape") :
                                ui_tr("Portrait"), 0xC0CCD9);
    }

    /* Mute */
    shade_set_toggle_active(SHADE_TOGGLE_MUTE, shade_muted);
    shade_set_toggle_status(SHADE_TOGGLE_MUTE,
                            shade_muted ? ui_tr("On") : ui_tr("Off"),
                            shade_muted ? 0x25C281 : 0x8B98A8);

    /* Brightness */
    if(brightness_slider && lv_obj_is_valid(brightness_slider)) {
        int value;
        int max_value;

        if(app_get_backlight_state(&value, &max_value) == 0 &&
           max_value > 0) {
            int percent = value * 100 / max_value;

            if(percent < 8) {
                percent = 8;
            }

            if((int)lv_slider_get_value(brightness_slider) != percent) {
                lv_slider_set_value(brightness_slider, percent, LV_ANIM_OFF);
            }
            if(brightness_value_label &&
               lv_obj_is_valid(brightness_value_label)) {
                char text[24];

                snprintf(text, sizeof(text), "%d%%", percent);
                lv_label_set_text(brightness_value_label, text);
            }
        }
    }

    /* Media volume */
    if(volume_slider && lv_obj_is_valid(volume_slider)) {
        int value = ui_audio_get_volume_value();
        int max_value = ui_audio_get_volume_max();
        int percent = max_value > 0 ? value * 100 / max_value : 0;

        if((int)lv_slider_get_value(volume_slider) != percent) {
            lv_slider_set_value(volume_slider, percent, LV_ANIM_OFF);
        }
        if(volume_value_label && lv_obj_is_valid(volume_value_label)) {
            char text[24];

            snprintf(text, sizeof(text), "%d%%", percent);
            lv_label_set_text(volume_value_label, text);
        }
    }

    for(i = 0; i < SHADE_TOGGLE_COUNT; ++i) {
        if(toggle_busy[i]) {
            shade_set_toggle_status((shade_toggle_t)i, ui_tr("Working..."),
                                    0xF5A524);
        }
    }
}

static lv_obj_t *shade_pixel_button(lv_obj_t *sheet,const char *text,int x,int y,int w,
                                    lv_event_cb_t callback)
{
    lv_obj_t *b=lv_obj_create(sheet);lv_obj_set_pos(b,x,y);lv_obj_set_size(b,w,ui_shade_skin_featured()?38:44);
    lv_obj_set_style_pad_all(b,0,0);lv_obj_clear_flag(b,LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(b,LV_OBJ_FLAG_CLICKABLE);ui_shade_skin_surface(b,UI_SHADE_BUTTON);
    lv_obj_add_event_cb(b,callback,LV_EVENT_CLICKED,NULL);
    lv_obj_t *label=shade_label(b,text,&lv_font_montserrat_16,0xF2F5F8);lv_obj_center(label);
    return b;
}
static void shade_build_pixel_controls(lv_obj_t *sheet)
{
    int mc=ui_theme_current()==UI_THEME_MINECRAFT,w=shade_sheet_width(),h=shade_sheet_height();
    int featured=ui_shade_skin_featured();
    int landscape=shade_is_landscape();char date[48];shade_format_date(date,sizeof(date));
    ui_shade_skin_sheet(sheet,1);
    lv_obj_t *label=shade_label(sheet,"Control center",&lv_font_montserrat_24,0xF2F5F8);
    lv_obj_set_pos(label,landscape?(mc?57:46):42,landscape?(featured?94:mc?98:91):96);
    label=shade_label(sheet,date,&lv_font_montserrat_14,0x8B98A8);
    if(landscape)lv_obj_align(label,LV_ALIGN_TOP_RIGHT,-55,104);
    else lv_obj_set_pos(label,42,140);
    int card_w=landscape?(featured?214:mc?218:212):(w-100)/2,card_h=124;
    int gap=landscape?(featured?21:mc?20:23):16,top=landscape?(featured?156:mc?169:154):220;
    for(int i=0;i<SHADE_TOGGLE_COUNT;i++) {
        int col=landscape?i%3:i%2,row=landscape?i/3:i/2;
        shade_toggle_card_create(sheet,(shade_toggle_t)i,(featured&&landscape?48:50)+col*(card_w+gap),top+row*(card_h+18),card_w,card_h);
    }
    int panel_x=landscape?(featured?773:mc?777:772):50,panel_y=landscape?(featured?156:mc?169:154):704;
    int panel_w=landscape?w-panel_x-50:w-100,panel_h=landscape?(featured?350:mc?338:356):400;
    lv_obj_t *panel=lv_obj_create(sheet);lv_obj_set_pos(panel,panel_x,panel_y);
    lv_obj_set_size(panel,panel_w,panel_h);lv_obj_set_style_pad_all(panel,0,0);
    lv_obj_clear_flag(panel,LV_OBJ_FLAG_SCROLLABLE|LV_OBJ_FLAG_CLICKABLE);
    ui_shade_skin_surface(panel,UI_SHADE_SLIDER_PANEL);
    for(int i=0;i<2;i++) {
        int sw=featured?82:mc?84:88,sh=landscape?(featured?252:mc?252:258):280;
        int sx=panel_x+panel_w*(i?70:35)/100-sw/2;
        int sy=panel_y+(landscape?(featured?58:mc?53:57):65);
        label=shade_label(sheet,i?"Media volume":"Brightness",&lv_font_montserrat_16,0xF2F5F8);
        lv_obj_set_width(label,panel_w/2-10);lv_obj_set_style_text_align(label,LV_TEXT_ALIGN_CENTER,0);
        lv_obj_set_pos(label,panel_x+panel_w*(i?70:35)/100-(panel_w/2-10)/2,panel_y+22);
        shade_slider_card_create(sheet,"",sx,sy,sw,sh,!i);
    }
    shade_pixel_button(sheet,"Settings",50,landscape?h-(featured?100:mc?106:102):164,114,shade_settings_event_cb);
    shade_pixel_button(sheet,"Skin",182,landscape?h-(featured?100:mc?106:102):164,114,shade_skin_button_event_cb);
    ui_shade_skin_art(sheet,1);
    shade_refresh_controls();
}

static void shade_build_controls(void)
{
    lv_obj_t *sheet = shade_sheet_begin();
    lv_obj_t *label;
    int landscape = shade_is_landscape();
    int w = shade_sheet_width();
    int h = shade_sheet_height();

    shade_sheet_kind = SHADE_KIND_CONTROLS;
    if(ui_shade_skin_active()) {shade_build_pixel_controls(sheet);return;}
    if(landscape) {
        label = shade_clock_create(sheet);
        lv_obj_set_pos(label, 36, 92);

        label = shade_label(sheet, "Control center", &lv_font_montserrat_20,
                            0xF2F5F8);
        lv_obj_set_pos(label, 232, 100);

        label = shade_label(sheet, "", &lv_font_montserrat_14, 0x8B98A8);
        lv_obj_align(label, LV_ALIGN_TOP_RIGHT, -32, 106);
        {
            char date[48];

            shade_format_date(date, sizeof(date));
            lv_label_set_text(label, date);
        }

        shade_toggle_card_create(sheet, SHADE_TOGGLE_WIFI, 36, 165, 226, 136);
        shade_toggle_card_create(sheet, SHADE_TOGGLE_BLE, 276, 165, 226, 136);
        shade_toggle_card_create(sheet, SHADE_TOGGLE_LTE, 516, 165, 226, 136);
        shade_toggle_card_create(sheet, SHADE_TOGGLE_GNSS, 36, 315, 226, 136);
        shade_toggle_card_create(sheet, SHADE_TOGGLE_ROTATE, 276, 315, 226,
                                 136);
        shade_toggle_card_create(sheet, SHADE_TOGGLE_MUTE, 516, 315, 226,
                                 136);

        shade_slider_card_create(sheet, ui_tr("Screen brightness"), 845, 176,
                                 114, 254, 1);
        shade_slider_card_create(sheet, ui_tr("Media volume"), 1008, 176, 114,
                                 254, 0);

        {
            lv_obj_t *btn = lv_obj_create(sheet);

            lv_obj_set_pos(btn, 50, h - 96);
            lv_obj_set_size(btn, 120, 42);
            lv_obj_set_style_bg_color(btn, lv_color_hex(0x171F28), 0);
            lv_obj_set_style_bg_opa(btn, LV_OPA_COVER, 0);
            lv_obj_set_style_radius(btn, 14, 0);
            lv_obj_set_style_border_width(btn, 0, 0);
            lv_obj_set_style_pad_all(btn, 0, 0);
            lv_obj_clear_flag(btn, LV_OBJ_FLAG_SCROLLABLE);
            lv_obj_add_flag(btn, LV_OBJ_FLAG_CLICKABLE);
            lv_obj_add_event_cb(btn, shade_settings_event_cb, LV_EVENT_CLICKED,
                                NULL);
            label = shade_label(btn, "Settings", &lv_font_montserrat_16,
                                0xF2F5F8);
            lv_obj_center(label);

            btn = lv_obj_create(sheet);
            lv_obj_set_pos(btn, 182, h - 96);
            lv_obj_set_size(btn, 120, 42);
            lv_obj_set_style_bg_color(btn, lv_color_hex(0x171F28), 0);
            lv_obj_set_style_bg_opa(btn, LV_OPA_COVER, 0);
            lv_obj_set_style_radius(btn, 14, 0);
            lv_obj_set_style_border_width(btn, 0, 0);
            lv_obj_set_style_pad_all(btn, 0, 0);
            lv_obj_clear_flag(btn, LV_OBJ_FLAG_SCROLLABLE);
            lv_obj_add_flag(btn, LV_OBJ_FLAG_CLICKABLE);
            lv_obj_add_event_cb(btn, shade_skin_button_event_cb,
                                LV_EVENT_CLICKED, NULL);
            label = shade_label(btn, "Skin", &lv_font_montserrat_16,
                                0xF2F5F8);
            lv_obj_center(label);
        }
    } else {
        label = shade_clock_create(sheet);
        lv_obj_set_pos(label, 32, 104);

        label = shade_label(sheet, "", &lv_font_montserrat_14, 0x8B98A8);
        lv_obj_set_pos(label, 36, 162);
        {
            char date[48];

            shade_format_date(date, sizeof(date));
            lv_label_set_text(label, date);
        }

        label = shade_label(sheet, "Control center", &lv_font_montserrat_24,
                            0xF2F5F8);
        lv_obj_set_pos(label, 32, 232);

        {
            lv_obj_t *btn = lv_obj_create(sheet);

            lv_obj_set_pos(btn, w - 244, 222);
            lv_obj_set_size(btn, 100, 48);
            lv_obj_set_style_bg_color(btn, lv_color_hex(0x171F28), 0);
            lv_obj_set_style_bg_opa(btn, LV_OPA_COVER, 0);
            lv_obj_set_style_radius(btn, 14, 0);
            lv_obj_set_style_border_width(btn, 0, 0);
            lv_obj_set_style_pad_all(btn, 0, 0);
            lv_obj_clear_flag(btn, LV_OBJ_FLAG_SCROLLABLE);
            lv_obj_add_flag(btn, LV_OBJ_FLAG_CLICKABLE);
            lv_obj_add_event_cb(btn, shade_skin_button_event_cb,
                                LV_EVENT_CLICKED, NULL);
            label = shade_label(btn, "Skin", &lv_font_montserrat_16,
                                0xF2F5F8);
            lv_obj_center(label);

            btn = lv_obj_create(sheet);
            lv_obj_set_pos(btn, w - 128, 222);
            lv_obj_set_size(btn, 100, 48);
            lv_obj_set_style_bg_color(btn, lv_color_hex(0x171F28), 0);
            lv_obj_set_style_bg_opa(btn, LV_OPA_COVER, 0);
            lv_obj_set_style_radius(btn, 14, 0);
            lv_obj_set_style_border_width(btn, 0, 0);
            lv_obj_set_style_pad_all(btn, 0, 0);
            lv_obj_clear_flag(btn, LV_OBJ_FLAG_SCROLLABLE);
            lv_obj_add_flag(btn, LV_OBJ_FLAG_CLICKABLE);
            lv_obj_add_event_cb(btn, shade_settings_event_cb, LV_EVENT_CLICKED,
                                NULL);
            label = shade_label(btn, "Settings", &lv_font_montserrat_16,
                                0xF2F5F8);
            lv_obj_center(label);
        }

        shade_toggle_card_create(sheet, SHADE_TOGGLE_WIFI, 28, 302, 250, 158);
        shade_toggle_card_create(sheet, SHADE_TOGGLE_BLE, 290, 302, 250, 158);
        shade_toggle_card_create(sheet, SHADE_TOGGLE_LTE, 28, 474, 250, 158);
        shade_toggle_card_create(sheet, SHADE_TOGGLE_GNSS, 290, 474, 250, 158);
        shade_toggle_card_create(sheet, SHADE_TOGGLE_ROTATE, 28, 646, 250,
                                 158);
        shade_toggle_card_create(sheet, SHADE_TOGGLE_MUTE, 290, 646, 250,
                                 158);

        shade_slider_card_create(sheet, ui_tr("Screen brightness"), 128, 838,
                                 114, 254, 1);
        shade_slider_card_create(sheet, ui_tr("Media volume"), 326, 838, 114,
                                 254, 0);
    }

    shade_refresh_controls();
}

/* ---------------- periodic refresh ---------------- */

static void shade_refresh_content(void)
{
    if(shade_sheet_kind == SHADE_KIND_NOTIFICATIONS) {
        shade_refresh_notifications();
    } else if(shade_sheet_kind == SHADE_KIND_CONTROLS) {
        shade_refresh_controls();
    }
}

static void shade_refresh_timer_cb(lv_timer_t *timer)
{
    char text[24];

    (void)timer;
    if(!shade_sheet || !lv_obj_is_valid(shade_sheet)) {
        return;
    }
    shade_format_time(text, sizeof(text));
    if(notif_time_label && lv_obj_is_valid(notif_time_label)) {
        lv_label_set_text(notif_time_label, text);
    }
    shade_refresh_content();
}

/* ---------------- worker result application (LVGL thread) ---------------- */

static void shade_apply_worker_result(const shade_result_t *result)
{
    switch(result->op) {
    case SHADE_OP_WIFI:
        shade_toggle_busy(SHADE_TOGGLE_WIFI, 0);
        break;
    case SHADE_OP_BLE:
        shade_toggle_busy(SHADE_TOGGLE_BLE, 0);
        break;
    case SHADE_OP_LTE:
        shade_toggle_busy(SHADE_TOGGLE_LTE, 0);
        break;
    case SHADE_OP_GNSS:
        shade_toggle_busy(SHADE_TOGGLE_GNSS, 0);
        break;
    case SHADE_OP_VOLUME:
        if(result->rc == 0) {
            ui_audio_quick_sync_volume(result->value);
        }
        break;
    default:
        return;
    }
    if(result->rc != 0) {
        shade_show_toast(result->error);
    }
    shade_refresh_controls();
}

/* ---------------- event hooks (any thread) ---------------- */

static char last_ble_state[32] = "offline";

void ui_status_shade_note_ble_state(const char *state, const char *detail)
{
    const char *value = state && state[0] ? state : "offline";
    char text[96];

    if(strcmp(value, last_ble_state) == 0) {
        return;
    }
    if(strcmp(value, "connected") == 0) {
        snprintf(text, sizeof(text), "%s%s%s", ui_tr("Device connected"),
                 detail && detail[0] ? ": " : "", detail ? detail : "");
        ui_notification_post("Bluetooth", text);
    } else if(strcmp(last_ble_state, "connected") == 0 &&
              strcmp(value, "connected") != 0) {
        ui_notification_post("Bluetooth", ui_tr("Device disconnected"));
    }
    snprintf(last_ble_state, sizeof(last_ble_state), "%s", value);
}

void ui_status_shade_note_meshtastic_rx(const char *line)
{
    char body[UI_NOTIFICATION_TEXT_MAX];
    const char *text = line;
    const char *colon;

    if(!line || !line[0]) {
        return;
    }
    colon = strstr(line, ": ");
    if(strncmp(line, "RX ", 3) == 0 && colon) {
        snprintf(body, sizeof(body), "%s", colon + 2);
        text = body;
    }
    /* Store the canonical source; rows translate it for display. */
    ui_notification_post("Meshtastic", text);
}

void ui_status_shade_note_screenshot(int ok, const char *detail)
{
    if(ok) {
        char text[UI_NOTIFICATION_TEXT_MAX];

        snprintf(text, sizeof(text), "%s%s%s",
                 ui_tr("Screenshot saved to gallery"),
                 detail && detail[0] ? " " : "", detail ? detail : "");
        ui_notification_post("Screenshot", text);
    }
}
