#include "ui_nrf9151_version_parser.h"

#include <stdio.h>
#include <string.h>

static int expect_version(const char *name, const char *xdfu,
                          const char *xsmver, const char *expected,
                          const char *source)
{
    k230_nrf9151_version_result_t result;
    int rc = k230_nrf9151_parse_application_version(xdfu, xsmver, &result);

    if(!expected) {
        if(rc == 0 || result.version[0] != '\0') {
            fprintf(stderr, "FAIL %s: unexpected version '%s' source=%s\n",
                    name, result.version, result.source_text);
            return 1;
        }
        return 0;
    }
    if(rc != 0 || strcmp(result.version, expected) != 0 ||
       strcmp(result.source_text, source) != 0) {
        fprintf(stderr, "FAIL %s: rc=%d version='%s' source='%s' error='%s'\n",
                name, rc, result.version, result.source_text, result.error);
        return 1;
    }
    return 0;
}

int main(void)
{
    static const char xdfu_b[] =
        "AT#XDFUSTATUS\r\n"
        "#XDFUSTATUS: t-display-k230,91,2.0.0+9,9,1,1,1\r\nOK\r\n";
    static const char xdfu_quoted[] =
        "#XDFUSTATUS: \"t-display-k230\",91,\"2.0.0+9\",9,1,1,1\r\n";
    static const char xsmver_b[] =
        "#XSMVER: \"v1.99.3\",\"3.4.0\",\"k230-dfu-B\"\r\n";
    static const char xsmver_a[] =
        "#XSMVER: \"v1.99.3\",\"3.4.0\",\"k230-dfu-A\"\r\n";
    static const char xsmver_modem_only[] =
        "#XSMVER: \"v1.99.3\",\"3.4.0\"\r\n";
    static const char xdfu_bad[] =
        "#XDFUSTATUS: t-display-k230,91,not-a-version,9,1,1,1\r\n";
    int failures = 0;

    failures += expect_version("xdfustatus-authoritative", xdfu_b, xsmver_b,
                               "2.0.0+9", "XDFUSTATUS.application");
    failures += expect_version("xdfustatus-quoted", xdfu_quoted, NULL,
                               "2.0.0+9", "XDFUSTATUS.application");
    failures += expect_version("xsmver-B-fallback", NULL, xsmver_b,
                               "2.0.0+9", "XSMVER.customer:k230-dfu-B");
    failures += expect_version("xsmver-A-fallback", NULL, xsmver_a,
                               "2.0.0+8", "XSMVER.customer:k230-dfu-A");
    failures += expect_version("modem-version-isolated", NULL,
                               xsmver_modem_only, NULL, NULL);
    failures += expect_version("bad-xdfu-with-known-fallback", xdfu_bad,
                               xsmver_b, "2.0.0+9",
                               "XSMVER.customer:k230-dfu-B");
    failures += expect_version("old-device-without-customer", "ERROR\r\n",
                               xsmver_modem_only, NULL, NULL);
    if(failures != 0) {
        return 1;
    }
    puts("PASS nRF9151 version parser fixtures");
    return 0;
}
