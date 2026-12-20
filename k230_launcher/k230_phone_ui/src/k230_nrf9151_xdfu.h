#ifndef K230_NRF9151_XDFU_H
#define K230_NRF9151_XDFU_H

#include <stddef.h>
#include <stdint.h>
#include <sys/types.h>

#ifdef __cplusplus
extern "C" {
#endif

/* The package contains a signed MCUboot application image.  The K230 checks
 * the package identity and digest before opening the modem UART. MCUboot
 * remains responsible for cryptographically validating the image. */
#define K230_NRF9151_XDFU_SCHEMA 1U
#define K230_NRF9151_XDFU_DEFAULT_DEVICE "/dev/ttyS3"
#define K230_NRF9151_XDFU_DEFAULT_STATE "/tmp/k230_nrf9151_xdfu.state"
#define K230_NRF9151_XDFU_DEFAULT_BLOCK_SIZE 1024U
#define K230_NRF9151_XDFU_DEFAULT_RETRIES 3U
#define K230_NRF9151_XDFU_DEFAULT_COMMAND_TIMEOUT_MS 3000U
#define K230_NRF9151_XDFU_DEFAULT_TOTAL_TIMEOUT_MS (10U * 60U * 1000U)
#define K230_NRF9151_XDFU_DEFAULT_REBOOT_TIMEOUT_MS (90U * 1000U)

typedef enum {
    K230_NRF9151_XDFU_IDLE = 0,
    K230_NRF9151_XDFU_PREFLIGHT,
    K230_NRF9151_XDFU_LOCKED,
    K230_NRF9151_XDFU_INITIALIZING,
    K230_NRF9151_XDFU_WRITING,
    K230_NRF9151_XDFU_APPLYING,
    K230_NRF9151_XDFU_REBOOTING,
    K230_NRF9151_XDFU_HEALTHCHECK,
    K230_NRF9151_XDFU_CONFIRMED,
    K230_NRF9151_XDFU_REVERTED,
    K230_NRF9151_XDFU_FAILED,
    K230_NRF9151_XDFU_RECOVERY_REQUIRED,
    K230_NRF9151_XDFU_CANCELLED,
    K230_NRF9151_XDFU_DRY_RUN,
} k230_nrf9151_xdfu_state_t;

typedef enum {
    K230_NRF9151_XDFU_OK = 0,
    K230_NRF9151_XDFU_ERR_INVALID_ARGUMENT = 1,
    K230_NRF9151_XDFU_ERR_MANIFEST = 2,
    K230_NRF9151_XDFU_ERR_PACKAGE_NOT_FOUND = 3,
    K230_NRF9151_XDFU_ERR_PACKAGE_SIZE = 4,
    K230_NRF9151_XDFU_ERR_PACKAGE_HASH = 5,
    K230_NRF9151_XDFU_ERR_SIGNATURE_KEY = 6,
    K230_NRF9151_XDFU_ERR_SIGNATURE_MISSING = 25,
    K230_NRF9151_XDFU_ERR_SIGNATURE_INVALID = 26,
    K230_NRF9151_XDFU_ERR_PRODUCT_MISMATCH = 7,
    K230_NRF9151_XDFU_ERR_HARDWARE_MISMATCH = 8,
    K230_NRF9151_XDFU_ERR_IMAGE_TYPE = 9,
    K230_NRF9151_XDFU_ERR_VERSION = 10,
    K230_NRF9151_XDFU_ERR_UART_BUSY = 11,
    K230_NRF9151_XDFU_ERR_MANAGER_UNAVAILABLE = 12,
    K230_NRF9151_XDFU_ERR_UART_OPEN = 13,
    K230_NRF9151_XDFU_ERR_AT = 14,
    K230_NRF9151_XDFU_ERR_DATA_MODE_TIMEOUT = 15,
    K230_NRF9151_XDFU_ERR_BLOCK_TIMEOUT = 16,
    K230_NRF9151_XDFU_ERR_BLOCK_RETRY_EXHAUSTED = 17,
    K230_NRF9151_XDFU_ERR_TOTAL_TIMEOUT = 18,
    K230_NRF9151_XDFU_ERR_CANCELLED = 19,
    K230_NRF9151_XDFU_ERR_REBOOT_TIMEOUT = 20,
    K230_NRF9151_XDFU_ERR_MCUBOOT_REJECT = 21,
    K230_NRF9151_XDFU_ERR_HEALTHCHECK = 22,
    K230_NRF9151_XDFU_ERR_ROLLBACK = 23,
    K230_NRF9151_XDFU_ERR_STATE = 24,
    K230_NRF9151_XDFU_ERR_DEVELOPMENT_ONLY = 27,
} k230_nrf9151_xdfu_error_t;

typedef struct {
    unsigned int schema;
    char channel[24];
    char product_id[64];
    int hardware_id;
    char image_type[24];
    char version[32];
    uint64_t version_counter;
    uint64_t monotonic_version;
    uint64_t image_size;
    char sha256[65];
    char signature_algorithm[32];
    char signature_key_id[64];
    char signature_value[1024];
    int bootloader_min_version;
    int app_abi;
    char image_name[256];
    char build_commit[64];
    int development_only;
} k230_nrf9151_xdfu_manifest_t;

typedef struct {
    const char *manifest_path;
    const char *package_path;
    const char *device_path;
    const char *expected_product_id;
    int expected_hardware_id;
    uint64_t current_monotonic_version;
    const char *allowed_signature_key_id;
    /* sim-hmac-sha256 uses this value as its explicit fixture secret.
     * Production ed25519 verification reads a PEM public key from this path.
     * Never pass an ed25519 public-key path as an HMAC secret. */
    const char *signature_key_material;
    const char *state_path;
    const char *manager_owner;
    size_t block_size;
    unsigned int max_retries;
    unsigned int command_timeout_ms;
    unsigned int total_timeout_ms;
    unsigned int reboot_timeout_ms;
    unsigned int reboot_wait_ms;
    int wait_lock_ms;
    int dry_run;
    int allow_development_only;
} k230_nrf9151_xdfu_config_t;

typedef struct {
    void *user;
    /* open receives flow_control=0. A callback that enables RTS/CTS violates
     * the K230 UART contract and is rejected by the updater. */
    void *(*open)(void *user, const char *device_path, int baud,
                  int flow_control);
    void (*close)(void *user, void *handle);
    ssize_t (*write)(void *user, void *handle, const void *data, size_t len);
    ssize_t (*read)(void *user, void *handle, void *data, size_t len,
                    unsigned int timeout_ms);
    int (*sleep_ms)(void *user, unsigned int timeout_ms);
} k230_nrf9151_xdfu_transport_t;

typedef int (*k230_nrf9151_xdfu_cancel_cb_t)(void *user);
typedef void (*k230_nrf9151_xdfu_progress_cb_t)(void *user, size_t sent,
                                                 size_t total);
typedef struct {
    k230_nrf9151_xdfu_state_t state;
    k230_nrf9151_xdfu_error_t error;
    size_t bytes_sent;
    size_t bytes_total;
    char stage[32];
    char detail[192];
    char target_version[32];
    uint64_t target_counter;
    char target_product[64];
    int target_hardware_id;
    char digest[65];
} k230_nrf9151_xdfu_status_t;

typedef void (*k230_nrf9151_xdfu_status_cb_t)(
    void *user, const k230_nrf9151_xdfu_status_t *status);

typedef struct {
    k230_nrf9151_xdfu_cancel_cb_t cancel;
    k230_nrf9151_xdfu_progress_cb_t progress;
    k230_nrf9151_xdfu_status_cb_t status;
    void *user;
} k230_nrf9151_xdfu_callbacks_t;

typedef struct k230_nrf9151_xdfu_context k230_nrf9151_xdfu_context_t;

void k230_nrf9151_xdfu_config_init(k230_nrf9151_xdfu_config_t *config);
const char *k230_nrf9151_xdfu_error_string(k230_nrf9151_xdfu_error_t error);
const char *k230_nrf9151_xdfu_state_string(k230_nrf9151_xdfu_state_t state);

/* Loads, parses and verifies the manifest, image length and SHA-256. */
int k230_nrf9151_xdfu_verify_package(
    const k230_nrf9151_xdfu_config_t *config,
    k230_nrf9151_xdfu_manifest_t *manifest,
    k230_nrf9151_xdfu_status_t *status);

/* P2 worker contract. prepare performs all write-before checks. */
k230_nrf9151_xdfu_context_t *nrf9151_update_prepare(
    const k230_nrf9151_xdfu_config_t *config);
int nrf9151_update_run(k230_nrf9151_xdfu_context_t *context,
                       const k230_nrf9151_xdfu_transport_t *transport,
                       const k230_nrf9151_xdfu_callbacks_t *callbacks);
int nrf9151_update_verify_postboot(k230_nrf9151_xdfu_context_t *context);
void nrf9151_update_abort(k230_nrf9151_xdfu_context_t *context);
const k230_nrf9151_xdfu_status_t *nrf9151_update_status(
    const k230_nrf9151_xdfu_context_t *context);
void nrf9151_update_destroy(k230_nrf9151_xdfu_context_t *context);

#ifdef __cplusplus
}
#endif

#endif
