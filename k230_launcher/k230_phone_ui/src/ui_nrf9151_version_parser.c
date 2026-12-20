#include "ui_nrf9151_version_parser.h"

#include <ctype.h>
#include <stdio.h>
#include <string.h>

static void version_set_text(char *dst, size_t dst_len, const char *value)
{
    if(!dst || dst_len == 0U) {
        return;
    }
    snprintf(dst, dst_len, "%s", value ? value : "");
}

static void version_trim(char *text)
{
    char *start;
    size_t len;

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
    while(len > 0U && isspace((unsigned char)text[len - 1U])) {
        text[--len] = '\0';
    }
}

static int version_line_with_marker(const char *response, const char *marker,
                                    char *line, size_t line_len)
{
    const char *cursor;

    if(!response || !marker || !line || line_len == 0U) {
        return -1;
    }
    cursor = response;
    while(*cursor) {
        const char *end = strchr(cursor, '\n');
        size_t length = end ? (size_t)(end - cursor) : strlen(cursor);

        if(length >= line_len) {
            length = line_len - 1U;
        }
        memcpy(line, cursor, length);
        line[length] = '\0';
        version_trim(line);
        {
            const char *marker_pos = strstr(line, marker);

            if(marker_pos &&
               (marker_pos[strlen(marker)] == ':' ||
                marker_pos[strlen(marker)] == '=')) {
                return 0;
            }
        }
        if(!end) {
            break;
        }
        cursor = end + 1;
    }
    return -1;
}

static int version_csv_field(const char *line, unsigned int wanted,
                             char *out, size_t out_len)
{
    const char *cursor;
    unsigned int index = 0U;

    if(!line || !out || out_len == 0U) {
        return -1;
    }
    out[0] = '\0';
    cursor = strchr(line, ':');
    if(cursor) {
        cursor++;
    } else {
        cursor = strchr(line, '=');
        if(cursor) {
            cursor++;
        } else {
            return -1;
        }
    }

    while(*cursor) {
        const char *start;
        const char *end;
        int quoted = 0;
        size_t length;

        while(*cursor == ' ' || *cursor == '\t' || *cursor == ',') {
            if(*cursor == ',') {
                index++;
            }
            cursor++;
        }
        if(!*cursor) {
            break;
        }
        start = cursor;
        if(*cursor == '"') {
            quoted = 1;
            start++;
            cursor++;
            while(*cursor && *cursor != '"') {
                cursor++;
            }
            end = cursor;
            if(*cursor == '"') {
                cursor++;
            }
        } else {
            while(*cursor && *cursor != ',') {
                cursor++;
            }
            end = cursor;
        }
        length = (size_t)(end - start);
        if(index == wanted) {
            if(length >= out_len) {
                length = out_len - 1U;
            }
            memcpy(out, start, length);
            out[length] = '\0';
            version_trim(out);
            (void)quoted;
            return out[0] ? 0 : -1;
        }
        while(*cursor && *cursor != ',') {
            cursor++;
        }
        if(*cursor == ',') {
            cursor++;
            index++;
        }
    }
    return -1;
}

static int version_is_semver(const char *text)
{
    const char *cursor;
    unsigned int components = 0U;

    if(!text || !isdigit((unsigned char)text[0])) {
        return 0;
    }
    cursor = text;
    while(*cursor && components < 3U) {
        if(!isdigit((unsigned char)*cursor)) {
            return 0;
        }
        while(isdigit((unsigned char)*cursor)) {
            cursor++;
        }
        components++;
        if(components == 3U) {
            break;
        }
        if(*cursor != '.') {
            return 0;
        }
        cursor++;
    }
    if(components != 3U) {
        return 0;
    }
    if(*cursor == '+') {
        cursor++;
        if(!*cursor) {
            return 0;
        }
        while(*cursor) {
            if(!(isalnum((unsigned char)*cursor) || *cursor == '.' ||
                 *cursor == '-')) {
                return 0;
            }
            cursor++;
        }
    } else if(*cursor && *cursor != '-') {
        return 0;
    } else if(*cursor == '-') {
        cursor++;
        if(!*cursor) {
            return 0;
        }
        while(*cursor) {
            if(!(isalnum((unsigned char)*cursor) || *cursor == '.' ||
                 *cursor == '-')) {
                return 0;
            }
            cursor++;
        }
    }
    return 1;
}

static void version_result_init(k230_nrf9151_version_result_t *result)
{
    memset(result, 0, sizeof(*result));
    result->source = K230_NRF9151_VERSION_NONE;
    version_set_text(result->source_text, sizeof(result->source_text),
                     "unavailable");
    version_set_text(result->error, sizeof(result->error),
                     "no application version response");
}

int k230_nrf9151_parse_application_version(
    const char *xdfu_response, const char *xsmver_response,
    k230_nrf9151_version_result_t *result)
{
    char line[256];
    char field[96];

    if(!result) {
        return -1;
    }
    version_result_init(result);

    if(version_line_with_marker(xdfu_response, "#XDFUSTATUS", line,
                                sizeof(line)) == 0) {
        if(version_csv_field(line, 2U, field, sizeof(field)) == 0 &&
           version_is_semver(field)) {
            result->found = 1;
            result->source = K230_NRF9151_VERSION_XDFUSTATUS;
            version_set_text(result->version, sizeof(result->version), field);
            version_set_text(result->source_text, sizeof(result->source_text),
                             "XDFUSTATUS.application");
            result->error[0] = '\0';
            return 0;
        }
        version_set_text(result->error, sizeof(result->error),
                         "XDFUSTATUS application field malformed");
        version_set_text(result->source_text, sizeof(result->source_text),
                         "XDFUSTATUS.error");
    }

    if(version_line_with_marker(xsmver_response, "#XSMVER", line,
                                sizeof(line)) == 0 &&
       version_csv_field(line, 2U, field, sizeof(field)) == 0) {
        if(strcmp(field, "k230-dfu-A") == 0) {
            result->found = 1;
            result->source = K230_NRF9151_VERSION_XSMVER_MAPPING;
            version_set_text(result->version, sizeof(result->version),
                             "2.0.0+8");
            version_set_text(result->source_text, sizeof(result->source_text),
                             "XSMVER.customer:k230-dfu-A");
            result->error[0] = '\0';
            return 0;
        }
        if(strcmp(field, "k230-dfu-B") == 0) {
            result->found = 1;
            result->source = K230_NRF9151_VERSION_XSMVER_MAPPING;
            version_set_text(result->version, sizeof(result->version),
                             "2.0.0+9");
            version_set_text(result->source_text, sizeof(result->source_text),
                             "XSMVER.customer:k230-dfu-B");
            result->error[0] = '\0';
            return 0;
        }
        version_set_text(result->error, sizeof(result->error),
                         "XSMVER customer field is not a known K230 image");
        version_set_text(result->source_text, sizeof(result->source_text),
                         "XSMVER.error");
    } else if(version_line_with_marker(xsmver_response, "#XSMVER", line,
                                       sizeof(line)) == 0) {
        version_set_text(result->error, sizeof(result->error),
                         "XSMVER customer field absent; modem version ignored");
        version_set_text(result->source_text, sizeof(result->source_text),
                         "XSMVER.error");
    }
    return -1;
}
