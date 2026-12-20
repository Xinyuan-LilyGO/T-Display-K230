#include "k230_nrf9151_xdfu.h"

#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace {

static void usage(const char *program)
{
    std::fprintf(stderr,
                 "Usage: %s --manifest FILE [--package FILE] --product ID "
                 "--hardware ID --key KEY [options]\n"
                 "  --current-version N  installed anti-rollback counter\n"
                 "  --key-material PATH  PEM public key, or simulation secret\n"
                 "  --device PATH        UART path, default /dev/ttyS3\n"
                 "  --block-size N       raw data block size, default 1024\n"
                 "  --dry-run            validate without opening UART\n",
                 program);
}

static void progress(void *, size_t sent, size_t total)
{
    std::fprintf(stderr, "\rXDFU %zu/%zu bytes", sent, total);
    if(sent == total) {
        std::fputc('\n', stderr);
    }
}

static bool parse_u64(const char *text, uint64_t *value)
{
    char *end = nullptr;
    unsigned long long parsed;
    if(!text || !text[0]) {
        return false;
    }
    errno = 0;
    parsed = std::strtoull(text, &end, 10);
    if(errno != 0 || end == text || *end != '\0') {
        return false;
    }
    *value = static_cast<uint64_t>(parsed);
    return true;
}

} // namespace

int main(int argc, char **argv)
{
    k230_nrf9151_xdfu_config_t config;
    k230_nrf9151_xdfu_context_t *context;
    const k230_nrf9151_xdfu_status_t *status;
    k230_nrf9151_xdfu_callbacks_t callbacks{};
    k230_nrf9151_xdfu_config_init(&config);
    for(int i = 1; i < argc; i++) {
        if(std::strcmp(argv[i], "--manifest") == 0 && i + 1 < argc) {
            config.manifest_path = argv[++i];
        } else if(std::strcmp(argv[i], "--package") == 0 && i + 1 < argc) {
            config.package_path = argv[++i];
        } else if(std::strcmp(argv[i], "--product") == 0 && i + 1 < argc) {
            config.expected_product_id = argv[++i];
        } else if(std::strcmp(argv[i], "--hardware") == 0 && i + 1 < argc) {
            uint64_t value;
            if(!parse_u64(argv[++i], &value) || value > 0x7fffffffU) {
                usage(argv[0]);
                return 2;
            }
            config.expected_hardware_id = static_cast<int>(value);
        } else if(std::strcmp(argv[i], "--key") == 0 && i + 1 < argc) {
            config.allowed_signature_key_id = argv[++i];
        } else if(std::strcmp(argv[i], "--key-material") == 0 && i + 1 < argc) {
            config.signature_key_material = argv[++i];
        } else if(std::strcmp(argv[i], "--current-version") == 0 && i + 1 < argc) {
            if(!parse_u64(argv[++i], &config.current_monotonic_version)) {
                usage(argv[0]);
                return 2;
            }
        } else if(std::strcmp(argv[i], "--device") == 0 && i + 1 < argc) {
            config.device_path = argv[++i];
        } else if(std::strcmp(argv[i], "--block-size") == 0 && i + 1 < argc) {
            uint64_t value;
            if(!parse_u64(argv[++i], &value) || value == 0 || value > 65536U) {
                usage(argv[0]);
                return 2;
            }
            config.block_size = static_cast<size_t>(value);
        } else if(std::strcmp(argv[i], "--dry-run") == 0) {
            config.dry_run = 1;
        } else {
            usage(argv[0]);
            return 2;
        }
    }
    if(!config.manifest_path || !config.expected_product_id ||
       !config.expected_hardware_id || !config.allowed_signature_key_id ||
       !config.signature_key_material) {
        usage(argv[0]);
        return 2;
    }
    context = nrf9151_update_prepare(&config);
    if(!context) {
        return 1;
    }
    status = nrf9151_update_status(context);
    if(status->error != K230_NRF9151_XDFU_OK) {
        std::fprintf(stderr, "XDFU preflight failed: %s (%s)\n",
                     k230_nrf9151_xdfu_error_string(status->error),
                     status->detail);
        nrf9151_update_destroy(context);
        return 1;
    }
    callbacks.progress = progress;
    if(nrf9151_update_run(context, nullptr, &callbacks) != 0) {
        status = nrf9151_update_status(context);
        std::fprintf(stderr, "XDFU failed: state=%s error=%s detail=%s\n",
                     k230_nrf9151_xdfu_state_string(status->state),
                     k230_nrf9151_xdfu_error_string(status->error),
                     status->detail);
        nrf9151_update_destroy(context);
        return 1;
    }
    status = nrf9151_update_status(context);
    std::fprintf(stdout, "XDFU %s target=%s version=%s bytes=%zu\n",
                 k230_nrf9151_xdfu_state_string(status->state),
                 status->target_product, status->target_version,
                 status->bytes_sent);
    nrf9151_update_destroy(context);
    return 0;
}
