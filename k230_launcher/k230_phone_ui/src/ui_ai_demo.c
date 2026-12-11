#include "ui_theme.h"

#include "ui_ai_demo.h"

#include "ui_i18n.h"

#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

#include <lvgl/src/misc/cache/instance/lv_image_cache.h>

#define VISION_SCRIPT "/root/app/k230_phone_ui/vision_lab_gesture.sh"
#define VISION_HELPER "/root/app/k230_phone_ui/k230_gesture_recognizer"
#define VISION_HAND_MODEL "/root/app/k230_phone_ui/models/hand_det.kmodel"
#define VISION_KEYPOINT_MODEL "/root/app/k230_phone_ui/models/handkp_det.kmodel"
#define VISION_PREVIEW_RAW "/tmp/k230_vision_live.rgb565"
#define VISION_LIVE_STATUS "/tmp/k230_vision_live.status"
#define VISION_LOG "/tmp/k230_vision_lab.log"

enum {
    SEG_A = 1 << 0,
    SEG_B = 1 << 1,
    SEG_C = 1 << 2,
    SEG_D = 1 << 3,
    SEG_E = 1 << 4,
    SEG_F = 1 << 5,
    SEG_G = 1 << 6,
};

static lv_obj_t *vision_status_label;
static lv_obj_t *vision_gesture_label;
static lv_obj_t *vision_detail_label;
static lv_obj_t *vision_fps_label;
static lv_obj_t *vision_preview;
static lv_obj_t *vision_placeholder;
static lv_obj_t *vision_digit_placeholder;
static lv_obj_t *vision_segments[7];
static lv_timer_t *vision_timer;
static pid_t vision_pid = -1;
static uint64_t vision_stop_started_us;
static uint8_t *vision_preview_pixels;
static size_t vision_preview_bytes;
static int vision_preview_w;
static int vision_preview_h;
static unsigned vision_last_sequence;
static int vision_page_active;
static lv_image_dsc_t vision_preview_dsc;
static char vision_status[96] = "Starting camera...";
static char vision_gesture[96] = "Show a number";
static char vision_detail[128] = "Recognition starts automatically.";
static char vision_fps[32] = "-- fps";

static int vision_resources_ready(void)
{
    return access(VISION_SCRIPT, X_OK) == 0 &&
           access(VISION_HELPER, X_OK) == 0 &&
           access(VISION_HAND_MODEL, R_OK) == 0 &&
           access(VISION_KEYPOINT_MODEL, R_OK) == 0;
}

static const char *vision_gesture_title(const char *gesture)
{
    if(strcmp(gesture, "fist") == 0) return "Number zero";
    if(strcmp(gesture, "one") == 0) return "Number one";
    if(strcmp(gesture, "yeah") == 0) return "Number two";
    if(strcmp(gesture, "three") == 0) return "Number three";
    if(strcmp(gesture, "four") == 0) return "Number four";
    if(strcmp(gesture, "five") == 0) return "Number five";
    if(strcmp(gesture, "six") == 0) return "Number six";
    if(strcmp(gesture, "gun") == 0) return "Finger gun";
    if(strcmp(gesture, "love") == 0) return "Love sign";
    if(strcmp(gesture, "thumbUp") == 0) return "Thumbs up";
    if(strcmp(gesture, "no_hand") == 0) return "Show a number";
    return "Gesture unclear";
}

static unsigned vision_digit_pattern(const char *gesture)
{
    if(strcmp(gesture, "fist") == 0)
        return SEG_A | SEG_B | SEG_C | SEG_D | SEG_E | SEG_F;
    if(strcmp(gesture, "one") == 0)
        return SEG_B | SEG_C;
    if(strcmp(gesture, "yeah") == 0)
        return SEG_A | SEG_B | SEG_D | SEG_E | SEG_G;
    if(strcmp(gesture, "three") == 0)
        return SEG_A | SEG_B | SEG_C | SEG_D | SEG_G;
    if(strcmp(gesture, "four") == 0)
        return SEG_B | SEG_C | SEG_F | SEG_G;
    if(strcmp(gesture, "five") == 0)
        return SEG_A | SEG_C | SEG_D | SEG_F | SEG_G;
    if(strcmp(gesture, "six") == 0)
        return SEG_A | SEG_C | SEG_D | SEG_E | SEG_F | SEG_G;
    return 0;
}

static void vision_show_digit(const char *gesture)
{
    unsigned pattern = vision_digit_pattern(gesture);

    for(size_t i = 0; i < 7; i++) {
        if(!vision_segments[i]) continue;
        if(pattern & (1U << i))
            lv_obj_clear_flag(vision_segments[i], LV_OBJ_FLAG_HIDDEN);
        else
            lv_obj_add_flag(vision_segments[i], LV_OBJ_FLAG_HIDDEN);
    }
    if(vision_digit_placeholder) {
        if(pattern)
            lv_obj_add_flag(vision_digit_placeholder, LV_OBJ_FLAG_HIDDEN);
        else
            lv_obj_clear_flag(vision_digit_placeholder, LV_OBJ_FLAG_HIDDEN);
    }
}

static void vision_set_result(const char *gesture, int hands, double fps)
{
    snprintf(vision_gesture, sizeof(vision_gesture), "%s",
             vision_gesture_title(gesture));
    snprintf(vision_fps, sizeof(vision_fps), "%.1f fps", fps);
    if(hands <= 0) {
        snprintf(vision_detail, sizeof(vision_detail), "%s",
                 "Move one hand into the camera view.");
    } else if(strcmp(gesture, "other") == 0) {
        snprintf(vision_detail, sizeof(vision_detail), "%s",
                 "Hold the number clearly for a moment.");
    } else {
        snprintf(vision_detail, sizeof(vision_detail), "%s",
                 "Recognizing continuously");
    }
    snprintf(vision_status, sizeof(vision_status), "%s", "Live recognition");
    vision_show_digit(gesture);
}

static int vision_spawn(void)
{
    pid_t pid;
    char width[16];
    char height[16];

    snprintf(width, sizeof(width), "%d", vision_preview_w);
    snprintf(height, sizeof(height), "%d", vision_preview_h);
    pid = fork();
    if(pid < 0) return -1;
    if(pid == 0) {
        int null_fd = open("/dev/null", O_RDONLY);
        int log_fd;

        setsid();
        log_fd = open(VISION_LOG, O_CREAT | O_WRONLY | O_TRUNC, 0644);
        if(null_fd >= 0) {
            dup2(null_fd, STDIN_FILENO);
            if(null_fd > STDERR_FILENO) close(null_fd);
        }
        if(log_fd >= 0) {
            dup2(log_fd, STDOUT_FILENO);
            dup2(log_fd, STDERR_FILENO);
            if(log_fd > STDERR_FILENO) close(log_fd);
        }
        execl(VISION_SCRIPT, VISION_SCRIPT, width, height, (char *)NULL);
        _exit(127);
    }
    vision_pid = pid;
    return 0;
}

static void vision_start(void)
{
    if(vision_pid > 0) return;
    vision_last_sequence = 0;
    if(!vision_resources_ready()) {
        snprintf(vision_status, sizeof(vision_status), "%s",
                 "Gesture resources missing");
        snprintf(vision_gesture, sizeof(vision_gesture), "%s",
                 "Feature unavailable");
        return;
    }
    if(vision_spawn() != 0) {
        snprintf(vision_status, sizeof(vision_status), "%s", "Unable to start");
        snprintf(vision_detail, sizeof(vision_detail), "%s", strerror(errno));
        return;
    }
    snprintf(vision_status, sizeof(vision_status), "%s", "Starting camera...");
    snprintf(vision_gesture, sizeof(vision_gesture), "%s", "Show a number");
    snprintf(vision_detail, sizeof(vision_detail), "%s",
             "Recognition starts automatically.");
}

static int vision_load_live_frame(void)
{
    FILE *fp;
    unsigned sequence;
    char gesture[64];
    int hands;
    double fps;
    size_t expected = (size_t)vision_preview_w * (size_t)vision_preview_h * 2U;
    size_t got;
    struct stat st;

    fp = fopen(VISION_LIVE_STATUS, "r");
    if(!fp) return 0;
    if(fscanf(fp, "%u %63s %d %lf", &sequence, gesture, &hands, &fps) != 4) {
        fclose(fp);
        return 0;
    }
    fclose(fp);
    if(sequence == vision_last_sequence || sequence == 0U) return 0;
    if(stat(VISION_PREVIEW_RAW, &st) != 0 || (size_t)st.st_size != expected)
        return 0;

    if(vision_preview_bytes != expected) {
        if(vision_preview_dsc.data) lv_image_cache_drop(&vision_preview_dsc);
        free(vision_preview_pixels);
        vision_preview_pixels = malloc(expected);
        vision_preview_bytes = vision_preview_pixels ? expected : 0;
    }
    if(!vision_preview_pixels) return 0;
    fp = fopen(VISION_PREVIEW_RAW, "rb");
    if(!fp) return 0;
    got = fread(vision_preview_pixels, 1, expected, fp);
    fclose(fp);
    if(got != expected) return 0;

    memset(&vision_preview_dsc, 0, sizeof(vision_preview_dsc));
    vision_preview_dsc.header.magic = LV_IMAGE_HEADER_MAGIC;
    vision_preview_dsc.header.cf = LV_COLOR_FORMAT_RGB565;
    vision_preview_dsc.header.w = vision_preview_w;
    vision_preview_dsc.header.h = vision_preview_h;
    vision_preview_dsc.header.stride = vision_preview_w * 2;
    vision_preview_dsc.data_size = expected;
    vision_preview_dsc.data = vision_preview_pixels;
    vision_last_sequence = sequence;
    vision_set_result(gesture, hands, fps);
    return 1;
}

static void vision_update_ui(int new_frame)
{
    if(vision_status_label) lv_label_set_text(vision_status_label, ui_tr(vision_status));
    if(vision_gesture_label) lv_label_set_text(vision_gesture_label, ui_tr(vision_gesture));
    if(vision_detail_label) lv_label_set_text(vision_detail_label, ui_tr(vision_detail));
    if(vision_fps_label) lv_label_set_text(vision_fps_label, vision_fps);
    if(new_frame && vision_preview && vision_preview_dsc.data) {
        lv_image_cache_drop(&vision_preview_dsc);
        lv_image_set_src(vision_preview, &vision_preview_dsc);
        lv_obj_clear_flag(vision_preview, LV_OBJ_FLAG_HIDDEN);
        if(vision_placeholder)
            lv_obj_add_flag(vision_placeholder, LV_OBJ_FLAG_HIDDEN);
    }
}

static void vision_finish(int status)
{
    int code = WIFEXITED(status) ? WEXITSTATUS(status) : -1;

    vision_pid = -1;
    vision_stop_started_us = 0;
    if(!vision_page_active) return;
    if(code == 4) {
        snprintf(vision_status, sizeof(vision_status), "%s", "Camera is busy");
        snprintf(vision_detail, sizeof(vision_detail), "%s",
                 "Close other camera features first.");
    } else {
        snprintf(vision_status, sizeof(vision_status), "%s", "Recognition failed");
        snprintf(vision_detail, sizeof(vision_detail), "%s",
                 "Leave this page and open it again to retry.");
    }
}

static void vision_timer_cb(lv_timer_t *timer)
{
    int status;
    pid_t result;
    int new_frame = 0;
    (void)timer;

    if(vision_pid > 0) {
        if(vision_stop_started_us &&
           ui_monotonic_us() - vision_stop_started_us > 2000000ULL) {
            kill(-vision_pid, SIGKILL);
            vision_stop_started_us = 0;
        }
        result = waitpid(vision_pid, &status, WNOHANG);
        if(result > 0) vision_finish(status);
    }
    if(vision_page_active && vision_pid > 0)
        new_frame = vision_load_live_frame();
    if(vision_status_label) vision_update_ui(new_frame);
    if(new_frame) app_request_fast_refresh();
    if(!vision_page_active && vision_pid <= 0 && vision_timer) {
        lv_timer_delete(vision_timer);
        vision_timer = NULL;
    }
}

static lv_obj_t *vision_segment(lv_obj_t *parent, int x, int y, int w, int h)
{
    lv_obj_t *segment = lv_obj_create(parent);
    lv_obj_set_pos(segment, x, y);
    lv_obj_set_size(segment, w, h);
    lv_obj_set_style_radius(segment, 5, 0);
    lv_obj_set_style_border_width(segment, 0, 0);
    lv_obj_set_style_bg_color(segment, lv_color_hex(0x20A4F3), 0);
    lv_obj_set_style_shadow_width(segment, 12, 0);
    lv_obj_set_style_shadow_color(segment, lv_color_hex(0x20A4F3), 0);
    lv_obj_set_style_shadow_opa(segment, LV_OPA_30, 0);
    lv_obj_clear_flag(segment, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(segment, LV_OBJ_FLAG_HIDDEN);
    return segment;
}

static void vision_create_digit(lv_obj_t *parent, int width)
{
    int base_x = (width - 188) / 2;

    vision_segments[0] = vision_segment(parent, base_x + 24, 0, 140, 22);
    vision_segments[1] = vision_segment(parent, base_x + 164, 18, 22, 92);
    vision_segments[2] = vision_segment(parent, base_x + 164, 122, 22, 92);
    vision_segments[3] = vision_segment(parent, base_x + 24, 210, 140, 22);
    vision_segments[4] = vision_segment(parent, base_x, 122, 22, 92);
    vision_segments[5] = vision_segment(parent, base_x, 18, 22, 92);
    vision_segments[6] = vision_segment(parent, base_x + 24, 105, 140, 22);
    vision_digit_placeholder = ui_label(parent, "--", &lv_font_montserrat_48,
                                        0x344454);
    lv_obj_center(vision_digit_placeholder);
}

void ui_ai_demo_cleanup(void)
{
    vision_page_active = 0;
    if(vision_pid > 0 && !vision_stop_started_us) {
        kill(-vision_pid, SIGTERM);
        vision_stop_started_us = ui_monotonic_us();
    }
    vision_status_label = NULL;
    vision_gesture_label = NULL;
    vision_detail_label = NULL;
    vision_fps_label = NULL;
    vision_preview = NULL;
    vision_placeholder = NULL;
    vision_digit_placeholder = NULL;
    memset(vision_segments, 0, sizeof(vision_segments));
    if(vision_timer && vision_pid <= 0) {
        lv_timer_delete(vision_timer);
        vision_timer = NULL;
    }
}

void ui_ai_demo_create(lv_obj_t *scr)
{
    int landscape = ui_is_landscape();
    int margin = landscape ? 44 : 24;
    int body_w = ui_screen_width();
    int panel_h = ui_body_height(144) - 40;
    int left_w = landscape ? 340 : body_w - 48;
    int preview_x = landscape ? margin + left_w + 24 : margin;
    int preview_y = landscape ? 20 : 498;
    int preview_panel_w = landscape ? body_w - preview_x - margin : body_w - 48;
    int preview_panel_h;
    lv_obj_t *body;
    lv_obj_t *panel;
    lv_obj_t *digit_area;
    lv_obj_t *label;

    if(panel_h > 536) panel_h = 536;
    if(panel_h < 440) panel_h = 440;
    preview_panel_h = landscape ? panel_h : 382;
    vision_page_active = 1;

    ui_create_header(scr, "Number Gesture");
    body = ui_page_body(scr, 144);
    lv_obj_set_style_bg_color(body, lv_color_hex(0x0B1016), 0);
    lv_obj_set_style_radius(body, 0, 0);
    lv_obj_set_style_border_width(body, 0, 0);
    lv_obj_set_style_pad_all(body, 0, 0);
    if(landscape) lv_obj_clear_flag(body, LV_OBJ_FLAG_SCROLLABLE);

    panel = ui_panel(body, margin, 20, left_w, landscape ? panel_h : 454);
    lv_obj_set_style_bg_color(panel, lv_color_hex(0x121923), 0);
    label = ui_label(panel, "Recognized number", &lv_font_montserrat_20, 0x9AA4AF);
    lv_obj_set_width(label, left_w - 36);
    lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(label, LV_ALIGN_TOP_LEFT, 0, 0);
    vision_gesture_label = ui_label(panel, vision_gesture,
                                    &lv_font_montserrat_24, 0xF2F5F8);
    lv_obj_set_width(vision_gesture_label, left_w - 36);
    lv_obj_set_style_text_align(vision_gesture_label, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(vision_gesture_label, LV_ALIGN_TOP_LEFT, 0, 32);

    digit_area = lv_obj_create(panel);
    lv_obj_set_pos(digit_area, 0, 72);
    lv_obj_set_size(digit_area, left_w - 36, 234);
    lv_obj_set_style_bg_opa(digit_area, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(digit_area, 0, 0);
    lv_obj_set_style_pad_all(digit_area, 0, 0);
    lv_obj_clear_flag(digit_area, LV_OBJ_FLAG_SCROLLABLE);
    vision_create_digit(digit_area, left_w - 36);

    vision_status_label = ui_label(panel, vision_status,
                                   &lv_font_montserrat_16, 0x25C281);
    lv_obj_set_width(vision_status_label, left_w - 36);
    lv_obj_set_style_text_align(vision_status_label, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(vision_status_label, LV_ALIGN_TOP_LEFT, 0, 322);
    vision_detail_label = ui_label(panel, vision_detail,
                                   &lv_font_montserrat_14, 0x9AA4AF);
    lv_obj_set_width(vision_detail_label, left_w - 36);
    lv_obj_set_style_text_align(vision_detail_label, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_long_mode(vision_detail_label, LV_LABEL_LONG_WRAP);
    lv_obj_align(vision_detail_label, LV_ALIGN_TOP_LEFT, 0, 352);

    panel = ui_panel(body, preview_x, preview_y, preview_panel_w, preview_panel_h);
    lv_obj_set_style_bg_color(panel, lv_color_hex(0x121923), 0);
    label = ui_label(panel, "Live recognition", &lv_font_montserrat_20, 0xF2F5F8);
    lv_obj_align(label, LV_ALIGN_TOP_LEFT, 0, 0);
    vision_fps_label = ui_label(panel, vision_fps, &lv_font_montserrat_14, 0x63C7FF);
    lv_obj_align(vision_fps_label, LV_ALIGN_TOP_RIGHT, 0, 4);

    vision_preview_w = preview_panel_w - 36;
    vision_preview_h = preview_panel_h - 72;
    vision_preview = lv_image_create(panel);
    lv_obj_set_size(vision_preview, vision_preview_w, vision_preview_h);
    lv_obj_align(vision_preview, LV_ALIGN_TOP_LEFT, 0, 38);
    lv_obj_add_flag(vision_preview, LV_OBJ_FLAG_HIDDEN);

    vision_placeholder = ui_panel(panel, 0, 38, vision_preview_w, vision_preview_h);
    lv_obj_set_style_bg_color(vision_placeholder, lv_color_hex(0x0E151D), 0);
    lv_obj_set_style_border_width(vision_placeholder, 1, 0);
    lv_obj_set_style_border_color(vision_placeholder, lv_color_hex(0x273442), 0);
    label = ui_label(vision_placeholder, "Starting live camera...",
                     &lv_font_montserrat_18, 0x788694);
    lv_obj_center(label);

    if(!vision_timer) vision_timer = lv_timer_create(vision_timer_cb, 200, NULL);
    vision_start();
    vision_update_ui(0);
}
