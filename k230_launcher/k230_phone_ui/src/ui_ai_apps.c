#include "ui_theme.h"

#include "ui_ai_apps.h"

#include "ui_i18n.h"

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

#define GESTURE_SCRIPT "/root/app/k230_phone_ui/vision_lab_gesture.sh"
#define GESTURE_RUNTIME "/root/app/k230_phone_ui/k230_gesture_recognizer"
#define HAND_MODEL "/root/app/k230_phone_ui/models/hand_det.kmodel"
#define HANDKP_MODEL "/root/app/k230_phone_ui/models/handkp_det.kmodel"
#define RPS_ICON_DIR "/root/app/k230_phone_ui/icons/rps/"
#define RPS_ROCK_ICON RPS_ICON_DIR "270a.png"
#define RPS_PAPER_ICON RPS_ICON_DIR "270b.png"
#define RPS_SCISSORS_ICON RPS_ICON_DIR "270c.png"
#define PREVIEW_PATH "/tmp/k230_vision_live.rgb565"
#define STATUS_PATH "/tmp/k230_vision_live.status"

static int ai_page_active;
static pid_t ai_pid = -1;
static uint64_t ai_stop_started_us;
static lv_timer_t *ai_timer;
static lv_obj_t *ai_preview;
static lv_obj_t *ai_placeholder;
static lv_obj_t *ai_fps_label;
static uint8_t *ai_pixels;
static size_t ai_pixel_bytes;
static int ai_preview_w;
static int ai_preview_h;
static unsigned ai_last_sequence;
static lv_image_dsc_t ai_preview_dsc;
static lv_obj_t *rps_player_image;

static int ai_resources_ready(void)
{
    return access(GESTURE_SCRIPT, X_OK) == 0 &&
           access(GESTURE_RUNTIME, X_OK) == 0 && access(HAND_MODEL, R_OK) == 0 &&
           access(HANDKP_MODEL, R_OK) == 0 && access(RPS_ROCK_ICON, R_OK) == 0 &&
           access(RPS_PAPER_ICON, R_OK) == 0 &&
           access(RPS_SCISSORS_ICON, R_OK) == 0;
}

static int ai_spawn(void)
{
    char width[16];
    char height[16];
    pid_t pid;

    snprintf(width, sizeof(width), "%d", ai_preview_w);
    snprintf(height, sizeof(height), "%d", ai_preview_h);
    pid = fork();
    if(pid < 0) return -1;
    if(pid == 0) {
        int null_fd = open("/dev/null", O_RDONLY);
        int log_fd = open("/tmp/k230_ai_apps.log",
                          O_CREAT | O_WRONLY | O_TRUNC, 0644);
        setsid();
        if(null_fd >= 0) {
            dup2(null_fd, STDIN_FILENO);
            if(null_fd > STDERR_FILENO) close(null_fd);
        }
        if(log_fd >= 0) {
            dup2(log_fd, STDOUT_FILENO);
            dup2(log_fd, STDERR_FILENO);
            if(log_fd > STDERR_FILENO) close(log_fd);
        }
        execl(GESTURE_SCRIPT, GESTURE_SCRIPT, width, height, (char *)NULL);
        _exit(127);
    }
    ai_pid = pid;
    return 0;
}

static int ai_load_frame(unsigned sequence)
{
    size_t expected = (size_t)ai_preview_w * (size_t)ai_preview_h * 2U;
    struct stat st;
    FILE *fp;
    size_t got;

    if(sequence == 0U || sequence == ai_last_sequence) return 0;
    if(stat(PREVIEW_PATH, &st) != 0 || (size_t)st.st_size != expected) return 0;
    if(ai_pixel_bytes != expected) {
        if(ai_preview_dsc.data) lv_image_cache_drop(&ai_preview_dsc);
        free(ai_pixels);
        ai_pixels = malloc(expected);
        ai_pixel_bytes = ai_pixels ? expected : 0;
    }
    if(!ai_pixels) return 0;
    fp = fopen(PREVIEW_PATH, "rb");
    if(!fp) return 0;
    got = fread(ai_pixels, 1, expected, fp);
    fclose(fp);
    if(got != expected) return 0;
    memset(&ai_preview_dsc, 0, sizeof(ai_preview_dsc));
    ai_preview_dsc.header.magic = LV_IMAGE_HEADER_MAGIC;
    ai_preview_dsc.header.cf = LV_COLOR_FORMAT_RGB565;
    ai_preview_dsc.header.w = ai_preview_w;
    ai_preview_dsc.header.h = ai_preview_h;
    ai_preview_dsc.header.stride = ai_preview_w * 2;
    ai_preview_dsc.data_size = expected;
    ai_preview_dsc.data = ai_pixels;
    ai_last_sequence = sequence;
    return 1;
}

static const char *rps_choice_image(int choice)
{
    if(choice == 0) return RPS_ROCK_ICON;
    if(choice == 1) return RPS_PAPER_ICON;
    return RPS_SCISSORS_ICON;
}

static int rps_gesture_choice(const char *gesture)
{
    if(strcmp(gesture, "fist") == 0) return 0;
    if(strcmp(gesture, "five") == 0) return 1;
    if(strcmp(gesture, "yeah") == 0) return 2;
    return -1;
}

static void rps_set_image(int choice)
{
    if(!rps_player_image) return;
    if(choice >= 0) {
        lv_image_set_src(rps_player_image, rps_choice_image(choice));
        lv_obj_clear_flag(rps_player_image, LV_OBJ_FLAG_HIDDEN);
    } else {
        lv_obj_add_flag(rps_player_image, LV_OBJ_FLAG_HIDDEN);
    }
}

static void rps_update(void)
{
    FILE *fp = fopen(STATUS_PATH, "r");
    unsigned sequence;
    int hands;
    int choice;
    char gesture[32], fps_text[32];
    double fps;
    int new_frame;

    if(!fp) return;
    if(fscanf(fp, "%u %31s %d %lf", &sequence, gesture, &hands, &fps) != 4) {
        fclose(fp);
        return;
    }
    fclose(fp);
    new_frame = ai_load_frame(sequence);
    snprintf(fps_text, sizeof(fps_text), "%.1f fps", fps);
    if(ai_fps_label) lv_label_set_text(ai_fps_label, fps_text);
    choice = rps_gesture_choice(gesture);
    rps_set_image(choice);
    if(new_frame) app_request_fast_refresh();
}

static void ai_update_preview(void)
{
    if(ai_preview && ai_preview_dsc.data) {
        lv_image_cache_drop(&ai_preview_dsc);
        lv_image_set_src(ai_preview, &ai_preview_dsc);
        lv_obj_clear_flag(ai_preview, LV_OBJ_FLAG_HIDDEN);
        if(ai_placeholder) lv_obj_add_flag(ai_placeholder, LV_OBJ_FLAG_HIDDEN);
    }
}

static void ai_timer_cb(lv_timer_t *timer)
{
    int status;
    pid_t result;
    unsigned before = ai_last_sequence;
    (void)timer;

    if(ai_pid > 0) {
        if(ai_stop_started_us &&
           ui_monotonic_us() - ai_stop_started_us > 2000000ULL) {
            kill(-ai_pid, SIGKILL);
            ai_stop_started_us = 0;
        }
        result = waitpid(ai_pid, &status, WNOHANG);
        if(result > 0) {
            ai_pid = -1;
            ai_stop_started_us = 0;
            if(ai_page_active && ai_placeholder) {
                lv_obj_t *label = lv_obj_get_child(ai_placeholder, 0);
                if(label) lv_label_set_text(label, ui_tr("Camera unavailable"));
            }
        }
    }
    if(ai_page_active && ai_pid > 0) {
        rps_update();
        if(ai_last_sequence != before) ai_update_preview();
    }
    if(!ai_page_active && ai_pid <= 0 && ai_timer) {
        lv_timer_delete(ai_timer);
        ai_timer = NULL;
    }
}

static void create_page_base(lv_obj_t *scr, const char *title,
                             lv_obj_t **left_panel)
{
    int landscape = ui_is_landscape();
    int width = ui_screen_width();
    int margin = landscape ? 36 : 24;
    int panel_y = 12;
    int panel_h = landscape ? ui_body_height(144) - 28 : 390;
    int left_w = landscape ? 330 : width - 48;
    int preview_x = landscape ? margin + left_w + 20 : margin;
    int preview_y = landscape ? panel_y : panel_y + panel_h + 18;
    int preview_w = landscape ? width - preview_x - margin : width - 48;
    int preview_h = landscape ? panel_h : 360;
    lv_obj_t *body;
    lv_obj_t *panel;
    lv_obj_t *label;

    ui_create_header(scr, title);
    body = ui_page_body(scr, 144);
    lv_obj_set_style_bg_color(body, lv_color_hex(0x0B1016), 0);
    lv_obj_set_style_border_width(body, 0, 0);
    lv_obj_set_style_radius(body, 0, 0);
    lv_obj_set_style_pad_all(body, 0, 0);
    if(landscape) lv_obj_clear_flag(body, LV_OBJ_FLAG_SCROLLABLE);

    *left_panel = ui_panel(body, margin, panel_y, left_w, panel_h);
    lv_obj_set_style_bg_color(*left_panel, lv_color_hex(0x121923), 0);
    panel = ui_panel(body, preview_x, preview_y, preview_w, preview_h);
    lv_obj_set_style_bg_color(panel, lv_color_hex(0x121923), 0);
    label = ui_label(panel, "Live camera", &lv_font_montserrat_18, 0xF2F5F8);
    lv_obj_align(label, LV_ALIGN_TOP_LEFT, 0, 0);
    ai_fps_label = ui_label(panel, "-- fps", &lv_font_montserrat_14, 0x63C7FF);
    lv_obj_align(ai_fps_label, LV_ALIGN_TOP_RIGHT, 0, 3);
    ai_preview_w = preview_w - 36;
    ai_preview_h = preview_h - 66;
    ai_preview = lv_image_create(panel);
    lv_obj_set_size(ai_preview, ai_preview_w, ai_preview_h);
    lv_obj_align(ai_preview, LV_ALIGN_TOP_LEFT, 0, 34);
    lv_obj_add_flag(ai_preview, LV_OBJ_FLAG_HIDDEN);
    ai_placeholder = lv_obj_create(panel);
    lv_obj_set_size(ai_placeholder, ai_preview_w, ai_preview_h);
    lv_obj_align(ai_placeholder, LV_ALIGN_TOP_LEFT, 0, 34);
    lv_obj_set_style_bg_color(ai_placeholder, lv_color_hex(0x0E151D), 0);
    lv_obj_set_style_border_color(ai_placeholder, lv_color_hex(0x273442), 0);
    lv_obj_set_style_border_width(ai_placeholder, 1, 0);
    label = ui_label(ai_placeholder, "Starting live camera...",
                     &lv_font_montserrat_18, 0x788694);
    lv_obj_center(label);
}

static void ai_start(void)
{
    int status;
    int tries;

    if(ai_pid > 0) {
        kill(-ai_pid, SIGTERM);
        for(tries = 0; tries < 10; tries++) {
            if(waitpid(ai_pid, &status, WNOHANG) == ai_pid) break;
            usleep(50000);
        }
        if(tries == 10) {
            kill(-ai_pid, SIGKILL);
            waitpid(ai_pid, &status, 0);
        }
        ai_pid = -1;
        ai_stop_started_us = 0;
    }
    ai_page_active = 1;
    ai_last_sequence = 0;
    if(!ai_resources_ready()) {
        if(ai_placeholder) {
            lv_obj_t *label = lv_obj_get_child(ai_placeholder, 0);
            if(label) lv_label_set_text(label, ui_tr("AI resources missing"));
        }
        return;
    }
    if(ai_spawn() != 0 && ai_placeholder) {
        lv_obj_t *label = lv_obj_get_child(ai_placeholder, 0);
        if(label) lv_label_set_text(label, ui_tr("Unable to start"));
        return;
    }
    if(!ai_timer) ai_timer = lv_timer_create(ai_timer_cb, 150, NULL);
}

void ui_ai_apps_cleanup(void)
{
    ai_page_active = 0;
    if(ai_pid > 0 && !ai_stop_started_us) {
        kill(-ai_pid, SIGTERM);
        ai_stop_started_us = ui_monotonic_us();
    }
    ai_preview = NULL;
    ai_placeholder = NULL;
    ai_fps_label = NULL;
    rps_player_image = NULL;
    if(ai_timer && ai_pid <= 0) {
        lv_timer_delete(ai_timer);
        ai_timer = NULL;
    }
}

void ui_ai_rps_create(lv_obj_t *scr)
{
    lv_obj_t *panel;
    create_page_base(scr, "Rock Paper Scissors", &panel);
    rps_player_image = lv_image_create(panel);
    lv_image_set_scale(rps_player_image, 900);
    lv_obj_align(rps_player_image, LV_ALIGN_CENTER, 0, 0);
    lv_obj_add_flag(rps_player_image, LV_OBJ_FLAG_HIDDEN);
    ai_start();
}
