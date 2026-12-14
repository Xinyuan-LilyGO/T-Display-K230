#ifndef UI_STATUS_SHADE_H
#define UI_STATUS_SHADE_H

#include <stdint.h>
#include <lvgl/lvgl.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Stable, dedicated GNSS owner used by the control-center quick toggle. */
#define UI_STATUS_SHADE_GNSS_OWNER "status-shade"

/* Startup / shutdown (LVGL thread) */
void ui_status_shade_init(void);
void ui_status_shade_shutdown(void);

/* Raw touch feed from the touch trace thread. Returns 1 while the shade
 * owns the current touch sequence, in which case edge-back must skip it. */
int ui_status_shade_raw_touch(int pressed, int32_t x, int32_t y);
int ui_status_shade_gesture_active(void);
/* LVGL indev wrapper: swallow events inside the post-gesture window so a
 * claimed drag/cancel never clicks through to objects below. */
int ui_status_shade_touch_blocked(void);

/* Main loop / LVGL thread */
void ui_status_shade_poll(void);
/* Rebuild shade geometry after the current event has finished. */
void ui_status_shade_theme_changed(void);
void ui_status_shade_force_close(void);
int ui_status_shade_handle_back(void);
int ui_status_shade_is_open(void);
int ui_status_shade_enabled(void);

/* Event hooks, safe from any thread (the notification model synchronizes
 * internally and the shade UI refresh happens on the LVGL thread). */
void ui_status_shade_note_ble_state(const char *state, const char *detail);
void ui_status_shade_note_meshtastic_rx(const char *line);
void ui_status_shade_note_screenshot(int ok, const char *detail);

#ifdef __cplusplus
}
#endif

#endif
