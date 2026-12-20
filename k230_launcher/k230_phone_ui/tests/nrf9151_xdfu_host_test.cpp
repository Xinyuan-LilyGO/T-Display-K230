#include "../src/k230_nrf9151_xdfu.h"

#include <openssl/sha.h>
#include <openssl/hmac.h>

#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <deque>
#include <fstream>
#include <string>
#include <vector>

extern "C" int k230_nrf9151_acquire_uart(const char *, int)
{
    return 41;
}

extern "C" void k230_nrf9151_release_uart(int fd)
{
    assert(fd == 41);
}

extern "C" int k230_nrf9151_stop_gnss_monitor_wait(int)
{
    return 0;
}

extern "C" void k230_nrf9151_status_monitor_stop(void) {}
extern "C" int k230_nrf9151_status_monitor_start(void) { return 0; }

struct MockTransport {
    std::deque<unsigned char> input;
    std::string command;
    std::vector<unsigned char> image;
    std::vector<unsigned char> accepted_image;
    bool data_mode = false;
    bool fail_first_block = true;
    bool opened = false;
    size_t block_count = 0;
    size_t init_calls = 0;
    size_t write_calls = 0;
    unsigned int flow_control = 99;
    bool healthy = true;
};

static void enqueue(MockTransport *mock, const char *text)
{
    mock->input.insert(mock->input.end(), text, text + std::strlen(text));
}

static void *mock_open(void *user, const char *, int baud, int flow_control)
{
    auto *mock = static_cast<MockTransport *>(user);
    assert(baud == 115200);
    mock->flow_control = static_cast<unsigned int>(flow_control);
    mock->opened = true;
    return mock;
}

static void mock_close(void *, void *) {}

static ssize_t mock_write(void *user, void *, const void *data, size_t length)
{
    auto *mock = static_cast<MockTransport *>(user);
    const auto *bytes = static_cast<const unsigned char *>(data);
    if(mock->data_mode) {
        mock->image.insert(mock->image.end(), bytes, bytes + length);
        mock->data_mode = false;
        if(mock->fail_first_block) {
            mock->fail_first_block = false;
            enqueue(mock, "#XDFU: 0,1,7\r\n");
        } else {
            mock->block_count++;
            mock->accepted_image.insert(mock->accepted_image.end(), bytes,
                                        bytes + length);
            enqueue(mock, "#XDFU: 0,1,0\r\nOK\r\n");
        }
        return static_cast<ssize_t>(length);
    }
    mock->command.append(reinterpret_cast<const char *>(bytes), length);
    const size_t end = mock->command.find('\r');
    if(end == std::string::npos) {
        return static_cast<ssize_t>(length);
    }
    const std::string line = mock->command.substr(0, end);
    size_t consumed = end + 1U;
    if(consumed < mock->command.size() && mock->command[consumed] == '\n') {
        consumed++;
    }
    mock->command.erase(0, consumed);
    if(line.find("AT#XDFUINIT=") == 0) {
        mock->init_calls++;
        enqueue(mock, "OK\r\n");
    } else if(line.find("AT#XDFUWRITE=") == 0) {
        mock->write_calls++;
        mock->data_mode = true;
        enqueue(mock, "> ");
    } else if(line == "AT#XDFUAPPLY=0") {
        enqueue(mock, "#XDFU: 0,2,0\r\nOK\r\n");
    } else if(line == "AT#XDFUCONFIRM" || line == "AT#XRESET") {
        enqueue(mock, "OK\r\n");
    } else if(line == "AT#XDFUSTATUS") {
        enqueue(mock, mock->healthy ?
                      "#XDFUSTATUS: t-display-k230,91,1.2.3+2,2,1,1,1,1,1\r\nOK\r\n" :
                      "#XDFUSTATUS: t-display-k230,91,1.2.3+2,2,1,1,1,0,1\r\nOK\r\n");
    } else if(line == "AT#XSMVER" || line == "AT+CGMR") {
        enqueue(mock, mock->healthy ?
                      "product_id=t-display-k230 hardware_id=91 "
                      "version_counter=2 bootloader_version=1 app_abi=1 "
                      "healthy=true nrf9151-app 1.2.3\r\nOK\r\n" :
                      "product_id=t-display-k230 hardware_id=91 "
                      "version_counter=2 bootloader_version=1 app_abi=1 "
                      "healthy=false nrf9151-app 1.2.3\r\nOK\r\n");
    } else if(line == "AT#XBOOTINFO") {
        enqueue(mock, "ERROR\r\n");
    } else {
        enqueue(mock, "ERROR\r\n");
    }
    return static_cast<ssize_t>(length);
}

static ssize_t mock_read(void *user, void *, void *data, size_t length,
                         unsigned int)
{
    auto *mock = static_cast<MockTransport *>(user);
    if(mock->input.empty()) {
        return 0;
    }
    const size_t count = std::min(length, mock->input.size());
    auto *bytes = static_cast<unsigned char *>(data);
    for(size_t i = 0; i < count; i++) {
        bytes[i] = mock->input.front();
        mock->input.pop_front();
    }
    return static_cast<ssize_t>(count);
}

static int mock_sleep(void *, unsigned int)
{
    return 0;
}

static int cancel_immediately(void *)
{
    return 1;
}

static std::string sha256(const std::string &data)
{
    unsigned char digest[SHA256_DIGEST_LENGTH];
    SHA256(reinterpret_cast<const unsigned char *>(data.data()), data.size(),
           digest);
    char result[65];
    for(size_t i = 0; i < SHA256_DIGEST_LENGTH; i++) {
        std::snprintf(result + i * 2U, 3U, "%02x", digest[i]);
    }
    result[64] = '\0';
    return result;
}

static std::string hmac_b64(const std::string &data)
{
    unsigned char digest[EVP_MAX_MD_SIZE];
    unsigned int digest_len = 0;
    HMAC(EVP_sha256(), "fixture-signing-key", 19,
         reinterpret_cast<const unsigned char *>(data.data()), data.size(),
         digest, &digest_len);
    char encoded[128];
    const int length = EVP_EncodeBlock(reinterpret_cast<unsigned char *>(encoded),
                                       digest, digest_len);
    return std::string(encoded, static_cast<size_t>(length));
}

static void write_fixture(const char *manifest_path, const char *image_path,
                          const std::string &image,
                          const char *key = "release-2026",
                          bool development_only = false,
                          const char *version = "1.2.3",
                          std::uint64_t counter = 2)
{
    std::ofstream image_file(image_path, std::ios::binary);
    image_file.write(image.data(), static_cast<std::streamsize>(image.size()));
    std::ofstream manifest(manifest_path);
    const std::string canonical =
        std::string("{\"app_abi\":1,\"bootloader\":{\"min_version\":1},") +
        "\"build\":{\"commit\":\"host-test\"},\"hardware_id\":91,\"image\":{"+
        "\"file\":\"image.bin\",\"sha256\":\"" + sha256(image) +
        "\",\"size\":" + std::to_string(image.size()) +
        "},\"image_type\":\"application\",\"product_id\":\"t-display-k230\","
        "\"schema\":1,\"signature\":{\"algorithm\":\"sim-hmac-sha256\","
        "\"key_id\":\"" + key + "\"},\"version\":{\"counter\":" +
        std::to_string(counter) + ",\"semver\":\"" + version + "\"}}";
    manifest << "{\n"
             << "  \"schema\": 1,\n"
             << "  \"channel\": \"nrf9151\",\n"
             << "  \"product_id\": \"t-display-k230\",\n"
             << "  \"hardware_id\": 91,\n"
             << "  \"image_type\": \"application\",\n"
             << "  \"version\": {\"semver\": \"" << version
             << "\", \"counter\": " << counter << "},\n"
             << "  \"image\": {\"file\": \"image.bin\", \"size\": "
             << image.size() << ", \"sha256\": \"" << sha256(image) << "\"},\n"
             << "  \"signature\": {\"algorithm\": \"sim-hmac-sha256\","
             << " \"key_id\": \"" << key << "\", \"value\": \""
             << hmac_b64(canonical) << "\"},\n"
             << "  \"bootloader\": {\"min_version\": 1},\n"
             << "  \"app_abi\": 1,\n"
             << "  \"build\": {\"commit\": \"host-test\"}";
    if(development_only) {
        manifest << ",\n"
                 << "  \"development_only\": true,\n"
                 << "  \"release_class\": \"DEVELOPMENT_ONLY\"\n";
    } else {
        manifest << "\n";
    }
    manifest << "}\n";
}

int main()
{
    const char *manifest_path = "/tmp/k230_xdfu_host.manifest.json";
    const char *image_path = "/tmp/k230_xdfu_host.image.bin";
    const char *state_path = "/tmp/k230_xdfu_host.state";
    const std::string image = "signed-mcuboot-image-for-host-test";
    write_fixture(manifest_path, image_path, image);

    k230_nrf9151_xdfu_config_t config;
    k230_nrf9151_xdfu_config_init(&config);
    config.manifest_path = manifest_path;
    config.package_path = image_path;
    config.expected_product_id = "t-display-k230";
    config.expected_hardware_id = 91;
    config.current_monotonic_version = 1;
    config.allowed_signature_key_id = "release-2026";
    config.signature_key_material = "fixture-signing-key";
    config.state_path = state_path;
    config.block_size = 8;
    config.max_retries = 3;
    config.reboot_wait_ms = 0;
    config.reboot_timeout_ms = 1000;
    config.total_timeout_ms = 5000;

    k230_nrf9151_xdfu_manifest_t manifest;
    k230_nrf9151_xdfu_status_t status;
    assert(k230_nrf9151_xdfu_verify_package(&config, &manifest, &status) == 0);
    assert(status.error == K230_NRF9151_XDFU_OK);

    /* A public-key path is not an HMAC secret. This catches the device-side
     * regression where test-key.pub was passed directly to HMAC(). */
    k230_nrf9151_xdfu_config_t rejected = config;
    rejected.signature_key_material = "/etc/k230/nrf9151/test-key.pub";
    assert(k230_nrf9151_xdfu_verify_package(&rejected, &manifest, &status) != 0);
    assert(status.error == K230_NRF9151_XDFU_ERR_SIGNATURE_INVALID);

    rejected.expected_product_id = "other-product";
    assert(k230_nrf9151_xdfu_verify_package(&rejected, &manifest, &status) != 0);
    assert(status.error == K230_NRF9151_XDFU_ERR_PRODUCT_MISMATCH);
    rejected = config;
    rejected.expected_hardware_id = 92;
    assert(k230_nrf9151_xdfu_verify_package(&rejected, &manifest, &status) != 0);
    assert(status.error == K230_NRF9151_XDFU_ERR_HARDWARE_MISMATCH);
    rejected = config;
    rejected.current_monotonic_version = 2;
    assert(k230_nrf9151_xdfu_verify_package(&rejected, &manifest, &status) != 0);
    assert(status.error == K230_NRF9151_XDFU_ERR_VERSION);
    k230_nrf9151_xdfu_context_t *context = nullptr;
    {
        /* Equal version and counter are rejected during prepare. The run
         * contract must therefore leave the modem untouched, including when
         * a stale XDFU state file names the same attempted target. */
        write_fixture(manifest_path, image_path, image, "release-2026", false,
                      "2.0.4", 14);
        config.current_monotonic_version = 14;
        std::ofstream stale_state(state_path);
        stale_state << "{\"state\":\"failed\",\"version_counter\":14,"
                       "\"target_version\":\"2.0.4\"}\n";
        stale_state.close();
        context = nrf9151_update_prepare(&config);
        assert(context != nullptr);
        assert(nrf9151_update_status(context)->error ==
               K230_NRF9151_XDFU_ERR_VERSION);
        MockTransport same_version_mock;
        const k230_nrf9151_xdfu_transport_t same_version_transport = {
            &same_version_mock, mock_open, mock_close, mock_write, mock_read,
            mock_sleep
        };
        assert(nrf9151_update_run(context, &same_version_transport, nullptr) != 0);
        const auto *same_status = nrf9151_update_status(context);
        assert(same_status->bytes_sent == 0U);
        assert(same_version_mock.init_calls == 0U);
        assert(same_version_mock.write_calls == 0U);
        assert(same_version_mock.image.empty());
        nrf9151_update_destroy(context);
        config.current_monotonic_version = 1;
    }
    rejected = config;
    rejected.manifest_path = "/tmp/k230_xdfu_host.missing.json";
    assert(k230_nrf9151_xdfu_verify_package(&rejected, &manifest, &status) != 0);
    assert(status.error == K230_NRF9151_XDFU_ERR_MANIFEST);
    {
        std::ofstream corrupt(image_path, std::ios::binary | std::ios::trunc);
        corrupt << std::string(image.size(), 'x');
    }
    assert(k230_nrf9151_xdfu_verify_package(&config, &manifest, &status) != 0);
    assert(status.error == K230_NRF9151_XDFU_ERR_PACKAGE_HASH);
    write_fixture(manifest_path, image_path, image);

    context = nrf9151_update_prepare(&config);
    assert(context != nullptr);
    MockTransport mock;
    const k230_nrf9151_xdfu_transport_t transport = {
        &mock, mock_open, mock_close, mock_write, mock_read, mock_sleep
    };
    const int run_result = nrf9151_update_run(context, &transport, nullptr);
    if(run_result != 0) {
        const auto *failed = nrf9151_update_status(context);
        std::fprintf(stderr, "run failed state=%s error=%s detail=%s\n",
                     k230_nrf9151_xdfu_state_string(failed->state),
                     k230_nrf9151_xdfu_error_string(failed->error),
                     failed->detail);
    }
    assert(run_result == 0);
    status = *nrf9151_update_status(context);
    assert(status.state == K230_NRF9151_XDFU_CONFIRMED);
    assert(status.bytes_sent == image.size());
    assert(mock.flow_control == 0U);
    assert(mock.block_count == (image.size() + 7U) / 8U);
    assert(std::string(mock.accepted_image.begin(), mock.accepted_image.end()) == image);
    nrf9151_update_destroy(context);

    std::ifstream persisted(state_path);
    std::string state_text((std::istreambuf_iterator<char>(persisted)),
                           std::istreambuf_iterator<char>());
    assert(state_text.find("\"state\":\"confirmed\"") != std::string::npos);

    const char *dev_manifest = "/tmp/k230_xdfu_host.development.json";
    {
        std::ifstream input(manifest_path);
        std::string text((std::istreambuf_iterator<char>(input)),
                         std::istreambuf_iterator<char>());
        const std::string marker = "  \"schema\": 1,\n";
        const size_t pos = text.find(marker);
        assert(pos != std::string::npos);
        text.insert(pos + marker.size(), "  \"development_only\": true,\n");
        std::ofstream output(dev_manifest);
        output << text;
    }
    config.manifest_path = dev_manifest;
    config.dry_run = 1;
    context = nrf9151_update_prepare(&config);
    assert(context != nullptr);
    assert(nrf9151_update_status(context)->error == K230_NRF9151_XDFU_OK);
    assert(nrf9151_update_run(context, nullptr, nullptr) == 0);
    assert(nrf9151_update_status(context)->state == K230_NRF9151_XDFU_DRY_RUN);
    nrf9151_update_destroy(context);

    config.dry_run = 0;
    context = nrf9151_update_prepare(&config);
    assert(context != nullptr);
    assert(nrf9151_update_status(context)->error ==
           K230_NRF9151_XDFU_ERR_DEVELOPMENT_ONLY);
    nrf9151_update_destroy(context);

    config.manifest_path = manifest_path;
    context = nrf9151_update_prepare(&config);
    assert(context != nullptr);
    MockTransport cancel_mock;
    const k230_nrf9151_xdfu_transport_t cancel_transport = {
        &cancel_mock, mock_open, mock_close, mock_write, mock_read, mock_sleep
    };
    k230_nrf9151_xdfu_callbacks_t cancel_callbacks{};
    cancel_callbacks.cancel = cancel_immediately;
    assert(nrf9151_update_run(context, &cancel_transport,
                              &cancel_callbacks) != 0);
    assert(nrf9151_update_status(context)->state ==
           K230_NRF9151_XDFU_CANCELLED);
    nrf9151_update_destroy(context);

    context = nrf9151_update_prepare(&config);
    assert(context != nullptr);
    MockTransport failed_mock;
    failed_mock.healthy = false;
    const k230_nrf9151_xdfu_transport_t failed_transport = {
        &failed_mock, mock_open, mock_close, mock_write, mock_read, mock_sleep
    };
    config.reboot_timeout_ms = 1;
    assert(nrf9151_update_run(context, &failed_transport, nullptr) != 0);
    assert(nrf9151_update_status(context)->state == K230_NRF9151_XDFU_REVERTED);
    nrf9151_update_destroy(context);

    config.manifest_path = manifest_path;
    config.allowed_signature_key_id = "wrong-key";
    context = nrf9151_update_prepare(&config);
    assert(nrf9151_update_status(context)->error == K230_NRF9151_XDFU_ERR_SIGNATURE_KEY);
    nrf9151_update_destroy(context);

    std::remove(manifest_path);
    std::remove(dev_manifest);
    std::remove(image_path);
    std::remove(state_path);
    std::remove((std::string(state_path) + ".tmp").c_str());
    std::puts("PASS nrf9151 xdfu host simulation, retry, identity and hash gates");
    return 0;
}
