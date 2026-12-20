#include "ui_nrf9151_mtp_upgrade.h"

#include "k230_dual_channel_updater.h"
#include "k230_nrf9151_xdfu.h"
#include "ui_common.h"
#include "ui_i18n.h"
#include "ui_nrf9151_manager.h"

#include <lvgl/lvgl.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cstdint>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

using k230::dual_update::DiscoveryRequest;
using k230::dual_update::MtpPackageProvider;
using k230::dual_update::PackageArtifact;
using k230::dual_update::PackageMetadata;
using k230::dual_update::Channel;

namespace {

constexpr const char *kMtpRoot = "/root/nrf9151/firmware";
constexpr const char *kStatePath = "/tmp/k230_nrf9151_xdfu.state";
constexpr const char *kProductId = "t-display-k230";
constexpr int kHardwareId = 91;
constexpr const char *kSignatureKeyId = "production-key";
constexpr const char *kSignatureKeyMaterial =
    "/etc/k230/nrf9151/production-ed25519.pub";
constexpr const char *kDevelopmentSignatureKeyId = "test-key";
constexpr const char *kDevelopmentSignatureKeyMaterial =
    "/etc/k230/nrf9151/test-key.pub";
/* sim-hmac-sha256 is a host/demo fixture algorithm.  Its material is the
 * explicit fixture secret, never the path to the Ed25519 public key. */
constexpr const char *kDevelopmentSignatureSecret = "fixture-signing-key";

/* The field UI has one update action and no user-facing development-mode
 * switch.  A development package is eligible for the authorized field
 * validation flow only when it uses the explicit fixture contract.  Packages
 * that merely claim DEVELOPMENT_ONLY, or use another key/algorithm, continue
 * to fail with error 27 before UART access. */
static bool field_update_policy_allows(const PackageArtifact &artifact)
{
    return artifact.metadata.development_only &&
           artifact.metadata.product_id == kProductId &&
           artifact.metadata.hardware_id == kHardwareId &&
           artifact.metadata.signature_key_id == kDevelopmentSignatureKeyId &&
           artifact.metadata.signature_algorithm == "sim-hmac-sha256";
}

std::mutex g_lock;
lv_timer_t *g_timer = nullptr;
lv_obj_t *g_manifest = nullptr;
lv_obj_t *g_status = nullptr;
lv_obj_t *g_detail = nullptr;
lv_obj_t *g_progress = nullptr;
lv_obj_t *g_percent = nullptr;
lv_obj_t *g_start = nullptr;
PackageArtifact g_artifact;
bool g_have_artifact = false;
bool g_update_allowed = false;
bool g_running = false;
bool g_cancel_requested = false;
int g_progress_value = 0;
std::string g_status_text = "Discovering update package";
std::string g_detail_text = "";
k230_nrf9151_xdfu_context_t *g_context = nullptr;

struct DeviceVersion {
    bool available = false;
    std::string version;
    std::uint64_t counter = 0;
};

static const char *stage_label(k230_nrf9151_xdfu_state_t state)
{
    switch(state) {
    case K230_NRF9151_XDFU_PREFLIGHT:
    case K230_NRF9151_XDFU_LOCKED:
        return "Checking package";
    case K230_NRF9151_XDFU_INITIALIZING:
    case K230_NRF9151_XDFU_WRITING:
        return "Transferring firmware";
    case K230_NRF9151_XDFU_APPLYING:
        return "Applying firmware";
    case K230_NRF9151_XDFU_REBOOTING:
        return "Restarting nRF9151";
    case K230_NRF9151_XDFU_HEALTHCHECK:
        return "Confirming update";
    case K230_NRF9151_XDFU_CONFIRMED:
        return "Update confirmed";
    case K230_NRF9151_XDFU_CANCELLED:
        return "Update cancelled";
    case K230_NRF9151_XDFU_REVERTED:
        return "Update rolled back";
    case K230_NRF9151_XDFU_RECOVERY_REQUIRED:
        return "Recovery required";
    case K230_NRF9151_XDFU_FAILED:
        return "Update failed";
    default:
        return "Updating nRF9151";
    }
}

static std::string terminal_detail(const k230_nrf9151_xdfu_status_t &status)
{
    std::string detail = std::string(ui_tr("Stage")) + ": " +
                         (status.stage[0] ? status.stage : "unknown");
    detail += "\n" + std::string(ui_tr("Error code")) + ": " +
              std::to_string(static_cast<int>(status.error));
    detail += " (" +
              std::string(k230_nrf9151_xdfu_error_string(status.error)) + "): " +
              (status.detail[0] ? status.detail : "unknown error");
    return detail;
}

static void set_status(const std::string &text, const std::string &detail = {})
{
    std::lock_guard<std::mutex> guard(g_lock);
    g_status_text = text;
    g_detail_text = detail;
}

static bool parse_device_version(const char *text, DeviceVersion *result)
{
    if(!text || !result) return false;
    const std::string application_version(text);
    const size_t plus = application_version.rfind('+');
    if(plus == std::string::npos || plus == 0U ||
       plus + 1U >= application_version.size()) return false;
    for(size_t i = plus + 1U; i < application_version.size(); i++) {
        if(application_version[i] < '0' || application_version[i] > '9') {
            return false;
        }
    }
    char *end = nullptr;
    const unsigned long long counter = std::strtoull(
        application_version.c_str() + plus + 1U, &end, 10);
    if(end != application_version.c_str() + application_version.size()) {
        return false;
    }
    result->available = true;
    result->version = application_version.substr(0, plus);
    result->counter = static_cast<std::uint64_t>(counter);
    return true;
}

static DeviceVersion read_live_device_version()
{
    k230_nrf9151_status_t status;
    DeviceVersion result;
    /* The manager cache is refreshed from AT#XDFUSTATUS. The XDFU state file
     * records attempted targets and is deliberately never used as a device
     * version source, so a stale failed/reverted state cannot make a package
     * look newer than the modem that is actually running. */
    if(k230_nrf9151_read_status(&status, 35) != 0 ||
       std::strcmp(status.application_version_source,
                   "XDFUSTATUS.application") != 0) {
        return result;
    }
    (void)parse_device_version(status.application_version, &result);
    return result;
}

static std::string package_version_label(const PackageMetadata &metadata)
{
    return metadata.version + "+" +
           std::to_string(metadata.version_counter);
}

static std::string base_version(const std::string &version)
{
    const size_t plus = version.find('+');
    return version.substr(0, plus == std::string::npos ? std::string::npos : plus);
}

static bool package_matches_device(const PackageArtifact &artifact,
                                   const DeviceVersion &device)
{
    return artifact.metadata.version_counter == device.counter &&
           base_version(artifact.metadata.version) ==
               base_version(device.version);
}

static void scan_packages()
{
    set_status("Discovering update package", "Scanning MTP storage");
    const DeviceVersion device = read_live_device_version();
    if(!device.available) {
        std::lock_guard<std::mutex> guard(g_lock);
        g_have_artifact = false;
        g_update_allowed = false;
        g_artifact = PackageArtifact{};
        g_status_text = "Update unavailable";
        g_detail_text =
            "Live nRF9151 application version and counter are unavailable. "
            "Refresh device status before updating.";
        return;
    }
    DiscoveryRequest request;
    request.channel = Channel::Nrf9151;
    request.product_id = kProductId;
    request.hardware_id = kHardwareId;
    /* Discover all matching manifests so an equal-counter package can be
     * shown as explicitly rejected instead of being presented as ready. */
    request.min_counter = 0;
    request.min_version = "0.0.0";
    MtpPackageProvider provider(kMtpRoot);
    std::vector<PackageArtifact> artifacts;
    std::string error;
    const bool provider_ok = provider.discover(request, &artifacts, &error);
    std::lock_guard<std::mutex> guard(g_lock);
    g_have_artifact = false;
    g_update_allowed = false;
    g_artifact = PackageArtifact{};
    for(const PackageArtifact &artifact : artifacts) {
        if(artifact.metadata.version_counter > device.counter) {
            g_artifact = artifact;
            g_have_artifact = true;
            g_update_allowed = true;
            break;
        }
    }
    if(g_have_artifact) {
        g_status_text = "Package discovered";
        g_detail_text = (g_artifact.metadata.development_only &&
                         !field_update_policy_allows(g_artifact)) ?
            "Development-only package is blocked by the device policy" :
            "Ready for package checks";
    } else {
        const PackageArtifact *same = nullptr;
        for(const PackageArtifact &artifact : artifacts) {
            if(package_matches_device(artifact, device)) {
                same = &artifact;
                break;
            }
        }
        if(same) {
            g_artifact = *same;
            g_have_artifact = true;
            g_status_text = "Update unavailable";
            g_detail_text = "Package " + package_version_label(same->metadata) +
                            " matches the installed nRF9151 version and counter " +
                            std::to_string(device.counter) + ". No upgrade was started.";
        } else {
            g_status_text = provider_ok ? "No compatible package" : "MTP scan failed";
            g_detail_text = error.empty() ?
                "Copy a newer signed package directory to /root/nrf9151/firmware" : error;
        }
    }
}

static int cancelled(void *)
{
    std::lock_guard<std::mutex> guard(g_lock);
    return g_cancel_requested ? 1 : 0;
}

static void progress(void *, size_t sent, size_t total)
{
    std::lock_guard<std::mutex> guard(g_lock);
    g_progress_value = total == 0 ? 0 : static_cast<int>((sent * 100U) / total);
}

static void status_update(void *, const k230_nrf9151_xdfu_status_t *status)
{
    if(!status) return;
    std::lock_guard<std::mutex> guard(g_lock);
    if(status->state == K230_NRF9151_XDFU_CONFIRMED ||
       status->state == K230_NRF9151_XDFU_FAILED ||
       status->state == K230_NRF9151_XDFU_REVERTED ||
       status->state == K230_NRF9151_XDFU_RECOVERY_REQUIRED ||
       status->state == K230_NRF9151_XDFU_CANCELLED) {
        g_status_text = stage_label(status->state);
        g_detail_text = terminal_detail(*status);
    } else {
        g_status_text = stage_label(status->state);
        g_detail_text = status->detail;
    }
    if(status->bytes_total > 0) {
        g_progress_value = static_cast<int>(
            (status->bytes_sent * 100U) / status->bytes_total);
    }
}

static void worker(bool dry_run)
{
    (void)dry_run;
    scan_packages();
    PackageArtifact artifact;
    DeviceVersion device;
    {
        std::lock_guard<std::mutex> guard(g_lock);
        artifact = g_artifact;
        device = read_live_device_version();
        if(!g_have_artifact || !g_update_allowed || !device.available) {
            g_running = false;
            app_request_fast_refresh();
            return;
        }
    }

    k230_nrf9151_xdfu_config_t config;
    k230_nrf9151_xdfu_config_init(&config);
    config.manifest_path = artifact.manifest_path.c_str();
    config.package_path = artifact.package_path.c_str();
    config.expected_product_id = kProductId;
    config.expected_hardware_id = kHardwareId;
    config.current_monotonic_version = device.counter;
    const bool development_package = artifact.metadata.development_only;
    config.allowed_signature_key_id = development_package ?
        kDevelopmentSignatureKeyId : kSignatureKeyId;
    if(development_package &&
       artifact.metadata.signature_algorithm == "sim-hmac-sha256") {
        config.signature_key_material = kDevelopmentSignatureSecret;
    } else {
        config.signature_key_material = development_package ?
            kDevelopmentSignatureKeyMaterial : kSignatureKeyMaterial;
    }
    config.state_path = kStatePath;
    config.manager_owner = "nrf9151-mtp-upgrade";
    config.dry_run = 0;
    config.allow_development_only =
        field_update_policy_allows(artifact) ? 1 : 0;

    k230_nrf9151_xdfu_context_t *context = nrf9151_update_prepare(&config);
    {
        std::lock_guard<std::mutex> guard(g_lock);
        g_context = context;
    }
    if(!context) {
        set_status("Update failed",
                   "Stage: preflight\nError code: 1 (invalid-manifest): "
                   "No XDFU context");
    } else {
        const k230_nrf9151_xdfu_status_t *status =
            nrf9151_update_status(context);
        if(status && status->error != K230_NRF9151_XDFU_OK) {
            std::lock_guard<std::mutex> guard(g_lock);
            g_status_text = "Update failed";
            g_detail_text = terminal_detail(*status);
        } else {
            k230_nrf9151_xdfu_callbacks_t callbacks{};
            callbacks.cancel = cancelled;
            callbacks.progress = progress;
            callbacks.status = status_update;
            int result = nrf9151_update_run(context, nullptr, &callbacks);
            status = nrf9151_update_status(context);
            if(result == 0 && status) {
                status_update(nullptr, status);
            } else if(status) {
                status_update(nullptr, status);
            } else {
                set_status("Update failed",
                           "Stage: unknown\nError code: 24 (state-error): "
                           "XDFU returned no status");
            }
        }
        nrf9151_update_destroy(context);
    }
    {
        std::lock_guard<std::mutex> guard(g_lock);
        g_context = nullptr;
        g_running = false;
    }
    app_request_fast_refresh();
}

static void start_event_cb(lv_event_t *event)
{
    (void)event;
    bool start = false;
    {
        std::lock_guard<std::mutex> guard(g_lock);
        if(g_running || !g_have_artifact) return;
        if(!g_update_allowed) {
            /* Discovery keeps an equal-version package visible so the user
             * can see why it was rejected. This guard repeats that decision
             * on the click path without opening UART or creating XDFU state. */
            g_status_text = "Update unavailable";
            if(g_detail_text.empty()) {
                g_detail_text = "The package is not newer than the installed "
                                "nRF9151 version and counter.";
            }
            return;
        }
        if(g_artifact.metadata.development_only &&
           !field_update_policy_allows(g_artifact)) {
            /* A preflight rejection is terminal before the worker starts.
             * Return immediately to the page so the readable error can be
             * inspected and the user can navigate away. */
            g_status_text = "Update failed";
            g_detail_text = "Stage: check\nError code: 27 (development-only): "
                            "Development-only packages are not available in the device UI";
            return;
        }
        g_running = true;
        g_cancel_requested = false;
        g_progress_value = 0;
        g_status_text = "Checking package";
        g_detail_text = "Validating manifest, signature, image size and SHA-256";
        start = true;
    }
    if(start) std::thread(worker, false).detach();
}

static void update_ui(lv_timer_t *)
{
    std::string status;
    std::string detail;
    int value;
    bool running;
    bool have;
    PackageArtifact artifact;
    {
        std::lock_guard<std::mutex> guard(g_lock);
        status = g_status_text;
        detail = g_detail_text;
        value = g_progress_value;
        running = g_running;
        have = g_have_artifact;
        artifact = g_artifact;
    }
    if(g_status) lv_label_set_text(g_status, ui_tr(status.c_str()));
    if(g_detail) lv_label_set_text(g_detail, ui_tr(detail.c_str()));
    if(g_manifest) {
        std::string text = have ?
            "product=" + artifact.metadata.product_id +
            "  hw=" + std::to_string(artifact.metadata.hardware_id) +
            "\nversion=" + artifact.metadata.version +
            "  counter=" + std::to_string(artifact.metadata.version_counter) +
            "\nsha256=" + artifact.metadata.sha256 +
            "\nkey=" + artifact.metadata.signature_key_id +
            (artifact.metadata.development_only ? "\nDEVELOPMENT_ONLY" : "") :
            detail;
        lv_label_set_text(g_manifest, text.c_str());
    }
    if(g_progress) lv_bar_set_value(g_progress, value, LV_ANIM_OFF);
    if(g_percent) {
        char text[24];
        std::snprintf(text, sizeof(text), "%d%%", value);
        lv_label_set_text(g_percent, text);
    }
    if(g_start) {
        if(running || !have) lv_obj_add_state(g_start, LV_STATE_DISABLED);
        else lv_obj_clear_state(g_start, LV_STATE_DISABLED);
    }
}

} // namespace

extern "C" {

void ui_nrf9151_mtp_upgrade_create(lv_obj_t *scr)
{
    ui_create_header(scr, "nRF9151 MTP upgrade");
    lv_obj_t *body = ui_page_body(scr, ui_page_top_y(154));
    /* The page body is a scroll panel.  Its LVGL width/content-width can be
     * transiently zero while the page is being assembled, which made the
     * safe-width fallback produce a 1188px child width and an x coordinate of
     * -594.  Use the same stable landscape panel geometry as the other pages.
     */
    const int width = ui_page_panel_width();
    const int x = ui_page_panel_x();
    const bool landscape = ui_is_landscape();
    const int detail_y = landscape ? 242 : 290;
    const int progress_y = landscape ? 300 : 348;
    const int action_y = landscape ? 364 : 416;
    const int action_width = landscape ? 373 : width;
    lv_obj_t *title = ui_label(body, "nRF9151 application XDFU",
                               &lv_font_montserrat_22, 0xF2F5F8);
    lv_obj_set_pos(title, x, 20);
    lv_obj_set_width(title, width);
    lv_obj_t *hint = ui_label(body,
        "Copy a manifest and image to /root/nrf9151/firmware with MTP.",
        &lv_font_montserrat_16, 0x9AA4AF);
    lv_obj_set_pos(hint, x, 58);
    lv_obj_set_width(hint, width);
    lv_label_set_long_mode(hint, LV_LABEL_LONG_WRAP);
    g_manifest = ui_label(body, "Scanning...", &lv_font_montserrat_16, 0xCBD5E1);
    lv_obj_set_pos(g_manifest, x, 108);
    lv_obj_set_width(g_manifest, width);
    lv_obj_set_height(g_manifest, landscape ? 112 : 142);
    lv_label_set_long_mode(g_manifest, LV_LABEL_LONG_WRAP);
    g_status = ui_label(body, "Discovering update package", &lv_font_montserrat_18,
                        0x25C281);
    lv_obj_set_pos(g_status, x, landscape ? 220 : 258);
    lv_obj_set_width(g_status, width);
    g_detail = ui_label(body, "Scanning MTP storage", &lv_font_montserrat_16,
                        0xCBD5E1);
    lv_obj_set_pos(g_detail, x, detail_y);
    lv_obj_set_width(g_detail, width);
    lv_obj_set_height(g_detail, 48);
    lv_label_set_long_mode(g_detail, LV_LABEL_LONG_WRAP);
    g_progress = lv_bar_create(body);
    lv_obj_set_pos(g_progress, x, progress_y);
    lv_obj_set_size(g_progress, width, 18);
    lv_bar_set_range(g_progress, 0, 100);
    g_percent = ui_label(body, "0%", &lv_font_montserrat_16, 0xF2F5F8);
    lv_obj_set_pos(g_percent, x + width - 48, progress_y + 24);
    /* The device page has one production action. Development/test, dry-run,
     * cancellation and package-management actions stay in host tools and
     * documentation, so they cannot be accidentally exposed on a field device. */
    g_start = ui_command_button(body, x, action_y, action_width,
                                "Update", 0x25C281);
    lv_obj_add_event_cb(g_start, start_event_cb, LV_EVENT_CLICKED, nullptr);

    bool running;
    {
        std::lock_guard<std::mutex> guard(g_lock);
        running = g_running;
        if(!running) {
            g_have_artifact = false;
            g_update_allowed = false;
            g_artifact = PackageArtifact{};
            g_cancel_requested = false;
            g_progress_value = 0;
            g_status_text = "Discovering update package";
            g_detail_text.clear();
        }
    }
    if(!running) scan_packages();
    g_timer = lv_timer_create(update_ui, 200, nullptr);
    update_ui(g_timer);
}

void ui_nrf9151_mtp_upgrade_cleanup(void)
{
    if(g_timer) {
        lv_timer_delete(g_timer);
        g_timer = nullptr;
    }
    g_manifest = nullptr;
    g_status = nullptr;
    g_detail = nullptr;
    g_progress = nullptr;
    g_percent = nullptr;
    g_start = nullptr;
}

int ui_nrf9151_mtp_upgrade_is_running(void)
{
    /* Kept for the existing main.c call site. Updates no longer own global
     * navigation, so this API must never report a page-wide lock. */
    return 0;
}

int ui_nrf9151_mtp_upgrade_input_locked(void)
{
    /* Input remains available while the Update button is disabled. */
    return 0;
}

} // extern "C"
