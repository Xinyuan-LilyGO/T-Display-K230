#include "k230_nrf9151_xdfu.h"

#include "ui_nrf9151_manager.h"
#include "ui_prefs.h"

#include <openssl/evp.h>
#include <openssl/hmac.h>
#include <openssl/pem.h>

#include <algorithm>
#include <cerrno>
#include <chrono>
#include <cctype>
#include <climits>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <fcntl.h>
#include <fstream>
#include <limits>
#include <poll.h>
#include <sstream>
#include <string>
#include <sys/stat.h>
#include <sys/ioctl.h>
#include <termios.h>
#include <thread>
#include <unistd.h>
#include <vector>

#ifndef CRTSCTS
#define CRTSCTS 0
#endif

/* The weak declarations keep the host simulation independent from the full
 * UI manager. The production target links the strong manager implementation.
 * A production run fails closed when the manager contract is unavailable. */
extern "C" {
int k230_nrf9151_acquire_uart(const char *, int) __attribute__((weak));
void k230_nrf9151_release_uart(int) __attribute__((weak));
int k230_nrf9151_stop_gnss_monitor_wait(int) __attribute__((weak));
void k230_nrf9151_status_monitor_stop(void) __attribute__((weak));
int k230_nrf9151_status_monitor_active(void) __attribute__((weak));
int k230_nrf9151_status_monitor_start(void) __attribute__((weak));
void k230_nrf9151_xdfu_exclusive_set(int) __attribute__((weak));
int ui_prefs_set(const char *, const char *) __attribute__((weak));
}

namespace {

using Clock = std::chrono::steady_clock;

static uint64_t now_ms()
{
    return static_cast<uint64_t>(std::chrono::duration_cast<
        std::chrono::milliseconds>(Clock::now().time_since_epoch()).count());
}

static void copy_text(char *dst, size_t dst_len, const std::string &text)
{
    if(dst && dst_len > 0U) {
        std::snprintf(dst, dst_len, "%s", text.c_str());
    }
}

static bool read_file(const char *path, std::string *out, size_t max_size)
{
    std::ifstream file(path ? path : "", std::ios::binary);
    if(!file) {
        return false;
    }
    file.seekg(0, std::ios::end);
    const std::streamoff length = file.tellg();
    if(length < 0 || static_cast<uint64_t>(length) > max_size) {
        return false;
    }
    file.seekg(0, std::ios::beg);
    out->assign(static_cast<size_t>(length), '\0');
    if(!out->empty()) {
        file.read(&(*out)[0], static_cast<std::streamsize>(out->size()));
    }
    return file.good() || file.eof();
}

static bool json_key_start(const std::string &json, const char *key,
                           size_t *value_pos)
{
    const std::string needle = std::string("\"") + key + "\"";
    size_t pos = 0;
    while((pos = json.find(needle, pos)) != std::string::npos) {
        size_t colon = pos + needle.size();
        while(colon < json.size() &&
              std::isspace(static_cast<unsigned char>(json[colon]))) {
            colon++;
        }
        if(colon < json.size() && json[colon] == ':') {
            colon++;
            while(colon < json.size() &&
                  std::isspace(static_cast<unsigned char>(json[colon]))) {
                colon++;
            }
            *value_pos = colon;
            return true;
        }
        pos += needle.size();
    }
    return false;
}

static bool json_string(const std::string &json, const char *key,
                        std::string *value)
{
    size_t pos;
    if(!json_key_start(json, key, &pos) || pos >= json.size() ||
       json[pos] != '"') {
        return false;
    }
    pos++;
    value->clear();
    while(pos < json.size()) {
        const char ch = json[pos++];
        if(ch == '"') {
            return true;
        }
        if(ch != '\\') {
            value->push_back(ch);
            continue;
        }
        if(pos >= json.size()) {
            return false;
        }
        const char escaped = json[pos++];
        switch(escaped) {
        case '"': value->push_back('"'); break;
        case '\\': value->push_back('\\'); break;
        case '/': value->push_back('/'); break;
        case 'b': value->push_back('\b'); break;
        case 'f': value->push_back('\f'); break;
        case 'n': value->push_back('\n'); break;
        case 'r': value->push_back('\r'); break;
        case 't': value->push_back('\t'); break;
        default: return false;
        }
    }
    return false;
}

static bool json_u64(const std::string &json, const char *key,
                     uint64_t *value)
{
    size_t pos;
    char *end = nullptr;
    unsigned long long parsed;
    if(!json_key_start(json, key, &pos) || pos >= json.size()) {
        return false;
    }
    errno = 0;
    parsed = std::strtoull(json.c_str() + pos, &end, 10);
    if(errno != 0 || end == json.c_str() + pos) {
        return false;
    }
    *value = static_cast<uint64_t>(parsed);
    return true;
}

static bool json_bool(const std::string &json, const char *key, bool *value)
{
    size_t pos;
    if(!json_key_start(json, key, &pos)) {
        return false;
    }
    if(json.compare(pos, 4, "true") == 0) {
        *value = true;
        return true;
    }
    if(json.compare(pos, 5, "false") == 0) {
        *value = false;
        return true;
    }
    return false;
}

static std::string json_escape(const std::string &value)
{
    std::string escaped;
    for(unsigned char ch : value) {
        switch(ch) {
        case '"': escaped += "\\\""; break;
        case '\\': escaped += "\\\\"; break;
        case '\b': escaped += "\\b"; break;
        case '\f': escaped += "\\f"; break;
        case '\n': escaped += "\\n"; break;
        case '\r': escaped += "\\r"; break;
        case '\t': escaped += "\\t"; break;
        default:
            if(ch < 0x20U) {
                char text[7];
                std::snprintf(text, sizeof(text), "\\u%04x", ch);
                escaped += text;
            } else {
                escaped.push_back(static_cast<char>(ch));
            }
            break;
        }
    }
    return escaped;
}

static std::string canonical_signature_input(
    const k230_nrf9151_xdfu_manifest_t &manifest)
{
    /* This is the recursively sorted schema defined by the worker contract.
     * signature.value is intentionally omitted. */
    std::ostringstream json;
    json << "{\"app_abi\":" << manifest.app_abi
         << ",\"bootloader\":{\"min_version\":"
         << manifest.bootloader_min_version << "},\"build\":{\"commit\":\""
         << json_escape(manifest.build_commit)
         << "\"},\"hardware_id\":" << manifest.hardware_id
         << ",\"image\":{\"file\":\"" << json_escape(manifest.image_name)
         << "\",\"sha256\":\"" << manifest.sha256
         << "\",\"size\":" << manifest.image_size
         << "},\"image_type\":\"" << json_escape(manifest.image_type)
         << "\",\"product_id\":\"" << json_escape(manifest.product_id)
         << "\",\"schema\":" << manifest.schema
         << ",\"signature\":{\"algorithm\":\""
         << json_escape(manifest.signature_algorithm)
         << "\",\"key_id\":\"" << json_escape(manifest.signature_key_id)
         << "\"},\"version\":{\"counter\":" << manifest.version_counter
         << ",\"semver\":\"" << json_escape(manifest.version)
         << "\"}}";
    return json.str();
}

static bool base64_decode(const std::string &encoded,
                          std::vector<unsigned char> *decoded)
{
    if(encoded.empty() || encoded.size() > 4096U) {
        return false;
    }
    if((encoded.size() % 4U) != 0U) {
        return false;
    }
    for(size_t i = 0; i < encoded.size(); i++) {
        const unsigned char ch = static_cast<unsigned char>(encoded[i]);
        if(!(std::isalnum(ch) || ch == '+' || ch == '/' || ch == '=')) {
            return false;
        }
        if(ch == '=' && i + 2U < encoded.size() && encoded[i + 1U] != '=' &&
           i + 1U != encoded.size() - 1U) {
            return false;
        }
    }
    decoded->assign((encoded.size() * 3U) / 4U + 4U, 0U);
    const int length = EVP_DecodeBlock(decoded->data(),
                                       reinterpret_cast<const unsigned char *>(
                                           encoded.data()),
                                       static_cast<int>(encoded.size()));
    if(length < 0) {
        decoded->clear();
        return false;
    }
    size_t padding = 0;
    if(encoded.size() >= 1U && encoded.back() == '=') padding++;
    if(encoded.size() >= 2U && encoded[encoded.size() - 2U] == '=') padding++;
    decoded->resize(static_cast<size_t>(length) - padding);
    return true;
}

static bool verify_signature(const k230_nrf9151_xdfu_config_t *config,
                             const k230_nrf9151_xdfu_manifest_t &manifest)
{
    if(!config->signature_key_material || !config->signature_key_material[0]) {
        return false;
    }
    std::vector<unsigned char> signature;
    const std::string canonical = canonical_signature_input(manifest);
    if(!base64_decode(manifest.signature_value, &signature)) {
        return false;
    }
    if(std::strcmp(manifest.signature_algorithm, "sim-hmac-sha256") == 0) {
        unsigned char digest[EVP_MAX_MD_SIZE];
        unsigned int digest_len = 0;
        if(!HMAC(EVP_sha256(), config->signature_key_material,
                 static_cast<int>(std::strlen(config->signature_key_material)),
                 reinterpret_cast<const unsigned char *>(canonical.data()),
                 canonical.size(), digest, &digest_len) || digest_len != 32U) {
            return false;
        }
        return signature.size() == digest_len &&
               CRYPTO_memcmp(signature.data(), digest, digest_len) == 0;
    }
    if(std::strcmp(manifest.signature_algorithm, "ed25519") == 0) {
        FILE *key_file = std::fopen(config->signature_key_material, "r");
        EVP_PKEY *key = key_file ? PEM_read_PUBKEY(key_file, nullptr, nullptr,
                                                   nullptr) : nullptr;
        EVP_MD_CTX *ctx = key ? EVP_MD_CTX_new() : nullptr;
        const bool valid = ctx && EVP_DigestVerifyInit(ctx, nullptr, nullptr,
                                                        nullptr, key) == 1 &&
                           EVP_DigestVerify(ctx, signature.data(), signature.size(),
                                            reinterpret_cast<const unsigned char *>(
                                                canonical.data()), canonical.size()) == 1;
        EVP_MD_CTX_free(ctx);
        EVP_PKEY_free(key);
        if(key_file) std::fclose(key_file);
        return valid;
    }
    return false;
}

static bool json_string_any(const std::string &json, const char *key,
                            std::string *value)
{
    return json_string(json, key, value);
}

static bool valid_hex_sha256(const std::string &value)
{
    if(value.size() != 64U) {
        return false;
    }
    for(char ch : value) {
        if(!std::isxdigit(static_cast<unsigned char>(ch))) {
            return false;
        }
    }
    return true;
}

static std::string lower(std::string value)
{
    for(char &ch : value) {
        ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    }
    return value;
}

static bool valid_semver(const std::string &value)
{
    size_t pos = 0;
    int components = 0;
    while(pos < value.size() && components < 3) {
        const size_t start = pos;
        while(pos < value.size() && std::isdigit(
                  static_cast<unsigned char>(value[pos]))) {
            pos++;
        }
        if(start == pos || (pos - start > 1U && value[start] == '0')) {
            return false;
        }
        components++;
        if(pos == value.size()) return components == 3;
        if(value[pos] != '.') break;
        pos++;
    }
    if(components != 3 || pos >= value.size() ||
       (value[pos] != '-' && value[pos] != '+')) return false;
    for(; pos < value.size(); pos++) {
        const unsigned char ch = static_cast<unsigned char>(value[pos]);
        if(!(std::isalnum(ch) || value[pos] == '.' || value[pos] == '-')) {
            return false;
        }
    }
    return value.back() != '.' && value.back() != '-';
}

static bool calculate_sha256(const std::string &path, std::string *digest,
                             uint64_t *file_size)
{
    std::ifstream file(path, std::ios::binary);
    EVP_MD_CTX *ctx = nullptr;
    unsigned char hash[EVP_MAX_MD_SIZE];
    unsigned int hash_len = 0;
    char buffer[16384];
    uint64_t total = 0;
    bool ok = false;

    if(!file) {
        return false;
    }
    ctx = EVP_MD_CTX_new();
    if(!ctx || EVP_DigestInit_ex(ctx, EVP_sha256(), nullptr) != 1) {
        EVP_MD_CTX_free(ctx);
        return false;
    }
    while(file) {
        file.read(buffer, sizeof(buffer));
        const std::streamsize count = file.gcount();
        if(count <= 0) {
            break;
        }
        if(total > std::numeric_limits<uint64_t>::max() -
                       static_cast<uint64_t>(count) ||
           EVP_DigestUpdate(ctx, buffer, static_cast<size_t>(count)) != 1) {
            EVP_MD_CTX_free(ctx);
            return false;
        }
        total += static_cast<uint64_t>(count);
    }
    if(file.bad() || EVP_DigestFinal_ex(ctx, hash, &hash_len) != 1 ||
       hash_len != 32U) {
        EVP_MD_CTX_free(ctx);
        return false;
    }
    EVP_MD_CTX_free(ctx);
    char text[65];
    for(unsigned int i = 0; i < hash_len; i++) {
        std::snprintf(text + i * 2U, 3U, "%02x", hash[i]);
    }
    text[64] = '\0';
    *digest = text;
    *file_size = total;
    ok = true;
    return ok;
}

static bool path_join_manifest(const char *manifest_path,
                               const std::string &image_name,
                               std::string *path)
{
    if(image_name.empty()) {
        return false;
    }
    if(image_name[0] == '/') {
        *path = image_name;
        return true;
    }
    const std::string manifest(manifest_path ? manifest_path : "");
    const size_t slash = manifest.find_last_of('/');
    *path = slash == std::string::npos ? image_name :
            manifest.substr(0, slash + 1U) + image_name;
    return true;
}

struct PosixHandle {
    int fd = -1;
};

static void *posix_open(void *, const char *path, int, int flow_control)
{
    struct termios settings;
    auto *handle = new PosixHandle;
    if(flow_control != 0) {
        delete handle;
        errno = EINVAL;
        return nullptr;
    }
    handle->fd = open(path, O_RDWR | O_NOCTTY | O_CLOEXEC);
    if(handle->fd < 0 || tcgetattr(handle->fd, &settings) != 0) {
        if(handle->fd >= 0) {
            close(handle->fd);
        }
        delete handle;
        return nullptr;
    }
    cfmakeraw(&settings);
    cfsetispeed(&settings, B115200);
    cfsetospeed(&settings, B115200);
    settings.c_cflag |= CLOCAL | CREAD;
    settings.c_cflag &= static_cast<tcflag_t>(~(CRTSCTS | PARENB | CSTOPB | CSIZE));
    settings.c_cflag |= CS8;
    settings.c_cc[VMIN] = 0;
    settings.c_cc[VTIME] = 0;
    if(tcsetattr(handle->fd, TCSANOW, &settings) != 0) {
        close(handle->fd);
        delete handle;
        return nullptr;
    }
    /* Match the modem bring-up used by the proven direct-AT path. DTR and a
     * short settling interval keep late GNSS URCs from racing XDFUINIT. */
    int modem_bits = TIOCM_DTR;
    (void)ioctl(handle->fd, TIOCMBIS, &modem_bits);
    (void)tcflush(handle->fd, TCIOFLUSH);
    std::this_thread::sleep_for(std::chrono::milliseconds(800));
    (void)tcflush(handle->fd, TCIOFLUSH);
    return handle;
}

static void posix_close(void *, void *opaque)
{
    auto *handle = static_cast<PosixHandle *>(opaque);
    if(handle) {
        if(handle->fd >= 0) {
            close(handle->fd);
        }
        delete handle;
    }
}

static ssize_t posix_write(void *, void *opaque, const void *data, size_t len)
{
    const auto *handle = static_cast<const PosixHandle *>(opaque);
    return handle && handle->fd >= 0 ? write(handle->fd, data, len) : -1;
}

static ssize_t posix_read(void *, void *opaque, void *data, size_t len,
                          unsigned int timeout_ms)
{
    const auto *handle = static_cast<const PosixHandle *>(opaque);
    struct pollfd poll_fd;
    int ready;
    if(!handle || handle->fd < 0) {
        errno = EBADF;
        return -1;
    }
    poll_fd.fd = handle->fd;
    poll_fd.events = POLLIN;
    do {
        ready = poll(&poll_fd, 1, static_cast<int>(timeout_ms));
    } while(ready < 0 && errno == EINTR);
    if(ready == 0) {
        return 0;
    }
    if(ready < 0) {
        return -1;
    }
    return read(handle->fd, data, len);
}

static int posix_sleep(void *, unsigned int timeout_ms)
{
    std::this_thread::sleep_for(std::chrono::milliseconds(timeout_ms));
    return 0;
}

static const k230_nrf9151_xdfu_transport_t k_posix_transport = {
    nullptr, posix_open, posix_close, posix_write, posix_read, posix_sleep
};

struct Context {
    k230_nrf9151_xdfu_config_t config{};
    std::string manifest_path;
    std::string package_path;
    std::string device_path;
    std::string state_path;
    std::string manager_owner;
    std::string expected_product;
    std::string allowed_key;
    std::string key_material;
    k230_nrf9151_xdfu_manifest_t manifest{};
    k230_nrf9151_xdfu_status_t status{};
    k230_nrf9151_xdfu_transport_t transport{};
    k230_nrf9151_xdfu_callbacks_t callbacks{};
    void *transport_handle = nullptr;
    int lock_fd = -1;
    bool manager_stopped = false;
    bool abort = false;
    bool applied = false;
    uint64_t deadline_ms = 0;
};

static void status_persist(const Context &context)
{
    const char *path = context.state_path.c_str();
    const std::string temp = context.state_path + ".tmp";
    FILE *file = std::fopen(temp.c_str(), "w");
    if(!file) {
        return;
    }
    std::fprintf(file,
                 "{\"state\":\"%s\",\"error\":\"%s\",\"stage\":\"%s\","
                 "\"detail\":\"%s\","
                 "\"bytes_sent\":%zu,\"total_bytes\":%zu,"
                 "\"target_version\":\"%s\",\"version_counter\":%llu,"
                 "\"product_id\":\"%s\",\"hardware_id\":%d,"
                 "\"updated_at\":%llu}\n",
                 k230_nrf9151_xdfu_state_string(context.status.state),
                 k230_nrf9151_xdfu_error_string(context.status.error),
                 json_escape(context.status.stage).c_str(),
                 json_escape(context.status.detail).c_str(),
                 context.status.bytes_sent, context.status.bytes_total,
                 json_escape(context.status.target_version).c_str(),
                 static_cast<unsigned long long>(context.status.target_counter),
                 json_escape(context.status.target_product).c_str(),
                 context.status.target_hardware_id,
                 static_cast<unsigned long long>(std::time(nullptr)));
    if(std::fclose(file) == 0) {
        (void)rename(temp.c_str(), path);
    } else {
        (void)unlink(temp.c_str());
    }
    if(ui_prefs_set) {
        (void)ui_prefs_set("nrf9151.xdfu.last_state",
                           k230_nrf9151_xdfu_state_string(context.status.state));
        (void)ui_prefs_set("nrf9151.xdfu.last_error", context.status.detail);
        (void)ui_prefs_set("nrf9151.xdfu.target_version",
                           context.status.target_version);
    }
}

static void set_status(Context &context, k230_nrf9151_xdfu_state_t state,
                       k230_nrf9151_xdfu_error_t error,
                       const char *stage, const std::string &detail)
{
    context.status.state = state;
    context.status.error = error;
    copy_text(context.status.stage, sizeof(context.status.stage), stage ?
              stage : "");
    copy_text(context.status.detail, sizeof(context.status.detail), detail);
    status_persist(context);
    if(context.callbacks.status) {
        context.callbacks.status(context.callbacks.user, &context.status);
    }
}

static bool cancelled(Context &context)
{
    return context.abort ||
           (context.callbacks.cancel &&
            context.callbacks.cancel(context.callbacks.user) != 0);
}

static bool timed_out(const Context &context)
{
    return now_ms() >= context.deadline_ms;
}

static void close_transport(Context &context)
{
    if(context.transport_handle) {
        context.transport.close(context.transport.user,
                                context.transport_handle);
        context.transport_handle = nullptr;
    }
}

static bool write_all(Context &context, const void *data, size_t length)
{
    const auto *bytes = static_cast<const unsigned char *>(data);
    size_t written = 0;
    while(written < length) {
        if(cancelled(context)) {
            return false;
        }
        if(timed_out(context)) {
            return false;
        }
        const ssize_t result = context.transport.write(
            context.transport.user, context.transport_handle, bytes + written,
            length - written);
        if(result <= 0) {
            if(result < 0 && errno == EINTR) {
                continue;
            }
            return false;
        }
        written += static_cast<size_t>(result);
    }
    return true;
}

/* Reads text responses while retaining URCs. Binary image bytes are only sent
 * after the prompt is observed, so this buffer is never used for image data. */
static int read_response(Context &context, std::string *response,
                         bool prompt, unsigned int timeout_ms)
{
    const uint64_t deadline = now_ms() + timeout_ms;
    char buffer[256];
    response->clear();
    while(now_ms() < deadline && !timed_out(context)) {
        if(cancelled(context)) {
            return -3;
        }
        const uint64_t remaining = deadline - now_ms();
        const ssize_t count = context.transport.read(
            context.transport.user, context.transport_handle, buffer,
            sizeof(buffer), static_cast<unsigned int>(std::min<uint64_t>(
                remaining, 100U)));
        if(count < 0) {
            if(errno == EINTR || errno == EAGAIN) {
                continue;
            }
            return -1;
        }
        if(count == 0) {
            continue;
        }
        response->append(buffer, static_cast<size_t>(count));
        if(response->size() > 8192U) {
            response->erase(0, response->size() - 8192U);
        }
        if(response->find("ERROR") != std::string::npos ||
           response->find("+CME ERROR") != std::string::npos) {
            return -1;
        }
        if(prompt && (response->find("CONNECT") != std::string::npos ||
                      response->find("DOWNLOAD") != std::string::npos ||
                      response->find("#XDFU: 0,0,0") != std::string::npos ||
                      response->find("> ") != std::string::npos ||
                      /* K230 Serial Modem acknowledges XDFUWRITE with OK
                       * before switching to binary data mode. */
                      response->find("OK") != std::string::npos)) {
            return 1;
        }
        if(!prompt && response->find("OK") != std::string::npos) {
            return 0;
        }
        if(response->find("#XDFU:") != std::string::npos) {
            const size_t marker = response->find("#XDFU:");
            int target = -1;
            int event = -1;
            int code = -1;
            if(std::sscanf(response->c_str() + marker, "#XDFU: %d,%d,%d",
                           &target, &event, &code) == 3 && code != 0) {
                return -1;
            }
            if(!prompt && code == 0) {
                return 0;
            }
        }
    }
    return -2;
}

static int send_command(Context &context, const std::string &command,
                        std::string *response, bool prompt = false)
{
    /* The modem's stable direct-AT endpoint terminates commands with CR.  Keep
     * this identical for INIT, WRITE, APPLY, and health probes so the UI path
     * uses the same framing as the proven if03 transport. */
    const std::string wire = command + "\r";
    auto trace_bytes = [](const char *direction, const std::string &bytes,
                          int result) {
        FILE *file = std::fopen("/tmp/k230_nrf9151_xdfu_raw.log", "a");
        if(!file) {
            return;
        }
        std::fprintf(file, "%llu %s rc=%d len=%zu hex=",
                     static_cast<unsigned long long>(now_ms()), direction,
                     result, bytes.size());
        for(unsigned char byte : bytes) {
            std::fprintf(file, "%02x", static_cast<unsigned int>(byte));
        }
        std::fputc('\n', file);
        std::fclose(file);
    };
    trace_bytes("TX", wire, 0);
    if(!write_all(context, wire.data(), wire.size())) {
        const int result = cancelled(context) ? -3 : -2;
        trace_bytes("TX_FAIL", wire, result);
        return result;
    }
    const int result = read_response(context, response, prompt,
                                     context.config.command_timeout_ms);
    trace_bytes("RX", response ? *response : std::string(), result);
    return result;
}

static bool parse_xdfu_error(const std::string &response)
{
    const size_t marker = response.find("#XDFU:");
    int target = -1;
    int event = -1;
    int code = -1;
    return marker != std::string::npos &&
           std::sscanf(response.c_str() + marker, "#XDFU: %d,%d,%d",
                       &target, &event, &code) == 3 && code != 0;
}

static int verify_manifest(const k230_nrf9151_xdfu_config_t *config,
                           k230_nrf9151_xdfu_manifest_t *manifest,
                           k230_nrf9151_xdfu_status_t *status,
                           std::string *package_path)
{
    std::string json;
    std::string value;
    uint64_t number;
    std::string actual_digest;
    uint64_t actual_size = 0;
    const std::string manifest_path(config->manifest_path ?
                                    config->manifest_path : "");
    if(manifest_path.empty() || !read_file(manifest_path.c_str(), &json, 65536U)) {
        status->error = K230_NRF9151_XDFU_ERR_MANIFEST;
        copy_text(status->detail, sizeof(status->detail), "manifest cannot be read");
        return -1;
    }
    std::memset(manifest, 0, sizeof(*manifest));
    if(!json_u64(json, "schema", &number) || number != K230_NRF9151_XDFU_SCHEMA) {
        status->error = K230_NRF9151_XDFU_ERR_MANIFEST;
        copy_text(status->detail, sizeof(status->detail), "unsupported manifest schema");
        return -1;
    }
    manifest->schema = static_cast<unsigned int>(number);
#define GET_REQUIRED_STRING(KEY, DEST) \
    do { \
        if(!json_string(json, KEY, &value) || value.empty() || \
           value.size() >= sizeof(manifest->DEST)) { \
            status->error = K230_NRF9151_XDFU_ERR_MANIFEST; \
            copy_text(status->detail, sizeof(status->detail), \
                      "missing or invalid " KEY); \
            return -1; \
        } \
        copy_text(manifest->DEST, sizeof(manifest->DEST), value); \
    } while(0)
    GET_REQUIRED_STRING("channel", channel);
    GET_REQUIRED_STRING("product_id", product_id);
    GET_REQUIRED_STRING("image_type", image_type);
    if(!json_string_any(json, "semver", &value) || value.empty() ||
       value.size() >= sizeof(manifest->version)) {
        status->error = K230_NRF9151_XDFU_ERR_MANIFEST;
        copy_text(status->detail, sizeof(status->detail), "missing version.semver");
        return -1;
    }
    copy_text(manifest->version, sizeof(manifest->version), value);
    if(!json_string_any(json, "sha256", &value) || value.empty() ||
       value.size() >= sizeof(manifest->sha256)) {
        status->error = K230_NRF9151_XDFU_ERR_MANIFEST;
        copy_text(status->detail, sizeof(status->detail), "missing image.sha256");
        return -1;
    }
    copy_text(manifest->sha256, sizeof(manifest->sha256), value);
    if(json_string_any(json, "algorithm", &value)) {
        copy_text(manifest->signature_algorithm,
                  sizeof(manifest->signature_algorithm), value);
    }
    if(!json_string_any(json, "key_id", &value) || value.empty() ||
       value.size() >= sizeof(manifest->signature_key_id)) {
        status->error = K230_NRF9151_XDFU_ERR_SIGNATURE_MISSING;
        copy_text(status->detail, sizeof(status->detail), "missing signature.key_id");
        return -1;
    }
    copy_text(manifest->signature_key_id,
              sizeof(manifest->signature_key_id), value);
    if(json_string_any(json, "value", &value) && !value.empty()) {
        copy_text(manifest->signature_value,
                  sizeof(manifest->signature_value), value);
    }
    if(json_string_any(json, "file", &value) && !value.empty()) {
        copy_text(manifest->image_name, sizeof(manifest->image_name), value);
    }
    if(!json_string(json, "commit", &value) || value.empty() ||
       value.size() >= sizeof(manifest->build_commit)) {
        status->error = K230_NRF9151_XDFU_ERR_MANIFEST;
        copy_text(status->detail, sizeof(status->detail), "missing build.commit");
        return -1;
    }
    copy_text(manifest->build_commit, sizeof(manifest->build_commit), value);
#undef GET_REQUIRED_STRING
    bool development_only = false;
    if(json_bool(json, "development_only", &development_only)) {
        manifest->development_only = development_only ? 1 : 0;
    }
    if(json_string_any(json, "release_class", &value) &&
       lower(value) == "development_only") {
        manifest->development_only = 1;
    }
    if(json_string_any(json, "distribution", &value) &&
       lower(value) == "development_only") {
        manifest->development_only = 1;
    }
    if(!json_u64(json, "hardware_id", &number) || number > INT_MAX) {
        status->error = K230_NRF9151_XDFU_ERR_MANIFEST;
        copy_text(status->detail, sizeof(status->detail), "invalid hardware_id");
        return -1;
    }
    manifest->hardware_id = static_cast<int>(number);
    if(!json_u64(json, "counter", &manifest->version_counter)) {
        status->error = K230_NRF9151_XDFU_ERR_MANIFEST;
        copy_text(status->detail, sizeof(status->detail),
                  "missing version.counter");
        return -1;
    }
    if(!json_u64(json, "monotonic_version", &manifest->monotonic_version)) {
        manifest->monotonic_version = manifest->version_counter;
    }
    if(!json_u64(json, "size", &manifest->image_size) ||
       manifest->image_size > 16U * 1024U * 1024U ||
       !valid_hex_sha256(manifest->sha256) ||
       std::string(manifest->sha256) != lower(manifest->sha256) ||
       !valid_semver(manifest->version)) {
        status->error = K230_NRF9151_XDFU_ERR_MANIFEST;
        copy_text(status->detail, sizeof(status->detail),
                  "invalid version, image_size or sha256");
        return -1;
    }
    if(manifest->signature_algorithm[0] == '\0' ||
       manifest->signature_value[0] == '\0' || manifest->image_name[0] == '\0') {
        status->error = manifest->signature_algorithm[0] == '\0' ||
                        manifest->signature_value[0] == '\0' ?
                        K230_NRF9151_XDFU_ERR_SIGNATURE_MISSING :
                        K230_NRF9151_XDFU_ERR_MANIFEST;
        copy_text(status->detail, sizeof(status->detail),
                  "signature, image.file or signature.value is missing");
        return -1;
    }
    if(std::strcmp(manifest->signature_algorithm, "ed25519") != 0 &&
       std::strcmp(manifest->signature_algorithm, "sim-hmac-sha256") != 0) {
        status->error = K230_NRF9151_XDFU_ERR_MANIFEST;
        copy_text(status->detail, sizeof(status->detail),
                  "unsupported signature.algorithm");
        return -1;
    }
    if(std::strchr(manifest->image_name, '/') ||
       std::strchr(manifest->image_name, '\\')) {
        status->error = K230_NRF9151_XDFU_ERR_MANIFEST;
        copy_text(status->detail, sizeof(status->detail),
                  "image.file must be a basename");
        return -1;
    }
    if(!json_u64(json, "min_version", &number) || number > INT_MAX) {
        status->error = K230_NRF9151_XDFU_ERR_MANIFEST;
        copy_text(status->detail, sizeof(status->detail),
                  "missing bootloader.min_version");
        return -1;
    }
    manifest->bootloader_min_version = static_cast<int>(number);
    if(!json_u64(json, "app_abi", &number) || number > INT_MAX) {
        status->error = K230_NRF9151_XDFU_ERR_MANIFEST;
        copy_text(status->detail, sizeof(status->detail), "missing app_abi");
        return -1;
    }
    manifest->app_abi = static_cast<int>(number);
    if(std::strcmp(manifest->image_type, "application") != 0) {
        status->error = K230_NRF9151_XDFU_ERR_IMAGE_TYPE;
        copy_text(status->detail, sizeof(status->detail),
                  "only application XDFU packages are supported");
        return -1;
    }
    if(std::strcmp(manifest->channel, "nrf9151") != 0) {
        status->error = K230_NRF9151_XDFU_ERR_MANIFEST;
        copy_text(status->detail, sizeof(status->detail),
                  "channel must be nrf9151");
        return -1;
    }
    if(manifest->development_only && !config->allow_development_only &&
       !config->dry_run) {
        status->error = K230_NRF9151_XDFU_ERR_DEVELOPMENT_ONLY;
        copy_text(status->detail, sizeof(status->detail),
                  "DEVELOPMENT_ONLY package cannot be applied in production");
        return -1;
    }
    if(!config->expected_product_id || !config->expected_product_id[0] ||
       std::strcmp(manifest->product_id, config->expected_product_id) != 0) {
        status->error = K230_NRF9151_XDFU_ERR_PRODUCT_MISMATCH;
        copy_text(status->detail, sizeof(status->detail), "product_id mismatch");
        return -1;
    }
    if(config->expected_hardware_id <= 0 ||
       manifest->hardware_id != config->expected_hardware_id) {
        status->error = K230_NRF9151_XDFU_ERR_HARDWARE_MISMATCH;
        copy_text(status->detail, sizeof(status->detail), "hardware_id mismatch");
        return -1;
    }
    if(config->current_monotonic_version > 0 &&
       manifest->version_counter <= config->current_monotonic_version) {
        status->error = K230_NRF9151_XDFU_ERR_VERSION;
        copy_text(status->detail, sizeof(status->detail),
                  "package version is not newer than installed version");
        return -1;
    }
    if(!config->allowed_signature_key_id ||
       !config->allowed_signature_key_id[0] ||
       std::strcmp(manifest->signature_key_id,
                   config->allowed_signature_key_id) != 0) {
        status->error = K230_NRF9151_XDFU_ERR_SIGNATURE_KEY;
        copy_text(status->detail, sizeof(status->detail),
                  "signature key id is not trusted");
        return -1;
    }
    if(!verify_signature(config, *manifest)) {
        status->error = K230_NRF9151_XDFU_ERR_SIGNATURE_INVALID;
        copy_text(status->detail, sizeof(status->detail),
                  "detached manifest signature is invalid");
        return -1;
    }
    if(config->package_path && config->package_path[0]) {
        *package_path = config->package_path;
    } else if(!path_join_manifest(config->manifest_path, manifest->image_name,
                                  package_path)) {
        status->error = K230_NRF9151_XDFU_ERR_PACKAGE_NOT_FOUND;
        copy_text(status->detail, sizeof(status->detail), "package path is missing");
        return -1;
    }
    if(!calculate_sha256(*package_path, &actual_digest, &actual_size)) {
        status->error = K230_NRF9151_XDFU_ERR_PACKAGE_NOT_FOUND;
        copy_text(status->detail, sizeof(status->detail), "package cannot be read");
        return -1;
    }
    if(actual_size != manifest->image_size) {
        status->error = K230_NRF9151_XDFU_ERR_PACKAGE_SIZE;
        copy_text(status->detail, sizeof(status->detail), "package length mismatch");
        return -1;
    }
    if(actual_digest != lower(manifest->sha256)) {
        status->error = K230_NRF9151_XDFU_ERR_PACKAGE_HASH;
        copy_text(status->detail, sizeof(status->detail), "package SHA-256 mismatch");
        return -1;
    }
    status->error = K230_NRF9151_XDFU_OK;
    status->bytes_total = static_cast<size_t>(manifest->image_size);
    copy_text(status->target_version, sizeof(status->target_version),
              manifest->version);
    status->target_counter = manifest->version_counter;
    copy_text(status->target_product, sizeof(status->target_product),
              manifest->product_id);
    status->target_hardware_id = manifest->hardware_id;
    copy_text(status->digest, sizeof(status->digest), actual_digest);
    copy_text(status->detail, sizeof(status->detail), "package verified");
    return 0;
}

static int open_transport(Context &context)
{
    context.transport_handle = context.transport.open(
        context.transport.user, context.device_path.c_str(), 115200, 0);
    return context.transport_handle ? 0 : -1;
}

static bool xdfu_status_has_pending_swap(const std::string &response)
{
    const size_t marker = response.find("#XDFUSTATUS");
    if(marker == std::string::npos) {
        return false;
    }
    const size_t colon = response.find(':', marker);
    if(colon == std::string::npos) {
        return false;
    }
    const size_t line_end = response.find_first_of("\r\n", colon + 1U);
    const std::string csv = response.substr(
        colon + 1U, line_end == std::string::npos ? std::string::npos :
                                                    line_end - colon - 1U);
    std::stringstream stream(csv);
    std::string field;
    for(unsigned int index = 0; std::getline(stream, field, ','); index++) {
        const size_t first = field.find_first_not_of(" \t\"");
        const size_t last = field.find_last_not_of(" \t\"");
        const std::string value = first == std::string::npos ? std::string() :
                                  field.substr(first, last - first + 1U);
        if(index == 6U) {
            return value == "2" || value == "4";
        }
    }
    return false;
}

static bool xdfu_status_matches_manifest(const std::string &response,
                                         const k230_nrf9151_xdfu_manifest_t &manifest,
                                         bool require_confirmed)
{
    const size_t marker = response.find("#XDFUSTATUS");
    const size_t colon = marker == std::string::npos ? std::string::npos :
                         response.find(':', marker);
    if(colon == std::string::npos) {
        return false;
    }
    const size_t line_end = response.find_first_of("\r\n", colon + 1U);
    const std::string csv = response.substr(
        colon + 1U, line_end == std::string::npos ? std::string::npos :
                                                    line_end - colon - 1U);
    std::vector<std::string> fields;
    std::stringstream stream(csv);
    std::string field;
    while(std::getline(stream, field, ',')) {
        const size_t first = field.find_first_not_of(" \t\"");
        const size_t last = field.find_last_not_of(" \t\"");
        fields.push_back(first == std::string::npos ? std::string() :
                         field.substr(first, last - first + 1U));
    }
    if(fields.size() < 9U || fields[0] != manifest.product_id) {
        return false;
    }
    char *end = nullptr;
    errno = 0;
    const unsigned long long hardware = std::strtoull(fields[1].c_str(), &end, 10);
    if(errno != 0 || end == fields[1].c_str() || *end != '\0') return false;
    errno = 0;
    const unsigned long long counter = std::strtoull(fields[3].c_str(), &end, 10);
    if(errno != 0 || end == fields[3].c_str() || *end != '\0') return false;
    errno = 0;
    const unsigned long long confirmed = std::strtoull(fields[7].c_str(), &end, 10);
    if(errno != 0 || end == fields[7].c_str() || *end != '\0') return false;
    errno = 0;
    const unsigned long long ready = std::strtoull(fields[8].c_str(), &end, 10);
    if(errno != 0 || end == fields[8].c_str() || *end != '\0') return false;
    const std::string version_prefix = std::string(manifest.version) + "+";
    const bool version_matches = fields[2] == manifest.version ||
        (fields[2].compare(0U, version_prefix.size(), version_prefix) == 0);
    return hardware == static_cast<unsigned long long>(manifest.hardware_id) &&
           version_matches &&
           counter == manifest.version_counter &&
           ready == 1U && (!require_confirmed || confirmed == 1U);
}

static int healthcheck(Context &context)
{
    std::string xdfu_response;
    std::string response;
    if(send_command(context, "AT#XDFUSTATUS", &xdfu_response) != 0) {
        return -1;
    }

    /* XBOOTINFO is not implemented by every Serial Modem build. Keep the
     * response for diagnostics, but use XDFUSTATUS as the application health
     * contract because it is the stable CSV interface on K230 targets. */
    (void)send_command(context, "AT#XSMVER", &response);
    (void)send_command(context, "AT#XBOOTINFO", &response);
    (void)send_command(context, "AT+CGMR", &response);

    const size_t marker = xdfu_response.find("#XDFUSTATUS");
    if(marker == std::string::npos) {
        return -1;
    }
    const size_t colon = xdfu_response.find(':', marker);
    if(colon == std::string::npos) {
        return -1;
    }
    const size_t line_end = xdfu_response.find_first_of("\r\n", colon + 1U);
    const std::string csv = xdfu_response.substr(
        colon + 1U, line_end == std::string::npos ? std::string::npos :
                                               line_end - colon - 1U);
    std::vector<std::string> fields;
    std::stringstream stream(csv);
    std::string field;
    while(std::getline(stream, field, ',')) {
        const size_t first = field.find_first_not_of(" \t\"");
        const size_t last = field.find_last_not_of(" \t\"");
        fields.push_back(first == std::string::npos ? std::string() :
                         field.substr(first, last - first + 1U));
    }
    if(fields.size() < 9U) {
        return -1;
    }

    char *end = nullptr;
    errno = 0;
    const unsigned long long hardware = std::strtoull(fields[1].c_str(), &end, 10);
    if(errno != 0 || end == fields[1].c_str() || *end != '\0') return -1;
    errno = 0;
    const unsigned long long counter = std::strtoull(fields[3].c_str(), &end, 10);
    if(errno != 0 || end == fields[3].c_str() || *end != '\0') return -1;
    errno = 0;
    const unsigned long long confirmed = std::strtoull(fields[7].c_str(), &end, 10);
    if(errno != 0 || end == fields[7].c_str() || *end != '\0') return -1;
    errno = 0;
    const unsigned long long ready = std::strtoull(fields[8].c_str(), &end, 10);
    if(errno != 0 || end == fields[8].c_str() || *end != '\0') return -1;
    const std::string version_prefix = std::string(context.manifest.version) + "+";
    const bool version_matches = fields[2] == context.manifest.version ||
        (fields[2].compare(0U, version_prefix.size(), version_prefix) == 0);
    if(fields[0] != context.manifest.product_id ||
       hardware != static_cast<unsigned long long>(context.manifest.hardware_id) ||
       !version_matches ||
       counter != context.manifest.version_counter || confirmed != 1U ||
       ready != 1U) {
        return -1;
    }
    return 0;
}

static void manager_stop(Context &context)
{
    if(k230_nrf9151_xdfu_exclusive_set) {
        k230_nrf9151_xdfu_exclusive_set(1);
    }
    if(k230_nrf9151_status_monitor_stop) {
        k230_nrf9151_status_monitor_stop();
    }
    if(k230_nrf9151_stop_gnss_monitor_wait) {
        (void)k230_nrf9151_stop_gnss_monitor_wait(2000);
    }
    /* status_monitor_stop requests a stop asynchronously.  Do not race its
     * in-flight UART exchange when the updater takes the shared lock. */
    if(k230_nrf9151_status_monitor_active) {
        const uint64_t deadline = now_ms() + 2500U;
        while(k230_nrf9151_status_monitor_active() != 0 &&
              now_ms() < deadline) {
            std::this_thread::sleep_for(std::chrono::milliseconds(20));
        }
    }
    context.manager_stopped = true;
}

static void manager_restore(Context &context)
{
    if(k230_nrf9151_xdfu_exclusive_set) {
        k230_nrf9151_xdfu_exclusive_set(0);
    }
    if(context.manager_stopped && k230_nrf9151_status_monitor_start) {
        (void)k230_nrf9151_status_monitor_start();
    }
    context.manager_stopped = false;
}

static void release_lock(Context &context)
{
    if(context.lock_fd >= 0) {
        if(k230_nrf9151_release_uart) {
            k230_nrf9151_release_uart(context.lock_fd);
        } else {
            close(context.lock_fd);
        }
        context.lock_fd = -1;
    }
}

static int run_internal(Context &context)
{
    std::ifstream package;
    std::vector<unsigned char> block;
    std::string response;
    const size_t block_size = context.config.block_size;
    if(context.status.error != K230_NRF9151_XDFU_OK) {
        return -1;
    }
    context.deadline_ms = now_ms() + context.config.total_timeout_ms;
    if(context.config.dry_run) {
        set_status(context, K230_NRF9151_XDFU_DRY_RUN,
                   K230_NRF9151_XDFU_OK, "dry-run", "package verified; UART not opened");
        return 0;
    }
    if(!k230_nrf9151_acquire_uart || !k230_nrf9151_release_uart ||
       !k230_nrf9151_stop_gnss_monitor_wait) {
        set_status(context, K230_NRF9151_XDFU_FAILED,
                   K230_NRF9151_XDFU_ERR_MANAGER_UNAVAILABLE, "manager",
                   "ui_nrf9151_manager contract is unavailable");
        return -1;
    }
    set_status(context, K230_NRF9151_XDFU_PREFLIGHT,
               K230_NRF9151_XDFU_OK, "manager", "stopping nRF9151 background users");
    manager_stop(context);
    context.lock_fd = k230_nrf9151_acquire_uart(
        context.manager_owner.c_str(), context.config.wait_lock_ms);
    if(context.lock_fd < 0) {
        set_status(context, K230_NRF9151_XDFU_FAILED,
                   K230_NRF9151_XDFU_ERR_UART_BUSY, "lock",
                   "nRF9151 UART is busy");
        manager_restore(context);
        return -1;
    }
    set_status(context, K230_NRF9151_XDFU_LOCKED,
               K230_NRF9151_XDFU_OK, "lock", "UART lock acquired; RTS/CTS disabled");
    if(open_transport(context) != 0) {
        set_status(context, K230_NRF9151_XDFU_FAILED,
                   K230_NRF9151_XDFU_ERR_UART_OPEN, "open", "cannot open /dev/ttyS3");
        release_lock(context);
        manager_restore(context);
        return -1;
    }
    package.open(context.package_path, std::ios::binary);
    if(!package) {
        set_status(context, K230_NRF9151_XDFU_FAILED,
                   K230_NRF9151_XDFU_ERR_PACKAGE_NOT_FOUND, "package",
                   "verified package disappeared before transfer");
        close_transport(context);
        release_lock(context);
        manager_restore(context);
        return -1;
    }
    set_status(context, K230_NRF9151_XDFU_INITIALIZING,
               K230_NRF9151_XDFU_OK, "init", "sending AT#XDFUINIT");
    /* Prime the modem's command parser with the same read-only probes used by
     * the proven direct-AT path.  This also records the live application state
     * immediately before INIT after GNSS ownership has been released. */
    std::string preflight_response;
    std::string status_response;
    (void)send_command(context, "AT#XSMVER", &preflight_response);
    (void)send_command(context, "AT#XDFUSTATUS", &status_response);
    (void)send_command(context, "AT+CGMR", &preflight_response);
    if(xdfu_status_has_pending_swap(status_response)) {
        /* A previous failed UI transfer can leave MCUboot in swap=2 while the
         * application reports confirmed=1. Reset that pending state through
         * the same UI-owned UART session before starting a fresh INIT. */
        std::string reset_response;
        if(send_command(context, "AT#XRESET", &reset_response) != 0) {
            set_status(context, K230_NRF9151_XDFU_FAILED,
                       K230_NRF9151_XDFU_ERR_AT, "preflight",
                       "AT#XRESET failed while clearing pending swap");
            close_transport(context);
            release_lock(context);
            manager_restore(context);
            return -1;
        }
        close_transport(context);
        /* XDFU direct-AT recovery waits for the modem's full reboot window
         * before querying status again.  Three seconds can leave ttyS3 silent
         * and turn the following INIT into a misleading UART timeout. */
        (void)context.transport.sleep_ms(context.transport.user,
                                         context.config.reboot_wait_ms);
        if(open_transport(context) != 0) {
            set_status(context, K230_NRF9151_XDFU_FAILED,
                       K230_NRF9151_XDFU_ERR_UART_OPEN, "open",
                       "cannot reopen /dev/ttyS3 after pending-swap reset");
            release_lock(context);
            manager_restore(context);
            return -1;
        }
        (void)send_command(context, "AT#XDFUSTATUS", &status_response);
    }
    /* The proven direct-AT flow closes the query handle before opening the
     * XDFU handle.  Recreate that boundary here so the modem command parser
     * and DTR/URC state are reset before INIT while retaining the UART lock. */
    close_transport(context);
    if(open_transport(context) != 0) {
        set_status(context, K230_NRF9151_XDFU_FAILED,
                   K230_NRF9151_XDFU_ERR_UART_OPEN, "open",
                   "cannot reopen /dev/ttyS3 before XDFUINIT");
        release_lock(context);
        manager_restore(context);
        return -1;
    }
    if(send_command(context, "AT#XDFUINIT=0," +
                     std::to_string(context.manifest.image_size), &response) != 0) {
        const bool was_cancelled = cancelled(context);
        set_status(context, was_cancelled ? K230_NRF9151_XDFU_CANCELLED :
                   K230_NRF9151_XDFU_FAILED,
                   was_cancelled ? K230_NRF9151_XDFU_ERR_CANCELLED :
                   K230_NRF9151_XDFU_ERR_AT, "init",
                   was_cancelled ? "update cancelled" : "AT#XDFUINIT failed");
        close_transport(context);
        release_lock(context);
        manager_restore(context);
        return -1;
    }
    block.resize(block_size);
    while(context.status.bytes_sent < context.status.bytes_total) {
        const size_t offset = context.status.bytes_sent;
        const size_t remaining = context.status.bytes_total - offset;
        const size_t length = std::min(block_size, remaining);
        package.seekg(static_cast<std::streamoff>(offset), std::ios::beg);
        package.read(reinterpret_cast<char *>(block.data()),
                     static_cast<std::streamsize>(length));
        if(package.gcount() != static_cast<std::streamsize>(length)) {
            set_status(context, K230_NRF9151_XDFU_FAILED,
                       K230_NRF9151_XDFU_ERR_PACKAGE_SIZE, "read",
                       "package changed while transferring");
            close_transport(context);
            release_lock(context);
            manager_restore(context);
            return -1;
        }
        bool block_ok = false;
        for(unsigned int attempt = 0; attempt <= context.config.max_retries;
            attempt++) {
            if(cancelled(context)) {
                set_status(context, K230_NRF9151_XDFU_CANCELLED,
                           K230_NRF9151_XDFU_ERR_CANCELLED, "cancel",
                           "update cancelled");
                close_transport(context);
                release_lock(context);
                manager_restore(context);
                return -1;
            }
            if(timed_out(context)) {
                set_status(context, K230_NRF9151_XDFU_FAILED,
                           K230_NRF9151_XDFU_ERR_TOTAL_TIMEOUT, "write",
                           "total update timeout");
                close_transport(context);
                release_lock(context);
                manager_restore(context);
                return -1;
            }
            set_status(context, K230_NRF9151_XDFU_WRITING,
                       K230_NRF9151_XDFU_OK, "write", "sending XDFU block");
            const std::string command = "AT#XDFUWRITE=0," +
                                        std::to_string(offset) + "," +
                                        std::to_string(length);
            int result = send_command(context, command, &response, true);
            if(result == 1 && write_all(context, block.data(), length)) {
                result = read_response(context, &response, false,
                                       context.config.command_timeout_ms);
                if(result == 0 && !parse_xdfu_error(response)) {
                    block_ok = true;
                    break;
                }
            }
            if(result == -3 || cancelled(context)) {
                set_status(context, K230_NRF9151_XDFU_CANCELLED,
                           K230_NRF9151_XDFU_ERR_CANCELLED, "cancel",
                           "update cancelled");
                close_transport(context);
                release_lock(context);
                manager_restore(context);
                return -1;
            }
        }
        if(!block_ok) {
            set_status(context, K230_NRF9151_XDFU_FAILED,
                       K230_NRF9151_XDFU_ERR_BLOCK_RETRY_EXHAUSTED, "write",
                       "XDFU block retries exhausted");
            close_transport(context);
            release_lock(context);
            manager_restore(context);
            return -1;
        }
        context.status.bytes_sent += length;
        status_persist(context);
        if(context.callbacks.progress) {
            context.callbacks.progress(context.callbacks.user,
                                       context.status.bytes_sent,
                                       context.status.bytes_total);
        }
    }
    if(cancelled(context)) {
        set_status(context, K230_NRF9151_XDFU_CANCELLED,
                   K230_NRF9151_XDFU_ERR_CANCELLED, "cancel",
                   "update cancelled before apply");
        close_transport(context);
        release_lock(context);
        manager_restore(context);
        return -1;
    }
    if(timed_out(context)) {
        set_status(context, K230_NRF9151_XDFU_FAILED,
                   K230_NRF9151_XDFU_ERR_TOTAL_TIMEOUT, "apply",
                   "total update timeout before apply");
        close_transport(context);
        release_lock(context);
        manager_restore(context);
        return -1;
    }
    set_status(context, K230_NRF9151_XDFU_APPLYING,
               K230_NRF9151_XDFU_OK, "apply", "sending AT#XDFUAPPLY");
    if(send_command(context, "AT#XDFUAPPLY=0", &response) != 0 ||
       parse_xdfu_error(response)) {
        set_status(context, K230_NRF9151_XDFU_FAILED,
                   K230_NRF9151_XDFU_ERR_MCUBOOT_REJECT, "apply",
                   "nRF9151 rejected XDFU apply");
        close_transport(context);
        release_lock(context);
        manager_restore(context);
        return -1;
    }
    context.applied = true;
    set_status(context, K230_NRF9151_XDFU_REBOOTING,
               K230_NRF9151_XDFU_OK, "reboot", "sending first AT#XRESET");
    if(send_command(context, "AT#XRESET", &response) != 0) {
        set_status(context, K230_NRF9151_XDFU_FAILED,
                   K230_NRF9151_XDFU_ERR_AT, "reboot",
                   "first AT#XRESET failed after apply");
        close_transport(context);
        release_lock(context);
        manager_restore(context);
        return -1;
    }
    close_transport(context);
    if(context.config.reboot_wait_ms > 0) {
        (void)context.transport.sleep_ms(context.transport.user,
                                          context.config.reboot_wait_ms);
    }
    const uint64_t reboot_deadline = std::min<uint64_t>(
        context.deadline_ms, now_ms() + context.config.reboot_timeout_ms);
    bool first_status_ready = false;
    while(now_ms() < reboot_deadline) {
        if(cancelled(context)) {
            set_status(context, K230_NRF9151_XDFU_CANCELLED,
                       K230_NRF9151_XDFU_ERR_CANCELLED, "cancel",
                       "update cancelled while waiting for first reboot");
            close_transport(context);
            release_lock(context);
            manager_restore(context);
            return -1;
        }
        if(open_transport(context) == 0) {
            std::string first_status;
            if(send_command(context, "AT#XDFUSTATUS", &first_status) == 0 &&
               xdfu_status_matches_manifest(first_status, context.manifest, false)) {
                first_status_ready = true;
                break;
            }
            close_transport(context);
        }
        if(context.transport.sleep_ms) {
            (void)context.transport.sleep_ms(context.transport.user, 250U);
        }
    }
    if(!first_status_ready) {
        set_status(context, K230_NRF9151_XDFU_REVERTED,
                   K230_NRF9151_XDFU_ERR_REBOOT_TIMEOUT, "reboot",
                   "nRF9151 first reboot/status timeout");
        close_transport(context);
        release_lock(context);
        manager_restore(context);
        return -1;
    }
    set_status(context, K230_NRF9151_XDFU_CONFIRMED,
               K230_NRF9151_XDFU_OK, "confirm", "sending AT#XDFUCONFIRM");
    if(send_command(context, "AT#XDFUCONFIRM", &response) != 0) {
        set_status(context, K230_NRF9151_XDFU_FAILED,
                   K230_NRF9151_XDFU_ERR_MCUBOOT_REJECT, "confirm",
                   "AT#XDFUCONFIRM failed");
        close_transport(context);
        release_lock(context);
        manager_restore(context);
        return -1;
    }
    if(send_command(context, "AT#XRESET", &response) != 0) {
        set_status(context, K230_NRF9151_XDFU_FAILED,
                   K230_NRF9151_XDFU_ERR_AT, "reboot",
                   "second AT#XRESET failed after confirm");
        close_transport(context);
        release_lock(context);
        manager_restore(context);
        return -1;
    }
    close_transport(context);
    if(context.config.reboot_wait_ms > 0) {
        (void)context.transport.sleep_ms(context.transport.user,
                                          context.config.reboot_wait_ms);
    }
    const uint64_t final_reboot_deadline = std::min<uint64_t>(
        context.deadline_ms, now_ms() + context.config.reboot_timeout_ms);
    int health_result = -1;
    while(now_ms() < final_reboot_deadline) {
        if(cancelled(context)) {
            set_status(context, K230_NRF9151_XDFU_CANCELLED,
                       K230_NRF9151_XDFU_ERR_CANCELLED, "cancel",
                       "update cancelled while waiting for final reboot");
            close_transport(context);
            release_lock(context);
            manager_restore(context);
            return -1;
        }
        if(open_transport(context) == 0) {
            set_status(context, K230_NRF9151_XDFU_HEALTHCHECK,
                       K230_NRF9151_XDFU_OK, "health", "checking final postboot identity");
            health_result = healthcheck(context);
            if(health_result == 0) {
                break;
            }
            close_transport(context);
        }
        if(context.transport.sleep_ms) {
            (void)context.transport.sleep_ms(context.transport.user, 250U);
        }
    }
    if(health_result != 0) {
        const k230_nrf9151_xdfu_state_t state = context.applied ?
            K230_NRF9151_XDFU_REVERTED : K230_NRF9151_XDFU_RECOVERY_REQUIRED;
        set_status(context, state,
                   context.applied ? K230_NRF9151_XDFU_ERR_HEALTHCHECK :
                                     K230_NRF9151_XDFU_ERR_REBOOT_TIMEOUT,
                   "health", context.applied ?
                   "postboot health failed; MCUboot may have reverted" :
                   "nRF9151 reboot timeout");
        close_transport(context);
        release_lock(context);
        manager_restore(context);
        return -1;
    }
    set_status(context, K230_NRF9151_XDFU_CONFIRMED,
               K230_NRF9151_XDFU_OK, "confirmed", "postboot version and health verified");
    close_transport(context);
    release_lock(context);
    manager_restore(context);
    return 0;
}

} // namespace

struct k230_nrf9151_xdfu_context {
    Context impl;
};

extern "C" {

void k230_nrf9151_xdfu_config_init(k230_nrf9151_xdfu_config_t *config)
{
    if(!config) {
        return;
    }
    std::memset(config, 0, sizeof(*config));
    config->device_path = K230_NRF9151_XDFU_DEFAULT_DEVICE;
    config->state_path = K230_NRF9151_XDFU_DEFAULT_STATE;
    config->manager_owner = "nrf9151-update";
    config->block_size = K230_NRF9151_XDFU_DEFAULT_BLOCK_SIZE;
    config->max_retries = K230_NRF9151_XDFU_DEFAULT_RETRIES;
    config->command_timeout_ms = K230_NRF9151_XDFU_DEFAULT_COMMAND_TIMEOUT_MS;
    config->total_timeout_ms = K230_NRF9151_XDFU_DEFAULT_TOTAL_TIMEOUT_MS;
    config->reboot_timeout_ms = K230_NRF9151_XDFU_DEFAULT_REBOOT_TIMEOUT_MS;
    config->reboot_wait_ms = 30000U;
    config->wait_lock_ms = 5000;
}

const char *k230_nrf9151_xdfu_error_string(k230_nrf9151_xdfu_error_t error)
{
    switch(error) {
    case K230_NRF9151_XDFU_OK: return "ok";
    case K230_NRF9151_XDFU_ERR_INVALID_ARGUMENT: return "invalid-manifest";
    case K230_NRF9151_XDFU_ERR_MANIFEST: return "invalid-manifest";
    case K230_NRF9151_XDFU_ERR_PACKAGE_NOT_FOUND: return "image-not-found";
    case K230_NRF9151_XDFU_ERR_PACKAGE_SIZE: return "image-size-mismatch";
    case K230_NRF9151_XDFU_ERR_PACKAGE_HASH: return "image-hash-mismatch";
    case K230_NRF9151_XDFU_ERR_SIGNATURE_KEY: return "signature-key-untrusted";
    case K230_NRF9151_XDFU_ERR_SIGNATURE_MISSING: return "signature-missing";
    case K230_NRF9151_XDFU_ERR_SIGNATURE_INVALID: return "signature-invalid";
    case K230_NRF9151_XDFU_ERR_PRODUCT_MISMATCH: return "product-mismatch";
    case K230_NRF9151_XDFU_ERR_HARDWARE_MISMATCH: return "hardware-mismatch";
    case K230_NRF9151_XDFU_ERR_IMAGE_TYPE: return "invalid-manifest";
    case K230_NRF9151_XDFU_ERR_VERSION: return "version-rollback";
    case K230_NRF9151_XDFU_ERR_UART_BUSY: return "manager-busy";
    case K230_NRF9151_XDFU_ERR_MANAGER_UNAVAILABLE: return "state-error";
    case K230_NRF9151_XDFU_ERR_UART_OPEN: return "uart-error";
    case K230_NRF9151_XDFU_ERR_AT: return "uart-error";
    case K230_NRF9151_XDFU_ERR_DATA_MODE_TIMEOUT: return "data-mode-timeout";
    case K230_NRF9151_XDFU_ERR_BLOCK_TIMEOUT: return "block-timeout";
    case K230_NRF9151_XDFU_ERR_BLOCK_RETRY_EXHAUSTED: return "retries-exhausted";
    case K230_NRF9151_XDFU_ERR_TOTAL_TIMEOUT: return "total-timeout";
    case K230_NRF9151_XDFU_ERR_CANCELLED: return "cancelled";
    case K230_NRF9151_XDFU_ERR_REBOOT_TIMEOUT: return "device-reboot-timeout";
    case K230_NRF9151_XDFU_ERR_MCUBOOT_REJECT: return "mcuboot-reject";
    case K230_NRF9151_XDFU_ERR_HEALTHCHECK: return "health-check-failed";
    case K230_NRF9151_XDFU_ERR_ROLLBACK: return "rollback-failed";
    case K230_NRF9151_XDFU_ERR_STATE: return "state-error";
    case K230_NRF9151_XDFU_ERR_DEVELOPMENT_ONLY: return "development-only";
    default: return "unknown";
    }
}

const char *k230_nrf9151_xdfu_state_string(k230_nrf9151_xdfu_state_t state)
{
    switch(state) {
    case K230_NRF9151_XDFU_IDLE: return "idle";
    case K230_NRF9151_XDFU_PREFLIGHT: return "preflight";
    case K230_NRF9151_XDFU_LOCKED: return "locked";
    case K230_NRF9151_XDFU_INITIALIZING: return "initializing";
    case K230_NRF9151_XDFU_WRITING: return "writing";
    case K230_NRF9151_XDFU_APPLYING: return "applying";
    case K230_NRF9151_XDFU_REBOOTING: return "rebooting";
    case K230_NRF9151_XDFU_HEALTHCHECK: return "healthcheck";
    case K230_NRF9151_XDFU_CONFIRMED: return "confirmed";
    case K230_NRF9151_XDFU_REVERTED: return "reverted";
    case K230_NRF9151_XDFU_FAILED: return "failed";
    case K230_NRF9151_XDFU_RECOVERY_REQUIRED: return "recovery-required";
    case K230_NRF9151_XDFU_CANCELLED: return "cancelled";
    case K230_NRF9151_XDFU_DRY_RUN: return "dry-run";
    default: return "unknown";
    }
}

int k230_nrf9151_xdfu_verify_package(
    const k230_nrf9151_xdfu_config_t *config,
    k230_nrf9151_xdfu_manifest_t *manifest,
    k230_nrf9151_xdfu_status_t *status)
{
    std::string package_path;
    if(!config || !manifest || !status || !config->manifest_path ||
       !config->manifest_path[0]) {
        if(status) {
            std::memset(status, 0, sizeof(*status));
            status->error = K230_NRF9151_XDFU_ERR_INVALID_ARGUMENT;
        }
        return -1;
    }
    std::memset(status, 0, sizeof(*status));
    status->state = K230_NRF9151_XDFU_PREFLIGHT;
    return verify_manifest(config, manifest, status, &package_path);
}

k230_nrf9151_xdfu_context_t *nrf9151_update_prepare(
    const k230_nrf9151_xdfu_config_t *config)
{
    auto *context = new k230_nrf9151_xdfu_context;
    if(!config) {
        set_status(context->impl, K230_NRF9151_XDFU_FAILED,
                   K230_NRF9151_XDFU_ERR_INVALID_ARGUMENT, "preflight",
                   "configuration is missing");
        return context;
    }
    context->impl.config = *config;
    context->impl.manifest_path = config->manifest_path ? config->manifest_path : "";
    context->impl.device_path = config->device_path && config->device_path[0] ?
                                config->device_path : K230_NRF9151_XDFU_DEFAULT_DEVICE;
    context->impl.state_path = config->state_path && config->state_path[0] ?
                               config->state_path : K230_NRF9151_XDFU_DEFAULT_STATE;
    context->impl.manager_owner = config->manager_owner && config->manager_owner[0] ?
                                  config->manager_owner : "nrf9151-update";
    context->impl.expected_product = config->expected_product_id ?
                                     config->expected_product_id : "";
    context->impl.allowed_key = config->allowed_signature_key_id ?
                                config->allowed_signature_key_id : "";
    context->impl.key_material = config->signature_key_material ?
                                 config->signature_key_material : "";
    context->impl.config.manifest_path = context->impl.manifest_path.c_str();
    context->impl.config.device_path = context->impl.device_path.c_str();
    context->impl.config.state_path = context->impl.state_path.c_str();
    context->impl.config.manager_owner = context->impl.manager_owner.c_str();
    context->impl.config.expected_product_id = context->impl.expected_product.c_str();
    context->impl.config.allowed_signature_key_id = context->impl.allowed_key.c_str();
    context->impl.config.signature_key_material = context->impl.key_material.c_str();
    if(context->impl.config.block_size == 0U ||
       context->impl.config.block_size > 4096U) {
        context->impl.config.block_size = K230_NRF9151_XDFU_DEFAULT_BLOCK_SIZE;
    }
    if(context->impl.config.command_timeout_ms == 0U) {
        context->impl.config.command_timeout_ms =
            K230_NRF9151_XDFU_DEFAULT_COMMAND_TIMEOUT_MS;
    }
    if(context->impl.config.total_timeout_ms == 0U) {
        context->impl.config.total_timeout_ms =
            K230_NRF9151_XDFU_DEFAULT_TOTAL_TIMEOUT_MS;
    }
    if(context->impl.config.reboot_timeout_ms == 0U) {
        context->impl.config.reboot_timeout_ms =
            K230_NRF9151_XDFU_DEFAULT_REBOOT_TIMEOUT_MS;
    }
    std::memset(&context->impl.status, 0, sizeof(context->impl.status));
    context->impl.status.state = K230_NRF9151_XDFU_PREFLIGHT;
    if(verify_manifest(&context->impl.config, &context->impl.manifest,
                       &context->impl.status, &context->impl.package_path) != 0) {
        context->impl.status.state = K230_NRF9151_XDFU_FAILED;
        status_persist(context->impl);
        return context;
    }
    context->impl.status.error = K230_NRF9151_XDFU_OK;
    context->impl.status.state = K230_NRF9151_XDFU_PREFLIGHT;
    status_persist(context->impl);
    return context;
}

int nrf9151_update_run(k230_nrf9151_xdfu_context_t *context,
                       const k230_nrf9151_xdfu_transport_t *transport,
                       const k230_nrf9151_xdfu_callbacks_t *callbacks)
{
    if(!context) {
        return -1;
    }
    context->impl.transport = transport ? *transport : k_posix_transport;
    if(!context->impl.transport.sleep_ms) {
        context->impl.transport.sleep_ms = posix_sleep;
    }
    context->impl.callbacks = callbacks ? *callbacks :
                               k230_nrf9151_xdfu_callbacks_t{};
    if(!context->impl.transport.open || !context->impl.transport.close ||
       !context->impl.transport.write || !context->impl.transport.read) {
        set_status(context->impl, K230_NRF9151_XDFU_FAILED,
                   K230_NRF9151_XDFU_ERR_INVALID_ARGUMENT, "transport",
                   "transport callbacks are incomplete");
        return -1;
    }
    return run_internal(context->impl);
}

int nrf9151_update_verify_postboot(k230_nrf9151_xdfu_context_t *context)
{
    if(!context || !context->impl.transport_handle) {
        return -1;
    }
    return healthcheck(context->impl);
}

void nrf9151_update_abort(k230_nrf9151_xdfu_context_t *context)
{
    if(context) {
        context->impl.abort = true;
    }
}

const k230_nrf9151_xdfu_status_t *nrf9151_update_status(
    const k230_nrf9151_xdfu_context_t *context)
{
    return context ? &context->impl.status : nullptr;
}

void nrf9151_update_destroy(k230_nrf9151_xdfu_context_t *context)
{
    if(!context) {
        return;
    }
    close_transport(context->impl);
    release_lock(context->impl);
    manager_restore(context->impl);
    delete context;
}

} // extern "C"
