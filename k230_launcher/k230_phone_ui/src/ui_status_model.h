#ifndef UI_STATUS_MODEL_H
#define UI_STATUS_MODEL_H
#include <stddef.h>
#include <stdint.h>
#include <time.h>
#ifdef __cplusplus
extern "C" {
#endif
#define UI_NOTIFICATION_CAPACITY 24
#define UI_NOTIFICATION_SOURCE_MAX 48
#define UI_NOTIFICATION_TEXT_MAX 384
typedef struct {
    uint64_t sequence;
    time_t timestamp;
    int unread;
    char source[UI_NOTIFICATION_SOURCE_MAX];
    char text[UI_NOTIFICATION_TEXT_MAX];
} ui_notification_t;
/* Producer safe, bounded storage. No LVGL calls from event producers. */
void ui_notification_post(const char *source,const char *text);
size_t ui_notification_snapshot(ui_notification_t *out,size_t capacity,unsigned *generation);
void ui_notification_clear(void);
void ui_notification_mark_read(void);
unsigned ui_notification_unread(void);
#ifdef __cplusplus
}
#endif
#endif
