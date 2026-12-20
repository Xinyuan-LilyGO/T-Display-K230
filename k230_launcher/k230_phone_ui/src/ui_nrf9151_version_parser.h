#ifndef K230_PHONE_UI_NRF9151_VERSION_PARSER_H
#define K230_PHONE_UI_NRF9151_VERSION_PARSER_H

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    K230_NRF9151_VERSION_NONE = 0,
    K230_NRF9151_VERSION_XDFUSTATUS,
    K230_NRF9151_VERSION_XSMVER_MAPPING,
} k230_nrf9151_version_source_t;

typedef struct {
    int found;
    k230_nrf9151_version_source_t source;
    char version[64];
    char source_text[32];
    char error[128];
} k230_nrf9151_version_result_t;

/* Resolve the nRF9151 application version without treating modem or Serial
 * Modem versions as the application version. XDFUSTATUS is authoritative,
 * and the XSMVER customer field is retained as a compatibility fallback for
 * known K230 A/B images. */
int k230_nrf9151_parse_application_version(
    const char *xdfu_response, const char *xsmver_response,
    k230_nrf9151_version_result_t *result);

#ifdef __cplusplus
}
#endif

#endif
