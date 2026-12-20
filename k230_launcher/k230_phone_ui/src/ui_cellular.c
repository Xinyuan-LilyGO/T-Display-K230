#include "ui_theme.h"

#include "ui_cellular.h"

#include "ui_i18n.h"
#include "ui_haptic.h"
#include "ui_icons.h"
#include "ui_input.h"
#include "ui_nrf9151_manager.h"
#include "ui_settings.h"

#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <gpiod.h>
#include <math.h>
#include <pthread.h>
#include <stdint.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/select.h>
#include <termios.h>
#include <time.h>
#include <unistd.h>

#define NRF9151_UART_DEV K230_NRF9151_UART_DEV
#define NRF9151_UART_BAUD B115200
#define NRF9151_EN_GPIO 2U
#define NRF9151_EN_CONTROL_ENABLED 1
#define K230_IOMUX_BASE 0x91105000UL
#define K230_IOMUX_SIZE 0x1000UL
#define K230_IOMUX_IO2_OFFSET (2U * 4U)
#define K230_IOMUX_IO28_OFFSET (28U * 4U)
#define K230_IOMUX_IO29_OFFSET (29U * 4U)
#define K230_IOMUX_IO50_OFFSET (50U * 4U)
#define K230_IOMUX_IO51_OFFSET (51U * 4U)
#define K230_IOMUX_FUNC_MASK (0x7U << 11)
#define K230_IOMUX_FUNC_ALT0 (0U << 11)
#define K230_IOMUX_FUNC_ALT2 (2U << 11)
#define K230_IOMUX_IE_BIT (1U << 8)
#define K230_IOMUX_OE_BIT (1U << 7)
#define K230_IOMUX_PU_BIT (1U << 6)
#define K230_IOMUX_PD_BIT (1U << 5)
#define K230_IOMUX_ST_BIT (1U << 0)
#define K230_IOMUX_DS_MASK (0xFU << 1)
#define K230_IOMUX_DS_8MA (8U << 1)
#define NRF9151_LOG_MAX 4096
#define NRF9151_LOG_VIEW_MAX 4096
#define NRF9151_HTTP_BODY_MAX 2048
#define NRF9151_RESULT_TEXT_MAX 3072
#define NRF9151_TEST_LOG "/tmp/k230_nrf9151_test.log"
#define NRF9151_CMD_TIMEOUT_US 1800000ULL
#define NRF9151_NMEA_READ_SECONDS 15U
#define NRF9151_FULL_TEST_NMEA_SECONDS 20U
#define NRF9151_LTE_PING_READ_SECONDS 12U
#define NRF9151_NMEA_LINE_MAX 192
#define NRF9151_UART_LINE_MAX 512
#define NRF9151_MAX_SATS 48
#define NRF9151_SAT_TEXT_MAX 2048
#define NRF9151_CN0_BAR_MAX 32
#define NRF9151_SKY_DOT_MAX 24
#define NRF9151_CN0_MAX 60
#define NRF9151_PI 3.14159265358979323846

typedef enum {
    CELLULAR_ACTION_LINK = 0,
    CELLULAR_ACTION_SIM,
    CELLULAR_ACTION_LTE_STATUS,
    CELLULAR_ACTION_LTE_GNSS_MODE,
    CELLULAR_ACTION_GNSS_START,
    CELLULAR_ACTION_GNSS_STATUS,
    CELLULAR_ACTION_GNSS_NMEA,
    CELLULAR_ACTION_GNSS_STOP,
    CELLULAR_ACTION_FULL_TEST,
    CELLULAR_ACTION_HTTP_GET,
    CELLULAR_ACTION_HTTP_POST,
    CELLULAR_ACTION_MQTT_TEST,
    CELLULAR_ACTION_MQTT_CONNECT,
    CELLULAR_ACTION_MQTT_DISCONNECT,
    CELLULAR_ACTION_MQTT_SUBSCRIBE,
    CELLULAR_ACTION_MQTT_UNSUBSCRIBE,
    CELLULAR_ACTION_MQTT_PUBLISH,
    CELLULAR_ACTION_MQTT_POLL,
} cellular_action_t;

typedef enum {
    CELLULAR_PAGE_HOME = 0,
    CELLULAR_PAGE_MODEM,
    CELLULAR_PAGE_GNSS,
    CELLULAR_PAGE_HTTP,
    CELLULAR_PAGE_MQTT,
} cellular_page_t;

typedef struct {
    cellular_action_t action;
    unsigned int generation;
} cellular_worker_ctx_t;

typedef struct {
    char talker[3];
    int prn;
    int elevation;
    int azimuth;
    int cn0;
    uint64_t last_seen_us;
    int valid;
} cellular_satellite_t;

typedef struct {
    lv_obj_t *column;
    lv_obj_t *value;
    lv_obj_t *track;
    lv_obj_t *fill;
    lv_obj_t *label;
} cellular_cn0_bar_t;

typedef struct {
    lv_obj_t *dot;
    lv_obj_t *label;
} cellular_sky_dot_t;

typedef struct {
    int gps;
    int beidou;
    int galileo;
    int glonass;
    int qzss;
    int navic;
    int mixed;
    int other;
} cellular_constellation_counts_t;

static const char *const cellular_link_cmds[] = {
    "AT",
    "AT+CMEE=1",
    "AT+CGSN",
    "AT+CGMR",
};

static const char *const cellular_sim_cmds[] = {
    "AT",
    "AT+CMEE=1",
    "AT+CFUN=1",
    "AT%XSIM=1",
    "AT%XSIM?",
    "AT+CPIN?",
    "AT%XICCID",
    "AT+CIMI",
    "AT+CRSM=176,12258,0,0,10",
};

static const char *const cellular_lte_status_cmds[] = {
    "AT",
    "AT+CMEE=1",
    "AT%XSIM=1",
    "AT%XSIM?",
    "AT+CPIN?",
    "AT+CFUN?",
    "AT%XSYSTEMMODE?",
    "AT+CEREG=5",
    "AT+CEREG?",
    "AT+CESQ",
    "AT%XMONITOR",
    "AT+COPS?",
    "AT+CGATT?",
    "AT+CGACT?",
    "AT+CGPADDR",
    "AT+CGDCONT?",
    "AT#XPING=\"223.5.5.5\",32,5000,3,1000",
};

static const char *const cellular_lte_gnss_mode_cmds[] = {
    "AT",
    "AT+CMEE=1",
    "AT%XSIM=1",
    "AT+CFUN=1",
    "AT+CEREG=5",
    "AT%XSIM?",
    "AT+CPIN?",
    "AT%XSYSTEMMODE?",
    "AT+CEREG?",
    "AT+CESQ",
    "AT%XMONITOR",
    "AT+CGATT?",
    "AT+CGACT?",
    "AT+CGPADDR",
};

static const char *const cellular_gnss_start_cmds[] = {
    "AT+CFUN=31",
    "AT%XSYSTEMMODE?",
    "AT#XNMEA=1",
    "AT#XGNSS=1,0,0,0",
};

static const char *const cellular_gnss_status_cmds[] = {
    "AT#XGNSS?",
    "AT#XNMEA?",
    "AT%XSYSTEMMODE?",
};

static const char *const cellular_gnss_stop_cmds[] = {
    "AT#XGNSS=0",
    "AT#XNMEA=0",
};

static lv_obj_t *cellular_status_label;
static lv_obj_t *cellular_root_page;
static lv_obj_t *cellular_modem_page;
static lv_obj_t *cellular_gnss_page;
static lv_obj_t *cellular_http_page;
static lv_obj_t *cellular_link_label;
static lv_obj_t *cellular_sim_label;
static lv_obj_t *cellular_lte_label;
static lv_obj_t *cellular_gnss_label;
static lv_obj_t *cellular_imei_label;
static lv_obj_t *cellular_network_label;
static lv_obj_t *cellular_modem_detail_label;
static lv_obj_t *cellular_modem_chip_label;
static lv_obj_t *cellular_modem_signal_label;
static lv_obj_t *cellular_modem_sim_label;
static lv_obj_t *cellular_modem_imei_label;
static lv_obj_t *cellular_modem_firmware_label;
static lv_obj_t *cellular_modem_application_label;
static lv_obj_t *cellular_modem_operator_label;
static lv_obj_t *cellular_modem_ip_label;
static lv_obj_t *cellular_modem_apn_label;
static lv_obj_t *cellular_modem_pdp_label;
static lv_obj_t *cellular_modem_packet_label;
static lv_obj_t *cellular_modem_lte_label;
static lv_obj_t *cellular_modem_uart_label;
static lv_obj_t *cellular_menu_modem_value;
static lv_obj_t *cellular_menu_gnss_value;
static lv_obj_t *cellular_menu_http_value;
static lv_obj_t *cellular_menu_mqtt_value;
static lv_obj_t *cellular_http_get_label;
static lv_obj_t *cellular_http_post_label;
static lv_obj_t *cellular_gps_label;
static lv_obj_t *cellular_ttff_label;
static lv_obj_t *cellular_sat_chart;
static lv_obj_t *cellular_sat_label;
static lv_obj_t *cellular_gnss_position_label;
static lv_obj_t *cellular_gnss_precision_label;
static lv_obj_t *cellular_gnss_motion_label;
static lv_obj_t *cellular_gnss_time_label;
static lv_obj_t *cellular_gnss_signal_summary_label;
static lv_obj_t *cellular_gnss_cno_stats_label;
static lv_obj_t *cellular_sky_plot_panel;
static lv_obj_t *cellular_sky_plot_disc;
static lv_obj_t *cellular_sky_plot_empty_label;
static lv_obj_t *cellular_log_label;
static lv_obj_t *cellular_cno_button;
static lv_obj_t *cellular_check_panel;
static lv_obj_t *cellular_check_dialog;
static lv_obj_t *cellular_check_spinner;
static lv_obj_t *cellular_check_label;
static lv_obj_t *cellular_result_panel;
static lv_obj_t *cellular_mqtt_panel;
static lv_obj_t *cellular_mqtt_status_label;
static lv_obj_t *cellular_mqtt_broker_label;
static lv_obj_t *cellular_mqtt_topic_label;
static lv_obj_t *cellular_mqtt_payload_label;
static lv_obj_t *cellular_mqtt_log_label;
static cellular_cn0_bar_t cellular_cn0_bars[NRF9151_CN0_BAR_MAX];
static cellular_sky_dot_t cellular_sky_dots[NRF9151_SKY_DOT_MAX];
static lv_timer_t *cellular_timer;

static pthread_mutex_t cellular_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_mutex_t cellular_uart_owner_lock = PTHREAD_MUTEX_INITIALIZER;
static int cellular_worker_active;
static int cellular_cno_monitor_active;
static uint64_t cellular_last_modem_refresh_request_us;
static int cellular_cno_monitor_stop;
static int cellular_manager_gnss_started;
static int cellular_page_active;
static cellular_page_t cellular_current_page = CELLULAR_PAGE_HOME;
static int cellular_check_was_active;
static unsigned int cellular_action_generation;
static char cellular_running_title[64] = "LTE";
static uint64_t cellular_check_hide_us;
static int cellular_result_pending;
static int cellular_result_ok;
static int cellular_mqtt_page_open;
static int cellular_mqtt_connected;
static int cellular_mqtt_disconnect_pending;
static uint64_t cellular_mqtt_last_poll_us;
static char cellular_result_title[96];
static char cellular_result_message[NRF9151_RESULT_TEXT_MAX];
static char cellular_status[160] = "Ready";
static char cellular_link_status[160] = "Not tested";
static char cellular_sim_status[160] = "Not tested";
static char cellular_lte_status[160] = "Not tested";
static char cellular_gnss_status[160] = "Not tested";
static char cellular_imei_status[96] = "--";
static char cellular_operator_status[96] = "--";
static char cellular_ip_status[96] = "--";
static char cellular_apn_status[96] = "--";
static char cellular_signal_status[128] = "--";
static char cellular_network_status[192] = "-- / --";
static char cellular_gps_status[256] = "Waiting for NMEA";
static char cellular_sat_status[NRF9151_SAT_TEXT_MAX] = "No satellite data";
static char cellular_log[NRF9151_LOG_MAX];
static unsigned int cellular_urc_count;
static unsigned int cellular_nmea_count;
static int cellular_sim_positive_seen;
static int cellular_lte_sim_fault_seen;
static int cellular_led_auto_pending;
static uint64_t cellular_last_uart_us;
static char cellular_last_nmea[NRF9151_NMEA_LINE_MAX];
static char cellular_last_urc[192];
static char cellular_http_url[256] = "http://example.com/";
static char cellular_http_post_spec[512] = "http://httpbingo.org/post|hello=k230";
static char cellular_mqtt_spec[512] =
    "broker.hivemq.com|1883|||k230/nrf9151/test|hello from k230|-1";
static char cellular_mqtt_broker[160] = "broker.hivemq.com";
static char cellular_mqtt_client_id[96] = "k230-nrf9151";
static char cellular_mqtt_username[96];
static char cellular_mqtt_password[96];
static char cellular_mqtt_topic[160] = "k230/nrf9151/test";
static char cellular_mqtt_payload[256] = "hello from k230";
static char cellular_mqtt_sec_tag_text[16] = "-1";
static int cellular_mqtt_port = 1883;
static int cellular_mqtt_qos;
static int cellular_mqtt_retain;
static char cellular_mqtt_status[160] = "Disconnected";
static char cellular_mqtt_log[NRF9151_LOG_MAX];
static cellular_satellite_t cellular_sats[NRF9151_MAX_SATS];

static void cellular_show_page(cellular_page_t page);
static uint64_t cellular_gnss_start_us;
static uint64_t cellular_gnss_fix_us;
static int cellular_gnss_fix_valid;
static pthread_mutex_t cellular_gpio_lock = PTHREAD_MUTEX_INITIALIZER;
static struct gpiod_chip *cellular_en_gpio_chip;
static struct gpiod_line_request *cellular_en_gpio_request;
static unsigned int cellular_en_gpio_offset;
static int cellular_uart_lock_fd = -1;

static int cellular_response_gnss_active(const char *resp);
static const char *cellular_skip_spaces(const char *s);
static void cellular_lte_update_from_line(const char *line, int rc);
static void cellular_process_response_lines(const char *resp);
static int cellular_try_led_mode(int fd, int mode, const char *reason);
static void cellular_apply_led_auto_if_pending(int fd);
static void cellular_mqtt_refresh(void);
static void cellular_sat_status_rebuild_locked(void);

static void cellular_iomux_write(volatile uint32_t *base, unsigned int offset,
                                 uint32_t value, const char *name)
{
    volatile uint32_t *reg = (volatile uint32_t *)((uint8_t *)base + offset);
    uint32_t before = *reg;

    if(before != value) {
        *reg = value;
    }
    fprintf(stderr, "[nrf9151] %s iomux 0x%08x -> 0x%08x\n", name, before,
            value);
}

static int cellular_configure_uart3_iomux(void)
{
    int fd;
    void *map;
    volatile uint32_t *regs;

    fd = open("/dev/mem", O_RDWR | O_SYNC);
    if(fd < 0) {
        fprintf(stderr, "[nrf9151] open /dev/mem failed: %s\n",
                strerror(errno));
        return -1;
    }

    map = mmap(NULL, K230_IOMUX_SIZE, PROT_READ | PROT_WRITE, MAP_SHARED, fd,
               K230_IOMUX_BASE);
    if(map == MAP_FAILED) {
        int saved_errno = errno;
        close(fd);
        errno = saved_errno;
        fprintf(stderr, "[nrf9151] mmap iomux failed: %s\n", strerror(errno));
        return -1;
    }

    regs = (volatile uint32_t *)map;
    cellular_iomux_write(regs, K230_IOMUX_IO28_OFFSET,
                         K230_IOMUX_FUNC_ALT2 | K230_IOMUX_IE_BIT |
                             K230_IOMUX_OE_BIT | K230_IOMUX_ST_BIT |
                             K230_IOMUX_DS_8MA,
                         "IO28 UART3_TXD");
    cellular_iomux_write(regs, K230_IOMUX_IO29_OFFSET,
                         K230_IOMUX_FUNC_ALT2 | K230_IOMUX_IE_BIT |
                             K230_IOMUX_ST_BIT | K230_IOMUX_DS_8MA,
                         "IO29 UART3_RXD");
    /* IO50/IO51 are another UART3 mux group on K230. Leaving them on UART3
     * conflicts with the IO28/IO29 UART path used by the keyboard/LTE base. */
    cellular_iomux_write(regs, K230_IOMUX_IO50_OFFSET,
                         K230_IOMUX_FUNC_ALT0 | K230_IOMUX_DS_8MA,
                         "IO50 GPIO");
    cellular_iomux_write(regs, K230_IOMUX_IO51_OFFSET,
                         K230_IOMUX_FUNC_ALT0 | K230_IOMUX_DS_8MA,
                         "IO51 GPIO");

    munmap(map, K230_IOMUX_SIZE);
    close(fd);
    return 0;
}

static int cellular_configure_en_iomux(void)
{
    int fd;
    void *map;
    volatile uint32_t *reg;
    uint32_t before;
    uint32_t after;

    fd = open("/dev/mem", O_RDWR | O_SYNC);
    if(fd < 0) {
        fprintf(stderr, "[nrf9151] open /dev/mem failed: %s\n",
                strerror(errno));
        return -1;
    }

    map = mmap(NULL, K230_IOMUX_SIZE, PROT_READ | PROT_WRITE, MAP_SHARED, fd,
               K230_IOMUX_BASE);
    if(map == MAP_FAILED) {
        int saved_errno = errno;
        close(fd);
        errno = saved_errno;
        fprintf(stderr, "[nrf9151] mmap iomux failed: %s\n", strerror(errno));
        return -1;
    }

    reg = (volatile uint32_t *)((uint8_t *)map + K230_IOMUX_IO2_OFFSET);
    before = *reg;
    after = before;
    after &= ~K230_IOMUX_FUNC_MASK;
    after &= ~(K230_IOMUX_IE_BIT | K230_IOMUX_PU_BIT | K230_IOMUX_PD_BIT);
    after &= ~K230_IOMUX_DS_MASK;
    after |= K230_IOMUX_OE_BIT | K230_IOMUX_DS_8MA;
    if(after != before) {
        *reg = after;
    }
    munmap(map, K230_IOMUX_SIZE);
    close(fd);
    fprintf(stderr, "[nrf9151] IO2 iomux 0x%08x -> 0x%08x\n", before, after);
    return 0;
}

static int cellular_gpio_request_locked(unsigned int gpio, int value)
{
    struct gpiod_chip *chip = NULL;
    struct gpiod_line_settings *settings = NULL;
    struct gpiod_line_config *line_config = NULL;
    struct gpiod_request_config *request_config = NULL;
    struct gpiod_line_request *request = NULL;
    unsigned int chip_index = gpio / 32U;
    unsigned int offset = gpio % 32U;
    char chip_path[32];
    int ok = -1;
    int saved_errno = 0;

    if(cellular_en_gpio_request) {
        return 0;
    }

    if(chip_index > 1U) {
        errno = EINVAL;
        return -1;
    }
    snprintf(chip_path, sizeof(chip_path), "/dev/gpiochip%u", chip_index);
    chip = gpiod_chip_open(chip_path);
    if(!chip) {
        return -1;
    }

    settings = gpiod_line_settings_new();
    line_config = gpiod_line_config_new();
    request_config = gpiod_request_config_new();
    if(!settings || !line_config || !request_config) {
        saved_errno = errno;
        goto out;
    }

    gpiod_line_settings_set_direction(settings, GPIOD_LINE_DIRECTION_OUTPUT);
    gpiod_line_settings_set_bias(settings, GPIOD_LINE_BIAS_AS_IS);
    gpiod_line_settings_set_output_value(settings, value ?
                                         GPIOD_LINE_VALUE_ACTIVE :
                                         GPIOD_LINE_VALUE_INACTIVE);
    gpiod_request_config_set_consumer(request_config, "k230-phone-nrf9151-en");
    if(gpiod_line_config_add_line_settings(line_config, &offset, 1,
                                           settings) != 0) {
        saved_errno = errno;
        goto out;
    }

    request = gpiod_chip_request_lines(chip, request_config, line_config);
    if(!request) {
        saved_errno = errno;
        goto out;
    }
    cellular_en_gpio_chip = chip;
    cellular_en_gpio_request = request;
    cellular_en_gpio_offset = offset;
    chip = NULL;
    request = NULL;
    ok = 0;

out:
    if(request) {
        gpiod_line_request_release(request);
    }
    gpiod_line_settings_free(settings);
    gpiod_line_config_free(line_config);
    gpiod_request_config_free(request_config);
    if(chip) {
        gpiod_chip_close(chip);
    }
    if(saved_errno) {
        errno = saved_errno;
    }
    return ok;
}

static int cellular_gpio_set(unsigned int gpio, int value)
{
    int ok;
    int saved_errno = 0;

    if(gpio == NRF9151_EN_GPIO) {
        cellular_configure_en_iomux();
    }

    pthread_mutex_lock(&cellular_gpio_lock);
    ok = cellular_gpio_request_locked(gpio, value);
    if(ok == 0) {
        ok = gpiod_line_request_set_value(cellular_en_gpio_request,
                                          cellular_en_gpio_offset,
                                          value ? GPIOD_LINE_VALUE_ACTIVE :
                                          GPIOD_LINE_VALUE_INACTIVE);
        if(ok != 0) {
            saved_errno = errno;
        }
    } else {
        saved_errno = errno;
    }
    pthread_mutex_unlock(&cellular_gpio_lock);

    usleep(1000);
    if(saved_errno) {
        errno = saved_errno;
    }
    return ok;
}

static void cellular_file_log(const char *line)
{
    FILE *fp = fopen(NRF9151_TEST_LOG, "a");

    if(!fp) {
        return;
    }
    fprintf(fp, "%llu %s\n", (unsigned long long)ui_monotonic_us(), line);
    fclose(fp);
}

static void cellular_log_append(const char *fmt, ...)
{
    char line[512];
    size_t used;
    size_t add;
    va_list ap;

    va_start(ap, fmt);
    vsnprintf(line, sizeof(line), fmt, ap);
    va_end(ap);

    pthread_mutex_lock(&cellular_lock);
    used = strlen(cellular_log);
    add = strlen(line);
    if(used + add + 2U >= sizeof(cellular_log)) {
        size_t keep = sizeof(cellular_log) / 2U;

        memmove(cellular_log, cellular_log + used - keep, keep + 1U);
        used = strlen(cellular_log);
    }
    snprintf(cellular_log + used, sizeof(cellular_log) - used, "%s\n", line);
    pthread_mutex_unlock(&cellular_lock);

    cellular_file_log(line);
}

static void cellular_mqtt_log_append(const char *fmt, ...)
{
    char line[512];
    size_t used;
    size_t add;
    va_list ap;

    va_start(ap, fmt);
    vsnprintf(line, sizeof(line), fmt, ap);
    va_end(ap);

    pthread_mutex_lock(&cellular_lock);
    used = strlen(cellular_mqtt_log);
    add = strlen(line);
    if(used + add + 2U >= sizeof(cellular_mqtt_log)) {
        size_t keep = sizeof(cellular_mqtt_log) / 2U;

        memmove(cellular_mqtt_log, cellular_mqtt_log + used - keep, keep + 1U);
        used = strlen(cellular_mqtt_log);
    }
    snprintf(cellular_mqtt_log + used, sizeof(cellular_mqtt_log) - used,
             "%s\n", line);
    pthread_mutex_unlock(&cellular_lock);
    cellular_file_log(line);
}

static void cellular_set_status(const char *fmt, ...)
{
    va_list ap;

    pthread_mutex_lock(&cellular_lock);
    va_start(ap, fmt);
    vsnprintf(cellular_status, sizeof(cellular_status), fmt, ap);
    va_end(ap);
    pthread_mutex_unlock(&cellular_lock);
}

static void cellular_queue_result(const char *title, int ok,
                                  const char *message)
{
    pthread_mutex_lock(&cellular_lock);
    cellular_result_pending = 1;
    cellular_result_ok = ok ? 1 : 0;
    snprintf(cellular_result_title, sizeof(cellular_result_title), "%s",
             title && title[0] ? title : "Result");
    snprintf(cellular_result_message, sizeof(cellular_result_message), "%s",
             message && message[0] ? message : "-");
    pthread_mutex_unlock(&cellular_lock);
}

static void cellular_log_tail_lines(const char *log, char *out, size_t out_len,
                                    int max_lines)
{
    const char *start;
    const char *p;
    int lines = 0;

    if(!out || out_len == 0U) {
        return;
    }
    out[0] = '\0';
    if(!log || !log[0]) {
        snprintf(out, out_len, "%s", "No modem log");
        return;
    }
    start = log;
    p = log + strlen(log);
    while(p > log && lines < max_lines) {
        p--;
        if(*p == '\n' && p[1] != '\0') {
            lines++;
            if(lines == max_lines) {
                start = p + 1;
                break;
            }
        }
    }
    snprintf(out, out_len, "%s", start);
    ui_trim_text(out);
}

static void cellular_failure_reason(int rc, int status_code, const char *log,
                                    char *out, size_t out_len)
{
    if(!out || out_len == 0U) {
        return;
    }
    if(rc == -2) {
        snprintf(out, out_len, "%s", "Canceled");
    } else if(status_code >= 0 && (status_code < 200 || status_code >= 300)) {
        snprintf(out, out_len, "HTTP status %d", status_code);
    } else if(log && strstr(log, "Invalid URL")) {
        snprintf(out, out_len, "%s", "Invalid URL");
    } else if(log && strstr(log, "HTTPS needs")) {
        snprintf(out, out_len, "%s", "HTTPS requires modem TLS credentials");
    } else if(log && strstr(log, "HTTP response timeout")) {
        snprintf(out, out_len, "%s", "HTTP response timeout");
    } else if(log && strstr(log, "HTTP status is not 2xx")) {
        snprintf(out, out_len, "%s", "HTTP status is not 2xx");
    } else if(log && strstr(log, "UART busy")) {
        snprintf(out, out_len, "%s", "nRF9151 UART is busy");
    } else if(log && strstr(log, "< no response")) {
        snprintf(out, out_len, "%s", "Modem command timeout");
    } else if(log && strstr(log, "ERROR")) {
        snprintf(out, out_len, "%s", "Modem returned ERROR");
    } else {
        cellular_log_tail_lines(log, out, out_len, 3);
    }
}

static void cellular_queue_http_result(cellular_action_t action, int rc,
                                       int status_code, const char *url,
                                       const char *body, const char *log)
{
    char title[96];
    char reason[256];
    char message[NRF9151_RESULT_TEXT_MAX];
    const char *action_name =
        action == CELLULAR_ACTION_HTTP_POST ? "HTTP POST" : "HTTP GET";

    if(rc == 0) {
        const char *payload = body && body[0] ? body : "No payload";

        snprintf(title, sizeof(title), "%s OK", action_name);
        snprintf(message, sizeof(message),
                 "%s\nStatus: %d\nURL: %s\n\nPayload:\n%s",
                 action_name, status_code >= 0 ? status_code : 0,
                 url && url[0] ? url : "-", payload);
        cellular_queue_result(title, 1, message);
        return;
    }

    cellular_failure_reason(rc, status_code, log, reason, sizeof(reason));
    snprintf(title, sizeof(title), "%s Failed", action_name);
    snprintf(message, sizeof(message),
             "%s failed\nURL: %s\nReason: %s\n\nLast log:\n",
             action_name, url && url[0] ? url : "-", reason);
    {
        size_t used = strlen(message);
        if(used + 1U < sizeof(message)) {
            cellular_log_tail_lines(log, message + used,
                                    sizeof(message) - used, 8);
        }
    }
    cellular_queue_result(title, 0, message);
}

static void cellular_queue_lte_result(int rc,
                                      const k230_nrf9151_status_t *status,
                                      const char *log)
{
    char reason[256];
    char message[NRF9151_RESULT_TEXT_MAX];

    if(rc == 0 && status) {
        snprintf(message, sizeof(message),
                 "LTE OK\nSIM: %s\nNetwork: %s\nIP: %s\nIMEI: %s\nFW: %s",
                 status->sim_status[0] ? status->sim_status : "-",
                 status->operator_name[0] ? status->operator_name : "-",
                 status->ip[0] ? status->ip : "-",
                 status->imei[0] ? status->imei : "-",
                 status->firmware[0] ? status->firmware : "-");
        cellular_queue_result("LTE OK", 1, message);
        return;
    }

    cellular_failure_reason(rc, -1, log, reason, sizeof(reason));
    snprintf(message, sizeof(message), "LTE failed\nReason: %s\n\nLast log:\n",
             reason);
    {
        size_t used = strlen(message);
        if(used + 1U < sizeof(message)) {
            cellular_log_tail_lines(log, message + used,
                                    sizeof(message) - used, 8);
        }
    }
    cellular_queue_result("LTE Failed", 0, message);
}

static int cellular_log_has(const char *log, const char *needle)
{
    return log && needle && strstr(log, needle) != NULL;
}

static void cellular_queue_mqtt_result(int rc,
                                       const k230_nrf9151_mqtt_request_t *request,
                                       const char *broker, const char *topic,
                                       const char *payload, const char *log)
{
    char reason[256];
    char message[NRF9151_RESULT_TEXT_MAX];
    const char *broker_text =
        broker && broker[0] ? broker :
        (request && request->broker ? request->broker : "-");
    const char *topic_text =
        topic && topic[0] ? topic :
        (request && request->topic ? request->topic : "-");
    const char *payload_text =
        payload && payload[0] ? payload :
        (request && request->payload ? request->payload : "-");
    int connect_ok = cellular_log_has(log, "#XMQTTEVT: 0,0");
    int subscribe_ok = cellular_log_has(log, "#XMQTTEVT: 7,0");
    int publish_ok = cellular_log_has(log, "MQTT publish command accepted") ||
                     cellular_log_has(log, "#XMQTTEVT: 3,0") ||
                     cellular_log_has(log, "#XMQTTEVT: 4,0") ||
                     cellular_log_has(log, "#XMQTTEVT: 6,0");
    int receive_ok = cellular_log_has(log, "#XMQTTMSG:") ||
                     cellular_log_has(log, "#XMQTTEVT: 2,0");

    if(rc == 0) {
        snprintf(message, sizeof(message),
                 "MQTT OK\nBroker: %s\nTopic: %s\nPayload: %s\n\nConnect: %s\nSubscribe: %s\nPublish: %s\nLoopback: %s",
                 broker_text, topic_text, payload_text,
                 connect_ok ? "OK" : "not confirmed",
                 subscribe_ok ? "OK" : "not confirmed",
                 publish_ok ? "OK" : "not confirmed",
                 receive_ok ? "received" : "not observed");
        cellular_queue_result("MQTT OK", 1, message);
        return;
    }

    cellular_failure_reason(rc, -1, log, reason, sizeof(reason));
    snprintf(message, sizeof(message),
             "MQTT failed\nBroker: %s\nTopic: %s\nReason: %s\n\nConnect: %s\nSubscribe: %s\nPublish: %s\nLoopback: %s\n\nLast log:\n",
             broker_text, topic_text, reason,
             connect_ok ? "OK" : "not confirmed",
             subscribe_ok ? "OK" : "not confirmed",
             publish_ok ? "OK" : "not confirmed",
             receive_ok ? "received" : "not observed");
    {
        size_t used = strlen(message);
        if(used + 1U < sizeof(message)) {
            cellular_log_tail_lines(log, message + used,
                                    sizeof(message) - used, 8);
        }
    }
    cellular_queue_result("MQTT Failed", 0, message);
}

static void cellular_set_summary(char *dst, size_t dst_len, const char *fmt, ...)
{
    va_list ap;

    pthread_mutex_lock(&cellular_lock);
    va_start(ap, fmt);
    vsnprintf(dst, dst_len, fmt, ap);
    va_end(ap);
    pthread_mutex_unlock(&cellular_lock);
}

static void cellular_network_rebuild_locked(void)
{
    snprintf(cellular_network_status, sizeof(cellular_network_status),
             "%s / %s", cellular_operator_status[0] ?
             cellular_operator_status : "--",
             cellular_ip_status[0] ? cellular_ip_status : "--");
}

static void cellular_set_imei(const char *imei)
{
    pthread_mutex_lock(&cellular_lock);
    snprintf(cellular_imei_status, sizeof(cellular_imei_status), "%s",
             imei && imei[0] ? imei : "--");
    pthread_mutex_unlock(&cellular_lock);
}

static void cellular_set_operator(const char *name)
{
    pthread_mutex_lock(&cellular_lock);
    snprintf(cellular_operator_status, sizeof(cellular_operator_status), "%s",
             name && name[0] ? name : "--");
    cellular_network_rebuild_locked();
    pthread_mutex_unlock(&cellular_lock);
}

static void cellular_set_ip(const char *ip)
{
    pthread_mutex_lock(&cellular_lock);
    snprintf(cellular_ip_status, sizeof(cellular_ip_status), "%s",
             ip && ip[0] ? ip : "--");
    cellular_network_rebuild_locked();
    pthread_mutex_unlock(&cellular_lock);
}

static void cellular_apply_manager_status(const k230_nrf9151_status_t *status)
{
    uint64_t now_us;
    if(!status) {
        return;
    }
    now_us = ui_monotonic_us();
    pthread_mutex_lock(&cellular_lock);
    cellular_cno_monitor_active = k230_nrf9151_gnss_uart_owned();
    snprintf(cellular_link_status, sizeof(cellular_link_status), "%s",
             status->link_ok ?
             (status->firmware[0] && strcmp(status->firmware, "--") != 0 ?
              status->firmware : "OK") :
             (status->present ? "No AT response" : "Not detected"));
    snprintf(cellular_sim_status, sizeof(cellular_sim_status), "%s",
             status->sim_ready ? "OK" :
             (status->sim_status[0] && strcmp(status->sim_status, "--") != 0 ?
              status->sim_status : "Not tested"));
    snprintf(cellular_lte_status, sizeof(cellular_lte_status), "%s",
             status->lte_status[0] ? status->lte_status : "Not tested");
    snprintf(cellular_gnss_status, sizeof(cellular_gnss_status), "%s",
             status->gnss_status[0] ? status->gnss_status :
             (status->gnss_running ? "GNSS running" : "Off"));
    snprintf(cellular_imei_status, sizeof(cellular_imei_status), "%s",
             status->imei[0] ? status->imei : "--");
    snprintf(cellular_operator_status, sizeof(cellular_operator_status), "%s",
             status->operator_name[0] ? status->operator_name : "--");
    snprintf(cellular_ip_status, sizeof(cellular_ip_status), "%s",
             status->ip[0] ? status->ip : "--");
    snprintf(cellular_apn_status, sizeof(cellular_apn_status), "%s",
             status->apn[0] ? status->apn : "--");
    snprintf(cellular_signal_status, sizeof(cellular_signal_status), "%s",
             status->signal_text[0] ? status->signal_text : "--");
    cellular_network_rebuild_locked();

    cellular_nmea_count = status->nmea_rx_count;
    cellular_urc_count = status->nmea_valid_count;
    memset(cellular_sats, 0, sizeof(cellular_sats));
    for(size_t i = 0, out = 0;
        i < K230_NRF9151_MAX_GNSS_SATS && out < NRF9151_MAX_SATS; i++) {
        const k230_nrf9151_satellite_t *src = &status->satellite_detail[i];
        cellular_satellite_t *dst;

        if(!src->valid || src->prn <= 0) {
            continue;
        }
        dst = &cellular_sats[out++];
        snprintf(dst->talker, sizeof(dst->talker), "%s",
                 src->talker[0] ? src->talker : "--");
        dst->prn = src->prn;
        dst->elevation = src->elevation;
        dst->azimuth = src->azimuth;
        dst->cn0 = src->cn0;
        dst->last_seen_us = now_us;
        dst->valid = 1;
    }
    if(status->gnss_has_fix) {
        snprintf(cellular_gps_status, sizeof(cellular_gps_status),
                 "Lat %.6f  Lon %.6f  Sats %u",
                 status->latitude, status->longitude, status->satellites);
        cellular_gnss_fix_valid = 1;
        cellular_gnss_fix_us = now_us;
        if(status->ttff_ms > 0UL) {
            cellular_gnss_start_us =
                now_us > status->ttff_ms * 1000ULL ?
                now_us - status->ttff_ms * 1000ULL : now_us;
        } else if(cellular_gnss_start_us == 0ULL) {
            cellular_gnss_start_us = now_us;
        }
    } else {
        snprintf(cellular_gps_status, sizeof(cellular_gps_status),
                 "%s  NMEA rx=%u valid=%u nofix=%u sats=%u",
                 status->gnss_phase[0] ? status->gnss_phase :
                 (status->gnss_running ? "searching" : "off"),
                 status->nmea_rx_count, status->nmea_valid_count,
                 status->nmea_nofix_count, status->satellites);
        if(status->gnss_running && cellular_gnss_start_us == 0ULL) {
            cellular_gnss_start_us = now_us;
        }
        cellular_gnss_fix_valid = 0;
    }
    if(status->satellite_detail_count > 0U) {
        cellular_sat_status_rebuild_locked();
        snprintf(cellular_gnss_status, sizeof(cellular_gnss_status), "%s",
                 status->gnss_status[0] ? status->gnss_status :
                 (status->gnss_running ? "GNSS running" : "Off"));
    } else {
        snprintf(cellular_sat_status, sizeof(cellular_sat_status),
                 "NMEA rx=%u valid=%u nofix=%u sats=%u last=%lums",
                 status->nmea_rx_count, status->nmea_valid_count,
                 status->nmea_nofix_count, status->satellites,
                 status->last_nmea_ms);
    }
    pthread_mutex_unlock(&cellular_lock);
}

static void cellular_sync_manager_status(void)
{
    k230_nrf9151_status_t status;

    if(k230_nrf9151_read_status(&status, 0) == 0) {
        cellular_apply_manager_status(&status);
    }
}

void ui_cellular_startup(void)
{
#if NRF9151_EN_CONTROL_ENABLED
    if(cellular_gpio_set(NRF9151_EN_GPIO, 1) == 0) {
        cellular_log_append("GPIO%u default EN=1", NRF9151_EN_GPIO);
        cellular_set_status("Power on");
    } else {
        cellular_log_append("GPIO%u default EN failed: %s", NRF9151_EN_GPIO,
                            strerror(errno));
    }
#else
    cellular_log_append("GPIO%u EN control disabled; leave modem power unchanged",
                        NRF9151_EN_GPIO);
    cellular_set_status("EN external/no control");
#endif
    if(k230_nrf9151_status_monitor_start() == 0) {
        cellular_log_append("nRF9151 status manager started");
        k230_nrf9151_status_monitor_request_refresh();
        if(k230_nrf9151_apply_background_location() == 0) {
            cellular_log_append("nRF9151 background location applied");
        } else {
            cellular_log_append("nRF9151 background location waiting for modem");
        }
        cellular_sync_manager_status();
    } else {
        cellular_log_append("nRF9151 status manager start failed: %s",
                            strerror(errno));
    }
}

static void cellular_gnss_reset_locked(void)
{
    memset(cellular_sats, 0, sizeof(cellular_sats));
    cellular_urc_count = 0;
    cellular_nmea_count = 0;
    cellular_last_uart_us = 0;
    cellular_last_nmea[0] = '\0';
    cellular_last_urc[0] = '\0';
    cellular_gnss_start_us = 0;
    cellular_gnss_fix_us = 0;
    cellular_gnss_fix_valid = 0;
    cellular_led_auto_pending = 0;
    snprintf(cellular_gps_status, sizeof(cellular_gps_status),
             "%s", "Waiting for NMEA");
    snprintf(cellular_sat_status, sizeof(cellular_sat_status),
             "%s", "No satellite data");
}

static void cellular_gnss_session_start_locked(void)
{
    memset(cellular_sats, 0, sizeof(cellular_sats));
    cellular_urc_count = 0;
    cellular_nmea_count = 0;
    cellular_last_uart_us = 0;
    cellular_last_nmea[0] = '\0';
    cellular_last_urc[0] = '\0';
    cellular_gnss_start_us = ui_monotonic_us();
    cellular_gnss_fix_us = 0;
    cellular_gnss_fix_valid = 0;
    cellular_led_auto_pending = 0;
    snprintf(cellular_gps_status, sizeof(cellular_gps_status),
             "%s", "Searching for fix");
    snprintf(cellular_sat_status, sizeof(cellular_sat_status),
             "%s", "No satellite data");
}

static int cellular_gnss_note_fix_locked(double *ttff_s)
{
    uint64_t now = ui_monotonic_us();

    if(!cellular_gnss_start_us) {
        cellular_gnss_start_us = now;
        cellular_gnss_fix_us = now;
        cellular_gnss_fix_valid = 1;
        cellular_led_auto_pending = 1;
        if(ttff_s) {
            *ttff_s = 0.0;
        }
        return 1;
    }
    if(cellular_gnss_fix_valid) {
        if(ttff_s) {
            *ttff_s =
                (double)(cellular_gnss_fix_us - cellular_gnss_start_us) /
                1000000.0;
        }
        return 0;
    }
    cellular_gnss_fix_us = now;
    cellular_gnss_fix_valid = 1;
    cellular_led_auto_pending = 1;
    if(ttff_s) {
        *ttff_s = (double)(cellular_gnss_fix_us - cellular_gnss_start_us) /
                  1000000.0;
    }
    return 1;
}

static void cellular_gnss_write_fix_cache(double lat, double lon, int has_alt,
                                          double alt_m, int sats,
                                          const char *source)
{
    if(k230_nrf9151_write_gnss_fix(lat, lon, has_alt, alt_m, sats,
                                   source && source[0] ? source : "lte") != 0) {
        cellular_log_append("GNSS fix cache write failed: %s", strerror(errno));
    }
}

static void cellular_ttff_text(char *out, size_t out_len, uint64_t start_us,
                               uint64_t fix_us, int fix_valid)
{
    uint64_t now;
    double seconds;

    if(!out || out_len == 0) {
        return;
    }
    if(!start_us) {
        snprintf(out, out_len, "TTFF: not started");
        return;
    }
    if(fix_valid && fix_us >= start_us) {
        seconds = (double)(fix_us - start_us) / 1000000.0;
        snprintf(out, out_len, "TTFF: %.1fs", seconds);
        return;
    }
    now = ui_monotonic_us();
    seconds = now > start_us ? (double)(now - start_us) / 1000000.0 : 0.0;
    snprintf(out, out_len, "TTFF: searching %.1fs", seconds);
}

static void cellular_ttff_value_text(char *out, size_t out_len,
                                     uint64_t start_us, uint64_t fix_us,
                                     int fix_valid)
{
    uint64_t now;
    double seconds;

    if(!out || out_len == 0) {
        return;
    }
    if(!start_us) {
        snprintf(out, out_len, "--");
        return;
    }
    if(fix_valid && fix_us >= start_us) {
        seconds = (double)(fix_us - start_us) / 1000000.0;
        snprintf(out, out_len, "%.1fs", seconds);
        return;
    }
    now = ui_monotonic_us();
    seconds = now > start_us ? (double)(now - start_us) / 1000000.0 : 0.0;
    snprintf(out, out_len, "%.1fs", seconds);
}

static void cellular_sat_stats(const cellular_satellite_t *sats,
                               size_t sat_count, int *best, int *avg,
                               int *active)
{
    int sum = 0;
    int count = 0;
    int best_value = -1;

    if(!best || !avg || !active) {
        return;
    }
    for(size_t i = 0; sats && i < sat_count; i++) {
        if(!sats[i].valid) {
            continue;
        }
        if(sats[i].cn0 > best_value) {
            best_value = sats[i].cn0;
        }
        if(sats[i].cn0 > 0) {
            sum += sats[i].cn0;
            count++;
        }
    }
    *best = best_value >= 0 ? best_value : 0;
    *avg = count > 0 ? sum / count : 0;
    *active = count;
}

static void cellular_sat_constellation_counts(
    const cellular_satellite_t *sats, size_t sat_count,
    cellular_constellation_counts_t *out)
{
    if(!out) {
        return;
    }
    memset(out, 0, sizeof(*out));
    for(size_t i = 0; sats && i < sat_count; i++) {
        const char *talker = sats[i].talker;

        if(!sats[i].valid || !talker || !talker[0]) {
            continue;
        }
        if(strcmp(talker, "GP") == 0) {
            out->gps++;
        } else if(strcmp(talker, "GB") == 0 || strcmp(talker, "BD") == 0) {
            out->beidou++;
        } else if(strcmp(talker, "GA") == 0) {
            out->galileo++;
        } else if(strcmp(talker, "GL") == 0) {
            out->glonass++;
        } else if(strcmp(talker, "GQ") == 0) {
            out->qzss++;
        } else if(strcmp(talker, "GI") == 0) {
            out->navic++;
        } else if(strcmp(talker, "GN") == 0) {
            out->mixed++;
        } else {
            out->other++;
        }
    }
}

static uint32_t cellular_sat_color(const char *talker)
{
    if(!talker) {
        return 0x9AA4AF;
    }
    if(strcmp(talker, "GP") == 0 || strcmp(talker, "GN") == 0) {
        return 0x25C281;
    }
    if(strcmp(talker, "GL") == 0) {
        return 0x60A5FA;
    }
    if(strcmp(talker, "GB") == 0 || strcmp(talker, "BD") == 0) {
        return 0xF5A524;
    }
    if(strcmp(talker, "GA") == 0) {
        return 0x8B5CF6;
    }
    if(strcmp(talker, "GQ") == 0) {
        return 0xEF4D5A;
    }
    return 0x9AA4AF;
}

static void cellular_cn0_chart_refresh(const cellular_satellite_t *sats,
                                       size_t sat_count)
{
    size_t bar_index = 0;

    if(!cellular_sat_chart || !sats) {
        return;
    }
    for(size_t i = 0; i < sat_count && bar_index < NRF9151_CN0_BAR_MAX; i++) {
        const cellular_satellite_t *sat = &sats[i];
        cellular_cn0_bar_t *bar;
        lv_coord_t track_h;
        lv_coord_t fill_h;
        int cn0;

        if(!sat->valid) {
            continue;
        }
        bar = &cellular_cn0_bars[bar_index];
        cn0 = sat->cn0;
        if(cn0 < 0) {
            cn0 = 0;
        }
        if(cn0 > NRF9151_CN0_MAX) {
            cn0 = NRF9151_CN0_MAX;
        }
        track_h = lv_obj_get_height(bar->track);
        if(track_h <= 0) {
            track_h = 78;
        }
        fill_h = (track_h * cn0) / NRF9151_CN0_MAX;
        if(cn0 > 0 && fill_h < 2) {
            fill_h = 2;
        }
        lv_label_set_text_fmt(bar->value, sat->cn0 > 0 ? "%d" : "--",
                              sat->cn0);
        lv_label_set_text_fmt(bar->label, "%02d", sat->prn);
        lv_obj_set_style_text_color(bar->label,
                                    lv_color_hex(cellular_sat_color(sat->talker)),
                                    0);
        lv_obj_set_style_bg_color(bar->fill,
                                  lv_color_hex(cellular_sat_color(sat->talker)),
                                  0);
        lv_obj_set_height(bar->fill, fill_h);
        lv_obj_align(bar->fill, LV_ALIGN_BOTTOM_MID, 0, 0);
        lv_obj_clear_flag(bar->column, LV_OBJ_FLAG_HIDDEN);
        bar_index++;
    }
    for(size_t i = bar_index; i < NRF9151_CN0_BAR_MAX; i++) {
        lv_obj_add_flag(cellular_cn0_bars[i].column, LV_OBJ_FLAG_HIDDEN);
    }
}

static int cellular_sky_plot_collect(const cellular_satellite_t *sats,
                                     size_t sat_count,
                                     const cellular_satellite_t **out,
                                     size_t out_count)
{
    size_t used = 0;

    if(!sats || !out || out_count == 0U) {
        return 0;
    }
    for(size_t pass = 0; pass < 2U && used < out_count; pass++) {
        for(size_t i = 0; i < sat_count && used < out_count; i++) {
            if(!sats[i].valid || sats[i].prn <= 0) {
                continue;
            }
            if(pass == 0 && sats[i].cn0 <= 0) {
                continue;
            }
            if(pass == 1 && sats[i].cn0 > 0) {
                continue;
            }
            out[used++] = &sats[i];
        }
    }
    return (int)used;
}

static void cellular_sky_plot_refresh(const cellular_satellite_t *sats,
                                      size_t sat_count)
{
    const cellular_satellite_t *visible[NRF9151_SKY_DOT_MAX];
    int count;
    int disc_w;
    int center;
    int plot_radius;

    if(!cellular_sky_plot_disc || !sats) {
        return;
    }
    count = cellular_sky_plot_collect(sats, sat_count, visible,
                                      NRF9151_SKY_DOT_MAX);
    disc_w = lv_obj_get_width(cellular_sky_plot_disc);
    if(disc_w <= 0) {
        disc_w = 260;
    }
    center = disc_w / 2;
    plot_radius = center - 18;
    if(plot_radius < 60) {
        plot_radius = 60;
    }
    if(cellular_sky_plot_empty_label) {
        if(count > 0) {
            lv_obj_add_flag(cellular_sky_plot_empty_label,
                            LV_OBJ_FLAG_HIDDEN);
        } else {
            lv_obj_clear_flag(cellular_sky_plot_empty_label,
                              LV_OBJ_FLAG_HIDDEN);
        }
    }
    for(size_t i = 0; i < NRF9151_SKY_DOT_MAX; i++) {
        cellular_sky_dot_t *dot = &cellular_sky_dots[i];
        const cellular_satellite_t *sat;
        int dot_size;
        int elev;
        int az;
        double angle;
        double radius;
        int x;
        int y;

        if(!dot->dot || !dot->label) {
            continue;
        }
        if((int)i >= count) {
            lv_obj_add_flag(dot->dot, LV_OBJ_FLAG_HIDDEN);
            continue;
        }
        sat = visible[i];
        elev = sat->elevation;
        az = sat->azimuth;
        if(elev < 0) {
            elev = 0;
        }
        if(elev > 90) {
            elev = 90;
        }
        if(az < 0 || az >= 360) {
            az %= 360;
            if(az < 0) {
                az += 360;
            }
        }
        if((sat->elevation == 0 && sat->azimuth == 0) || count == 1) {
            az = count > 0 ? (int)((360U * (unsigned int)i) /
                                   (unsigned int)count) : 0;
        }
        radius = ((double)(90 - elev) / 90.0) * (double)plot_radius;
        angle = ((double)az * NRF9151_PI) / 180.0;
        dot_size = sat->cn0 >= 35 ? 24 : sat->cn0 >= 20 ? 21 : 18;
        x = center + (int)(sin(angle) * radius) - dot_size / 2;
        y = center - (int)(cos(angle) * radius) - dot_size / 2;
        lv_obj_set_size(dot->dot, dot_size, dot_size);
        lv_obj_set_pos(dot->dot, x, y);
        lv_obj_set_style_radius(dot->dot, dot_size / 2, 0);
        lv_obj_set_style_bg_color(dot->dot,
                                  lv_color_hex(cellular_sat_color(sat->talker)),
                                  0);
        lv_obj_set_style_bg_opa(dot->dot, sat->cn0 > 0 ? LV_OPA_COVER :
                                LV_OPA_60, 0);
        lv_label_set_text_fmt(dot->label, "%02d", sat->prn);
        lv_obj_set_size(dot->label, dot_size, dot_size);
        lv_obj_center(dot->label);
        lv_obj_clear_flag(dot->dot, LV_OBJ_FLAG_HIDDEN);
    }
}

static void cellular_cn0_bar_create(lv_obj_t *parent, cellular_cn0_bar_t *bar)
{
    const lv_coord_t col_w = 32;
    const lv_coord_t track_w = 12;
    const lv_coord_t col_h = ui_is_landscape() ? 154 : 122;
    const lv_coord_t track_h = ui_is_landscape() ? 108 : 78;

    bar->column = lv_obj_create(parent);
    lv_obj_set_size(bar->column, col_w, col_h);
    lv_obj_set_style_bg_opa(bar->column, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(bar->column, 0, 0);
    lv_obj_set_style_radius(bar->column, 0, 0);
    lv_obj_set_style_pad_all(bar->column, 0, 0);
    lv_obj_clear_flag(bar->column, LV_OBJ_FLAG_SCROLLABLE);

    bar->value = ui_label(bar->column, "--", &lv_font_montserrat_12, 0xDCE5EE);
    lv_obj_set_width(bar->value, col_w);
    lv_obj_set_style_text_align(bar->value, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(bar->value, LV_ALIGN_TOP_MID, 0, 0);

    bar->track = lv_obj_create(bar->column);
    lv_obj_set_size(bar->track, track_w, track_h);
    lv_obj_set_style_bg_color(bar->track, lv_color_hex(0x26313D), 0);
    lv_obj_set_style_bg_opa(bar->track, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(bar->track, 0, 0);
    lv_obj_set_style_radius(bar->track, 0, 0);
    lv_obj_set_style_pad_all(bar->track, 0, 0);
    lv_obj_clear_flag(bar->track, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_align(bar->track, LV_ALIGN_TOP_MID, 0, 18);

    bar->fill = lv_obj_create(bar->track);
    lv_obj_set_width(bar->fill, LV_PCT(100));
    lv_obj_set_height(bar->fill, 0);
    lv_obj_set_style_bg_color(bar->fill, lv_color_hex(0x25C281), 0);
    lv_obj_set_style_bg_opa(bar->fill, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(bar->fill, 0, 0);
    lv_obj_set_style_radius(bar->fill, 0, 0);
    lv_obj_set_style_pad_all(bar->fill, 0, 0);
    lv_obj_clear_flag(bar->fill, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_align(bar->fill, LV_ALIGN_BOTTOM_MID, 0, 0);

    bar->label = ui_label(bar->column, "--", &lv_font_montserrat_12, 0x9AA4AF);
    lv_obj_set_width(bar->label, col_w);
    lv_obj_set_style_text_align(bar->label, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(bar->label, LV_ALIGN_BOTTOM_MID, 0, 0);

    lv_obj_add_flag(bar->column, LV_OBJ_FLAG_HIDDEN);
}

static lv_obj_t *cellular_cn0_chart_create(lv_obj_t *parent, int width)
{
    lv_obj_t *chart = lv_obj_create(parent);

    lv_obj_set_size(chart, width, ui_is_landscape() ? 176 : 140);
    lv_obj_set_style_bg_opa(chart, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(chart, 1, 0);
    lv_obj_set_style_border_color(chart, lv_color_hex(0x25303A), 0);
    lv_obj_set_style_radius(chart, 8, 0);
    lv_obj_set_style_pad_top(chart, 4, 0);
    lv_obj_set_style_pad_bottom(chart, 4, 0);
    lv_obj_set_style_pad_left(chart, 6, 0);
    lv_obj_set_style_pad_right(chart, 6, 0);
    lv_obj_set_style_pad_column(chart, 8, 0);
    lv_obj_set_flex_flow(chart, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(chart, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    lv_obj_set_scroll_dir(chart, LV_DIR_HOR);
    lv_obj_set_scrollbar_mode(chart, LV_SCROLLBAR_MODE_OFF);
    lv_obj_clear_flag(chart, LV_OBJ_FLAG_SCROLL_CHAIN);
    lv_obj_add_flag(chart, LV_OBJ_FLAG_SCROLLABLE);
    for(size_t i = 0; i < NRF9151_CN0_BAR_MAX; i++) {
        cellular_cn0_bar_create(chart, &cellular_cn0_bars[i]);
    }
    return chart;
}

static lv_obj_t *cellular_sky_plot_create(lv_obj_t *parent, int width)
{
    lv_obj_t *panel;
    lv_obj_t *label;
    lv_obj_t *disc;
    lv_obj_t *ring;
    lv_obj_t *line;
    int plot_size = width - 32;

    if(plot_size > 330) {
        plot_size = 330;
    }
    if(plot_size < 230) {
        plot_size = 230;
    }
    panel = lv_obj_create(parent);
    lv_obj_set_pos(panel, 0, 350);
    lv_obj_set_size(panel, width, plot_size + 82);
    lv_obj_set_style_bg_color(panel, lv_color_hex(0x0B1117), 0);
    lv_obj_set_style_bg_opa(panel, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(panel, 1, 0);
    lv_obj_set_style_border_color(panel, lv_color_hex(0x25303A), 0);
    lv_obj_set_style_radius(panel, 10, 0);
    lv_obj_set_style_pad_all(panel, 0, 0);
    lv_obj_clear_flag(panel, LV_OBJ_FLAG_SCROLLABLE);

    label = ui_label(panel, "Constellation sky", &lv_font_montserrat_20,
                     0xF2F5F8);
    lv_obj_set_width(label, width - 32);
    lv_label_set_long_mode(label, LV_LABEL_LONG_DOT);
    lv_obj_align(label, LV_ALIGN_TOP_LEFT, 16, 12);

    label = ui_label(panel, "N", &lv_font_montserrat_14, 0x94A3B8);
    lv_obj_align(label, LV_ALIGN_TOP_MID, 0, 42);

    disc = lv_obj_create(panel);
    cellular_sky_plot_disc = disc;
    lv_obj_set_size(disc, plot_size, plot_size);
    lv_obj_set_style_bg_color(disc, lv_color_hex(0x101820), 0);
    lv_obj_set_style_bg_opa(disc, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(disc, 2, 0);
    lv_obj_set_style_border_color(disc, lv_color_hex(0x334155), 0);
    lv_obj_set_style_radius(disc, plot_size / 2, 0);
    lv_obj_set_style_pad_all(disc, 0, 0);
    lv_obj_clear_flag(disc, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_align(disc, LV_ALIGN_TOP_MID, 0, 62);

    for(int i = 1; i <= 3; i++) {
        int size = (plot_size * i) / 4;

        ring = lv_obj_create(disc);
        lv_obj_set_size(ring, size, size);
        lv_obj_set_style_bg_opa(ring, LV_OPA_TRANSP, 0);
        lv_obj_set_style_border_width(ring, 1, 0);
        lv_obj_set_style_border_color(ring, lv_color_hex(0x243244), 0);
        lv_obj_set_style_radius(ring, size / 2, 0);
        lv_obj_set_style_pad_all(ring, 0, 0);
        lv_obj_clear_flag(ring, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_center(ring);
    }

    line = lv_obj_create(disc);
    lv_obj_set_size(line, plot_size - 28, 1);
    lv_obj_set_style_bg_color(line, lv_color_hex(0x243244), 0);
    lv_obj_set_style_bg_opa(line, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(line, 0, 0);
    lv_obj_clear_flag(line, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_center(line);

    line = lv_obj_create(disc);
    lv_obj_set_size(line, 1, plot_size - 28);
    lv_obj_set_style_bg_color(line, lv_color_hex(0x243244), 0);
    lv_obj_set_style_bg_opa(line, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(line, 0, 0);
    lv_obj_clear_flag(line, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_center(line);

    cellular_sky_plot_empty_label =
        ui_label(disc, "Waiting for satellite geometry",
                 &lv_font_montserrat_16, 0x94A3B8);
    lv_obj_set_width(cellular_sky_plot_empty_label, plot_size - 44);
    lv_obj_set_style_text_align(cellular_sky_plot_empty_label,
                                LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_long_mode(cellular_sky_plot_empty_label, LV_LABEL_LONG_WRAP);
    lv_obj_center(cellular_sky_plot_empty_label);

    for(size_t i = 0; i < NRF9151_SKY_DOT_MAX; i++) {
        cellular_sky_dot_t *dot = &cellular_sky_dots[i];

        dot->dot = lv_obj_create(disc);
        lv_obj_set_size(dot->dot, 20, 20);
        lv_obj_set_style_bg_color(dot->dot, lv_color_hex(0x25C281), 0);
        lv_obj_set_style_bg_opa(dot->dot, LV_OPA_COVER, 0);
        lv_obj_set_style_border_width(dot->dot, 1, 0);
        lv_obj_set_style_border_color(dot->dot, lv_color_hex(0xF8FAFC), 0);
        lv_obj_set_style_radius(dot->dot, 10, 0);
        lv_obj_set_style_pad_all(dot->dot, 0, 0);
        lv_obj_clear_flag(dot->dot, LV_OBJ_FLAG_SCROLLABLE);
        dot->label = ui_label(dot->dot, "--", &lv_font_montserrat_12,
                              0x071018);
        lv_obj_set_style_text_align(dot->label, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_center(dot->label);
        lv_obj_add_flag(dot->dot, LV_OBJ_FLAG_HIDDEN);
    }
    return panel;
}

static void cellular_log_refresh(void)
{
    if(cellular_log_label) {
        char text[NRF9151_LOG_VIEW_MAX];

        pthread_mutex_lock(&cellular_lock);
        snprintf(text, sizeof(text), "%s", cellular_log[0] ?
                 cellular_log : ui_tr("No log yet"));
        pthread_mutex_unlock(&cellular_lock);
        text[sizeof(text) - 1U] = '\0';
        lv_label_set_text(cellular_log_label, text);
    }
}

static void cellular_check_progress_refresh(int active, const char *status,
                                            const char *active_title)
{
    uint64_t now;

    if(!cellular_check_panel || !cellular_check_label ||
       !cellular_check_spinner) {
        return;
    }

    now = ui_monotonic_us();
    if(active) {
        cellular_check_was_active = 1;
        cellular_check_hide_us = 0;
        lv_obj_clear_flag(cellular_check_panel, LV_OBJ_FLAG_HIDDEN);
        lv_obj_clear_flag(cellular_check_spinner, LV_OBJ_FLAG_HIDDEN);
        lv_obj_move_foreground(cellular_check_panel);
        lv_label_set_text(cellular_check_label,
                          ui_tr(active_title && active_title[0] ?
                                active_title : "Working"));
        return;
    }

    if(cellular_check_was_active) {
        const char *done = status && strstr(status, "issues") ?
                           "Check issues" : "Check complete";

        cellular_check_was_active = 0;
        cellular_check_hide_us = now + 1200000ULL;
        lv_obj_clear_flag(cellular_check_panel, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(cellular_check_spinner, LV_OBJ_FLAG_HIDDEN);
        lv_obj_move_foreground(cellular_check_panel);
        lv_label_set_text(cellular_check_label, ui_tr(done));
        return;
    }

    if(cellular_check_hide_us != 0 && now >= cellular_check_hide_us) {
        cellular_check_hide_us = 0;
        lv_obj_add_flag(cellular_check_panel, LV_OBJ_FLAG_HIDDEN);
    }
}

static void cellular_result_close_event_cb(lv_event_t *event)
{
    (void)event;
    if(cellular_result_panel) {
        lv_obj_delete(cellular_result_panel);
        cellular_result_panel = NULL;
    }
}

static void cellular_result_popup_refresh(void)
{
    char title[96];
    char message[NRF9151_RESULT_TEXT_MAX];
    int ok;
    int pending;
    int screen_w;
    int screen_h;
    int panel_w;
    int panel_h;
    int pad;
    int button_w;
    int button_h = 52;
    lv_obj_t *dialog;
    lv_obj_t *label;
    lv_obj_t *text_box;
    lv_obj_t *btn;

    if(cellular_result_panel) {
        return;
    }

    pthread_mutex_lock(&cellular_lock);
    pending = cellular_result_pending;
    if(pending) {
        cellular_result_pending = 0;
        ok = cellular_result_ok;
        snprintf(title, sizeof(title), "%s", cellular_result_title);
        snprintf(message, sizeof(message), "%s", cellular_result_message);
    }
    pthread_mutex_unlock(&cellular_lock);
    if(!pending) {
        return;
    }

    if(cellular_check_panel) {
        lv_obj_add_flag(cellular_check_panel, LV_OBJ_FLAG_HIDDEN);
        cellular_check_was_active = 0;
        cellular_check_hide_us = 0;
    }

    screen_w = ui_screen_width();
    screen_h = ui_screen_height();
    panel_w = ui_is_landscape() ? screen_w - 160 : screen_w - 52;
    panel_h = ui_is_landscape() ? screen_h - 96 : screen_h - 220;
    if(panel_w > 760) {
        panel_w = 760;
    }
    if(panel_w < 420) {
        panel_w = screen_w - 36;
    }
    if(panel_h > 560) {
        panel_h = 560;
    }
    if(panel_h < 320) {
        panel_h = screen_h - 72;
    }
    pad = ui_is_landscape() ? 28 : 24;
    button_w = panel_w < 460 ? panel_w - pad * 2 : 180;

    cellular_result_panel = lv_obj_create(lv_layer_top());
    ui_set_fullscreen(cellular_result_panel);
    lv_obj_set_style_bg_color(cellular_result_panel, lv_color_hex(0x000000), 0);
    lv_obj_set_style_bg_opa(cellular_result_panel, LV_OPA_60, 0);
    lv_obj_set_style_border_width(cellular_result_panel, 0, 0);
    lv_obj_set_style_pad_all(cellular_result_panel, 0, 0);
    lv_obj_add_flag(cellular_result_panel, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(cellular_result_panel, LV_OBJ_FLAG_SCROLLABLE);

    dialog = lv_obj_create(cellular_result_panel);
    lv_obj_set_size(dialog, panel_w, panel_h);
    lv_obj_set_style_bg_color(dialog, lv_color_hex(0x101820), 0);
    lv_obj_set_style_bg_opa(dialog, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(dialog, 16, 0);
    lv_obj_set_style_border_width(dialog, 1, 0);
    lv_obj_set_style_border_color(dialog, lv_color_hex(ok ? 0x25C281 : 0xEF4444),
                                  0);
    lv_obj_set_style_shadow_width(dialog, 18, 0);
    lv_obj_set_style_shadow_opa(dialog, LV_OPA_30, 0);
    lv_obj_set_style_shadow_color(dialog, lv_color_hex(0x000000), 0);
    lv_obj_set_style_pad_all(dialog, 0, 0);
    lv_obj_clear_flag(dialog, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_center(dialog);

    label = ui_label(dialog, title, &lv_font_montserrat_24,
                     ok ? 0x25C281 : 0xF87171);
    lv_obj_set_width(label, panel_w - pad * 2);
    lv_label_set_long_mode(label, LV_LABEL_LONG_DOT);
    lv_obj_align(label, LV_ALIGN_TOP_LEFT, pad, 22);

    text_box = lv_obj_create(dialog);
    lv_obj_set_pos(text_box, pad, 68);
    lv_obj_set_size(text_box, panel_w - pad * 2,
                    panel_h - 68 - button_h - pad * 2);
    lv_obj_set_style_bg_color(text_box, lv_color_hex(0x0B1117), 0);
    lv_obj_set_style_bg_opa(text_box, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(text_box, 1, 0);
    lv_obj_set_style_border_color(text_box, lv_color_hex(0x22303D), 0);
    lv_obj_set_style_radius(text_box, 10, 0);
    lv_obj_set_style_pad_all(text_box, 14, 0);
    lv_obj_set_scroll_dir(text_box, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(text_box, LV_SCROLLBAR_MODE_AUTO);

    label = ui_label(text_box, message, &lv_font_montserrat_16, 0xDCE5EE);
    lv_obj_set_width(label, panel_w - pad * 2 - 32);
    lv_label_set_long_mode(label, LV_LABEL_LONG_WRAP);
    lv_obj_align(label, LV_ALIGN_TOP_LEFT, 0, 0);

    btn = ui_command_button(dialog,
                            (panel_w - button_w) / 2,
                            panel_h - button_h - pad,
                            button_w, "OK", ok ? 0x25C281 : 0xEF4444);
    lv_obj_add_event_cb(btn, cellular_result_close_event_cb,
                        LV_EVENT_CLICKED, NULL);
    lv_obj_move_foreground(cellular_result_panel);
}

static void cellular_mqtt_refresh(void)
{
    char status[160];
    char broker[224];
    char topic[200];
    char payload[300];
    char log[NRF9151_LOG_VIEW_MAX];
    int connected;

    pthread_mutex_lock(&cellular_lock);
    connected = cellular_mqtt_connected;
    snprintf(status, sizeof(status), "%s", cellular_mqtt_status);
    snprintf(broker, sizeof(broker), "%s:%d  client=%s",
             cellular_mqtt_broker,
             cellular_mqtt_port > 0 ? cellular_mqtt_port : 1883,
             cellular_mqtt_client_id[0] ? cellular_mqtt_client_id :
             "auto");
    snprintf(topic, sizeof(topic), "%s: %s  QoS:%d  %s:%s",
             ui_tr("Topic"), cellular_mqtt_topic, cellular_mqtt_qos,
             ui_tr("Retain"), cellular_mqtt_retain ? ui_tr("yes") :
             ui_tr("no"));
    snprintf(payload, sizeof(payload), "%s: %s", ui_tr("Payload"),
             cellular_mqtt_payload[0] ? cellular_mqtt_payload : "-");
    snprintf(log, sizeof(log), "%s", cellular_mqtt_log[0] ?
             cellular_mqtt_log : ui_tr("MQTT log is empty"));
    pthread_mutex_unlock(&cellular_lock);

    if(cellular_mqtt_status_label) {
        lv_label_set_text(cellular_mqtt_status_label, ui_tr(status));
        lv_obj_set_style_text_color(cellular_mqtt_status_label,
                                    lv_color_hex(connected ? 0x25C281 :
                                                 0x94A3B8), 0);
    }
    if(cellular_mqtt_broker_label) {
        lv_label_set_text(cellular_mqtt_broker_label, broker);
    }
    if(cellular_mqtt_topic_label) {
        lv_label_set_text(cellular_mqtt_topic_label, topic);
    }
    if(cellular_mqtt_payload_label) {
        lv_label_set_text(cellular_mqtt_payload_label, payload);
    }
    if(cellular_mqtt_log_label) {
        lv_label_set_text(cellular_mqtt_log_label, log);
    }
}

static void cellular_status_refresh(void)
{
    char status[160];
    char link[160];
    char sim[160];
    char lte[160];
    char gnss[160];
    char imei[96];
    char apn[96];
    char signal[128];
    char operator_name[96];
    char ip_addr[96];
    char firmware[96];
    char registration[48];
    int lte_registered;
    int packet_attached;
    int pdp_active;
    int lte_signal_level;
    int lte_signal_valid;
    int registration_stat;
    unsigned long lte_status_age_s;
    char http_url[256];
    char http_post_spec[512];
    char network[192];
    char ttff[64];
    char ttff_value[32];
    char gnss_utc[32];
    char gnss_date[32];
    char gnss_pdop[24];
    char gnss_hdop[24];
    char gnss_vdop[24];
    char running_title[64];
    cellular_satellite_t sats_copy[NRF9151_MAX_SATS];
    cellular_constellation_counts_t constellations;
    double latitude = 0.0;
    double longitude = 0.0;
    double altitude_m = 0.0;
    double speed_knots = 0.0;
    double course_deg = 0.0;
    unsigned int satellite_count = 0;
    unsigned int nmea_rx_count = 0;
    int gnss_has_fix = 0;
    int has_altitude = 0;
    int has_speed = 0;
    int has_course = 0;
    int best_cn0 = 0;
    int avg_cn0 = 0;
    int active_cn0 = 0;
    uint64_t gnss_start_us;
    uint64_t gnss_fix_us;
    int gnss_fix_valid;
    int active;
    int monitor_active;
    int exists = k230_nrf9151_uart_present();
    k230_nrf9151_status_t manager_status;

    memset(&manager_status, 0, sizeof(manager_status));
    if(k230_nrf9151_read_status(&manager_status, 0) == 0) {
        cellular_apply_manager_status(&manager_status);
    } else {
        k230_nrf9151_status_init(&manager_status);
    }

    snprintf(firmware, sizeof(firmware), "%s",
             manager_status.firmware[0] ? manager_status.firmware : link);
    snprintf(registration, sizeof(registration), "%s",
             manager_status.lte_registration_reason[0] ?
             manager_status.lte_registration_reason : "unknown");
    lte_registered = manager_status.lte_registered;
    packet_attached = manager_status.packet_attached;
    pdp_active = manager_status.pdp_active;
    lte_signal_level = manager_status.lte_signal_level;
    lte_signal_valid = manager_status.lte_signal_valid;
    registration_stat = manager_status.lte_registration_stat;
    lte_status_age_s = manager_status.lte_status_age_s;

    pthread_mutex_lock(&cellular_lock);
    if(cellular_current_page == CELLULAR_PAGE_MODEM &&
       lte_status_age_s > 15UL &&
       (cellular_last_modem_refresh_request_us == 0ULL ||
        ui_monotonic_us() - cellular_last_modem_refresh_request_us >=
        15000000ULL)) {
        cellular_last_modem_refresh_request_us = ui_monotonic_us();
        pthread_mutex_unlock(&cellular_lock);
        k230_nrf9151_status_monitor_request_refresh();
    } else {
        pthread_mutex_unlock(&cellular_lock);
    }

    pthread_mutex_lock(&cellular_lock);
    snprintf(status, sizeof(status), "%s", cellular_status);
    snprintf(link, sizeof(link), "%s", cellular_link_status);
    snprintf(sim, sizeof(sim), "%s", cellular_sim_status);
    snprintf(lte, sizeof(lte), "%s", cellular_lte_status);
    snprintf(gnss, sizeof(gnss), "%s", cellular_gnss_status);
    snprintf(imei, sizeof(imei), "%s", cellular_imei_status);
    snprintf(apn, sizeof(apn), "%s", cellular_apn_status);
    snprintf(signal, sizeof(signal), "%s", cellular_signal_status);
    snprintf(operator_name, sizeof(operator_name), "%s",
             cellular_operator_status);
    snprintf(ip_addr, sizeof(ip_addr), "%s", cellular_ip_status);
    snprintf(http_url, sizeof(http_url), "%s", cellular_http_url);
    snprintf(http_post_spec, sizeof(http_post_spec), "%s",
             cellular_http_post_spec);
    snprintf(network, sizeof(network), "%s", cellular_network_status);
    memcpy(sats_copy, cellular_sats, sizeof(sats_copy));
    latitude = manager_status.latitude;
    longitude = manager_status.longitude;
    altitude_m = manager_status.altitude_m;
    speed_knots = manager_status.speed_knots;
    course_deg = manager_status.course_deg;
    satellite_count = manager_status.satellites;
    nmea_rx_count = manager_status.nmea_rx_count;
    gnss_has_fix = manager_status.gnss_has_fix;
    has_altitude = manager_status.has_altitude;
    has_speed = manager_status.has_speed;
    has_course = manager_status.has_course;
    snprintf(gnss_utc, sizeof(gnss_utc), "%s",
             manager_status.gnss_utc_time[0] ?
             manager_status.gnss_utc_time : "--");
    snprintf(gnss_date, sizeof(gnss_date), "%s",
             manager_status.gnss_utc_date[0] ?
             manager_status.gnss_utc_date : "--");
    snprintf(gnss_pdop, sizeof(gnss_pdop), "%s",
             manager_status.gnss_pdop[0] ? manager_status.gnss_pdop : "--");
    snprintf(gnss_hdop, sizeof(gnss_hdop), "%s",
             manager_status.gnss_hdop[0] ? manager_status.gnss_hdop : "--");
    snprintf(gnss_vdop, sizeof(gnss_vdop), "%s",
             manager_status.gnss_vdop[0] ? manager_status.gnss_vdop : "--");
    gnss_start_us = cellular_gnss_start_us;
    gnss_fix_us = cellular_gnss_fix_us;
    gnss_fix_valid = cellular_gnss_fix_valid;
    active = cellular_worker_active;
    monitor_active = cellular_cno_monitor_active;
    snprintf(running_title, sizeof(running_title), "%s",
             cellular_running_title);
    pthread_mutex_unlock(&cellular_lock);
    cellular_ttff_text(ttff, sizeof(ttff), gnss_start_us, gnss_fix_us,
                       gnss_fix_valid);
    cellular_ttff_value_text(ttff_value, sizeof(ttff_value), gnss_start_us,
                             gnss_fix_us, gnss_fix_valid);
    cellular_sat_stats(sats_copy, NRF9151_MAX_SATS, &best_cn0, &avg_cn0,
                       &active_cn0);
    cellular_sat_constellation_counts(sats_copy, NRF9151_MAX_SATS,
                                      &constellations);

    if(cellular_status_label) {
        char text[224];

        snprintf(text, sizeof(text), "%s  EN=%s  %s",
                 exists ? NRF9151_UART_DEV : ui_tr("nRF9151 UART missing"),
                 NRF9151_EN_CONTROL_ENABLED ? "GPIO2" : "external",
                 active || monitor_active ? ui_tr("Running") : ui_tr(status));
        lv_label_set_text(cellular_status_label, text);
        lv_obj_set_style_text_color(cellular_status_label,
                                    lv_color_hex(exists ? 0x25C281 : 0xF5A524),
                                    0);
    }
    if(cellular_menu_modem_value) {
        char text[192];

        snprintf(text, sizeof(text), "%s  %s",
                 sim[0] ? sim : "--", lte[0] ? lte : "--");
        lv_label_set_text(cellular_menu_modem_value, text);
    }
    if(cellular_menu_gnss_value) {
        char text[160];

        snprintf(text, sizeof(text), "%s  S%u  C/N0 %d/%d",
                 gnss_has_fix ? "Fix" :
                 (manager_status.gnss_running ? "Searching" : "Off"),
                 satellite_count, best_cn0, avg_cn0);
        lv_label_set_text(cellular_menu_gnss_value, text);
    }
    if(cellular_menu_http_value) {
        lv_label_set_text(cellular_menu_http_value, network);
    }
    if(cellular_menu_mqtt_value) {
        char mqtt_status[160];

        pthread_mutex_lock(&cellular_lock);
        snprintf(mqtt_status, sizeof(mqtt_status), "%s", cellular_mqtt_status);
        pthread_mutex_unlock(&cellular_lock);
        lv_label_set_text(cellular_menu_mqtt_value, ui_tr(mqtt_status));
    }
    if(cellular_modem_detail_label) {
        char text[224];

        snprintf(text, sizeof(text), "Reg: %s (stat %d)  %s  age %lus",
                 registration, registration_stat,
                 lte_registered ? "registered" : "not registered",
                 lte_status_age_s);
        lv_label_set_text(cellular_modem_detail_label, ui_tr(text));
    }
    if(cellular_modem_chip_label) {
        lv_label_set_text(cellular_modem_chip_label, "nRF9151");
    }
    if(cellular_modem_signal_label) {
        char text[176];

        snprintf(text, sizeof(text), "%s %d%s  %s", ui_tr("Level"),
                 lte_signal_valid ? lte_signal_level : ui_cellular_lte_signal_level(),
                 lte_signal_valid ? "" : " (unknown)", signal);
        lv_label_set_text(cellular_modem_signal_label, text);
    }
    if(cellular_modem_sim_label) {
        lv_label_set_text(cellular_modem_sim_label, ui_tr(sim));
    }
    if(cellular_modem_imei_label) {
        lv_label_set_text(cellular_modem_imei_label, imei);
    }
    if(cellular_modem_firmware_label) {
        lv_label_set_text(cellular_modem_firmware_label, ui_tr(firmware));
    }
    if(cellular_modem_application_label) {
        lv_label_set_text(cellular_modem_application_label,
                          manager_status.application_version[0] ?
                          manager_status.application_version : "--");
    }
    if(cellular_modem_operator_label) {
        lv_label_set_text(cellular_modem_operator_label,
                          operator_name[0] ? operator_name : "--");
    }
    if(cellular_modem_ip_label) {
        lv_label_set_text(cellular_modem_ip_label,
                          ip_addr[0] ? ip_addr : "--");
    }
    if(cellular_modem_apn_label) {
        lv_label_set_text(cellular_modem_apn_label, apn);
    }
    if(cellular_modem_pdp_label) {
        lv_label_set_text(cellular_modem_pdp_label,
                          ui_tr(pdp_active ? "Active" : "Inactive"));
    }
    if(cellular_modem_packet_label) {
        lv_label_set_text(cellular_modem_packet_label,
                          ui_tr(packet_attached ? "Attached" : "Detached"));
    }
    if(cellular_modem_lte_label) {
        lv_label_set_text(cellular_modem_lte_label, ui_tr(lte));
    }
    if(cellular_modem_uart_label) {
        lv_label_set_text(cellular_modem_uart_label,
                          exists ? NRF9151_UART_DEV :
                          ui_tr("nRF9151 UART missing"));
    }
    if(cellular_http_get_label) {
        char text[320];

        snprintf(text, sizeof(text), "%s\n%s", ui_tr("GET URL"), http_url);
        lv_label_set_text(cellular_http_get_label, text);
    }
    if(cellular_http_post_label) {
        char text[640];

        snprintf(text, sizeof(text), "%s\n%s", ui_tr("POST URL|body"),
                 http_post_spec);
        lv_label_set_text(cellular_http_post_label, text);
    }
    cellular_check_progress_refresh(
        active && strcmp(running_title, "MQTT Poll") != 0,
        status, running_title);
    cellular_result_popup_refresh();
    if(cellular_link_label) {
        lv_label_set_text(cellular_link_label, ui_tr(link));
    }
    if(cellular_sim_label) {
        lv_label_set_text(cellular_sim_label, ui_tr(sim));
    }
    if(cellular_lte_label) {
        lv_label_set_text(cellular_lte_label, ui_tr(lte));
    }
    if(cellular_gnss_label) {
        lv_label_set_text(cellular_gnss_label, ui_tr(gnss));
    }
    if(cellular_imei_label) {
        lv_label_set_text(cellular_imei_label, imei);
    }
    if(cellular_network_label) {
        lv_label_set_text(cellular_network_label, network);
    }
    if(cellular_gps_label) {
        lv_label_set_text(cellular_gps_label,
                          ui_tr(gnss_has_fix ? "Position locked" :
                                (manager_status.gnss_running ?
                                 "Searching satellites" : "GNSS off")));
        lv_obj_set_style_text_color(cellular_gps_label,
                                    lv_color_hex(gnss_has_fix ? 0x25C281 :
                                                 (manager_status.gnss_running ?
                                                  0xF5A524 : 0x94A3B8)), 0);
    }
    if(cellular_ttff_label) {
        lv_label_set_text(cellular_ttff_label, ttff);
        lv_obj_set_style_text_color(cellular_ttff_label,
                                    lv_color_hex(gnss_fix_valid ? 0x25C281 :
                                                 0xF5A524),
                                    0);
    }
    cellular_cn0_chart_refresh(sats_copy, NRF9151_MAX_SATS);
    cellular_sky_plot_refresh(sats_copy, NRF9151_MAX_SATS);
    if(cellular_sat_label) {
        char text[160];

        snprintf(text, sizeof(text),
                 "GPS %d  BDS %d  GAL %d  GLO %d  RX %u",
                 constellations.gps, constellations.beidou,
                 constellations.galileo, constellations.glonass,
                 nmea_rx_count);
        lv_label_set_text(cellular_sat_label, text);
    }
    if(cellular_gnss_position_label) {
        char text[192];
        char alt_text[32];

        snprintf(alt_text, sizeof(alt_text), "%s", "--");
        if(gnss_has_fix && has_altitude) {
            snprintf(alt_text, sizeof(alt_text), "%.1f m", altitude_m);
        }
        snprintf(text, sizeof(text),
                 "Lat  %s\nLon  %s\nAlt  %s",
                 "--", "--", alt_text);
        if(gnss_has_fix) {
            snprintf(text, sizeof(text),
                     "Lat  %.6f\nLon  %.6f\nAlt  %s",
                     latitude, longitude, alt_text);
        }
        lv_label_set_text(cellular_gnss_position_label, text);
    }
    if(cellular_gnss_precision_label) {
        char text[192];

        snprintf(text, sizeof(text),
                 "PDOP %s\nHDOP %s\nVDOP %s",
                 gnss_pdop, gnss_hdop, gnss_vdop);
        lv_label_set_text(cellular_gnss_precision_label, text);
    }
    if(cellular_gnss_motion_label) {
        char text[192];
        char speed_text[32];
        char course_text[32];

        snprintf(speed_text, sizeof(speed_text), "%s", "--");
        snprintf(course_text, sizeof(course_text), "%s", "--");
        if(gnss_has_fix && has_speed) {
            snprintf(speed_text, sizeof(speed_text), "%.1f kn", speed_knots);
        }
        if(gnss_has_fix && has_course) {
            snprintf(course_text, sizeof(course_text), "%.0f deg", course_deg);
        }
        snprintf(text, sizeof(text),
                 "Speed  %s\nCourse %s\nTTFF   %s",
                 speed_text, course_text, ttff_value);
        lv_label_set_text(cellular_gnss_motion_label, text);
    }
    if(cellular_gnss_time_label) {
        char text[224];

        snprintf(text, sizeof(text),
                 "Date  %s\nUTC   %s\nAge   %lds\nState %s",
                 gnss_date, gnss_utc, manager_status.age_seconds,
                 gnss_has_fix ? "Fix" :
                 (manager_status.gnss_running ? "Search" : "Off"));
        lv_label_set_text(cellular_gnss_time_label, text);
    }
    if(cellular_gnss_signal_summary_label) {
        lv_label_set_text_fmt(cellular_gnss_signal_summary_label, "%s",
                              gnss_has_fix ? "LOCKED" :
                              (manager_status.gnss_running ? "SEARCH" : "OFF"));
        lv_obj_set_style_text_color(cellular_gnss_signal_summary_label,
                                    lv_color_hex(gnss_has_fix ? 0x25C281 :
                                                 (manager_status.gnss_running ?
                                                  0xF5A524 : 0x94A3B8)), 0);
    }
    if(cellular_gnss_cno_stats_label) {
        lv_label_set_text_fmt(cellular_gnss_cno_stats_label,
                              "Best %d  Avg %d  Seen %d/%u",
                              best_cn0, avg_cn0, active_cn0, satellite_count);
    }
    cellular_mqtt_refresh();
}

int ui_cellular_lte_signal_level(void)
{
    k230_nrf9151_status_t status;
    static int last_valid_level;
    int level;
    int transient_refresh;

    if(!k230_nrf9151_uart_present()) {
        last_valid_level = 0;
        return 0;
    }
    if(k230_nrf9151_read_status(&status, 300) != 0) {
        return 0;
    }
    transient_refresh = strstr(status.lte_status, "Refreshing") ||
                        strstr(status.lte_status, "Checking");
    if(transient_refresh && last_valid_level > 0) {
        return last_valid_level;
    }
    if(!status.present || !status.link_ok || !status.sim_ready) {
        last_valid_level = 0;
        return 0;
    }
    level = status.lte_signal_valid && status.lte_signal_level > 0 ?
            status.lte_signal_level : 0;
    if(level > 0) {
        last_valid_level = level;
    } else {
        last_valid_level = 0;
    }
    return level;
}

static int cellular_open_uart(void)
{
    errno = ENOTSUP;
    return -1;
}

static void cellular_close_uart(int fd)
{
    int lock_fd;

    if(fd >= 0) {
        close(fd);
    }

    pthread_mutex_lock(&cellular_uart_owner_lock);
    lock_fd = cellular_uart_lock_fd;
    cellular_uart_lock_fd = -1;
    pthread_mutex_unlock(&cellular_uart_owner_lock);

    if(lock_fd >= 0) {
        k230_nrf9151_release_uart(lock_fd);
    }
}

static void cellular_response_clean(const char *src, char *dst, size_t dst_len)
{
    size_t j = 0;

    if(!dst || dst_len == 0) {
        return;
    }
    if(!src) {
        dst[0] = '\0';
        return;
    }
    for(size_t i = 0; src[i] && j + 1U < dst_len; i++) {
        char c = src[i];

        if(c == '\r') {
            continue;
        }
        if(c == '\n') {
            if(j > 0 && dst[j - 1U] != '\n') {
                dst[j++] = '\n';
            }
            continue;
        }
        dst[j++] = c;
    }
    dst[j] = '\0';
}

static int cellular_response_has_ok(const char *resp)
{
    return resp && (strstr(resp, "\r\nOK\r\n") ||
                    strstr(resp, "\nOK\n") ||
                    strstr(resp, "\r\nOK\n") ||
                    strstr(resp, "\nOK\r\n") ||
                    strcmp(resp, "OK") == 0);
}

static int cellular_response_has_error(const char *resp)
{
    return resp && (strstr(resp, "ERROR") || strstr(resp, "+CME ERROR") ||
                    strstr(resp, "+CMS ERROR"));
}

static int cellular_exchange_fd(int fd, const char *cmd, char *resp,
                                size_t resp_len, uint64_t timeout_us)
{
    char tx[128];
    char clean[768];
    uint64_t deadline;
    size_t used = 0;
    int result = -1;

    if(resp_len > 0) {
        resp[0] = '\0';
    }
    if(!cmd || !cmd[0]) {
        return -1;
    }

    snprintf(tx, sizeof(tx), "%s\r\n", cmd);
    cellular_log_append("> %s", cmd);
    if(write(fd, tx, strlen(tx)) < 0) {
        cellular_log_append("< write failed: %s", strerror(errno));
        return -1;
    }
    tcdrain(fd);

    deadline = ui_monotonic_us() + timeout_us;
    while(ui_monotonic_us() < deadline) {
        fd_set rfds;
        struct timeval tv;
        char buf[160];
        ssize_t rd;

        FD_ZERO(&rfds);
        FD_SET(fd, &rfds);
        tv.tv_sec = 0;
        tv.tv_usec = 200000;
        if(select(fd + 1, &rfds, NULL, NULL, &tv) <= 0) {
            continue;
        }
        rd = read(fd, buf, sizeof(buf) - 1);
        if(rd <= 0) {
            if(errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR) {
                continue;
            }
            break;
        }
        buf[rd] = '\0';
        if(resp && resp_len > 1U && used + (size_t)rd + 1U < resp_len) {
            memcpy(resp + used, buf, (size_t)rd);
            used += (size_t)rd;
            resp[used] = '\0';
        }
        if(cellular_response_has_ok(resp) || cellular_response_has_error(resp)) {
            break;
        }
    }

    if(resp && resp[0]) {
        cellular_response_clean(resp, clean, sizeof(clean));
        cellular_log_append("< %s", clean);
        result = cellular_response_has_ok(resp) ? 0 :
                 cellular_response_has_error(resp) ? 1 : -1;
    } else {
        cellular_log_append("< timeout");
    }
    return result;
}

static int cellular_try_led_mode(int fd, int mode, const char *reason)
{
    char cmd[32];
    char resp[256];
    int rc;

    if(fd < 0) {
        return -1;
    }
    snprintf(cmd, sizeof(cmd), "AT#XK230LED=%d", mode);
    rc = cellular_exchange_fd(fd, cmd, resp, sizeof(resp),
                              NRF9151_CMD_TIMEOUT_US);
    cellular_process_response_lines(resp);
    if(rc == 0) {
        cellular_log_append("GNSS LED %s mode=%d", reason ? reason : "set",
                            mode);
    } else {
        cellular_log_append("GNSS LED control unavailable rc=%d", rc);
    }
    return rc;
}

static void cellular_apply_led_auto_if_pending(int fd)
{
    int pending;

    pthread_mutex_lock(&cellular_lock);
    pending = cellular_led_auto_pending;
    if(pending) {
        cellular_led_auto_pending = 0;
    }
    pthread_mutex_unlock(&cellular_lock);

    if(pending) {
        cellular_try_led_mode(fd, 2, "fix");
    }
}

static int cellular_line_containing(const char *resp, const char *needle,
                                    char *out, size_t out_len)
{
    const char *p;

    if(!resp || !needle || !out || out_len == 0) {
        return -1;
    }
    out[0] = '\0';
    p = strstr(resp, needle);
    if(!p) {
        return -1;
    }
    while(p > resp && p[-1] != '\n' && p[-1] != '\r') {
        p--;
    }
    for(size_t i = 0; p[i] && p[i] != '\n' && p[i] != '\r' &&
        i + 1U < out_len; i++) {
        out[i] = p[i];
        out[i + 1U] = '\0';
    }
    ui_trim_text(out);
    return out[0] ? 0 : -1;
}

static int cellular_parse_int_field(const char *s)
{
    if(!s || !s[0]) {
        return -1;
    }
    return atoi(s);
}

static int cellular_nmea_checksum_ok(const char *line)
{
    const char *star;
    unsigned int calc = 0;
    unsigned int expect;

    if(!line || line[0] != '$') {
        return 0;
    }
    star = strchr(line, '*');
    if(!star) {
        return 1;
    }
    if(!isxdigit((unsigned char)star[1]) ||
       !isxdigit((unsigned char)star[2])) {
        return 0;
    }
    for(const char *p = line + 1; p < star; p++) {
        calc ^= (unsigned char)*p;
    }
    expect = (unsigned int)strtoul(star + 1, NULL, 16);
    return (calc & 0xFFU) == (expect & 0xFFU);
}

static int cellular_nmea_split(char *body, char **fields, int max_fields)
{
    int count = 0;
    char *p = body;

    while(count < max_fields) {
        fields[count++] = p;
        while(*p && *p != ',') {
            p++;
        }
        if(!*p) {
            break;
        }
        *p++ = '\0';
    }
    return count;
}

static int cellular_nmea_coord_to_decimal(const char *value, const char *dir,
                                          char *out, size_t out_len)
{
    int deg_width;
    int degrees;
    double raw;
    double minutes;
    double decimal;
    char deg_str[4];

    if(!value || !value[0] || !dir || !dir[0] || !out || out_len == 0) {
        return -1;
    }
    deg_width = (dir[0] == 'N' || dir[0] == 'S') ? 2 : 3;
    if((int)strlen(value) <= deg_width) {
        return -1;
    }
    memset(deg_str, 0, sizeof(deg_str));
    memcpy(deg_str, value, (size_t)deg_width);
    degrees = atoi(deg_str);
    raw = strtod(value + deg_width, NULL);
    minutes = raw / 60.0;
    decimal = (double)degrees + minutes;
    if(dir[0] == 'S' || dir[0] == 'W') {
        decimal = -decimal;
    }
    snprintf(out, out_len, "%.6f", decimal);
    return 0;
}

static void cellular_sat_status_rebuild_locked(void)
{
    char text[NRF9151_SAT_TEXT_MAX];
    size_t used = 0;
    int count = 0;
    int best = -1;

    used += snprintf(text + used, sizeof(text) - used,
                     "GPS C/N0 quality\n");
    for(size_t i = 0; i < NRF9151_MAX_SATS && used + 1U < sizeof(text); i++) {
        const cellular_satellite_t *sat = &cellular_sats[i];
        char bar[16];
        int bars;

        if(!sat->valid) {
            continue;
        }
        bars = sat->cn0 > 0 ? sat->cn0 / 4 : 0;
        if(bars > 12) {
            bars = 12;
        }
        memset(bar, '#', (size_t)bars);
        bar[bars] = '\0';
        used += snprintf(text + used, sizeof(text) - used,
                         "%s%02d  el%02d az%03d  %2d dB-Hz  %-12s\n",
                         sat->talker, sat->prn, sat->elevation, sat->azimuth,
                         sat->cn0, bar);
        if(sat->cn0 > best) {
            best = sat->cn0;
        }
        count++;
    }
    if(count == 0) {
        snprintf(cellular_sat_status, sizeof(cellular_sat_status),
                 "%s", "No satellite data");
    } else {
        snprintf(cellular_sat_status, sizeof(cellular_sat_status),
                 "%s", text);
    }
}

static void cellular_nmea_upsert_sat(const char *talker, int prn, int elevation,
                                     int azimuth, int cn0)
{
    cellular_satellite_t *slot = NULL;
    uint64_t now = ui_monotonic_us();

    if(!talker || prn <= 0) {
        return;
    }

    pthread_mutex_lock(&cellular_lock);
    for(size_t i = 0; i < NRF9151_MAX_SATS; i++) {
        if(cellular_sats[i].valid &&
           cellular_sats[i].prn == prn &&
           strcmp(cellular_sats[i].talker, talker) == 0) {
            slot = &cellular_sats[i];
            break;
        }
        if(!cellular_sats[i].valid && !slot) {
            slot = &cellular_sats[i];
        }
    }
    if(slot) {
        snprintf(slot->talker, sizeof(slot->talker), "%s", talker);
        slot->prn = prn;
        slot->elevation = elevation >= 0 ? elevation : 0;
        slot->azimuth = azimuth >= 0 ? azimuth : 0;
        slot->cn0 = cn0 >= 0 ? cn0 : 0;
        slot->last_seen_us = now;
        slot->valid = 1;
        cellular_sat_status_rebuild_locked();
    }
    pthread_mutex_unlock(&cellular_lock);
}

static void cellular_nmea_parse_gga(char **fields, int count)
{
    char lat[32] = "";
    char lon[32] = "";
    const char *utc = count > 1 ? fields[1] : "";
    const char *hdop = count > 8 ? fields[8] : "";
    int fix = count > 6 ? cellular_parse_int_field(fields[6]) : -1;
    int sats = count > 7 ? cellular_parse_int_field(fields[7]) : -1;
    int first_fix = 0;
    double ttff_s = 0.0;
    double lat_value = 0.0;
    double lon_value = 0.0;
    double alt_value = 0.0;
    int has_alt = 0;

    if(count > 5) {
        cellular_nmea_coord_to_decimal(fields[2], fields[3], lat, sizeof(lat));
        cellular_nmea_coord_to_decimal(fields[4], fields[5], lon, sizeof(lon));
    }
    if(lat[0] && lon[0]) {
        lat_value = strtod(lat, NULL);
        lon_value = strtod(lon, NULL);
    }
    if(count > 9 && fields[9] && fields[9][0]) {
        alt_value = strtod(fields[9], NULL);
        has_alt = isfinite(alt_value) ? 1 : 0;
    }

    pthread_mutex_lock(&cellular_lock);
    if(fix > 0 && lat[0] && lon[0]) {
        first_fix = cellular_gnss_note_fix_locked(&ttff_s);
        snprintf(cellular_gps_status, sizeof(cellular_gps_status),
                 "Fix %d  Sat %d  HDOP %s\nLat %s\nLon %s",
                 fix, sats, hdop[0] ? hdop : "--", lat, lon);
        snprintf(cellular_gnss_status, sizeof(cellular_gnss_status),
                 "%s", "OK");
    } else {
        snprintf(cellular_gps_status, sizeof(cellular_gps_status),
                 "No fix  Sat=%d  HDOP=%s\nUTC=%s",
                 sats, hdop[0] ? hdop : "--", utc[0] ? utc : "--");
        snprintf(cellular_gnss_status, sizeof(cellular_gnss_status),
                 "%s", "OK");
    }
    pthread_mutex_unlock(&cellular_lock);
    if(fix > 0 && lat[0] && lon[0]) {
        cellular_gnss_write_fix_cache(lat_value, lon_value, has_alt, alt_value,
                                      sats, "lte-gga");
    }
    if(first_fix) {
        cellular_log_append("GNSS first fix TTFF %.1fs", ttff_s);
    }
}

static void cellular_nmea_parse_rmc(char **fields, int count)
{
    char lat[32] = "";
    char lon[32] = "";
    const char *valid = count > 2 ? fields[2] : "";
    const char *speed = count > 7 ? fields[7] : "";
    int first_fix;
    double ttff_s = 0.0;
    double lat_value = 0.0;
    double lon_value = 0.0;

    if(count > 6) {
        cellular_nmea_coord_to_decimal(fields[3], fields[4], lat, sizeof(lat));
        cellular_nmea_coord_to_decimal(fields[5], fields[6], lon, sizeof(lon));
    }
    if(valid[0] != 'A' || !lat[0] || !lon[0]) {
        return;
    }
    lat_value = strtod(lat, NULL);
    lon_value = strtod(lon, NULL);

    pthread_mutex_lock(&cellular_lock);
    first_fix = cellular_gnss_note_fix_locked(&ttff_s);
    snprintf(cellular_gps_status, sizeof(cellular_gps_status),
             "RMC valid  Speed %s kn\nLat %s\nLon %s",
             speed[0] ? speed : "--", lat, lon);
    snprintf(cellular_gnss_status, sizeof(cellular_gnss_status),
             "%s", "OK");
    pthread_mutex_unlock(&cellular_lock);
    cellular_gnss_write_fix_cache(lat_value, lon_value, 0, 0.0, -1,
                                  "lte-rmc");
    if(first_fix) {
        cellular_log_append("GNSS first fix TTFF %.1fs", ttff_s);
    }
}

static void cellular_parse_gnsspos(const char *line)
{
    const char *p;
    double lat = 0.0;
    double lon = 0.0;
    double alt = 0.0;
    double acc = 0.0;
    double speed = 0.0;
    double heading = 0.0;
    char datetime[64] = "";
    int parsed;
    int first_fix;
    double ttff_s = 0.0;

    if(!line) {
        return;
    }
    p = strchr(line, ':');
    if(!p) {
        return;
    }
    p = cellular_skip_spaces(p + 1);
    parsed = sscanf(p, "%lf,%lf,%lf,%lf,%lf,%lf,\"%63[^\"]\"",
                    &lat, &lon, &alt, &acc, &speed, &heading, datetime);
    if(parsed < 2) {
        cellular_log_append("GNSS POS parse failed: %.96s", line);
        return;
    }

    pthread_mutex_lock(&cellular_lock);
    first_fix = cellular_gnss_note_fix_locked(&ttff_s);
    snprintf(cellular_gps_status, sizeof(cellular_gps_status),
             "POS fix  Acc %.1fm\nLat %.6f\nLon %.6f",
             acc, lat, lon);
    snprintf(cellular_gnss_status, sizeof(cellular_gnss_status),
             "%s", "OK");
    pthread_mutex_unlock(&cellular_lock);
    cellular_gnss_write_fix_cache(lat, lon, parsed >= 3, alt, -1,
                                  "lte-xgnsspos");

    if(first_fix) {
        cellular_log_append("GNSS first fix TTFF %.1fs from XGNSSPOS", ttff_s);
    }
}

static void cellular_nmea_parse_gsv(const char *talker, char **fields,
                                    int count)
{
    int total_sats = count > 3 ? cellular_parse_int_field(fields[3]) : -1;

    for(int i = 4; i + 3 < count; i += 4) {
        int prn = cellular_parse_int_field(fields[i]);
        int elevation = cellular_parse_int_field(fields[i + 1]);
        int azimuth = cellular_parse_int_field(fields[i + 2]);
        int cn0 = cellular_parse_int_field(fields[i + 3]);

        if(prn > 0) {
            cellular_nmea_upsert_sat(talker, prn, elevation, azimuth, cn0);
        }
    }
    if(total_sats >= 0) {
        pthread_mutex_lock(&cellular_lock);
        if(strcmp(cellular_sat_status, "No satellite data") == 0) {
            snprintf(cellular_sat_status, sizeof(cellular_sat_status),
                     "GSV reports %d satellites, no C/N0 yet", total_sats);
        }
        pthread_mutex_unlock(&cellular_lock);
    }
}

static void cellular_nmea_parse_sentence(const char *line)
{
    char body[NRF9151_NMEA_LINE_MAX];
    char talker[3] = "";
    char type[4] = "";
    char *fields[32];
    const char *star;
    size_t len;
    int count;

    if(!line || line[0] != '$') {
        return;
    }
    if(!cellular_nmea_checksum_ok(line)) {
        cellular_log_append("NMEA checksum failed: %.80s", line);
        return;
    }

    star = strchr(line, '*');
    len = star ? (size_t)(star - line - 1) : strlen(line + 1);
    if(len >= sizeof(body)) {
        len = sizeof(body) - 1U;
    }
    memcpy(body, line + 1, len);
    body[len] = '\0';
    count = cellular_nmea_split(body, fields, (int)(sizeof(fields) /
                                  sizeof(fields[0])));
    if(count <= 0 || strlen(fields[0]) < 5U) {
        return;
    }
    snprintf(talker, sizeof(talker), "%.2s", fields[0]);
    snprintf(type, sizeof(type), "%.3s", fields[0] + strlen(fields[0]) - 3U);

    if(strcmp(type, "GGA") == 0) {
        cellular_nmea_parse_gga(fields, count);
    } else if(strcmp(type, "RMC") == 0) {
        cellular_nmea_parse_rmc(fields, count);
    } else if(strcmp(type, "GSV") == 0) {
        cellular_nmea_parse_gsv(talker, fields, count);
    }
}

static const char *cellular_skip_spaces(const char *s)
{
    while(s && *s && isspace((unsigned char)*s)) {
        s++;
    }
    return s ? s : "";
}

static int cellular_line_has_nmea_prefix(const char *line)
{
    return line && (strncmp(line, "$GP", 3) == 0 ||
                    strncmp(line, "$GN", 3) == 0 ||
                    strncmp(line, "$GA", 3) == 0 ||
                    strncmp(line, "$GB", 3) == 0 ||
                    strncmp(line, "$BD", 3) == 0);
}

static void cellular_note_nmea_sentence(const char *nmea)
{
    if(!nmea || !cellular_line_has_nmea_prefix(nmea)) {
        return;
    }

    pthread_mutex_lock(&cellular_lock);
    cellular_nmea_count++;
    snprintf(cellular_last_nmea, sizeof(cellular_last_nmea), "%s", nmea);
    pthread_mutex_unlock(&cellular_lock);
    cellular_nmea_parse_sentence(nmea);
}

static void cellular_process_uart_line(const char *line)
{
    char clean[NRF9151_UART_LINE_MAX];
    const char *nmea = NULL;

    if(!line) {
        return;
    }
    snprintf(clean, sizeof(clean), "%s", line);
    ui_trim_text(clean);
    if(!clean[0]) {
        return;
    }

    cellular_log_append("< %s", clean);

    pthread_mutex_lock(&cellular_lock);
    cellular_urc_count++;
    cellular_last_uart_us = ui_monotonic_us();
    snprintf(cellular_last_urc, sizeof(cellular_last_urc), "%s", clean);
    pthread_mutex_unlock(&cellular_lock);

    cellular_lte_update_from_line(clean, 0);

    if(strncmp(clean, "#XGNSSNMEA:", 11) == 0) {
        nmea = cellular_skip_spaces(clean + 11);
    } else if(cellular_line_has_nmea_prefix(clean)) {
        nmea = clean;
    }

    if(nmea && cellular_line_has_nmea_prefix(nmea)) {
        cellular_note_nmea_sentence(nmea);
        return;
    }

    if(strncmp(clean, "#XGNSSPOS:", 10) == 0) {
        cellular_parse_gnsspos(clean);
        return;
    }

    if(strncmp(clean, "#XGNSS:", 7) == 0 ||
       strncmp(clean, "GNSS:", 5) == 0 ||
       strncmp(clean, "#XNMEA:", 7) == 0 ||
       strncmp(clean, "#XGPS:", 6) == 0) {
        int gnss_active = cellular_response_gnss_active(clean);

        cellular_set_summary(cellular_gnss_status, sizeof(cellular_gnss_status),
                             "%s", gnss_active == 0 ? "FAIL" : "OK");
    }
}

static void cellular_uart_line_feed(char *line, size_t *used, const char *buf,
                                    size_t len)
{
    if(!line || !used || !buf) {
        return;
    }
    for(size_t i = 0; i < len; i++) {
        char c = buf[i];

        if(c == '\r') {
            continue;
        }
        if(c == '\n') {
            line[*used] = '\0';
            cellular_process_uart_line(line);
            *used = 0;
            continue;
        }
        if(*used + 1U >= NRF9151_UART_LINE_MAX) {
            line[*used] = '\0';
            cellular_process_uart_line(line);
            *used = 0;
        }
        line[(*used)++] = c;
    }
}

static void cellular_process_response_line(const char *line)
{
    char clean[NRF9151_UART_LINE_MAX];
    const char *nmea = NULL;

    if(!line) {
        return;
    }
    snprintf(clean, sizeof(clean), "%s", line);
    ui_trim_text(clean);
    if(!clean[0] || strcmp(clean, "OK") == 0 || strcmp(clean, "ERROR") == 0) {
        return;
    }

    if(strncmp(clean, "#XGNSSNMEA:", 11) == 0) {
        nmea = cellular_skip_spaces(clean + 11);
    } else if(cellular_line_has_nmea_prefix(clean)) {
        nmea = clean;
    }

    if(nmea && cellular_line_has_nmea_prefix(nmea)) {
        cellular_note_nmea_sentence(nmea);
        return;
    }

    if(strncmp(clean, "#XGNSSPOS:", 10) == 0) {
        cellular_parse_gnsspos(clean);
        return;
    }

    if(strncmp(clean, "#XGNSS:", 7) == 0 ||
       strncmp(clean, "GNSS:", 5) == 0 ||
       strncmp(clean, "#XNMEA:", 7) == 0 ||
       strncmp(clean, "#XGPS:", 6) == 0) {
        int gnss_active = cellular_response_gnss_active(clean);

        cellular_set_summary(cellular_gnss_status, sizeof(cellular_gnss_status),
                             "%s", gnss_active == 0 ? "FAIL" : "OK");
    }
}

static void cellular_process_response_lines(const char *resp)
{
    char line[NRF9151_UART_LINE_MAX];
    size_t used = 0;

    if(!resp) {
        return;
    }
    for(size_t i = 0; resp[i]; i++) {
        char c = resp[i];

        if(c == '\r') {
            continue;
        }
        if(c == '\n') {
            line[used] = '\0';
            cellular_process_response_line(line);
            used = 0;
            continue;
        }
        if(used + 1U >= sizeof(line)) {
            line[used] = '\0';
            cellular_process_response_line(line);
            used = 0;
        }
        line[used++] = c;
    }
    if(used > 0U) {
        line[used] = '\0';
        cellular_process_response_line(line);
    }
}

static int cellular_response_gnss_active(const char *resp)
{
    char line[160];
    const char *p;

    if(cellular_line_containing(resp, "#XGNSS:", line, sizeof(line)) != 0 &&
       cellular_line_containing(resp, "GNSS:", line, sizeof(line)) != 0) {
        return -1;
    }
    p = strchr(line, ':');
    if(!p) {
        return -1;
    }
    p = cellular_skip_spaces(p + 1);
    return atoi(p) > 0;
}

static int cellular_xsim_ready_line(const char *line)
{
    const char *p = strchr(line, ':');

    if(!p) {
        return 0;
    }
    p = cellular_skip_spaces(p + 1);
    return atoi(p) > 0;
}

static int cellular_cpin_ready_line(const char *line)
{
    const char *p = strchr(line, ':');

    if(!p) {
        return 0;
    }
    p = cellular_skip_spaces(p + 1);
    return strncmp(p, "READY", 5) == 0 || strncmp(p, "SIM PIN", 7) == 0 ||
           strncmp(p, "SIM PUK", 7) == 0;
}

static int cellular_iccid_line_valid(const char *line)
{
    const char *p = strchr(line, ':');

    if(!p) {
        return 0;
    }
    p = cellular_skip_spaces(p + 1);
    while(*p) {
        if(isdigit((unsigned char)*p)) {
            return 1;
        }
        p++;
    }
    return 0;
}

static int cellular_response_has_imsi(const char *resp)
{
    const char *p = resp;

    while(p && *p) {
        const char *line = p;
        size_t digits = 0;

        while(*p && *p != '\n' && *p != '\r') {
            p++;
        }
        for(const char *q = line; q < p; q++) {
            if(isdigit((unsigned char)*q)) {
                digits++;
            } else if(!isspace((unsigned char)*q)) {
                digits = 0;
                break;
            }
        }
        if(digits >= 5U) {
            return 1;
        }
        while(*p == '\n' || *p == '\r') {
            p++;
        }
    }
    return 0;
}

static int cellular_response_numeric_line(const char *resp, char *out,
                                          size_t out_len, size_t min_digits,
                                          size_t max_digits)
{
    const char *p = resp;

    if(!resp || !out || out_len == 0) {
        return -1;
    }
    out[0] = '\0';
    while(p && *p) {
        const char *line = p;
        char digits[32];
        size_t count = 0;
        int invalid = 0;

        while(*p && *p != '\n' && *p != '\r') {
            p++;
        }
        for(const char *q = line; q < p; q++) {
            if(isdigit((unsigned char)*q)) {
                if(count + 1U < sizeof(digits)) {
                    digits[count++] = *q;
                }
            } else if(!isspace((unsigned char)*q)) {
                invalid = 1;
                break;
            }
        }
        if(!invalid && count >= min_digits && count <= max_digits) {
            size_t copy = count;

            if(copy >= out_len) {
                copy = out_len - 1U;
            }
            memcpy(out, digits, copy);
            out[copy] = '\0';
            return 0;
        }
        while(*p == '\n' || *p == '\r') {
            p++;
        }
    }
    return -1;
}

static int cellular_crsm_success_line(const char *line)
{
    const char *p = strchr(line, ':');
    int sw1;

    if(!p) {
        return 0;
    }
    p = cellular_skip_spaces(p + 1);
    sw1 = atoi(p);
    return sw1 == 144 || sw1 == 145;
}

static void cellular_lte_sim_fault_set(int fault)
{
    pthread_mutex_lock(&cellular_lock);
    cellular_lte_sim_fault_seen = fault ? 1 : 0;
    pthread_mutex_unlock(&cellular_lock);
}

static int cellular_lte_sim_fault_snapshot(void)
{
    int fault;

    pthread_mutex_lock(&cellular_lock);
    fault = cellular_lte_sim_fault_seen;
    pthread_mutex_unlock(&cellular_lock);
    return fault;
}

static int cellular_cereg_stat_from_line(const char *line)
{
    const char *p = strchr(line, ':');
    char *end = NULL;
    long first;
    long second = -1;

    if(!p) {
        return -1;
    }
    p = cellular_skip_spaces(p + 1);
    errno = 0;
    first = strtol(p, &end, 10);
    if(errno != 0 || end == p) {
        return -1;
    }
    p = cellular_skip_spaces(end);
    if(*p == ',') {
        p = cellular_skip_spaces(p + 1);
        errno = 0;
        second = strtol(p, &end, 10);
        if(errno == 0 && end != p) {
            return (int)second;
        }
    }
    return (int)first;
}

static const char *cellular_cereg_stat_text(int stat)
{
    switch(stat) {
    case 0:
        return "Not registered";
    case 1:
        return "Registered home";
    case 2:
        return "Searching";
    case 3:
        return "Registration denied";
    case 4:
        return "Unknown";
    case 5:
        return "Registered roaming";
    case 90:
        return "SIM/network error";
    default:
        return NULL;
    }
}

static int cellular_line_first_quoted(const char *line, char *out,
                                      size_t out_len)
{
    const char *start;
    const char *end;
    size_t len;

    if(!line || !out || out_len == 0) {
        return -1;
    }
    out[0] = '\0';
    start = strchr(line, '"');
    if(!start) {
        return -1;
    }
    start++;
    end = strchr(start, '"');
    if(!end || end <= start) {
        return -1;
    }
    len = (size_t)(end - start);
    if(len >= out_len) {
        len = out_len - 1U;
    }
    memcpy(out, start, len);
    out[len] = '\0';
    return out[0] ? 0 : -1;
}

static int cellular_line_cgpaddr_ip(const char *line, char *out,
                                    size_t out_len)
{
    const char *p;
    size_t len = 0;

    if(!line || !out || out_len == 0) {
        return -1;
    }
    out[0] = '\0';
    if(cellular_line_first_quoted(line, out, out_len) == 0) {
        return strcmp(out, "0.0.0.0") == 0 ? -1 : 0;
    }
    p = strchr(line, ':');
    if(!p) {
        return -1;
    }
    p = strchr(p, ',');
    if(!p) {
        return -1;
    }
    p = cellular_skip_spaces(p + 1);
    while(p[len] && p[len] != ',' && p[len] != '\r' && p[len] != '\n' &&
          !isspace((unsigned char)p[len])) {
        len++;
    }
    if(len == 0 || len >= out_len) {
        return -1;
    }
    memcpy(out, p, len);
    out[len] = '\0';
    return strcmp(out, "0.0.0.0") == 0 ? -1 : 0;
}

static int cellular_line_cops_operator(const char *line, char *out,
                                       size_t out_len)
{
    const char *p;
    const char *start;
    const char *end;
    size_t len = 0;

    if(!line || !out || out_len == 0) {
        return -1;
    }
    out[0] = '\0';
    if(cellular_line_first_quoted(line, out, out_len) == 0) {
        return 0;
    }
    p = strchr(line, ':');
    if(!p) {
        return -1;
    }
    start = p + 1;
    end = start + strlen(start);
    while(start < end && (*start == ' ' || *start == ',')) {
        start++;
    }
    while(start < end && end[-1] && (end[-1] == '\r' || end[-1] == '\n' ||
          isspace((unsigned char)end[-1]))) {
        end--;
    }
    if(end <= start) {
        return -1;
    }
    len = (size_t)(end - start);
    if(len >= out_len) {
        len = out_len - 1U;
    }
    memcpy(out, start, len);
    out[len] = '\0';
    return out[0] ? 0 : -1;
}

static void cellular_lte_update_from_line(const char *line, int rc)
{
    char ip[64];
    char op[80];
    const char *p;
    int value;

    if(!line) {
        return;
    }
    if(strncmp(line, "+CEREG:", 7) == 0) {
        int stat = cellular_cereg_stat_from_line(line);
        const char *text = cellular_cereg_stat_text(stat);

        if(stat == 90 && cellular_lte_sim_fault_snapshot()) {
            cellular_set_summary(cellular_lte_status,
                                 sizeof(cellular_lte_status),
                                 "SIM not detected");
        } else if(rc == 0 && text) {
            cellular_set_summary(cellular_lte_status,
                                 sizeof(cellular_lte_status), "%s", text);
        } else if(stat >= 0) {
            cellular_set_summary(cellular_lte_status,
                                 sizeof(cellular_lte_status),
                                 "CEREG %d", stat);
        } else {
            cellular_set_summary(cellular_lte_status,
                                 sizeof(cellular_lte_status),
                                 rc == 0 ? "CEREG OK" : "CEREG fail");
        }
        return;
    }
    if(strncmp(line, "+CGATT:", 8) == 0) {
        p = strchr(line, ':');
        value = p ? atoi(cellular_skip_spaces(p + 1)) : 0;
        cellular_set_summary(cellular_lte_status,
                             sizeof(cellular_lte_status),
                             value ? "Packet attached" : "Not attached");
        return;
    }
    if(strncmp(line, "+CGACT:", 8) == 0) {
        p = strrchr(line, ',');
        value = p ? atoi(cellular_skip_spaces(p + 1)) : 0;
        if(value) {
            cellular_set_summary(cellular_lte_status,
                                 sizeof(cellular_lte_status), "PDP active");
        }
        return;
    }
    if(strncmp(line, "+CGPADDR:", 9) == 0) {
        if(cellular_line_cgpaddr_ip(line, ip, sizeof(ip)) == 0) {
            cellular_set_ip(ip);
            cellular_set_summary(cellular_lte_status,
                                 sizeof(cellular_lte_status), "IP %s", ip);
        }
        return;
    }
    if(strncmp(line, "+COPS:", 6) == 0) {
        if(cellular_line_cops_operator(line, op, sizeof(op)) == 0) {
            cellular_set_operator(op);
        }
        return;
    }
    if(strncmp(line, "#XPING:", 7) == 0) {
        cellular_set_summary(cellular_lte_status, sizeof(cellular_lte_status),
                             strstr(line, "average") ? "Ping OK" :
                             "Ping reply");
        return;
    }
}

static void cellular_sim_mark_positive(void)
{
    pthread_mutex_lock(&cellular_lock);
    cellular_sim_positive_seen = 1;
    snprintf(cellular_sim_status, sizeof(cellular_sim_status), "%s", "OK");
    pthread_mutex_unlock(&cellular_lock);
}

static int cellular_sim_positive_snapshot(void)
{
    int positive;

    pthread_mutex_lock(&cellular_lock);
    positive = cellular_sim_positive_seen;
    pthread_mutex_unlock(&cellular_lock);
    return positive;
}

static void cellular_sim_mark_fail_if_no_positive(void)
{
    pthread_mutex_lock(&cellular_lock);
    if(!cellular_sim_positive_seen) {
        snprintf(cellular_sim_status, sizeof(cellular_sim_status), "%s", "FAIL");
    }
    pthread_mutex_unlock(&cellular_lock);
}

static void cellular_set_action_result(cellular_action_t action, int ok)
{
    const char *text = ok ? "OK" : "FAIL";

    switch(action) {
    case CELLULAR_ACTION_LINK:
        cellular_set_summary(cellular_link_status, sizeof(cellular_link_status),
                             "%s", text);
        break;
    case CELLULAR_ACTION_SIM:
        cellular_set_summary(cellular_sim_status, sizeof(cellular_sim_status),
                             "%s", text);
        break;
    case CELLULAR_ACTION_LTE_STATUS:
    case CELLULAR_ACTION_LTE_GNSS_MODE:
        cellular_set_summary(cellular_lte_status, sizeof(cellular_lte_status),
                             "%s", text);
        break;
    case CELLULAR_ACTION_GNSS_START:
    case CELLULAR_ACTION_GNSS_STATUS:
    case CELLULAR_ACTION_GNSS_NMEA:
    case CELLULAR_ACTION_GNSS_STOP:
    case CELLULAR_ACTION_FULL_TEST:
        cellular_set_summary(cellular_gnss_status, sizeof(cellular_gnss_status),
                             "%s", text);
        break;
    case CELLULAR_ACTION_HTTP_GET:
    case CELLULAR_ACTION_HTTP_POST:
    case CELLULAR_ACTION_MQTT_TEST:
    case CELLULAR_ACTION_MQTT_CONNECT:
    case CELLULAR_ACTION_MQTT_DISCONNECT:
    case CELLULAR_ACTION_MQTT_SUBSCRIBE:
    case CELLULAR_ACTION_MQTT_UNSUBSCRIBE:
    case CELLULAR_ACTION_MQTT_PUBLISH:
    case CELLULAR_ACTION_MQTT_POLL:
        cellular_set_summary(cellular_lte_status, sizeof(cellular_lte_status),
                             "%s", text);
        break;
    }
}

static void cellular_update_from_response(cellular_action_t action,
                                          const char *cmd, const char *resp,
                                          int rc)
{
    char line[160];

    cellular_process_response_lines(resp);

    if(rc == 0 && strcmp(cmd, "AT") == 0) {
        cellular_set_summary(cellular_link_status, sizeof(cellular_link_status),
                             "OK");
    } else if(rc != 0 && strcmp(cmd, "AT") == 0) {
        cellular_set_summary(cellular_link_status, sizeof(cellular_link_status),
                             "FAIL");
    }

    if(rc == 0 && strcmp(cmd, "AT+CGSN") == 0) {
        char imei[32];

        if(cellular_response_numeric_line(resp, imei, sizeof(imei), 14, 17) == 0) {
            cellular_set_imei(imei);
        }
        if(action == CELLULAR_ACTION_LINK ||
           action == CELLULAR_ACTION_FULL_TEST) {
            cellular_set_summary(cellular_link_status,
                                 sizeof(cellular_link_status), "OK");
        }
    }
    if(rc == 0 && strcmp(cmd, "AT+CGMR") == 0) {
        char version[96];

        if(cellular_line_containing(resp, "mfw_", version,
                                    sizeof(version)) == 0) {
            cellular_set_summary(cellular_link_status,
                                 sizeof(cellular_link_status),
                                 "%s", version);
        }
    }

    if(cellular_line_containing(resp, "%XSIM:", line, sizeof(line)) == 0) {
        if(rc == 0 && cellular_xsim_ready_line(line)) {
            cellular_sim_mark_positive();
            if(action == CELLULAR_ACTION_LTE_STATUS ||
               action == CELLULAR_ACTION_LTE_GNSS_MODE) {
                cellular_lte_sim_fault_set(0);
            }
        } else {
            cellular_sim_mark_fail_if_no_positive();
            if(action == CELLULAR_ACTION_LTE_STATUS ||
               action == CELLULAR_ACTION_LTE_GNSS_MODE) {
                cellular_lte_sim_fault_set(1);
                cellular_set_summary(cellular_lte_status,
                                     sizeof(cellular_lte_status),
                                     "SIM not detected");
            }
        }
    }
    if(cellular_line_containing(resp, "+CPIN:", line, sizeof(line)) == 0) {
        if(rc == 0 && cellular_cpin_ready_line(line)) {
            cellular_sim_mark_positive();
            if(action == CELLULAR_ACTION_LTE_STATUS ||
               action == CELLULAR_ACTION_LTE_GNSS_MODE) {
                cellular_lte_sim_fault_set(0);
            }
        } else {
            cellular_sim_mark_fail_if_no_positive();
            if(action == CELLULAR_ACTION_LTE_STATUS ||
               action == CELLULAR_ACTION_LTE_GNSS_MODE) {
                cellular_lte_sim_fault_set(1);
                cellular_set_summary(cellular_lte_status,
                                     sizeof(cellular_lte_status),
                                     "SIM not ready");
            }
        }
    }
    if(cellular_line_containing(resp, "%XICCID:", line, sizeof(line)) == 0) {
        if(rc == 0 && cellular_iccid_line_valid(line)) {
            cellular_sim_mark_positive();
        } else {
            cellular_sim_mark_fail_if_no_positive();
        }
    }
    if((action == CELLULAR_ACTION_SIM || action == CELLULAR_ACTION_FULL_TEST) &&
       rc == 0 && strcmp(cmd, "AT+CIMI") == 0) {
        if(cellular_response_has_imsi(resp)) {
            cellular_sim_mark_positive();
        }
    }
    if(cellular_line_containing(resp, "+CRSM:", line, sizeof(line)) == 0) {
        if(rc == 0 && cellular_crsm_success_line(line)) {
            cellular_sim_mark_positive();
        } else {
            cellular_sim_mark_fail_if_no_positive();
        }
    }

    if(cellular_line_containing(resp, "+CEREG:", line, sizeof(line)) == 0) {
        cellular_lte_update_from_line(line, rc);
    }
    if(cellular_line_containing(resp, "+CGATT:", line, sizeof(line)) == 0) {
        cellular_lte_update_from_line(line, rc);
    }
    if(cellular_line_containing(resp, "+CGACT:", line, sizeof(line)) == 0) {
        cellular_lte_update_from_line(line, rc);
    }
    if(cellular_line_containing(resp, "+CGPADDR:", line, sizeof(line)) == 0) {
        cellular_lte_update_from_line(line, rc);
    }
    if(cellular_line_containing(resp, "+COPS:", line, sizeof(line)) == 0) {
        cellular_lte_update_from_line(line, rc);
    }
    if(cellular_line_containing(resp, "#XPING:", line, sizeof(line)) == 0) {
        cellular_lte_update_from_line(line, rc);
    }

    if(cellular_line_containing(resp, "#XGNSS:", line, sizeof(line)) == 0 ||
       cellular_line_containing(resp, "GNSS:", line, sizeof(line)) == 0) {
        int gnss_active = cellular_response_gnss_active(line);

        cellular_set_summary(cellular_gnss_status, sizeof(cellular_gnss_status),
                             rc == 0 && gnss_active != 0 ? "OK" : "FAIL");
    } else if(cellular_line_containing(resp, "#XGPS:", line, sizeof(line)) == 0 ||
              cellular_line_containing(resp, "#XNMEA:", line,
                                       sizeof(line)) == 0) {
        cellular_set_summary(cellular_gnss_status, sizeof(cellular_gnss_status),
                             rc == 0 ? "OK" : "FAIL");
    }
    if(rc != 0 && strstr(cmd, "AT#X")) {
        if(action == CELLULAR_ACTION_FULL_TEST &&
           strcmp(cmd, "AT#XGNSS=1,0,0,0") == 0) {
            cellular_set_summary(cellular_gnss_status,
                                 sizeof(cellular_gnss_status),
                                 "FAIL");
        } else {
            cellular_set_summary(cellular_gnss_status,
                                 sizeof(cellular_gnss_status),
                                 "FAIL");
        }
    }
    if((action == CELLULAR_ACTION_GNSS_START ||
        action == CELLULAR_ACTION_FULL_TEST) &&
       strcmp(cmd, "AT#XGNSS=1,0,0,0") == 0 && rc == 0) {
        cellular_set_summary(cellular_gnss_status, sizeof(cellular_gnss_status),
                             "OK");
    }
    if(action == CELLULAR_ACTION_GNSS_STOP && strcmp(cmd, "AT#XGNSS=0") == 0 &&
       rc == 0) {
        cellular_set_summary(cellular_gnss_status, sizeof(cellular_gnss_status),
                             "OK");
    }
    if(rc != 0 &&
       (action == CELLULAR_ACTION_SIM || action == CELLULAR_ACTION_FULL_TEST) &&
       (strstr(cmd, "XSIM") || strcmp(cmd, "AT+CPIN?") == 0 ||
        strcmp(cmd, "AT%XICCID") == 0 || strcmp(cmd, "AT+CIMI") == 0 ||
        strstr(cmd, "AT+CRSM") == cmd)) {
        cellular_sim_mark_fail_if_no_positive();
    }
    if(rc != 0 &&
       (action == CELLULAR_ACTION_LTE_STATUS ||
        action == CELLULAR_ACTION_LTE_GNSS_MODE) &&
       (strstr(cmd, "XSIM") || strcmp(cmd, "AT+CPIN?") == 0 ||
        strcmp(cmd, "AT%XICCID") == 0 || strcmp(cmd, "AT+CIMI") == 0)) {
        cellular_lte_sim_fault_set(1);
        cellular_set_summary(cellular_lte_status, sizeof(cellular_lte_status),
                             strcmp(cmd, "AT+CPIN?") == 0 ?
                             "SIM not ready" : "SIM not detected");
    }
}

static void cellular_read_unsolicited(int fd, unsigned int seconds)
{
    uint64_t deadline = ui_monotonic_us() + (uint64_t)seconds * 1000000ULL;
    char uart_line[NRF9151_UART_LINE_MAX];
    unsigned int urc_before;
    unsigned int nmea_before;
    unsigned int urc_after;
    unsigned int nmea_after;
    size_t uart_used = 0;
    int byte_seen = 0;

    pthread_mutex_lock(&cellular_lock);
    urc_before = cellular_urc_count;
    nmea_before = cellular_nmea_count;
    pthread_mutex_unlock(&cellular_lock);
    cellular_log_append("Reading NMEA/URC UART data for %us", seconds);
    while(ui_monotonic_us() < deadline) {
        fd_set rfds;
        struct timeval tv;
        char buf[256];
        ssize_t rd;

        FD_ZERO(&rfds);
        FD_SET(fd, &rfds);
        tv.tv_sec = 0;
        tv.tv_usec = 250000;
        if(select(fd + 1, &rfds, NULL, NULL, &tv) <= 0) {
            continue;
        }
        rd = read(fd, buf, sizeof(buf) - 1);
        if(rd <= 0) {
            continue;
        }
        byte_seen = 1;
        cellular_uart_line_feed(uart_line, &uart_used, buf, (size_t)rd);
        cellular_apply_led_auto_if_pending(fd);
    }
    if(uart_used > 0U) {
        uart_line[uart_used] = '\0';
        cellular_process_uart_line(uart_line);
        cellular_apply_led_auto_if_pending(fd);
    }

    pthread_mutex_lock(&cellular_lock);
    urc_after = cellular_urc_count;
    nmea_after = cellular_nmea_count;
    pthread_mutex_unlock(&cellular_lock);

    if(!byte_seen) {
        cellular_log_append("< no UART data");
        cellular_set_summary(cellular_gnss_status, sizeof(cellular_gnss_status),
                             "FAIL");
    } else {
        cellular_log_append("NMEA read summary: urc=%u nmea=%u",
                            urc_after - urc_before,
                            nmea_after - nmea_before);
        cellular_set_summary(cellular_gnss_status, sizeof(cellular_gnss_status),
                             nmea_after > nmea_before ? "OK" : "FAIL");
    }
}

static void cellular_ping_line_process(char *line, int *ping_seen,
                                       int *average_seen, int *error_seen)
{
    char clean[NRF9151_UART_LINE_MAX];

    if(!line) {
        return;
    }
    snprintf(clean, sizeof(clean), "%s", line);
    ui_trim_text(clean);
    if(!clean[0]) {
        return;
    }
    if(strncmp(clean, "#XPING:", 7) == 0) {
        if(ping_seen) {
            *ping_seen = 1;
        }
        if(strstr(clean, "average") && average_seen) {
            *average_seen = 1;
        }
    } else if(strstr(clean, "ERROR") && error_seen) {
        *error_seen = 1;
    }
    cellular_process_uart_line(clean);
}

static int cellular_read_ping_result(int fd, unsigned int seconds)
{
    uint64_t deadline = ui_monotonic_us() + (uint64_t)seconds * 1000000ULL;
    char uart_line[NRF9151_UART_LINE_MAX];
    size_t uart_used = 0;
    int ping_seen = 0;
    int average_seen = 0;
    int error_seen = 0;

    cellular_set_summary(cellular_lte_status, sizeof(cellular_lte_status),
                         "Pinging");
    cellular_log_append("Reading XPING result for %us", seconds);
    while(ui_monotonic_us() < deadline && !average_seen && !error_seen) {
        fd_set rfds;
        struct timeval tv;
        char buf[256];
        ssize_t rd;

        FD_ZERO(&rfds);
        FD_SET(fd, &rfds);
        tv.tv_sec = 0;
        tv.tv_usec = 250000;
        if(select(fd + 1, &rfds, NULL, NULL, &tv) <= 0) {
            continue;
        }
        rd = read(fd, buf, sizeof(buf));
        if(rd <= 0) {
            continue;
        }
        for(ssize_t i = 0; i < rd; i++) {
            char c = buf[i];

            if(c == '\r') {
                continue;
            }
            if(c == '\n') {
                uart_line[uart_used] = '\0';
                cellular_ping_line_process(uart_line, &ping_seen,
                                           &average_seen, &error_seen);
                uart_used = 0;
                if(average_seen || error_seen) {
                    break;
                }
                continue;
            }
            if(uart_used + 1U >= sizeof(uart_line)) {
                uart_line[uart_used] = '\0';
                cellular_ping_line_process(uart_line, &ping_seen,
                                           &average_seen, &error_seen);
                uart_used = 0;
            }
            uart_line[uart_used++] = c;
        }
    }
    if(uart_used > 0U) {
        uart_line[uart_used] = '\0';
        cellular_ping_line_process(uart_line, &ping_seen, &average_seen,
                                   &error_seen);
    }

    if(average_seen) {
        cellular_set_summary(cellular_lte_status, sizeof(cellular_lte_status),
                             "Ping OK");
        return 0;
    }
    cellular_set_summary(cellular_lte_status, sizeof(cellular_lte_status),
                         ping_seen ? "Ping incomplete" : "Ping timeout");
    return 1;
}

static int cellular_run_command_list(int fd, cellular_action_t action,
                                     const char *const *cmds, size_t count)
{
    int failures = 0;

    for(size_t i = 0; i < count; i++) {
        char resp[1024];
        int is_ping = strncmp(cmds[i], "AT#XPING", 8) == 0;
        int rc = cellular_exchange_fd(fd, cmds[i], resp, sizeof(resp),
                                      NRF9151_CMD_TIMEOUT_US);

        cellular_update_from_response(action, cmds[i], resp, rc);
        cellular_apply_led_auto_if_pending(fd);
        if(rc != 0) {
            failures++;
        } else if(is_ping &&
                  cellular_read_ping_result(fd,
                                            NRF9151_LTE_PING_READ_SECONDS) != 0) {
            failures++;
        }
        usleep(120000);
    }
    return failures;
}

static int cellular_run_gnss_start(int fd, int reset_first)
{
    static const char *const setup_cmds[] = {
        "AT+CFUN=1",
        "AT%XSYSTEMMODE?",
        "AT#XNMEA=1",
    };
    char resp[1024];
    int rc;
    int failures = 0;

    if(reset_first) {
        cellular_log_append("GNSS cleanup before start");
        rc = cellular_exchange_fd(fd, "AT#XGNSS=0", resp, sizeof(resp),
                                  NRF9151_CMD_TIMEOUT_US);
        cellular_update_from_response(CELLULAR_ACTION_GNSS_STOP,
                                      "AT#XGNSS=0", resp, rc);
        rc = cellular_exchange_fd(fd, "AT#XNMEA=0", resp, sizeof(resp),
                                  NRF9151_CMD_TIMEOUT_US);
        cellular_update_from_response(CELLULAR_ACTION_GNSS_STOP,
                                      "AT#XNMEA=0", resp, rc);
    } else {
        rc = cellular_exchange_fd(fd, "AT#XGNSS?", resp, sizeof(resp),
                                  NRF9151_CMD_TIMEOUT_US);
        cellular_update_from_response(CELLULAR_ACTION_GNSS_STATUS,
                                      "AT#XGNSS?", resp, rc);
        if(rc == 0 && cellular_response_gnss_active(resp) > 0) {
            rc = cellular_exchange_fd(fd, "AT#XNMEA=1", resp, sizeof(resp),
                                      NRF9151_CMD_TIMEOUT_US);
            cellular_update_from_response(CELLULAR_ACTION_GNSS_START,
                                          "AT#XNMEA=1", resp, rc);
            if(rc == 0) {
                cellular_try_led_mode(fd, 1, "search");
            }
            cellular_set_summary(cellular_gnss_status,
                                 sizeof(cellular_gnss_status),
                                 rc == 0 ? "OK" : "FAIL");
            cellular_log_append("GNSS already running; start skipped");
            return rc == 0 ? 0 : 1;
        }
    }

    failures += cellular_run_command_list(fd, CELLULAR_ACTION_GNSS_START,
                                          setup_cmds,
                                          sizeof(setup_cmds) /
                                          sizeof(setup_cmds[0]));
    pthread_mutex_lock(&cellular_lock);
    cellular_gnss_session_start_locked();
    pthread_mutex_unlock(&cellular_lock);
    cellular_log_append("GNSS TTFF timer reset");
    cellular_try_led_mode(fd, 1, "search");
    rc = cellular_exchange_fd(fd, "AT#XGNSS=1,0,0,0", resp, sizeof(resp),
                              NRF9151_CMD_TIMEOUT_US);
    cellular_update_from_response(CELLULAR_ACTION_GNSS_START,
                                  "AT#XGNSS=1,0,0,0", resp, rc);
    if(rc != 0) {
        char status[1024];
        int status_rc = cellular_exchange_fd(fd, "AT#XGNSS?", status,
                                             sizeof(status),
                                             NRF9151_CMD_TIMEOUT_US);

        cellular_update_from_response(CELLULAR_ACTION_GNSS_STATUS,
                                      "AT#XGNSS?", status, status_rc);
        if(status_rc == 0 && cellular_response_gnss_active(status) > 0) {
            cellular_log_append("GNSS start returned ERROR but status is active");
            cellular_set_summary(cellular_gnss_status,
                                 sizeof(cellular_gnss_status), "OK");
            return failures;
        }
        failures++;
    }
    cellular_set_summary(cellular_gnss_status, sizeof(cellular_gnss_status),
                         failures == 0 ? "OK" : "FAIL");
    return failures;
}

static int cellular_run_gnss_start_lte_mode(int fd, int reset_first)
{
    char resp[1024];
    int rc;
    int failures = 0;

    if(reset_first) {
        cellular_log_append("GNSS cleanup before LTE+GNSS start");
        rc = cellular_exchange_fd(fd, "AT#XGNSS=0", resp, sizeof(resp),
                                  NRF9151_CMD_TIMEOUT_US);
        cellular_update_from_response(CELLULAR_ACTION_GNSS_STOP,
                                      "AT#XGNSS=0", resp, rc);
        rc = cellular_exchange_fd(fd, "AT#XNMEA=0", resp, sizeof(resp),
                                  NRF9151_CMD_TIMEOUT_US);
        cellular_update_from_response(CELLULAR_ACTION_GNSS_STOP,
                                      "AT#XNMEA=0", resp, rc);
    } else {
        rc = cellular_exchange_fd(fd, "AT#XGNSS?", resp, sizeof(resp),
                                  NRF9151_CMD_TIMEOUT_US);
        cellular_update_from_response(CELLULAR_ACTION_GNSS_STATUS,
                                      "AT#XGNSS?", resp, rc);
        if(rc == 0 && cellular_response_gnss_active(resp) > 0) {
            rc = cellular_exchange_fd(fd, "AT#XNMEA=1", resp, sizeof(resp),
                                      NRF9151_CMD_TIMEOUT_US);
            cellular_update_from_response(CELLULAR_ACTION_GNSS_START,
                                          "AT#XNMEA=1", resp, rc);
            if(rc == 0) {
                cellular_try_led_mode(fd, 1, "search");
            }
            cellular_set_summary(cellular_gnss_status,
                                 sizeof(cellular_gnss_status),
                                 rc == 0 ? "OK" : "FAIL");
            cellular_log_append("GNSS already running in LTE+GNSS mode");
            return rc == 0 ? 0 : 1;
        }
    }

    rc = cellular_exchange_fd(fd, "AT+CFUN=31", resp, sizeof(resp),
                              NRF9151_CMD_TIMEOUT_US);
    cellular_update_from_response(CELLULAR_ACTION_GNSS_START,
                                  "AT+CFUN=31", resp, rc);
    if(rc != 0) {
        failures++;
    }

    rc = cellular_exchange_fd(fd, "AT%XSYSTEMMODE?", resp, sizeof(resp),
                              NRF9151_CMD_TIMEOUT_US);
    cellular_update_from_response(CELLULAR_ACTION_GNSS_STATUS,
                                  "AT%XSYSTEMMODE?", resp, rc);
    if(rc != 0) {
        failures++;
    }

    rc = cellular_exchange_fd(fd, "AT#XNMEA=1", resp, sizeof(resp),
                              NRF9151_CMD_TIMEOUT_US);
    cellular_update_from_response(CELLULAR_ACTION_GNSS_START,
                                  "AT#XNMEA=1", resp, rc);
    if(rc != 0) {
        failures++;
    }

    pthread_mutex_lock(&cellular_lock);
    cellular_gnss_session_start_locked();
    pthread_mutex_unlock(&cellular_lock);
    cellular_log_append("GNSS TTFF timer reset");
    cellular_try_led_mode(fd, 1, "search");

    rc = cellular_exchange_fd(fd, "AT#XGNSS=1,0,0,0", resp, sizeof(resp),
                              NRF9151_CMD_TIMEOUT_US);
    cellular_update_from_response(CELLULAR_ACTION_GNSS_START,
                                  "AT#XGNSS=1,0,0,0", resp, rc);
    if(rc != 0) {
        char status[1024];
        int status_rc = cellular_exchange_fd(fd, "AT#XGNSS?", status,
                                             sizeof(status),
                                             NRF9151_CMD_TIMEOUT_US);

        cellular_update_from_response(CELLULAR_ACTION_GNSS_STATUS,
                                      "AT#XGNSS?", status, status_rc);
        if(status_rc == 0 && cellular_response_gnss_active(status) > 0) {
            cellular_log_append("GNSS start returned ERROR but status is active");
            cellular_set_summary(cellular_gnss_status,
                                 sizeof(cellular_gnss_status), "OK");
            return failures;
        }
        failures++;
    }
    cellular_set_summary(cellular_gnss_status, sizeof(cellular_gnss_status),
                         failures == 0 ? "OK" : "FAIL");
    return failures;
}

static void cellular_run_full_test(int fd)
{
    int link_failures;
    int sim_failures;
    int lte_failures;
    int total_failures;

    pthread_mutex_lock(&cellular_lock);
    cellular_sim_positive_seen = 0;
    cellular_lte_sim_fault_seen = 0;
    snprintf(cellular_link_status, sizeof(cellular_link_status), "%s",
             "Testing");
    snprintf(cellular_sim_status, sizeof(cellular_sim_status), "%s",
             "Testing");
    snprintf(cellular_lte_status, sizeof(cellular_lte_status), "%s",
             "Testing");
    snprintf(cellular_imei_status, sizeof(cellular_imei_status), "%s", "--");
    snprintf(cellular_operator_status, sizeof(cellular_operator_status),
             "%s", "--");
    snprintf(cellular_ip_status, sizeof(cellular_ip_status), "%s", "--");
    cellular_network_rebuild_locked();
    pthread_mutex_unlock(&cellular_lock);

    cellular_log_append("LTE check: UART, SIM, registration, IP, ping");
    link_failures = cellular_run_command_list(fd, CELLULAR_ACTION_LINK,
                                              cellular_link_cmds,
                                              sizeof(cellular_link_cmds) /
                                              sizeof(cellular_link_cmds[0]));
    sim_failures = cellular_run_command_list(fd, CELLULAR_ACTION_SIM,
                                             cellular_sim_cmds,
                                             sizeof(cellular_sim_cmds) /
                                             sizeof(cellular_sim_cmds[0]));
    lte_failures = cellular_run_command_list(fd, CELLULAR_ACTION_LTE_STATUS,
                                             cellular_lte_status_cmds,
                                             sizeof(cellular_lte_status_cmds) /
                                             sizeof(cellular_lte_status_cmds[0]));
    total_failures = link_failures + sim_failures + lte_failures;
    cellular_set_status(total_failures == 0 ? "Check OK" : "Check issues");
    cellular_log_append("LTE check done failures=%d link=%d sim=%d lte=%d",
                        total_failures, link_failures, sim_failures,
                        lte_failures);
}

static int cellular_cno_monitor_should_stop(void)
{
    int stop;

    pthread_mutex_lock(&cellular_lock);
    stop = cellular_cno_monitor_stop;
    pthread_mutex_unlock(&cellular_lock);
    return stop;
}

static void *cellular_cno_monitor_main(void *arg)
{
    (void)arg;
    int fd;
    char uart_line[NRF9151_UART_LINE_MAX];
    size_t uart_used = 0;
    unsigned int idle_ticks = 0;
    unsigned int last_nmea_count = 0;
    int restart_attempted = 0;

    cellular_set_status("GNSS");
    cellular_log_append("=== GNSS monitor start ===");
#if NRF9151_EN_CONTROL_ENABLED
    if(cellular_gpio_set(NRF9151_EN_GPIO, 1) == 0) {
        cellular_log_append("GPIO%u EN=1", NRF9151_EN_GPIO);
        usleep(600000);
    } else {
        cellular_log_append("GPIO%u EN set failed: %s", NRF9151_EN_GPIO,
                            strerror(errno));
    }
#endif
    fd = cellular_open_uart();
    if(fd < 0) {
        cellular_log_append("open %s failed: %s", NRF9151_UART_DEV,
                            strerror(errno));
        cellular_set_status("UART open failed");
        goto out;
    }

    cellular_run_gnss_start_lte_mode(fd, 0);
    pthread_mutex_lock(&cellular_lock);
    last_nmea_count = cellular_nmea_count;
    pthread_mutex_unlock(&cellular_lock);
    cellular_log_append("GNSS monitor running; press GNSS again to stop");
    while(!cellular_cno_monitor_should_stop()) {
        fd_set rfds;
        struct timeval tv;
        char buf[256];
        ssize_t rd;

        FD_ZERO(&rfds);
        FD_SET(fd, &rfds);
        tv.tv_sec = 0;
        tv.tv_usec = 250000;
        if(select(fd + 1, &rfds, NULL, NULL, &tv) <= 0) {
            idle_ticks++;
            if(idle_ticks == 40U) {
                unsigned int current_nmea_count;

                pthread_mutex_lock(&cellular_lock);
                current_nmea_count = cellular_nmea_count;
                pthread_mutex_unlock(&cellular_lock);
                if(current_nmea_count == last_nmea_count) {
                    if(!restart_attempted) {
                        cellular_log_append("GNSS monitor no NMEA; restart GNSS");
                        cellular_run_gnss_start(fd, 1);
                        pthread_mutex_lock(&cellular_lock);
                        last_nmea_count = cellular_nmea_count;
                        pthread_mutex_unlock(&cellular_lock);
                        restart_attempted = 1;
                    } else {
                        cellular_log_append("GNSS monitor waiting for NMEA");
                    }
                } else {
                    last_nmea_count = current_nmea_count;
                    restart_attempted = 0;
                }
                idle_ticks = 0;
            }
            continue;
        }
        rd = read(fd, buf, sizeof(buf) - 1);
        if(rd <= 0) {
            continue;
        }
        idle_ticks = 0;
        cellular_uart_line_feed(uart_line, &uart_used, buf, (size_t)rd);
        cellular_apply_led_auto_if_pending(fd);
        pthread_mutex_lock(&cellular_lock);
        last_nmea_count = cellular_nmea_count;
        pthread_mutex_unlock(&cellular_lock);
    }
    if(uart_used > 0U) {
        uart_line[uart_used] = '\0';
        cellular_process_uart_line(uart_line);
        cellular_apply_led_auto_if_pending(fd);
    }
    cellular_log_append("=== GNSS monitor stop ===");
    cellular_set_status("GNSS stopped");
    cellular_close_uart(fd);

out:
    pthread_mutex_lock(&cellular_lock);
    cellular_cno_monitor_active = 0;
    cellular_cno_monitor_stop = 0;
    pthread_mutex_unlock(&cellular_lock);
    return NULL;
}

static void cellular_start_cno_monitor_after_check(void)
{
    pthread_t thread;
    int start = 0;

    pthread_mutex_lock(&cellular_lock);
    if(!cellular_cno_monitor_active) {
        if(!cellular_page_active) {
            pthread_mutex_unlock(&cellular_lock);
            return;
        }
        cellular_cno_monitor_active = 1;
        cellular_cno_monitor_stop = 0;
        start = 1;
    }
    pthread_mutex_unlock(&cellular_lock);

    if(!start) {
        return;
    }

    if(pthread_create(&thread, NULL, cellular_cno_monitor_main, NULL) == 0) {
        pthread_detach(thread);
        cellular_log_append("GNSS NMEA parser monitor started");
    } else {
        pthread_mutex_lock(&cellular_lock);
        cellular_cno_monitor_active = 0;
        cellular_cno_monitor_stop = 0;
        pthread_mutex_unlock(&cellular_lock);
        cellular_log_append("pthread_create GNSS monitor failed");
    }
    app_request_fast_refresh();
}

static void cellular_action_commands(cellular_action_t action,
                                     const char *const **cmds, size_t *count,
                                     const char **title)
{
    *cmds = NULL;
    *count = 0;
    *title = "nRF9151 test";

    switch(action) {
    case CELLULAR_ACTION_LINK:
        *cmds = cellular_link_cmds;
        *count = sizeof(cellular_link_cmds) / sizeof(cellular_link_cmds[0]);
        *title = "UART link test";
        break;
    case CELLULAR_ACTION_SIM:
        *cmds = cellular_sim_cmds;
        *count = sizeof(cellular_sim_cmds) / sizeof(cellular_sim_cmds[0]);
        *title = "SIM card";
        break;
    case CELLULAR_ACTION_LTE_STATUS:
        *cmds = cellular_lte_status_cmds;
        *count = sizeof(cellular_lte_status_cmds) /
                 sizeof(cellular_lte_status_cmds[0]);
        *title = "LTE status";
        break;
    case CELLULAR_ACTION_LTE_GNSS_MODE:
        *cmds = cellular_lte_gnss_mode_cmds;
        *count = sizeof(cellular_lte_gnss_mode_cmds) /
                 sizeof(cellular_lte_gnss_mode_cmds[0]);
        *title = "LTE+GNSS mode";
        break;
    case CELLULAR_ACTION_GNSS_START:
    case CELLULAR_ACTION_GNSS_STATUS:
    case CELLULAR_ACTION_GNSS_NMEA:
    case CELLULAR_ACTION_GNSS_STOP:
        *title = "GNSS refresh";
        break;
    case CELLULAR_ACTION_FULL_TEST:
        *title = "LTE";
        break;
    case CELLULAR_ACTION_HTTP_GET:
        *title = "HTTP GET";
        break;
    case CELLULAR_ACTION_HTTP_POST:
        *title = "HTTP POST";
        break;
    case CELLULAR_ACTION_MQTT_TEST:
        *title = "MQTT";
        break;
    case CELLULAR_ACTION_MQTT_CONNECT:
        *title = "MQTT Connect";
        break;
    case CELLULAR_ACTION_MQTT_DISCONNECT:
        *title = "MQTT Disconnect";
        break;
    case CELLULAR_ACTION_MQTT_SUBSCRIBE:
        *title = "MQTT Subscribe";
        break;
    case CELLULAR_ACTION_MQTT_UNSUBSCRIBE:
        *title = "MQTT Unsubscribe";
        break;
    case CELLULAR_ACTION_MQTT_PUBLISH:
        *title = "MQTT Publish";
        break;
    case CELLULAR_ACTION_MQTT_POLL:
        *title = "MQTT Poll";
        break;
    }
}

static int cellular_action_uses_lte_manager(cellular_action_t action)
{
    return action == CELLULAR_ACTION_LINK ||
           action == CELLULAR_ACTION_SIM ||
           action == CELLULAR_ACTION_LTE_STATUS ||
           action == CELLULAR_ACTION_LTE_GNSS_MODE ||
           action == CELLULAR_ACTION_FULL_TEST ||
           action == CELLULAR_ACTION_HTTP_GET ||
           action == CELLULAR_ACTION_HTTP_POST ||
           action == CELLULAR_ACTION_MQTT_TEST ||
           action == CELLULAR_ACTION_MQTT_CONNECT ||
           action == CELLULAR_ACTION_MQTT_DISCONNECT ||
           action == CELLULAR_ACTION_MQTT_SUBSCRIBE ||
           action == CELLULAR_ACTION_MQTT_UNSUBSCRIBE ||
           action == CELLULAR_ACTION_MQTT_PUBLISH ||
           action == CELLULAR_ACTION_MQTT_POLL;
}

static int cellular_action_releases_mqtt(cellular_action_t action)
{
    return cellular_action_uses_lte_manager(action) &&
           action != CELLULAR_ACTION_MQTT_TEST &&
           action != CELLULAR_ACTION_MQTT_CONNECT &&
           action != CELLULAR_ACTION_MQTT_DISCONNECT &&
           action != CELLULAR_ACTION_MQTT_SUBSCRIBE &&
           action != CELLULAR_ACTION_MQTT_UNSUBSCRIBE &&
           action != CELLULAR_ACTION_MQTT_PUBLISH &&
           action != CELLULAR_ACTION_MQTT_POLL;
}

static int cellular_generation_active(unsigned int generation)
{
    int active;

    pthread_mutex_lock(&cellular_lock);
    active = cellular_page_active && generation == cellular_action_generation;
    pthread_mutex_unlock(&cellular_lock);
    return active;
}

static int cellular_action_cancel_cb(void *user_data)
{
    unsigned int generation = (unsigned int)(uintptr_t)user_data;

    return !cellular_generation_active(generation);
}

static void cellular_copy_field(const char *text, int index,
                                char *out, size_t out_len)
{
    const char *start = text ? text : "";
    const char *end;
    int current = 0;
    size_t len;

    if(!out || out_len == 0U) {
        return;
    }
    out[0] = '\0';
    while(current < index && *start) {
        if(*start++ == '|') {
            current++;
        }
    }
    end = start;
    while(*end && *end != '|') {
        end++;
    }
    len = (size_t)(end - start);
    if(len >= out_len) {
        len = out_len - 1U;
    }
    memcpy(out, start, len);
    out[len] = '\0';
    ui_trim_text(out);
}

static void cellular_mqtt_sync_spec_locked(void)
{
    snprintf(cellular_mqtt_spec, sizeof(cellular_mqtt_spec),
             "%s|%d|%s|%s|%s|%s|%s",
             cellular_mqtt_broker,
             cellular_mqtt_port > 0 ? cellular_mqtt_port : 1883,
             cellular_mqtt_username,
             cellular_mqtt_password,
             cellular_mqtt_topic,
             cellular_mqtt_payload,
             cellular_mqtt_sec_tag_text[0] ? cellular_mqtt_sec_tag_text : "-1");
}

static void cellular_mqtt_load_spec(const char *spec)
{
    char broker[160];
    char port_text[16];
    char user[96];
    char pass[96];
    char topic[160];
    char payload[256];
    char sec_tag_text[16];

    cellular_copy_field(spec, 0, broker, sizeof(broker));
    cellular_copy_field(spec, 1, port_text, sizeof(port_text));
    cellular_copy_field(spec, 2, user, sizeof(user));
    cellular_copy_field(spec, 3, pass, sizeof(pass));
    cellular_copy_field(spec, 4, topic, sizeof(topic));
    cellular_copy_field(spec, 5, payload, sizeof(payload));
    cellular_copy_field(spec, 6, sec_tag_text, sizeof(sec_tag_text));

    pthread_mutex_lock(&cellular_lock);
    if(broker[0]) {
        snprintf(cellular_mqtt_broker, sizeof(cellular_mqtt_broker), "%s",
                 broker);
    }
    cellular_mqtt_port = port_text[0] ? atoi(port_text) : 1883;
    if(cellular_mqtt_port <= 0) {
        cellular_mqtt_port = 1883;
    }
    snprintf(cellular_mqtt_username, sizeof(cellular_mqtt_username), "%s",
             user);
    snprintf(cellular_mqtt_password, sizeof(cellular_mqtt_password), "%s",
             pass);
    if(topic[0]) {
        snprintf(cellular_mqtt_topic, sizeof(cellular_mqtt_topic), "%s",
                 topic);
    }
    snprintf(cellular_mqtt_payload, sizeof(cellular_mqtt_payload), "%s",
             payload[0] ? payload : "hello from k230");
    snprintf(cellular_mqtt_sec_tag_text, sizeof(cellular_mqtt_sec_tag_text),
             "%s", sec_tag_text[0] ? sec_tag_text : "-1");
    cellular_mqtt_sync_spec_locked();
    pthread_mutex_unlock(&cellular_lock);
}

static void cellular_mqtt_set_status(int connected, const char *fmt, ...)
{
    va_list ap;

    pthread_mutex_lock(&cellular_lock);
    cellular_mqtt_connected = connected ? 1 : 0;
    va_start(ap, fmt);
    vsnprintf(cellular_mqtt_status, sizeof(cellular_mqtt_status), fmt, ap);
    va_end(ap);
    pthread_mutex_unlock(&cellular_lock);
}

static int cellular_run_manager_action(cellular_action_t action,
                                       unsigned int generation)
{
    k230_nrf9151_status_t status;
    char log[NRF9151_LOG_MAX];
    int rc = -1;

    log[0] = '\0';
    if(cellular_action_uses_lte_manager(action)) {
        int stop_rc = 0;

        if(k230_nrf9151_gnss_uart_owned()) {
            stop_rc = k230_nrf9151_stop_gnss_monitor_wait(6000);
        }

        pthread_mutex_lock(&cellular_lock);
        cellular_cno_monitor_active = 0;
        cellular_cno_monitor_stop = 1;
        cellular_manager_gnss_started = 0;
        pthread_mutex_unlock(&cellular_lock);
        if(stop_rc != 0 && k230_nrf9151_gnss_monitor_active()) {
            snprintf(log, sizeof(log), "%s",
                     "GNSS monitor still owns UART");
            cellular_log_append("%s", log);
            cellular_set_status("nRF9151 busy");
            return -1;
        }
    }
    if(cellular_action_releases_mqtt(action) &&
       k230_nrf9151_mqtt_session_connected()) {
        char mqtt_log[1024];

        mqtt_log[0] = '\0';
        cellular_log_append("MQTT session is active; disconnect before LTE/HTTP");
        (void)k230_nrf9151_mqtt_session_disconnect(
            mqtt_log, sizeof(mqtt_log));
        cellular_mqtt_set_status(0, "Disconnected");
        if(mqtt_log[0]) {
            cellular_log_append("%s", mqtt_log);
        }
    }

    if(action == CELLULAR_ACTION_LINK ||
       action == CELLULAR_ACTION_SIM ||
       action == CELLULAR_ACTION_LTE_STATUS ||
       action == CELLULAR_ACTION_LTE_GNSS_MODE ||
       action == CELLULAR_ACTION_FULL_TEST) {
        rc = k230_nrf9151_run_lte_check_ex(
            &status, log, sizeof(log), cellular_action_cancel_cb,
            (void *)(uintptr_t)generation);
        cellular_apply_manager_status(&status);
        pthread_mutex_lock(&cellular_lock);
        int restore_gnss_page = cellular_current_page == CELLULAR_PAGE_GNSS;
        pthread_mutex_unlock(&cellular_lock);
        if(restore_gnss_page) {
            (void)k230_nrf9151_start_gnss_monitor_for("cellular");
        } else {
            (void)k230_nrf9151_apply_background_location();
        }
        if(action == CELLULAR_ACTION_FULL_TEST &&
           cellular_generation_active(generation)) {
            cellular_queue_lte_result(rc, &status, log);
        }
    } else if(action == CELLULAR_ACTION_HTTP_GET ||
              action == CELLULAR_ACTION_HTTP_POST) {
        k230_nrf9151_http_request_t req;
        char url[256];
        char body[256];
        char response_body[NRF9151_HTTP_BODY_MAX];
        int status_code = -1;

        memset(&req, 0, sizeof(req));
        response_body[0] = '\0';
        if(action == CELLULAR_ACTION_HTTP_GET) {
            snprintf(url, sizeof(url), "%s", cellular_http_url);
            body[0] = '\0';
            req.method = K230_NRF9151_HTTP_GET;
        } else {
            cellular_copy_field(cellular_http_post_spec, 0, url, sizeof(url));
            cellular_copy_field(cellular_http_post_spec, 1, body, sizeof(body));
            req.method = K230_NRF9151_HTTP_POST;
            req.body = body;
        }
        req.url = url;
        req.sec_tag = -1;
        req.response_body = response_body;
        req.response_body_len = sizeof(response_body);
        req.status_code = &status_code;
        rc = k230_nrf9151_http_request_ex(
            &req, log, sizeof(log), cellular_action_cancel_cb,
            (void *)(uintptr_t)generation);
        if(cellular_generation_active(generation)) {
            cellular_queue_http_result(action, rc, status_code, url,
                                       response_body, log);
        }
    } else if(action == CELLULAR_ACTION_MQTT_TEST) {
        k230_nrf9151_mqtt_request_t req;
        char broker[160];
        char port_text[16];
        char user[96];
        char pass[96];
        char topic[160];
        char payload[256];
        char sec_tag_text[16];
        char client_id[96];

        memset(&req, 0, sizeof(req));
        cellular_copy_field(cellular_mqtt_spec, 0, broker, sizeof(broker));
        cellular_copy_field(cellular_mqtt_spec, 1, port_text,
                            sizeof(port_text));
        cellular_copy_field(cellular_mqtt_spec, 2, user, sizeof(user));
        cellular_copy_field(cellular_mqtt_spec, 3, pass, sizeof(pass));
        cellular_copy_field(cellular_mqtt_spec, 4, topic, sizeof(topic));
        cellular_copy_field(cellular_mqtt_spec, 5, payload, sizeof(payload));
        cellular_copy_field(cellular_mqtt_spec, 6, sec_tag_text,
                            sizeof(sec_tag_text));
        snprintf(client_id, sizeof(client_id), "k230-%ld-%lu",
                 (long)getpid(), (unsigned long)time(NULL));
        req.broker = broker;
        req.port = port_text[0] ? atoi(port_text) : 1883;
        req.client_id = client_id;
        req.username = user;
        req.password = pass;
        req.topic = topic[0] ? topic : "k230/nrf9151/test";
        req.payload = payload;
        req.qos = 0;
        req.retain = 0;
        req.sec_tag = sec_tag_text[0] ? atoi(sec_tag_text) : -1;
        req.auth = user[0] || pass[0] ?
                   K230_NRF9151_MQTT_AUTH_USER_PASS :
                   K230_NRF9151_MQTT_AUTH_NONE;
        rc = k230_nrf9151_mqtt_test_ex(
            &req, log, sizeof(log), cellular_action_cancel_cb,
            (void *)(uintptr_t)generation);
        if(cellular_generation_active(generation)) {
            cellular_queue_mqtt_result(rc, &req, broker, req.topic,
                                       payload, log);
        }
    } else if(action == CELLULAR_ACTION_MQTT_CONNECT) {
        k230_nrf9151_mqtt_request_t req;
        char broker[160];
        char user[96];
        char pass[96];
        char topic[160];
        char client_id[96];
        char sec_tag_text[16];
        int port;
        int qos;
        int retain;

        memset(&req, 0, sizeof(req));
        pthread_mutex_lock(&cellular_lock);
        snprintf(broker, sizeof(broker), "%s", cellular_mqtt_broker);
        snprintf(user, sizeof(user), "%s", cellular_mqtt_username);
        snprintf(pass, sizeof(pass), "%s", cellular_mqtt_password);
        snprintf(topic, sizeof(topic), "%s", cellular_mqtt_topic);
        snprintf(client_id, sizeof(client_id), "%s", cellular_mqtt_client_id);
        snprintf(sec_tag_text, sizeof(sec_tag_text), "%s",
                 cellular_mqtt_sec_tag_text);
        port = cellular_mqtt_port;
        qos = cellular_mqtt_qos;
        retain = cellular_mqtt_retain;
        pthread_mutex_unlock(&cellular_lock);
        if(!client_id[0] || strcmp(client_id, "k230-nrf9151") == 0) {
            snprintf(client_id, sizeof(client_id), "k230-%ld-%lu",
                     (long)getpid(), (unsigned long)time(NULL));
        }
        req.broker = broker;
        req.port = port > 0 ? port : 1883;
        req.client_id = client_id;
        req.username = user;
        req.password = pass;
        req.topic = topic[0] ? topic : "k230/nrf9151/test";
        req.payload = "";
        req.qos = qos;
        req.retain = retain;
        req.sec_tag = sec_tag_text[0] ? atoi(sec_tag_text) : -1;
        req.auth = user[0] || pass[0] ?
                   K230_NRF9151_MQTT_AUTH_USER_PASS :
                   K230_NRF9151_MQTT_AUTH_NONE;
        rc = k230_nrf9151_mqtt_session_connect_ex(
            &req, log, sizeof(log), cellular_action_cancel_cb,
            (void *)(uintptr_t)generation);
        cellular_mqtt_set_status(rc == 0,
                                 rc == 0 ? "Connected %s:%d" :
                                 "Connect failed", broker, req.port);
        cellular_mqtt_log_append("=== MQTT Connect ===");
        cellular_mqtt_log_append("%s", log[0] ? log : "No modem log");
    } else if(action == CELLULAR_ACTION_MQTT_DISCONNECT) {
        rc = k230_nrf9151_mqtt_session_disconnect(log, sizeof(log));
        cellular_mqtt_set_status(0, "Disconnected");
        cellular_mqtt_log_append("=== MQTT Disconnect ===");
        cellular_mqtt_log_append("%s", log[0] ? log : "Disconnected");
    } else if(action == CELLULAR_ACTION_MQTT_SUBSCRIBE) {
        char topic[160];
        int qos;

        pthread_mutex_lock(&cellular_lock);
        snprintf(topic, sizeof(topic), "%s", cellular_mqtt_topic);
        qos = cellular_mqtt_qos;
        pthread_mutex_unlock(&cellular_lock);
        rc = k230_nrf9151_mqtt_session_subscribe(
            topic, qos, log, sizeof(log), cellular_action_cancel_cb,
            (void *)(uintptr_t)generation);
        if(rc == 0) {
            cellular_mqtt_set_status(1, "Subscribed %s", topic);
        } else {
            cellular_mqtt_set_status(k230_nrf9151_mqtt_session_connected(),
                                     "Subscribe failed");
        }
        cellular_mqtt_log_append("=== MQTT Subscribe ===");
        cellular_mqtt_log_append("%s", log[0] ? log : "No modem log");
    } else if(action == CELLULAR_ACTION_MQTT_UNSUBSCRIBE) {
        char topic[160];

        pthread_mutex_lock(&cellular_lock);
        snprintf(topic, sizeof(topic), "%s", cellular_mqtt_topic);
        pthread_mutex_unlock(&cellular_lock);
        rc = k230_nrf9151_mqtt_session_unsubscribe(
            topic, log, sizeof(log), cellular_action_cancel_cb,
            (void *)(uintptr_t)generation);
        cellular_mqtt_set_status(k230_nrf9151_mqtt_session_connected(),
                                 rc == 0 ? "Unsubscribed %s" :
                                 "Unsubscribe failed", topic);
        cellular_mqtt_log_append("=== MQTT Unsubscribe ===");
        cellular_mqtt_log_append("%s", log[0] ? log : "No modem log");
    } else if(action == CELLULAR_ACTION_MQTT_PUBLISH) {
        char topic[160];
        char payload[256];
        int qos;
        int retain;

        pthread_mutex_lock(&cellular_lock);
        snprintf(topic, sizeof(topic), "%s", cellular_mqtt_topic);
        snprintf(payload, sizeof(payload), "%s", cellular_mqtt_payload);
        qos = cellular_mqtt_qos;
        retain = cellular_mqtt_retain;
        pthread_mutex_unlock(&cellular_lock);
        rc = k230_nrf9151_mqtt_session_publish(
            topic, payload, qos, retain, log, sizeof(log),
            cellular_action_cancel_cb, (void *)(uintptr_t)generation);
        cellular_mqtt_set_status(k230_nrf9151_mqtt_session_connected(),
                                 rc == 0 ? "Published" : "Publish failed");
        cellular_mqtt_log_append("=== MQTT Publish ===");
        cellular_mqtt_log_append("%s", log[0] ? log : "No modem log");
    } else if(action == CELLULAR_ACTION_MQTT_POLL) {
        rc = k230_nrf9151_mqtt_session_poll(
            log, sizeof(log), 250, cellular_action_cancel_cb,
            (void *)(uintptr_t)generation);
        if(rc > 0 && log[0]) {
            cellular_mqtt_log_append("=== MQTT Message ===");
            cellular_mqtt_log_append("%s", log);
        }
        rc = rc < 0 ? rc : 0;
    } else if(action == CELLULAR_ACTION_GNSS_START ||
              action == CELLULAR_ACTION_GNSS_NMEA ||
              action == CELLULAR_ACTION_GNSS_STATUS ||
              action == CELLULAR_ACTION_GNSS_STOP) {
        rc = k230_nrf9151_read_status(&status, 0);
        if(rc == 0) {
            cellular_apply_manager_status(&status);
            snprintf(log, sizeof(log), "%s",
                     "GNSS data refreshed from nRF9151 manager cache");
        } else {
            snprintf(log, sizeof(log), "GNSS status cache unavailable: %s",
                     strerror(errno));
        }
    }

    if(log[0]) {
        char *saveptr = NULL;
        char *line = strtok_r(log, "\n", &saveptr);

        while(line) {
            cellular_log_append("%s", line);
            line = strtok_r(NULL, "\n", &saveptr);
        }
    }
    if(action != CELLULAR_ACTION_MQTT_POLL &&
       cellular_generation_active(generation)) {
        cellular_set_status(rc == -2 ? "%s canceled" :
                            (rc == 0 ? "%s OK" : "%s issues"),
                            action == CELLULAR_ACTION_HTTP_GET ? "HTTP GET" :
                            action == CELLULAR_ACTION_HTTP_POST ? "HTTP POST" :
                            (action == CELLULAR_ACTION_MQTT_TEST ||
                             action == CELLULAR_ACTION_MQTT_CONNECT ||
                             action == CELLULAR_ACTION_MQTT_DISCONNECT ||
                             action == CELLULAR_ACTION_MQTT_SUBSCRIBE ||
                             action == CELLULAR_ACTION_MQTT_UNSUBSCRIBE ||
                             action == CELLULAR_ACTION_MQTT_PUBLISH ||
                             action == CELLULAR_ACTION_MQTT_POLL) ? "MQTT" :
                            cellular_action_uses_lte_manager(action) ? "LTE" :
                            "GNSS");
    }
    return rc;
}

static void *cellular_worker_main(void *arg)
{
    cellular_worker_ctx_t *ctx = (cellular_worker_ctx_t *)arg;
    cellular_action_t action;
    unsigned int generation;
    const char *const *cmds;
    const char *title;
    size_t count;
    int rc;

    if(!ctx) {
        return NULL;
    }
    action = ctx->action;
    generation = ctx->generation;
    free(ctx);

    cellular_action_commands(action, &cmds, &count, &title);
    (void)cmds;
    (void)count;
    cellular_set_status("%s", title);
    cellular_log_append("=== %s ===", title);
    if(action == CELLULAR_ACTION_SIM || action == CELLULAR_ACTION_FULL_TEST) {
        pthread_mutex_lock(&cellular_lock);
        cellular_sim_positive_seen = 0;
        snprintf(cellular_sim_status, sizeof(cellular_sim_status),
                 "%s", "Testing");
        pthread_mutex_unlock(&cellular_lock);
    }
    if(action == CELLULAR_ACTION_LTE_STATUS ||
       action == CELLULAR_ACTION_LTE_GNSS_MODE) {
        pthread_mutex_lock(&cellular_lock);
        cellular_lte_sim_fault_seen = 0;
        snprintf(cellular_lte_status, sizeof(cellular_lte_status),
                 "%s", "Testing");
        pthread_mutex_unlock(&cellular_lock);
    }

    rc = cellular_run_manager_action(action, generation);
    if(action != CELLULAR_ACTION_MQTT_POLL &&
       cellular_generation_active(generation)) {
        cellular_set_action_result(action, rc == 0);
    }

    pthread_mutex_lock(&cellular_lock);
    if(generation == cellular_action_generation) {
        cellular_worker_active = 0;
    }
    pthread_mutex_unlock(&cellular_lock);
    return NULL;
}

static void cellular_start_action(cellular_action_t action)
{
    pthread_t thread;
    cellular_worker_ctx_t *ctx;
    const char *const *cmds;
    const char *title;
    size_t count;
    int busy = 0;
    unsigned int generation = 0;

    cellular_action_commands(action, &cmds, &count, &title);
    (void)cmds;
    (void)count;
    ctx = calloc(1, sizeof(*ctx));
    if(!ctx) {
        cellular_set_status("thread failed");
        cellular_log_append("calloc worker context failed");
        return;
    }
    pthread_mutex_lock(&cellular_lock);
    busy = cellular_worker_active ||
           (cellular_cno_monitor_active &&
            !cellular_action_uses_lte_manager(action) &&
            action != CELLULAR_ACTION_GNSS_STOP);
    if(!busy) {
        cellular_worker_active = 1;
        generation = ++cellular_action_generation;
        snprintf(cellular_running_title, sizeof(cellular_running_title), "%s",
                 title);
    }
    pthread_mutex_unlock(&cellular_lock);

    if(busy) {
        free(ctx);
        cellular_log_append("Action ignored: stop GNSS monitor or wait for worker");
        return;
    }

    ctx->action = action;
    ctx->generation = generation;
    if(pthread_create(&thread, NULL, cellular_worker_main, ctx) == 0) {
        pthread_detach(thread);
    } else {
        free(ctx);
        pthread_mutex_lock(&cellular_lock);
        if(generation == cellular_action_generation) {
            cellular_worker_active = 0;
        }
        pthread_mutex_unlock(&cellular_lock);
        cellular_set_status("thread failed");
        cellular_log_append("pthread_create failed");
    }
    app_request_fast_refresh();
}

static void cellular_mqtt_maybe_poll(void)
{
    uint64_t now = ui_monotonic_us();
    int should_poll = 0;
    int should_disconnect = 0;

    pthread_mutex_lock(&cellular_lock);
    if(cellular_mqtt_disconnect_pending &&
       !cellular_worker_active &&
       cellular_mqtt_connected) {
        cellular_mqtt_disconnect_pending = 0;
        should_disconnect = 1;
    } else if(cellular_mqtt_page_open && cellular_mqtt_connected &&
       !cellular_worker_active &&
       now - cellular_mqtt_last_poll_us > 1200000ULL) {
        cellular_mqtt_last_poll_us = now;
        should_poll = 1;
    }
    pthread_mutex_unlock(&cellular_lock);
    if(should_disconnect) {
        cellular_start_action(CELLULAR_ACTION_MQTT_DISCONNECT);
    } else if(should_poll) {
        cellular_start_action(CELLULAR_ACTION_MQTT_POLL);
    }
}

static void cellular_timer_cb(lv_timer_t *timer)
{
    (void)timer;
    cellular_mqtt_maybe_poll();
    cellular_status_refresh();
    cellular_log_refresh();
}

#if K230_PAGE_SMOKE_TEST
typedef enum {
    CELLULAR_FLOW_TEST_IDLE = 0,
    CELLULAR_FLOW_TEST_MODEM_START,
    CELLULAR_FLOW_TEST_MODEM_WAIT,
    CELLULAR_FLOW_TEST_GNSS_START,
    CELLULAR_FLOW_TEST_GNSS_WAIT,
    CELLULAR_FLOW_TEST_HTTP_START,
    CELLULAR_FLOW_TEST_HTTP_WAIT,
    CELLULAR_FLOW_TEST_MQTT_SHOW,
    CELLULAR_FLOW_TEST_MODEM_VERIFY_START,
    CELLULAR_FLOW_TEST_MODEM_VERIFY_WAIT,
    CELLULAR_FLOW_TEST_DONE,
    CELLULAR_FLOW_TEST_FAILED,
} cellular_flow_test_state_t;

static cellular_flow_test_state_t cellular_flow_test_state;
static uint64_t cellular_flow_test_deadline_us;
static uint64_t cellular_flow_test_stage_us;
static unsigned int cellular_flow_test_gnss_timeout_s = 240U;

static void cellular_flow_test_log(const char *fmt, ...)
{
    va_list ap;

    fprintf(stderr, "[cellular-flow-test] ");
    va_start(ap, fmt);
    vfprintf(stderr, fmt, ap);
    va_end(ap);
    fputc('\n', stderr);
}

static void cellular_flow_test_fail(const char *reason)
{
    cellular_flow_test_log("FAIL stage=%d reason=%s",
                           (int)cellular_flow_test_state,
                           reason && reason[0] ? reason : "unknown");
    cellular_flow_test_state = CELLULAR_FLOW_TEST_FAILED;
}

static int cellular_flow_test_worker_active(void)
{
    int active;

    pthread_mutex_lock(&cellular_lock);
    active = cellular_worker_active;
    pthread_mutex_unlock(&cellular_lock);
    return active;
}

static int cellular_flow_test_validate_lte(const char *stage)
{
    k230_nrf9151_status_t status;

    if(k230_nrf9151_read_status(&status, 0) != 0) {
        cellular_flow_test_fail("status cache unavailable");
        return -1;
    }
    cellular_flow_test_log(
        "%s SIM=%d registered=%d attached=%d PDP=%d operator=%s IP=%s app=%s",
        stage, status.sim_ready, status.lte_registered,
        status.packet_attached, status.pdp_active,
        status.operator_name[0] ? status.operator_name : "-",
        status.ip[0] ? status.ip : "-",
        status.application_version[0] ? status.application_version : "-");
    if(!status.sim_ready || !status.lte_registered ||
       !status.packet_attached || !status.pdp_active) {
        cellular_flow_test_fail("LTE registration or PDP is not ready");
        return -1;
    }
    if(!status.application_version[0] ||
       strcmp(status.application_version, "--") == 0) {
        cellular_flow_test_fail("nRF9151 application version is missing");
        return -1;
    }
    return 0;
}

void ui_cellular_flow_test_start(void)
{
    const char *timeout_text = getenv("K230_CELLULAR_GNSS_TIMEOUT_S");
    long timeout_value;

    if(timeout_text && timeout_text[0]) {
        timeout_value = strtol(timeout_text, NULL, 10);
        if(timeout_value >= 30 && timeout_value <= 900) {
            cellular_flow_test_gnss_timeout_s = (unsigned int)timeout_value;
        }
    }
    cellular_flow_test_state = CELLULAR_FLOW_TEST_MODEM_START;
    cellular_flow_test_deadline_us = 0;
    cellular_flow_test_stage_us = ui_monotonic_us();
    cellular_flow_test_log("START GNSS_timeout_s=%u",
                           cellular_flow_test_gnss_timeout_s);
}

int ui_cellular_flow_test_poll(void)
{
    uint64_t now = ui_monotonic_us();

    switch(cellular_flow_test_state) {
    case CELLULAR_FLOW_TEST_MODEM_START:
        cellular_flow_test_log("PAGE Modem information");
        cellular_show_page(CELLULAR_PAGE_MODEM);
        cellular_start_action(CELLULAR_ACTION_LTE_STATUS);
        cellular_flow_test_deadline_us = now + 150000000ULL;
        cellular_flow_test_state = CELLULAR_FLOW_TEST_MODEM_WAIT;
        break;
    case CELLULAR_FLOW_TEST_MODEM_WAIT:
        if(!cellular_flow_test_worker_active()) {
            if(cellular_flow_test_validate_lte("MODEM_INITIAL") != 0) {
                break;
            }
            cellular_flow_test_state = CELLULAR_FLOW_TEST_GNSS_START;
        } else if(now >= cellular_flow_test_deadline_us) {
            cellular_flow_test_fail("initial modem check timeout");
        }
        break;
    case CELLULAR_FLOW_TEST_GNSS_START:
        cellular_flow_test_log("PAGE GNSS");
        cellular_show_page(CELLULAR_PAGE_GNSS);
        cellular_flow_test_stage_us = now;
        cellular_flow_test_deadline_us =
            now + (uint64_t)cellular_flow_test_gnss_timeout_s * 1000000ULL;
        cellular_flow_test_state = CELLULAR_FLOW_TEST_GNSS_WAIT;
        break;
    case CELLULAR_FLOW_TEST_GNSS_WAIT:
        {
            k230_nrf9151_status_t status;

            if(k230_nrf9151_read_status(&status, 0) == 0 &&
               status.gnss_running && status.gnss_has_fix &&
               status.nmea_valid_count > 0U) {
                cellular_flow_test_log(
                    "GNSS PASS elapsed_ms=%llu satellites=%u valid_nmea=%u "
                    "lat=%.7f lon=%.7f",
                    (unsigned long long)((now - cellular_flow_test_stage_us) /
                                         1000ULL),
                    status.satellites, status.nmea_valid_count,
                    status.latitude, status.longitude);
                cellular_flow_test_log("PAGE Cellular home; restore LTE");
                cellular_show_page(CELLULAR_PAGE_HOME);
                cellular_flow_test_stage_us = now;
                cellular_flow_test_state = CELLULAR_FLOW_TEST_HTTP_START;
            } else if(now >= cellular_flow_test_deadline_us) {
                cellular_flow_test_fail("GNSS fix timeout");
            }
        }
        break;
    case CELLULAR_FLOW_TEST_HTTP_START:
        if(now - cellular_flow_test_stage_us < 2000000ULL) {
            break;
        }
        cellular_flow_test_log("PAGE HTTP; run GET %s", cellular_http_url);
        cellular_show_page(CELLULAR_PAGE_HTTP);
        pthread_mutex_lock(&cellular_lock);
        cellular_result_ok = 0;
        cellular_result_pending = 0;
        cellular_result_title[0] = '\0';
        pthread_mutex_unlock(&cellular_lock);
        cellular_start_action(CELLULAR_ACTION_HTTP_GET);
        cellular_flow_test_deadline_us = now + 210000000ULL;
        cellular_flow_test_state = CELLULAR_FLOW_TEST_HTTP_WAIT;
        break;
    case CELLULAR_FLOW_TEST_HTTP_WAIT:
        if(!cellular_flow_test_worker_active()) {
            int ok;
            char title[sizeof(cellular_result_title)];

            pthread_mutex_lock(&cellular_lock);
            ok = cellular_result_ok;
            snprintf(title, sizeof(title), "%s", cellular_result_title);
            pthread_mutex_unlock(&cellular_lock);
            if(!ok) {
                cellular_flow_test_fail(title[0] ? title : "HTTP GET failed");
                break;
            }
            cellular_flow_test_log("HTTP PASS result=%s", title);
            if(cellular_result_panel) {
                lv_obj_delete(cellular_result_panel);
                cellular_result_panel = NULL;
            }
            cellular_flow_test_log("PAGE MQTT display");
            cellular_show_page(CELLULAR_PAGE_MQTT);
            cellular_flow_test_stage_us = now;
            cellular_flow_test_state = CELLULAR_FLOW_TEST_MQTT_SHOW;
        } else if(now >= cellular_flow_test_deadline_us) {
            cellular_flow_test_fail("HTTP GET timeout");
        }
        break;
    case CELLULAR_FLOW_TEST_MQTT_SHOW:
        if(now - cellular_flow_test_stage_us >= 1500000ULL) {
            cellular_flow_test_state =
                CELLULAR_FLOW_TEST_MODEM_VERIFY_START;
        }
        break;
    case CELLULAR_FLOW_TEST_MODEM_VERIFY_START:
        cellular_flow_test_log("PAGE Modem information; verify LTE after GNSS");
        cellular_show_page(CELLULAR_PAGE_MODEM);
        cellular_start_action(CELLULAR_ACTION_LTE_STATUS);
        cellular_flow_test_deadline_us = now + 150000000ULL;
        cellular_flow_test_state = CELLULAR_FLOW_TEST_MODEM_VERIFY_WAIT;
        break;
    case CELLULAR_FLOW_TEST_MODEM_VERIFY_WAIT:
        if(!cellular_flow_test_worker_active()) {
            if(cellular_flow_test_validate_lte("MODEM_FINAL") != 0) {
                break;
            }
            cellular_show_page(CELLULAR_PAGE_HOME);
            cellular_flow_test_log("PASS all Cellular pages and services");
            cellular_flow_test_state = CELLULAR_FLOW_TEST_DONE;
        } else if(now >= cellular_flow_test_deadline_us) {
            cellular_flow_test_fail("final modem check timeout");
        }
        break;
    case CELLULAR_FLOW_TEST_DONE:
        return 1;
    case CELLULAR_FLOW_TEST_FAILED:
        return -1;
    case CELLULAR_FLOW_TEST_IDLE:
    default:
        break;
    }
    return 0;
}
#endif

static void cellular_action_event_cb(lv_event_t *event)
{
    cellular_action_t action =
        (cellular_action_t)(intptr_t)lv_event_get_user_data(event);

    cellular_start_action(action);
}

static void cellular_lte_refresh_event_cb(lv_event_t *event)
{
    (void)event;
    if(k230_nrf9151_status_monitor_start() == 0) {
        if(cellular_check_panel && cellular_check_spinner &&
           cellular_check_label) {
            lv_obj_clear_flag(cellular_check_panel, LV_OBJ_FLAG_HIDDEN);
            lv_obj_clear_flag(cellular_check_spinner, LV_OBJ_FLAG_HIDDEN);
            lv_obj_move_foreground(cellular_check_panel);
            lv_label_set_text(cellular_check_label, ui_tr("Refreshing modem"));
            cellular_check_hide_us = ui_monotonic_us() + 900000ULL;
        }
        k230_nrf9151_status_monitor_request_refresh();
        cellular_set_status("LTE refresh requested");
        cellular_log_append("LTE status refresh requested");
        cellular_sync_manager_status();
    } else {
        cellular_set_status("LTE refresh unavailable");
        cellular_log_append("LTE status manager unavailable: %s",
                            strerror(errno));
    }
    app_request_fast_refresh();
}

static void cellular_http_get_submit_cb(const char *text, void *user_data)
{
    (void)user_data;
    snprintf(cellular_http_url, sizeof(cellular_http_url), "%s",
             text && text[0] ? text : "http://example.com/");
    ui_trim_text(cellular_http_url);
    cellular_start_action(CELLULAR_ACTION_HTTP_GET);
}

static void cellular_http_post_submit_cb(const char *text, void *user_data)
{
    (void)user_data;
    snprintf(cellular_http_post_spec, sizeof(cellular_http_post_spec), "%s",
             text && text[0] ? text : "http://httpbingo.org/post|hello=k230");
    ui_trim_text(cellular_http_post_spec);
    cellular_start_action(CELLULAR_ACTION_HTTP_POST);
}

static void cellular_mqtt_config_submit_cb(const char *text, void *user_data)
{
    (void)user_data;
    if(text && text[0]) {
        cellular_mqtt_load_spec(text);
        cellular_mqtt_log_append("MQTT config updated");
        app_request_fast_refresh();
    }
}

static void cellular_mqtt_topic_submit_cb(const char *text, void *user_data)
{
    (void)user_data;
    pthread_mutex_lock(&cellular_lock);
    snprintf(cellular_mqtt_topic, sizeof(cellular_mqtt_topic), "%s",
             text && text[0] ? text : "k230/nrf9151/test");
    ui_trim_text(cellular_mqtt_topic);
    cellular_mqtt_sync_spec_locked();
    pthread_mutex_unlock(&cellular_lock);
    cellular_mqtt_log_append("MQTT topic updated");
    app_request_fast_refresh();
}

static void cellular_mqtt_payload_submit_cb(const char *text, void *user_data)
{
    (void)user_data;
    pthread_mutex_lock(&cellular_lock);
    snprintf(cellular_mqtt_payload, sizeof(cellular_mqtt_payload), "%s",
             text ? text : "");
    ui_trim_text(cellular_mqtt_payload);
    cellular_mqtt_sync_spec_locked();
    pthread_mutex_unlock(&cellular_lock);
    cellular_mqtt_log_append("MQTT payload updated");
    app_request_fast_refresh();
}

static void cellular_mqtt_qos_retain_event_cb(lv_event_t *event)
{
    (void)event;
    pthread_mutex_lock(&cellular_lock);
    if(cellular_mqtt_qos < 2) {
        cellular_mqtt_qos++;
    } else if(!cellular_mqtt_retain) {
        cellular_mqtt_qos = 0;
        cellular_mqtt_retain = 1;
    } else {
        cellular_mqtt_qos = 0;
        cellular_mqtt_retain = 0;
    }
    cellular_mqtt_sync_spec_locked();
    pthread_mutex_unlock(&cellular_lock);
    cellular_mqtt_log_append("MQTT QoS/retain changed");
    app_request_fast_refresh();
}

static void cellular_http_get_event_cb(lv_event_t *event)
{
    ui_input_dialog_config_t config;

    (void)event;
    memset(&config, 0, sizeof(config));
    config.title = "HTTP GET";
    config.placeholder = "http://host/path";
    config.initial_text = cellular_http_url;
    config.max_length = sizeof(cellular_http_url) - 1U;
    config.min_length = 8U;
    config.min_length_text = "Enter http:// or https:// URL";
    config.submit_cb = cellular_http_get_submit_cb;
    config.submit_text = "Run";
    config.cancel_text = "Cancel";
    ui_input_dialog_open(&config);
}

static void cellular_http_post_event_cb(lv_event_t *event)
{
    ui_input_dialog_config_t config;

    (void)event;
    memset(&config, 0, sizeof(config));
    config.title = "HTTP POST";
    config.placeholder = "http://host/path|body";
    config.initial_text = cellular_http_post_spec;
    config.max_length = sizeof(cellular_http_post_spec) - 1U;
    config.min_length = 8U;
    config.min_length_text = "Use URL|body";
    config.submit_cb = cellular_http_post_submit_cb;
    config.submit_text = "Run";
    config.cancel_text = "Cancel";
    ui_input_dialog_open(&config);
}

static void cellular_mqtt_config_event_cb(lv_event_t *event)
{
    ui_input_dialog_config_t config;

    (void)event;
    memset(&config, 0, sizeof(config));
    config.title = "MQTT";
    config.placeholder = "broker|port|user|pass|topic|payload|sec_tag";
    config.initial_text = cellular_mqtt_spec;
    config.max_length = sizeof(cellular_mqtt_spec) - 1U;
    config.min_length = 3U;
    config.min_length_text = "Enter MQTT broker";
    config.submit_cb = cellular_mqtt_config_submit_cb;
    config.submit_text = "Save";
    config.cancel_text = "Cancel";
    ui_input_dialog_open(&config);
}

static void cellular_mqtt_topic_event_cb(lv_event_t *event)
{
    ui_input_dialog_config_t config;
    char topic[160];

    (void)event;
    pthread_mutex_lock(&cellular_lock);
    snprintf(topic, sizeof(topic), "%s", cellular_mqtt_topic);
    pthread_mutex_unlock(&cellular_lock);
    memset(&config, 0, sizeof(config));
    config.title = "MQTT Topic";
    config.placeholder = "topic/name";
    config.initial_text = topic;
    config.max_length = sizeof(cellular_mqtt_topic) - 1U;
    config.min_length = 1U;
    config.min_length_text = "Enter topic";
    config.submit_cb = cellular_mqtt_topic_submit_cb;
    config.submit_text = "Save";
    config.cancel_text = "Cancel";
    ui_input_dialog_open(&config);
}

static void cellular_mqtt_payload_event_cb(lv_event_t *event)
{
    ui_input_dialog_config_t config;
    char payload[256];

    (void)event;
    pthread_mutex_lock(&cellular_lock);
    snprintf(payload, sizeof(payload), "%s", cellular_mqtt_payload);
    pthread_mutex_unlock(&cellular_lock);
    memset(&config, 0, sizeof(config));
    config.title = "MQTT Payload";
    config.placeholder = "message";
    config.initial_text = payload;
    config.max_length = sizeof(cellular_mqtt_payload) - 1U;
    config.submit_cb = cellular_mqtt_payload_submit_cb;
    config.submit_text = "Save";
    config.cancel_text = "Cancel";
    ui_input_dialog_open(&config);
}

static void cellular_mqtt_clear_event_cb(lv_event_t *event)
{
    (void)event;
    pthread_mutex_lock(&cellular_lock);
    cellular_mqtt_log[0] = '\0';
    pthread_mutex_unlock(&cellular_lock);
    cellular_mqtt_refresh();
}

static void cellular_cno_monitor_event_cb(lv_event_t *event)
{
    (void)event;
    cellular_sync_manager_status();
    cellular_log_append("GNSS page refreshed from manager cache");
    cellular_set_status("GNSS refreshed");
    app_request_fast_refresh();
}

static void cellular_clear_event_cb(lv_event_t *event)
{
    (void)event;
    pthread_mutex_lock(&cellular_lock);
    cellular_log[0] = '\0';
    snprintf(cellular_status, sizeof(cellular_status), "%s", "Ready");
    cellular_gnss_reset_locked();
    pthread_mutex_unlock(&cellular_lock);
    unlink(NRF9151_TEST_LOG);
    cellular_log_refresh();
    cellular_status_refresh();
}

static lv_obj_t *cellular_status_card(lv_obj_t *parent, int x, int y, int w,
                                      const char *title, uint32_t color,
                                      lv_obj_t **value_label)
{
    lv_obj_t *card = lv_obj_create(parent);
    lv_obj_t *label;

    lv_obj_set_pos(card, x, y);
    lv_obj_set_size(card, w, 76);
    lv_obj_set_style_bg_color(card, lv_color_hex(0x101820), 0);
    lv_obj_set_style_bg_opa(card, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(card, 8, 0);
    lv_obj_set_style_border_width(card, 1, 0);
    lv_obj_set_style_border_color(card, lv_color_hex(0x25303A), 0);
    lv_obj_set_style_pad_all(card, 10, 0);
    lv_obj_clear_flag(card, LV_OBJ_FLAG_SCROLLABLE);

    label = ui_label(card, title, &lv_font_montserrat_16, color);
    lv_obj_align(label, LV_ALIGN_TOP_LEFT, 0, 0);

    *value_label = ui_label(card, "Not tested", &lv_font_montserrat_14,
                            0xDCE5EE);
    lv_obj_set_width(*value_label, w - 20);
    lv_label_set_long_mode(*value_label, LV_LABEL_LONG_DOT);
    lv_obj_align(*value_label, LV_ALIGN_TOP_LEFT, 0, 30);
    return card;
}

static lv_obj_t *cellular_modem_info_card(lv_obj_t *parent, int x, int y,
                                          int w, const char *title,
                                          uint32_t color,
                                          lv_obj_t **value_label)
{
    lv_obj_t *card = lv_obj_create(parent);
    lv_obj_t *label;

    lv_obj_set_pos(card, x, y);
    lv_obj_set_size(card, w, 82);
    lv_obj_set_style_bg_color(card, lv_color_hex(0x101820), 0);
    lv_obj_set_style_bg_opa(card, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(card, 10, 0);
    lv_obj_set_style_border_width(card, 1, 0);
    lv_obj_set_style_border_color(card, lv_color_hex(0x25303A), 0);
    lv_obj_set_style_pad_all(card, 10, 0);
    lv_obj_clear_flag(card, LV_OBJ_FLAG_SCROLLABLE);

    label = ui_label(card, title, &lv_font_montserrat_14, color);
    lv_obj_set_width(label, w - 20);
    lv_label_set_long_mode(label, LV_LABEL_LONG_DOT);
    lv_obj_align(label, LV_ALIGN_TOP_LEFT, 0, 0);

    *value_label = ui_label(card, "--", &lv_font_montserrat_16, 0xF2F5F8);
    lv_obj_set_width(*value_label, w - 20);
    lv_label_set_long_mode(*value_label, LV_LABEL_LONG_DOT);
    lv_obj_align(*value_label, LV_ALIGN_TOP_LEFT, 0, 32);
    return card;
}

static lv_obj_t *cellular_gnss_metric_card(lv_obj_t *parent, int x, int y,
                                           int w, int h, const char *title,
                                           uint32_t color,
                                           lv_obj_t **value_label)
{
    lv_obj_t *card = lv_obj_create(parent);
    lv_obj_t *accent;
    lv_obj_t *label;

    lv_obj_set_pos(card, x, y);
    lv_obj_set_size(card, w, h);
    lv_obj_set_style_bg_color(card, lv_color_hex(0x101820), 0);
    lv_obj_set_style_bg_opa(card, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(card, 10, 0);
    lv_obj_set_style_border_width(card, 1, 0);
    lv_obj_set_style_border_color(card, lv_color_hex(0x25303A), 0);
    lv_obj_set_style_pad_all(card, 0, 0);
    lv_obj_clear_flag(card, LV_OBJ_FLAG_SCROLLABLE);

    accent = lv_obj_create(card);
    lv_obj_set_size(accent, 4, h - 18);
    lv_obj_set_style_bg_color(accent, lv_color_hex(color), 0);
    lv_obj_set_style_bg_opa(accent, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(accent, 0, 0);
    lv_obj_set_style_radius(accent, 4, 0);
    lv_obj_clear_flag(accent, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_align(accent, LV_ALIGN_LEFT_MID, 0, 0);

    label = ui_label(card, title, &lv_font_montserrat_16, 0x94A3B8);
    lv_obj_set_width(label, w - 34);
    lv_label_set_long_mode(label, LV_LABEL_LONG_DOT);
    lv_obj_align(label, LV_ALIGN_TOP_LEFT, 18, 10);

    if(value_label) {
        *value_label = ui_label(card, "--", &lv_font_montserrat_16, 0xF2F5F8);
        lv_obj_set_width(*value_label, w - 34);
        lv_label_set_long_mode(*value_label, LV_LABEL_LONG_WRAP);
        lv_obj_set_style_text_line_space(*value_label, 2, 0);
        lv_obj_align(*value_label, LV_ALIGN_TOP_LEFT, 18, 40);
    }
    return card;
}

static lv_obj_t *cellular_button(lv_obj_t *parent, int x, int y, int w,
                                 const char *text, uint32_t color,
                                 lv_event_cb_t cb, void *user_data)
{
    lv_obj_t *btn = ui_command_button(parent, x, y, w, text, color);

    lv_obj_add_event_cb(btn, cb, LV_EVENT_CLICKED, user_data);
    return btn;
}

static lv_obj_t *cellular_page_create(lv_obj_t *parent, int scrollable)
{
    lv_obj_t *page = lv_obj_create(parent);

    lv_obj_set_pos(page, 0, 0);
    lv_obj_set_size(page, ui_screen_width(), ui_body_height(144));
    lv_obj_set_style_bg_color(page, lv_color_hex(0x101418), 0);
    lv_obj_set_style_bg_opa(page, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(page, 0, 0);
    lv_obj_set_style_radius(page, 0, 0);
    lv_obj_set_style_pad_all(page, 0, 0);
    if(scrollable) {
        lv_obj_add_flag(page, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_set_scroll_dir(page, LV_DIR_VER);
        lv_obj_set_scrollbar_mode(page, LV_SCROLLBAR_MODE_OFF);
    } else {
        lv_obj_clear_flag(page, LV_OBJ_FLAG_SCROLLABLE);
    }
    return page;
}

static void cellular_show_page(cellular_page_t page)
{
    lv_obj_t *pages[] = {
        cellular_root_page,
        cellular_modem_page,
        cellular_gnss_page,
        cellular_http_page,
        cellular_mqtt_panel,
    };
    cellular_page_t previous_page;

    pthread_mutex_lock(&cellular_lock);
    previous_page = cellular_current_page;
    pthread_mutex_unlock(&cellular_lock);
    if(previous_page == CELLULAR_PAGE_GNSS && page != CELLULAR_PAGE_GNSS) {
        (void)k230_nrf9151_stop_gnss_monitor_for("cellular");
    } else if(previous_page != CELLULAR_PAGE_GNSS &&
              page == CELLULAR_PAGE_GNSS) {
        (void)k230_nrf9151_start_gnss_monitor_for("cellular");
    }

    for(size_t i = 0; i < sizeof(pages) / sizeof(pages[0]); i++) {
        if(pages[i]) {
            lv_obj_add_flag(pages[i], LV_OBJ_FLAG_HIDDEN);
        }
    }
    switch(page) {
    case CELLULAR_PAGE_HOME:
        if(cellular_root_page) {
            lv_obj_clear_flag(cellular_root_page, LV_OBJ_FLAG_HIDDEN);
        }
        break;
    case CELLULAR_PAGE_MODEM:
        if(cellular_modem_page) {
            lv_obj_clear_flag(cellular_modem_page, LV_OBJ_FLAG_HIDDEN);
        }
        cellular_last_modem_refresh_request_us = ui_monotonic_us();
        k230_nrf9151_status_monitor_request_refresh();
        cellular_sync_manager_status();
        break;
    case CELLULAR_PAGE_GNSS:
        if(cellular_gnss_page) {
            lv_obj_clear_flag(cellular_gnss_page, LV_OBJ_FLAG_HIDDEN);
        }
        cellular_sync_manager_status();
        break;
    case CELLULAR_PAGE_HTTP:
        if(cellular_http_page) {
            lv_obj_clear_flag(cellular_http_page, LV_OBJ_FLAG_HIDDEN);
        }
        break;
    case CELLULAR_PAGE_MQTT:
        if(cellular_mqtt_panel) {
            lv_obj_clear_flag(cellular_mqtt_panel, LV_OBJ_FLAG_HIDDEN);
        }
        break;
    }
    pthread_mutex_lock(&cellular_lock);
    cellular_current_page = page;
    cellular_mqtt_page_open = page == CELLULAR_PAGE_MQTT;
    pthread_mutex_unlock(&cellular_lock);
    app_request_fast_refresh();
}

static void cellular_show_page_event_cb(lv_event_t *event)
{
    cellular_page_t page =
        (cellular_page_t)(intptr_t)lv_event_get_user_data(event);

    cellular_show_page(page);
}

static void cellular_nrf_cloud_setup_event_cb(lv_event_t *event)
{
    (void)event;
    ui_settings_open_nrf_cloud_setup();
}

static void cellular_nrf9151_upgrade_event_cb(lv_event_t *event)
{
    (void)event;
    app_nav_to_page(PAGE_NRF9151_MTP_UPGRADE);
}

int ui_cellular_handle_back(void)
{
    int handled = 0;

    if(ui_settings_nrf_cloud_handle_back()) {
        return 1;
    }

    pthread_mutex_lock(&cellular_lock);
    if(cellular_page_active && cellular_current_page != CELLULAR_PAGE_HOME) {
        handled = 1;
    }
    pthread_mutex_unlock(&cellular_lock);
    if(handled) {
        cellular_show_page(CELLULAR_PAGE_HOME);
    }
    return handled;
}

static lv_obj_t *cellular_menu_card(lv_obj_t *parent, int x, int y, int w,
                                    int h, const char *title,
                                    const char *desc, uint32_t color,
                                    lv_obj_t **value_label,
                                    cellular_page_t target)
{
    lv_obj_t *card = ui_panel(parent, x, y, w, h);
    lv_obj_t *accent;
    lv_obj_t *label;

    lv_obj_set_style_bg_color(card, lv_color_hex(0x151B22), 0);
    lv_obj_set_style_radius(card, 12, 0);
    lv_obj_set_style_border_color(card, lv_color_hex(0x25303A), 0);
    lv_obj_clear_flag(card, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(card, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(card, cellular_show_page_event_cb, LV_EVENT_CLICKED,
                        (void *)(intptr_t)target);

    accent = lv_obj_create(card);
    lv_obj_set_size(accent, 5, h - 28);
    lv_obj_set_style_bg_color(accent, lv_color_hex(color), 0);
    lv_obj_set_style_bg_opa(accent, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(accent, 0, 0);
    lv_obj_set_style_radius(accent, 4, 0);
    lv_obj_clear_flag(accent, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_align(accent, LV_ALIGN_LEFT_MID, 0, 0);

    label = ui_label(card, title, &lv_font_montserrat_20, 0xF2F5F8);
    lv_obj_set_width(label, w - 54);
    lv_label_set_long_mode(label, LV_LABEL_LONG_DOT);
    lv_obj_align(label, LV_ALIGN_TOP_LEFT, 24, 16);

    label = ui_label(card, desc, &lv_font_montserrat_14, 0x9AA4AF);
    lv_obj_set_width(label, w - 54);
    lv_label_set_long_mode(label, LV_LABEL_LONG_DOT);
    lv_obj_align(label, LV_ALIGN_TOP_LEFT, 24, 50);

    if(value_label) {
        *value_label = ui_label(card, "--", &lv_font_montserrat_14, color);
        lv_obj_set_width(*value_label, w - 54);
        lv_label_set_long_mode(*value_label, LV_LABEL_LONG_DOT);
        lv_obj_align(*value_label, LV_ALIGN_TOP_LEFT, 24,
                     h > 132 ? h - 42 : 88);
    }
    return card;
}

static lv_obj_t *cellular_subpage_title(lv_obj_t *parent, const char *title,
                                        uint32_t color)
{
    int margin = ui_page_side_margin();
    int title_w = ui_screen_width() - margin * 2;
    lv_obj_t *label;

    label = ui_label(parent, title, &lv_font_montserrat_26, color);
    lv_obj_set_width(label, title_w);
    lv_label_set_long_mode(label, LV_LABEL_LONG_DOT);
    lv_obj_align(label, LV_ALIGN_TOP_LEFT, margin, 20);
    return label;
}

static lv_obj_t *cellular_nrf_cloud_card(lv_obj_t *parent, int x, int y,
                                         int w, int h)
{
    const uint32_t color = 0x25C281;
    lv_obj_t *card = ui_panel(parent, x, y, w, h);
    lv_obj_t *accent;
    lv_obj_t *label;

    lv_obj_set_style_bg_color(card, lv_color_hex(0x151B22), 0);
    lv_obj_set_style_radius(card, 12, 0);
    lv_obj_set_style_border_color(card, lv_color_hex(0x25303A), 0);
    lv_obj_clear_flag(card, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(card, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(card, cellular_nrf_cloud_setup_event_cb,
                        LV_EVENT_CLICKED, NULL);

    accent = lv_obj_create(card);
    lv_obj_set_size(accent, 5, h - 28);
    lv_obj_set_style_bg_color(accent, lv_color_hex(color), 0);
    lv_obj_set_style_bg_opa(accent, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(accent, 0, 0);
    lv_obj_set_style_radius(accent, 4, 0);
    lv_obj_clear_flag(accent, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_align(accent, LV_ALIGN_LEFT_MID, 0, 0);

    label = ui_label(card, "nRF Cloud", &lv_font_montserrat_20, 0xF2F5F8);
    lv_obj_set_width(label, w - 150);
    lv_label_set_long_mode(label, LV_LABEL_LONG_DOT);
    lv_obj_align(label, LV_ALIGN_TOP_LEFT, 24, 16);

    label = ui_label(card, "Pair device and enable automatic A-GNSS",
                     &lv_font_montserrat_14, 0x9AA4AF);
    lv_obj_set_width(label, w - 150);
    lv_label_set_long_mode(label, LV_LABEL_LONG_WRAP);
    lv_obj_set_style_text_line_space(label, 2, 0);
    lv_obj_align(label, LV_ALIGN_TOP_LEFT, 24, 50);

    label = ui_label(card, "SETUP", &lv_font_montserrat_14, color);
    lv_obj_align(label, LV_ALIGN_RIGHT_MID, -42, 0);
    label = ui_label(card, LV_SYMBOL_RIGHT, &lv_font_montserrat_20, color);
    lv_obj_align(label, LV_ALIGN_RIGHT_MID, -18, 0);
    return card;
}

static lv_obj_t *cellular_nrf9151_upgrade_card(lv_obj_t *parent, int x, int y,
                                               int w, int h)
{
    const uint32_t color = 0x8B5CF6;
    lv_obj_t *card = ui_panel(parent, x, y, w, h);
    lv_obj_t *accent;
    lv_obj_t *icon_box;
    lv_obj_t *label;

    lv_obj_set_style_bg_color(card, lv_color_hex(0x151B22), 0);
    lv_obj_set_style_radius(card, 12, 0);
    lv_obj_set_style_border_color(card, lv_color_hex(0x25303A), 0);
    lv_obj_clear_flag(card, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(card, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(card, cellular_nrf9151_upgrade_event_cb,
                        LV_EVENT_CLICKED, NULL);

    accent = lv_obj_create(card);
    lv_obj_set_size(accent, 5, h - 28);
    lv_obj_set_style_bg_color(accent, lv_color_hex(color), 0);
    lv_obj_set_style_bg_opa(accent, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(accent, 0, 0);
    lv_obj_set_style_radius(accent, 4, 0);
    lv_obj_clear_flag(accent, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_align(accent, LV_ALIGN_LEFT_MID, 0, 0);

    icon_box = lv_obj_create(card);
    lv_obj_set_size(icon_box, 54, 54);
    lv_obj_set_style_bg_opa(icon_box, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(icon_box, 0, 0);
    lv_obj_clear_flag(icon_box, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_align(icon_box, LV_ALIGN_RIGHT_MID, -14, 0);
    ui_style_icon_box_for_page(icon_box, PAGE_NRF9151_MTP_UPGRADE);
    ui_create_page_icon(icon_box, PAGE_NRF9151_MTP_UPGRADE, "XDFU",
                        &lv_font_montserrat_24, color, 46);
    ui_make_click_forwarder(icon_box);

    label = ui_label(card, "nRF9151 update", &lv_font_montserrat_20,
                     0xF2F5F8);
    lv_obj_set_width(label, w - 118);
    lv_label_set_long_mode(label, LV_LABEL_LONG_DOT);
    lv_obj_align(label, LV_ALIGN_TOP_LEFT, 24, 16);

    label = ui_label(card, "MTP package validation and XDFU", &lv_font_montserrat_14,
                     0x9AA4AF);
    lv_obj_set_width(label, w - 118);
    lv_label_set_long_mode(label, LV_LABEL_LONG_WRAP);
    lv_obj_set_style_text_line_space(label, 2, 0);
    lv_obj_align(label, LV_ALIGN_TOP_LEFT, 24, 50);
    return card;
}

static void cellular_mqtt_page_create(lv_obj_t *parent)
{
    int screen_w = ui_screen_width();
    int body_h = ui_body_height(144);
    int landscape = ui_is_landscape();
    int margin = ui_page_side_margin();
    int wide_layout = landscape && (screen_w - margin * 2) >= 700;
    int gap = wide_layout ? 18 : 16;
    int content_y = 82;
    int content_h = body_h - content_y - 18;
    int config_w = wide_layout ? 360 : screen_w - margin * 2;
    int log_w = wide_layout ? screen_w - margin * 2 - config_w - gap :
                screen_w - margin * 2;
    int config_h = wide_layout ? content_h : 384;
    int log_h = wide_layout ? content_h : 360;
    int log_x = wide_layout ? margin + config_w + gap : margin;
    int log_y = wide_layout ? content_y : content_y + config_h + gap;
    int btn_gap = wide_layout ? 24 : 12;
    int btn_row_gap = wide_layout ? 14 : 10;
    int btn_step = 60 + btn_row_gap;
    int btn_w = (config_w - 32 - btn_gap) / 2;
    lv_obj_t *config_panel;
    lv_obj_t *log_panel;
    lv_obj_t *label;

    if(content_h < 320) {
        content_h = 320;
    }
    if(log_w < 300) {
        log_w = screen_w - margin * 2;
    }

    cellular_mqtt_panel = cellular_page_create(parent, !wide_layout);
    lv_obj_add_flag(cellular_mqtt_panel, LV_OBJ_FLAG_HIDDEN);
    label = ui_label(cellular_mqtt_panel, "MQTT Console",
                     &lv_font_montserrat_26, 0xA78BFA);
    lv_obj_set_width(label, screen_w - margin * 2);
    lv_label_set_long_mode(label, LV_LABEL_LONG_DOT);
    lv_obj_align(label, LV_ALIGN_TOP_LEFT, margin, 20);

    config_panel = ui_panel(cellular_mqtt_panel, margin, content_y, config_w,
                            config_h);
    lv_obj_set_style_bg_color(config_panel, lv_color_hex(0x151B22), 0);
    lv_obj_set_style_pad_all(config_panel, 16, 0);
    lv_obj_add_flag(config_panel, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_scroll_dir(config_panel, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(config_panel, LV_SCROLLBAR_MODE_OFF);

    cellular_mqtt_status_label = ui_label(config_panel, "Disconnected",
                                          &lv_font_montserrat_18, 0x94A3B8);
    lv_obj_set_width(cellular_mqtt_status_label, config_w - 32);
    lv_label_set_long_mode(cellular_mqtt_status_label, LV_LABEL_LONG_DOT);
    lv_obj_align(cellular_mqtt_status_label, LV_ALIGN_TOP_LEFT, 0, 0);

    cellular_mqtt_broker_label = ui_label(config_panel, "-",
                                          &lv_font_montserrat_14, 0xDCE5EE);
    lv_obj_set_width(cellular_mqtt_broker_label, config_w - 32);
    lv_label_set_long_mode(cellular_mqtt_broker_label, LV_LABEL_LONG_DOT);
    lv_obj_align(cellular_mqtt_broker_label, LV_ALIGN_TOP_LEFT, 0, 38);

    cellular_mqtt_topic_label = ui_label(config_panel, "-",
                                         &lv_font_montserrat_14, 0xDCE5EE);
    lv_obj_set_width(cellular_mqtt_topic_label, config_w - 32);
    lv_label_set_long_mode(cellular_mqtt_topic_label, LV_LABEL_LONG_DOT);
    lv_obj_align(cellular_mqtt_topic_label, LV_ALIGN_TOP_LEFT, 0, 68);

    cellular_mqtt_payload_label = ui_label(config_panel, "-",
                                           &lv_font_montserrat_14, 0xDCE5EE);
    lv_obj_set_width(cellular_mqtt_payload_label, config_w - 32);
    lv_label_set_long_mode(cellular_mqtt_payload_label, LV_LABEL_LONG_DOT);
    lv_obj_align(cellular_mqtt_payload_label, LV_ALIGN_TOP_LEFT, 0, 98);

    cellular_button(config_panel, 0, 138, btn_w, "Broker", 0xA78BFA,
                    cellular_mqtt_config_event_cb, NULL);
    cellular_button(config_panel, btn_w + btn_gap, 138, btn_w, "Topic",
                    0x38BDF8, cellular_mqtt_topic_event_cb, NULL);
    cellular_button(config_panel, 0, 138 + btn_step, btn_w, "Payload",
                    0x60A5FA,
                    cellular_mqtt_payload_event_cb, NULL);
    cellular_button(config_panel, btn_w + btn_gap, 138 + btn_step,
                    btn_w, "QoS/Retain",
                    0xF5A524, cellular_mqtt_qos_retain_event_cb, NULL);
    cellular_button(config_panel, 0, 138 + btn_step * 2, btn_w, "Connect",
                    0x25C281,
                    cellular_action_event_cb,
                    (void *)(intptr_t)CELLULAR_ACTION_MQTT_CONNECT);
    cellular_button(config_panel, btn_w + btn_gap, 138 + btn_step * 2,
                    btn_w, "Disconnect",
                    0xEF4444, cellular_action_event_cb,
                    (void *)(intptr_t)CELLULAR_ACTION_MQTT_DISCONNECT);
    cellular_button(config_panel, 0, 138 + btn_step * 3, btn_w, "Subscribe",
                    0x22C55E,
                    cellular_action_event_cb,
                    (void *)(intptr_t)CELLULAR_ACTION_MQTT_SUBSCRIBE);
    cellular_button(config_panel, btn_w + btn_gap, 138 + btn_step * 3,
                    btn_w, "Publish",
                    0x3B82F6, cellular_action_event_cb,
                    (void *)(intptr_t)CELLULAR_ACTION_MQTT_PUBLISH);
    cellular_button(config_panel, 0, 138 + btn_step * 4, btn_w,
                    "Unsubscribe", 0xF97316,
                    cellular_action_event_cb,
                    (void *)(intptr_t)CELLULAR_ACTION_MQTT_UNSUBSCRIBE);
    cellular_button(config_panel, btn_w + btn_gap, 138 + btn_step * 4,
                    btn_w,
                    "Clear", 0x94A3B8, cellular_mqtt_clear_event_cb, NULL);

    log_panel = ui_panel(cellular_mqtt_panel, log_x, log_y, log_w, log_h);
    lv_obj_set_style_bg_color(log_panel, lv_color_hex(0x101820), 0);
    lv_obj_set_style_pad_all(log_panel, 16, 0);
    lv_obj_add_flag(log_panel, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_scroll_dir(log_panel, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(log_panel, LV_SCROLLBAR_MODE_OFF);

    label = ui_label(log_panel, "Messages", &lv_font_montserrat_20,
                     0xF2F5F8);
    lv_obj_set_width(label, log_w - 32);
    lv_label_set_long_mode(label, LV_LABEL_LONG_DOT);
    lv_obj_align(label, LV_ALIGN_TOP_LEFT, 0, 0);
    cellular_mqtt_log_label = ui_label(log_panel, "MQTT log is empty",
                                       &lv_font_montserrat_14, 0x9AA4AF);
    lv_obj_set_width(cellular_mqtt_log_label, log_w - 32);
    lv_label_set_long_mode(cellular_mqtt_log_label, LV_LABEL_LONG_WRAP);
    lv_obj_align(cellular_mqtt_log_label, LV_ALIGN_TOP_LEFT, 0, 42);
}

void ui_cellular_create(lv_obj_t *scr)
{
    lv_obj_t *body;
    lv_obj_t *panel;
    lv_obj_t *label;
    int landscape = ui_is_landscape();
    int body_h = ui_body_height(144);
    int margin = ui_page_side_margin();
    int panel_w = ui_page_panel_width();
    int wide_layout = landscape && panel_w >= 700;
    int gap = landscape ? 20 : 24;
    int content_y = 84;
    int content_h = body_h - content_y - 18;
    int card_w = landscape ? (panel_w - gap) / 2 : panel_w;
    int card_h = landscape ? 148 : 156;
    int card_x0 = margin;
    int card_x1 = landscape ? margin + card_w + gap : margin;
    int card_y_modem = content_y;
    int card_y_gnss = landscape ? content_y : content_y + card_h + gap;
    int card_y_http = landscape ? content_y + card_h + gap :
                      content_y + (card_h + gap) * 2;
    int card_y_mqtt = landscape ? content_y + card_h + gap :
                      content_y + (card_h + gap) * 3;
    int card_y_cloud = landscape ? content_y + (card_h + gap) * 2 :
                       content_y + (card_h + gap) * 4;
    int card_y_upgrade = landscape ? content_y + (card_h + gap) * 2 :
                         content_y + (card_h + gap) * 5;
    int left_w = wide_layout ? (panel_w * 46) / 100 : panel_w;
    int right_w = wide_layout ? panel_w - left_w - gap : panel_w;
    int right_x = wide_layout ? margin + left_w + gap : margin;
    int sub_y = 82;
    int sub_h = body_h - sub_y - 18;
    int gnss_sub_y = 16;
    int gnss_sub_h = body_h - gnss_sub_y - 16;
    int gnss_left_h;
    int gnss_right_h;
    int gnss_right_y;
    int btn_w;
    int chart_w;

    pthread_mutex_lock(&cellular_lock);
    cellular_page_active = 1;
    cellular_current_page = CELLULAR_PAGE_HOME;
    pthread_mutex_unlock(&cellular_lock);

    if(content_h < 320) {
        content_h = 320;
    }
    if(sub_h < 320) {
        sub_h = 320;
    }
    if(gnss_sub_h < 360) {
        gnss_sub_h = 360;
    }
    gnss_left_h = wide_layout ? gnss_sub_h : 520;
    gnss_right_h = wide_layout ? gnss_sub_h : 300;
    gnss_right_y = wide_layout ? gnss_sub_y : gnss_sub_y + gnss_left_h + gap;

    ui_create_header(scr, "Cellular");
    body = ui_page_body(scr, 144);
    lv_obj_set_style_bg_color(body, lv_color_hex(0x101418), 0);
    lv_obj_set_style_radius(body, 0, 0);
    lv_obj_set_style_border_width(body, 0, 0);
    lv_obj_set_style_pad_all(body, 0, 0);
    lv_obj_set_scroll_dir(body, LV_DIR_NONE);
    lv_obj_set_scrollbar_mode(body, LV_SCROLLBAR_MODE_OFF);

    cellular_root_page = cellular_page_create(body, 1);

    label = ui_label(cellular_root_page, "nRF9151 Cellular",
                     &lv_font_montserrat_28, 0xF2F5F8);
    lv_obj_set_width(label, panel_w - 80);
    lv_label_set_long_mode(label, LV_LABEL_LONG_DOT);
    lv_obj_align(label, LV_ALIGN_TOP_LEFT, margin, 24);

    cellular_status_label = ui_label(cellular_root_page, "--",
                                     &lv_font_montserrat_14,
                                     0x9AA4AF);
    lv_obj_set_width(cellular_status_label, panel_w);
    lv_label_set_long_mode(cellular_status_label, LV_LABEL_LONG_DOT);
    lv_obj_align(cellular_status_label, LV_ALIGN_TOP_LEFT, margin, 60);

    cellular_menu_card(cellular_root_page, card_x0, card_y_modem, card_w,
                       card_h,
                       "Modem information",
                       "SIM, signal, IMEI, APN and network",
                       0x25C281, &cellular_menu_modem_value,
                       CELLULAR_PAGE_MODEM);
    cellular_menu_card(cellular_root_page, card_x1,
                       card_y_gnss, card_w, card_h,
                       "GNSS",
                       "CN0 chart, TTFF, NMEA and fix state",
                       0xF97316, &cellular_menu_gnss_value,
                       CELLULAR_PAGE_GNSS);
    cellular_menu_card(cellular_root_page, card_x0, card_y_http, card_w,
                       card_h,
                       "HTTP",
                       "GET and POST request test",
                       0x38BDF8, &cellular_menu_http_value,
                       CELLULAR_PAGE_HTTP);
    cellular_menu_card(cellular_root_page, card_x1,
                       card_y_mqtt, card_w, card_h, "MQTT",
                       "Broker, subscribe and publish console",
                       0xA78BFA, &cellular_menu_mqtt_value,
                       CELLULAR_PAGE_MQTT);
    cellular_nrf_cloud_card(cellular_root_page, card_x0, card_y_cloud,
                            card_w, card_h);
    cellular_nrf9151_upgrade_card(cellular_root_page,
                                  landscape ? card_x1 : card_x0,
                                  card_y_upgrade, card_w, card_h);

    cellular_modem_page = cellular_page_create(body, 1);
    lv_obj_add_flag(cellular_modem_page, LV_OBJ_FLAG_HIDDEN);
    cellular_subpage_title(cellular_modem_page, "Modem information",
                           0x25C281);

    panel = ui_panel(cellular_modem_page, margin, sub_y, panel_w,
                     sub_h > 420 ? sub_h : 420);
    lv_obj_set_style_bg_color(panel, lv_color_hex(0x101820), 0);
    lv_obj_add_flag(panel, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_scroll_dir(panel, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(panel, LV_SCROLLBAR_MODE_OFF);
    label = ui_label(panel, "Live modem fields", &lv_font_montserrat_20,
                     0xF2F5F8);
    lv_obj_set_width(label, panel_w - 220);
    lv_label_set_long_mode(label, LV_LABEL_LONG_DOT);
    lv_obj_align(label, LV_ALIGN_TOP_LEFT, 0, 0);
    cellular_modem_detail_label = label;
    btn_w = 150;
    cellular_button(panel, panel_w - 32 - btn_w, 0, btn_w, "Refresh",
                    0x25C281, cellular_lte_refresh_event_cb, NULL);
    {
        int inner_w = panel_w - 32;
        int cols = inner_w >= 720 ? 3 : 2;
        int card_gap = 12;
        int info_w = (inner_w - card_gap * (cols - 1)) / cols;
        int start_y = 76;
#define MODEM_CARD(index, title, color, ptr) \
        cellular_modem_info_card(panel, \
            ((index) % cols) * (info_w + card_gap), \
            start_y + ((index) / cols) * 94, info_w, title, color, ptr)
        MODEM_CARD(0, "Chip", 0x60A5FA, &cellular_modem_chip_label);
        MODEM_CARD(1, "Signal", 0x22C55E, &cellular_modem_signal_label);
        MODEM_CARD(2, "SIM card", 0xA3E635, &cellular_modem_sim_label);
        MODEM_CARD(3, "IMEI", 0x38BDF8, &cellular_modem_imei_label);
        MODEM_CARD(4, "Firmware", 0x818CF8, &cellular_modem_firmware_label);
        MODEM_CARD(5, "Application version", 0xA78BFA,
                   &cellular_modem_application_label);
        MODEM_CARD(6, "Operator", 0x34D399, &cellular_modem_operator_label);
        MODEM_CARD(7, "IP address", 0x2DD4BF, &cellular_modem_ip_label);
        MODEM_CARD(8, "APN", 0xF5A524, &cellular_modem_apn_label);
        MODEM_CARD(9, "PDP context", 0xF97316, &cellular_modem_pdp_label);
        MODEM_CARD(10, "Packet service", 0xEF4444, &cellular_modem_packet_label);
        MODEM_CARD(11, "LTE status", 0x25C281, &cellular_modem_lte_label);
        MODEM_CARD(12, "UART", 0x94A3B8, &cellular_modem_uart_label);
#undef MODEM_CARD
    }

    cellular_gnss_page = cellular_page_create(body, !wide_layout);
    lv_obj_add_flag(cellular_gnss_page, LV_OBJ_FLAG_HIDDEN);

    panel = ui_panel(cellular_gnss_page, margin, gnss_sub_y, left_w,
                     gnss_left_h);
    lv_obj_set_style_bg_color(panel, lv_color_hex(0x121821), 0);
    lv_obj_clear_flag(panel, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_scrollbar_mode(panel, LV_SCROLLBAR_MODE_OFF);
    label = ui_label(panel, "GNSS", &lv_font_montserrat_26, 0xF97316);
    lv_obj_set_width(label, left_w - 32);
    lv_label_set_long_mode(label, LV_LABEL_LONG_DOT);
    lv_obj_align(label, LV_ALIGN_TOP_LEFT, 0, 0);
    {
        int metric_top = 54;
        int metric_gap = 12;
        int metric_cols = 2;
        int metric_w = (left_w - 32 - metric_gap * (metric_cols - 1)) /
                       metric_cols;
        int metric_h = (gnss_left_h - metric_top - metric_gap - 18) / 2;
        int metric_x;
        int metric_y;

        if(metric_h < 150) {
            metric_h = 150;
        }
#define GNSS_METRIC(index, title, color, ptr) \
        do { \
            metric_x = ((index) % metric_cols) * (metric_w + metric_gap); \
            metric_y = metric_top + ((index) / metric_cols) * \
                       (metric_h + metric_gap); \
            cellular_gnss_metric_card(panel, metric_x, metric_y, metric_w, \
                                      metric_h, title, color, ptr); \
        } while(0)
        GNSS_METRIC(0, "Position", 0x25C281,
                    &cellular_gnss_position_label);
        GNSS_METRIC(1, "Precision", 0xF5A524,
                    &cellular_gnss_precision_label);
        GNSS_METRIC(2, "Navigation", 0x38BDF8,
                    &cellular_gnss_motion_label);
        GNSS_METRIC(3, "Time", 0xA78BFA,
                    &cellular_gnss_time_label);
#undef GNSS_METRIC
    }

    panel = ui_panel(cellular_gnss_page, wide_layout ? right_x : margin,
                     gnss_right_y, wide_layout ? right_w : panel_w,
                     gnss_right_h);
    lv_obj_set_style_bg_color(panel, lv_color_hex(0x0E1720), 0);
    lv_obj_add_flag(panel, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_scroll_dir(panel, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(panel, LV_SCROLLBAR_MODE_OFF);
    label = ui_label(panel, "Signal radar", &lv_font_montserrat_24,
                     0xF2F5F8);
    lv_obj_set_width(label, (wide_layout ? right_w : panel_w) - 32);
    lv_label_set_long_mode(label, LV_LABEL_LONG_DOT);
    lv_obj_align(label, LV_ALIGN_TOP_LEFT, 0, 0);
    cellular_gnss_signal_summary_label =
        ui_label(panel, "SEARCH", &lv_font_montserrat_28, 0xF5A524);
    lv_obj_set_width(cellular_gnss_signal_summary_label,
                     (wide_layout ? right_w : panel_w) - 32);
    lv_label_set_long_mode(cellular_gnss_signal_summary_label,
                           LV_LABEL_LONG_DOT);
    lv_obj_align(cellular_gnss_signal_summary_label, LV_ALIGN_TOP_LEFT, 0, 38);
    cellular_gnss_cno_stats_label =
        ui_label(panel, "Best 0  Avg 0  Seen 0/0", &lv_font_montserrat_16,
                 0x94A3B8);
    lv_obj_set_width(cellular_gnss_cno_stats_label,
                     (wide_layout ? right_w : panel_w) - 32);
    lv_label_set_long_mode(cellular_gnss_cno_stats_label, LV_LABEL_LONG_DOT);
    lv_obj_align(cellular_gnss_cno_stats_label, LV_ALIGN_TOP_LEFT, 0, 76);
    cellular_sat_label = ui_label(panel, "Best 0 dB-Hz  Avg 0  Active 0  RX 0",
                                  &lv_font_montserrat_14, 0x9AA4AF);
    lv_obj_set_width(cellular_sat_label, (wide_layout ? right_w : panel_w) - 32);
    lv_label_set_long_mode(cellular_sat_label, LV_LABEL_LONG_DOT);
    lv_obj_align(cellular_sat_label, LV_ALIGN_TOP_LEFT, 0, 104);
    chart_w = (wide_layout ? right_w : panel_w) - 32;
    cellular_sat_chart = cellular_cn0_chart_create(panel, chart_w);
    lv_obj_align(cellular_sat_chart, LV_ALIGN_TOP_LEFT, 0, 136);
    cellular_sky_plot_panel = cellular_sky_plot_create(panel, chart_w);

    cellular_http_page = cellular_page_create(body, !wide_layout);
    lv_obj_add_flag(cellular_http_page, LV_OBJ_FLAG_HIDDEN);
    cellular_subpage_title(cellular_http_page, "HTTP", 0x38BDF8);

    panel = ui_panel(cellular_http_page, margin, sub_y, left_w, sub_h);
    lv_obj_set_style_bg_color(panel, lv_color_hex(0x151B22), 0);
    lv_obj_add_flag(panel, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_scroll_dir(panel, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(panel, LV_SCROLLBAR_MODE_AUTO);
    cellular_http_get_label = ui_label(panel, "--", &lv_font_montserrat_16,
                                       0xDCE5EE);
    lv_obj_set_width(cellular_http_get_label, left_w - 32);
    lv_label_set_long_mode(cellular_http_get_label, LV_LABEL_LONG_WRAP);
    lv_obj_align(cellular_http_get_label, LV_ALIGN_TOP_LEFT, 0, 0);
    cellular_http_post_label = ui_label(panel, "--", &lv_font_montserrat_16,
                                        0xDCE5EE);
    lv_obj_set_width(cellular_http_post_label, left_w - 32);
    lv_label_set_long_mode(cellular_http_post_label, LV_LABEL_LONG_WRAP);
    lv_obj_align(cellular_http_post_label, LV_ALIGN_TOP_LEFT, 0, 110);
    btn_w = (left_w - 44) / 2;
    cellular_button(panel, 0, 232, btn_w, "HTTP GET", 0x38BDF8,
                    cellular_http_get_event_cb, NULL);
    cellular_button(panel, btn_w + 12, 232, btn_w, "HTTP POST", 0x60A5FA,
                    cellular_http_post_event_cb, NULL);

    panel = ui_panel(cellular_http_page, wide_layout ? right_x : margin,
                     wide_layout ? sub_y : sub_y + sub_h + gap,
                     wide_layout ? right_w : panel_w, sub_h);
    lv_obj_set_style_bg_color(panel, lv_color_hex(0x101820), 0);
    lv_obj_add_flag(panel, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_scroll_dir(panel, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(panel, LV_SCROLLBAR_MODE_AUTO);
    label = ui_label(panel, "HTTP and modem log", &lv_font_montserrat_20,
                     0xF2F5F8);
    lv_obj_set_width(label, (wide_layout ? right_w : panel_w) - 32);
    lv_label_set_long_mode(label, LV_LABEL_LONG_DOT);
    lv_obj_align(label, LV_ALIGN_TOP_LEFT, 0, 0);
    cellular_log_label = ui_label(panel, "No log yet",
                                  &lv_font_montserrat_14, 0x9AA4AF);
    lv_obj_set_width(cellular_log_label, (wide_layout ? right_w : panel_w) - 32);
    lv_label_set_long_mode(cellular_log_label, LV_LABEL_LONG_WRAP);
    lv_obj_align(cellular_log_label, LV_ALIGN_TOP_LEFT, 0, 42);

    cellular_mqtt_page_create(body);

    cellular_check_panel = lv_obj_create(lv_layer_top());
    ui_set_fullscreen(cellular_check_panel);
    lv_obj_set_style_bg_color(cellular_check_panel, lv_color_hex(0x000000), 0);
    lv_obj_set_style_bg_opa(cellular_check_panel, LV_OPA_60, 0);
    lv_obj_set_style_border_width(cellular_check_panel, 0, 0);
    lv_obj_set_style_pad_all(cellular_check_panel, 0, 0);
    lv_obj_add_flag(cellular_check_panel, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(cellular_check_panel, LV_OBJ_FLAG_SCROLLABLE);

    cellular_check_dialog = lv_obj_create(cellular_check_panel);
    lv_obj_set_size(cellular_check_dialog, landscape ? 360 : 320, 174);
    lv_obj_set_style_bg_color(cellular_check_dialog, lv_color_hex(0x101820), 0);
    lv_obj_set_style_bg_opa(cellular_check_dialog, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(cellular_check_dialog, 14, 0);
    lv_obj_set_style_border_width(cellular_check_dialog, 1, 0);
    lv_obj_set_style_border_color(cellular_check_dialog, lv_color_hex(0x25303A),
                                  0);
    lv_obj_set_style_pad_all(cellular_check_dialog, 0, 0);
    lv_obj_clear_flag(cellular_check_dialog, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_center(cellular_check_dialog);

    cellular_check_spinner = lv_spinner_create(cellular_check_dialog);
    lv_obj_set_size(cellular_check_spinner, 72, 72);
    lv_obj_align(cellular_check_spinner, LV_ALIGN_TOP_MID, 0, 22);
    cellular_check_label = ui_label(cellular_check_dialog, "Checking LTE",
                                    &lv_font_montserrat_18, 0xDCE5EE);
    lv_obj_set_width(cellular_check_label, landscape ? 260 : 240);
    lv_label_set_long_mode(cellular_check_label, LV_LABEL_LONG_DOT);
    lv_obj_set_style_text_align(cellular_check_label, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(cellular_check_label, LV_ALIGN_TOP_MID, 0, 112);
    lv_obj_add_flag(cellular_check_panel, LV_OBJ_FLAG_HIDDEN);

    cellular_status_refresh();
    cellular_log_refresh();
    cellular_timer = lv_timer_create(cellular_timer_cb, 500, NULL);
}

void ui_cellular_cleanup(void)
{
    (void)k230_nrf9151_stop_gnss_monitor_for("cellular");
    pthread_mutex_lock(&cellular_lock);
    cellular_page_active = 0;
    cellular_action_generation++;
    cellular_worker_active = 0;
    cellular_result_pending = 0;
    cellular_mqtt_page_open = 0;
    cellular_mqtt_connected = 0;
    cellular_current_page = CELLULAR_PAGE_HOME;
    if(cellular_cno_monitor_active) {
        cellular_cno_monitor_stop = 1;
    }
    cellular_manager_gnss_started = 0;
    cellular_cno_monitor_active = 0;
    snprintf(cellular_running_title, sizeof(cellular_running_title), "%s",
             "LTE");
    pthread_mutex_unlock(&cellular_lock);
    cellular_log_append("Cellular page cleanup: shared GNSS manager unchanged");
    (void)k230_nrf9151_mqtt_session_disconnect(NULL, 0);

    if(cellular_timer) {
        lv_timer_delete(cellular_timer);
        cellular_timer = NULL;
    }
    cellular_status_label = NULL;
    cellular_root_page = NULL;
    cellular_modem_page = NULL;
    cellular_gnss_page = NULL;
    cellular_http_page = NULL;
    cellular_link_label = NULL;
    cellular_sim_label = NULL;
    cellular_lte_label = NULL;
    cellular_gnss_label = NULL;
    cellular_imei_label = NULL;
    cellular_network_label = NULL;
    cellular_modem_detail_label = NULL;
    cellular_modem_chip_label = NULL;
    cellular_modem_signal_label = NULL;
    cellular_modem_sim_label = NULL;
    cellular_modem_imei_label = NULL;
    cellular_modem_firmware_label = NULL;
    cellular_modem_application_label = NULL;
    cellular_modem_operator_label = NULL;
    cellular_modem_ip_label = NULL;
    cellular_modem_apn_label = NULL;
    cellular_modem_pdp_label = NULL;
    cellular_modem_packet_label = NULL;
    cellular_modem_lte_label = NULL;
    cellular_modem_uart_label = NULL;
    cellular_menu_modem_value = NULL;
    cellular_menu_gnss_value = NULL;
    cellular_menu_http_value = NULL;
    cellular_menu_mqtt_value = NULL;
    cellular_http_get_label = NULL;
    cellular_http_post_label = NULL;
    cellular_gps_label = NULL;
    cellular_ttff_label = NULL;
    cellular_sat_chart = NULL;
    cellular_sat_label = NULL;
    cellular_gnss_position_label = NULL;
    cellular_gnss_precision_label = NULL;
    cellular_gnss_motion_label = NULL;
    cellular_gnss_time_label = NULL;
    cellular_gnss_signal_summary_label = NULL;
    cellular_gnss_cno_stats_label = NULL;
    cellular_sky_plot_panel = NULL;
    cellular_sky_plot_disc = NULL;
    cellular_sky_plot_empty_label = NULL;
    memset(cellular_sky_dots, 0, sizeof(cellular_sky_dots));
    cellular_log_label = NULL;
    cellular_cno_button = NULL;
    if(cellular_check_panel) {
        lv_obj_delete(cellular_check_panel);
    }
    cellular_check_panel = NULL;
    cellular_check_dialog = NULL;
    cellular_check_spinner = NULL;
    cellular_check_label = NULL;
    if(cellular_mqtt_panel) {
        lv_obj_delete(cellular_mqtt_panel);
    }
    cellular_mqtt_panel = NULL;
    cellular_mqtt_status_label = NULL;
    cellular_mqtt_broker_label = NULL;
    cellular_mqtt_topic_label = NULL;
    cellular_mqtt_payload_label = NULL;
    cellular_mqtt_log_label = NULL;
    if(cellular_result_panel) {
        lv_obj_delete(cellular_result_panel);
    }
    cellular_result_panel = NULL;
    cellular_check_was_active = 0;
    cellular_check_hide_us = 0;
    memset(cellular_cn0_bars, 0, sizeof(cellular_cn0_bars));
}
