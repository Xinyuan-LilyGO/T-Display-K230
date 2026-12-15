#ifndef UI_ONLINE_MUSIC_BACKEND_H
#define UI_ONLINE_MUSIC_BACKEND_H
#include "music_subsonic.h"
#include <stdint.h>
#define OM_COVER_SIZE 320
#define OM_COVER_BYTES (OM_COVER_SIZE*OM_COVER_SIZE*2)
typedef enum { OM_IDLE, OM_BUFFERING, OM_PLAYING, OM_PAUSED, OM_ENDED, OM_FAILED } om_play_state;
typedef enum { OM_ORDER, OM_REPEAT_ALL, OM_REPEAT_ONE } om_repeat_mode;
typedef enum { OM_LIBRARY, OM_SEARCH, OM_ALBUM, OM_ARTIST, OM_TEST, OM_SAVE, OM_COVER } om_action;
typedef struct {
    unsigned revision, cover_revision, content_revision;
    int busy, cover_busy, configured, offset, queue_count, index, elapsed, duration, retry_count;
    om_play_state state;
    om_repeat_mode mode;
    ms_error error;
    om_action action, result_action;
    int result_offset;
    ms_result result;
    ms_item current;
} om_view;
void om_init(void);
void om_prepare_exec(void);
void om_cancel_exec(void);
void om_get_view(om_view *);
void om_get_config(ms_config *); /* UI thread; never log returned fields. */
int om_submit(om_action, const char *value, int offset, const ms_config *);
void om_play_album(const ms_result *, int index);
void om_toggle(void);
void om_set_mode(om_repeat_mode);
void om_get_queue(ms_result *);
void om_select(int index);
void om_next(int delta);
void om_seek(int seconds);
void om_stop(void); /* synchronous signal only, no join or I/O */
int om_active(void);
int om_copy_cover(void *pixels, unsigned revision);
/* Nonblocking cache lookup for the current account; copies decoded pixels only.
 * No HTTP, decoder, file I/O or request-generation changes on the UI thread. */
int om_copy_cached_cover(const char *id, void *pixels);
#if K230_PAGE_SMOKE_TEST
/* Opt-in fullswitch trace: event names, indices and monotonic time only. */
void om_cover_test_trace(const char *event, int value);
#endif
/* Early executable entry point: private inherited stdin, never command-line auth. */
int om_stream_worker(void);
#endif
