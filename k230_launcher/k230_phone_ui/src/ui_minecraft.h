#ifndef UI_MINECRAFT_H
#define UI_MINECRAFT_H
#include <lvgl/lvgl.h>
/* Native pixel artwork and an object-owned, clipped home-only chase. */
void ui_minecraft_wallpaper(lv_event_t *e);
void ui_minecraft_status(lv_event_t *e);
void ui_minecraft_dashboard(lv_event_t *e);
void ui_minecraft_grid(lv_event_t *e);
void ui_minecraft_icon(lv_event_t *e);
uint32_t ui_minecraft_ink(int index);
void ui_minecraft_home_bind(lv_obj_t *page, lv_obj_t *dashboard,
                            lv_obj_t *weather, lv_obj_t *temperature, lv_obj_t *city);
void ui_minecraft_home_leave(void);
void ui_minecraft_apply(void);
void ui_minecraft_grid_label(lv_obj_t *label);
/* Deterministic timeline, also used by the headless lifecycle/trajectory test.
 * Coordinates are screen-relative; negative x is intentional. */
typedef struct { int x, direction, frame, visible; } ui_minecraft_actor_t;
typedef struct {
    ui_minecraft_actor_t steve, pig, creeper, ocelot;
    unsigned phase;
} ui_minecraft_pose_t;
uint32_t ui_minecraft_cycle_ms(int right);
void ui_minecraft_pose(uint32_t elapsed_ms, int right, ui_minecraft_pose_t *pose);
#endif
