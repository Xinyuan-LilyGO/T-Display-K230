#ifndef MUSIC_SUBSONIC_H
#define MUSIC_SUBSONIC_H
#include <stddef.h>
#define MS_MAX_ITEMS 200
#define MS_ID 192
#define MS_TEXT 192
#define MS_RESPONSE_MAX (2u * 1024u * 1024u)
typedef enum { MS_OK, MS_CONFIG, MS_NETWORK, MS_AUTH, MS_PROTOCOL, MS_LIMIT, MS_CANCELLED, MS_STORAGE } ms_error;
typedef enum { MS_SONG, MS_ALBUM, MS_ARTIST } ms_kind;
typedef struct { char url[512], user[128], password[256]; } ms_config;
typedef struct {
    ms_kind kind;
    char id[MS_ID], title[MS_TEXT], artist[MS_TEXT], album[MS_TEXT];
    char album_id[MS_ID], cover[MS_ID];
    int duration, track, count;
} ms_item;
typedef struct { ms_item items[MS_MAX_ITEMS]; int count, full; ms_item parent; } ms_result;
typedef int (*ms_cancel_fn)(void *);
typedef size_t (*ms_write_fn)(char *, size_t, size_t, void *);
int ms_config_valid(const ms_config *cfg);
ms_error ms_parse(const char *json, size_t length, const char *method, ms_result *out);
ms_error ms_request(const ms_config *, const char *method, const char *params, ms_result *, ms_cancel_fn, void *);
ms_error ms_transfer(const ms_config *, const char *method, const char *params, ms_write_fn, void *, ms_cancel_fn, void *, long timeout);
/* Percent-encode a single value, never a complete query. Returns false on overflow. */
int ms_encode(const char *, char *, size_t);
const char *ms_error_text(ms_error);
void ms_erase(void *, size_t);
#endif
