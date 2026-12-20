#include "k230_dual_channel_updater.h"

#include <openssl/sha.h>

#include <algorithm>
#include <array>
#include <cctype>
#include <cerrno>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <utility>

namespace fs = std::filesystem;

namespace k230::dual_update {
namespace {

static bool read_text(const fs::path &path, std::string *out)
{
    std::ifstream input(path, std::ios::binary);
    if(!input) return false;
    std::ostringstream content;
    content << input.rdbuf();
    *out = content.str();
    return true;
}

static bool json_value_start(const std::string &json, const char *key,
                             size_t *value)
{
    const std::string needle = std::string("\"") + key + "\"";
    size_t pos = 0;
    while((pos = json.find(needle, pos)) != std::string::npos) {
        size_t cursor = pos + needle.size();
        while(cursor < json.size() && std::isspace(
                  static_cast<unsigned char>(json[cursor]))) cursor++;
        if(cursor < json.size() && json[cursor] == ':') {
            cursor++;
            while(cursor < json.size() && std::isspace(
                      static_cast<unsigned char>(json[cursor]))) cursor++;
            *value = cursor;
            return true;
        }
        pos += needle.size();
    }
    return false;
}

static bool json_string(const std::string &json, const char *key,
                        std::string *value)
{
    size_t cursor;
    if(!json_value_start(json, key, &cursor) || cursor >= json.size() ||
       json[cursor] != '"') return false;
    cursor++;
    value->clear();
    while(cursor < json.size()) {
        char ch = json[cursor++];
        if(ch == '"') return true;
        if(ch != '\\') {
            value->push_back(ch);
            continue;
        }
        if(cursor >= json.size()) return false;
        ch = json[cursor++];
        switch(ch) {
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
                     std::uint64_t *value)
{
    size_t cursor;
    if(!json_value_start(json, key, &cursor)) return false;
    char *end = nullptr;
    errno = 0;
    unsigned long long parsed = std::strtoull(json.c_str() + cursor, &end, 10);
    if(errno || end == json.c_str() + cursor) return false;
    *value = static_cast<std::uint64_t>(parsed);
    return true;
}

static bool json_int(const std::string &json, const char *key, int *value)
{
    std::uint64_t parsed;
    if(!json_u64(json, key, &parsed) || parsed > 0x7fffffffU) return false;
    *value = static_cast<int>(parsed);
    return true;
}

static bool json_bool(const std::string &json, const char *key, bool *value)
{
    size_t cursor;
    if(!json_value_start(json, key, &cursor)) return false;
    if(json.compare(cursor, 4, "true") == 0) {
        *value = true;
        return true;
    }
    if(json.compare(cursor, 5, "false") == 0) {
        *value = false;
        return true;
    }
    return false;
}

static std::string lower(std::string value)
{
    for(char &ch : value) ch = static_cast<char>(std::tolower(
        static_cast<unsigned char>(ch)));
    return value;
}

static bool valid_hex(const std::string &value)
{
    if(value.size() != 64U) return false;
    return std::all_of(value.begin(), value.end(), [](char ch) {
        return std::isxdigit(static_cast<unsigned char>(ch)) != 0;
    });
}

static std::string sha256_file(const fs::path &path, bool *ok)
{
    std::ifstream input(path, std::ios::binary);
    SHA256_CTX context;
    SHA256_Init(&context);
    std::array<unsigned char, 16384> buffer{};
    while(input) {
        input.read(reinterpret_cast<char *>(buffer.data()), buffer.size());
        const std::streamsize count = input.gcount();
        if(count > 0) SHA256_Update(&context, buffer.data(),
                                    static_cast<size_t>(count));
    }
    if(!input.eof()) {
        *ok = false;
        return {};
    }
    unsigned char digest[SHA256_DIGEST_LENGTH];
    SHA256_Final(digest, &context);
    std::string result(64, '0');
    for(size_t i = 0; i < SHA256_DIGEST_LENGTH; i++) {
        std::snprintf(&result[i * 2U], 3, "%02x", digest[i]);
    }
    *ok = true;
    return result;
}

static bool semver_at_least(const std::string &actual,
                            const std::string &minimum)
{
    if(minimum.empty()) return true;
    auto parse = [](const std::string &text, std::array<unsigned long, 3> *v) {
        std::stringstream stream(text);
        char dot;
        for(size_t i = 0; i < 3; i++) {
            if(!(stream >> (*v)[i])) return false;
            if(i != 2 && (!(stream >> dot) || dot != '.')) return false;
        }
        stream >> std::ws;
        return stream.eof();
    };
    std::array<unsigned long, 3> a{}, b{};
    if(!parse(actual, &a) || !parse(minimum, &b)) return false;
    return a >= b;
}

static VerifyResult fail(VerifyCode code, const std::string &detail)
{
    VerifyResult result;
    result.code = code;
    result.detail = detail;
    return result;
}

static bool parse_metadata(const fs::path &manifest_path,
                           PackageMetadata *metadata, std::string *error)
{
    std::string json;
    if(!read_text(manifest_path, &json)) {
        *error = "manifest unreadable";
        return false;
    }
    std::string channel;
    if(json_string(json, "channel", &channel)) {
        channel = lower(channel);
        if(channel == "nrf9151" || channel == "nrf91") {
            metadata->channel = Channel::Nrf9151;
        } else if(channel != "nrf52840" && channel != "nrf52") {
            *error = "unsupported channel";
            return false;
        }
    } else {
        *error = "manifest missing channel";
        return false;
    }
    std::uint64_t number;
    if(json_u64(json, "schema", &number)) metadata->schema = number;
    if(!json_string(json, "product_id", &metadata->product_id) ||
       !json_string(json, "image_type", &metadata->image_type)) {
        *error = "manifest missing target fields";
        return false;
    }
    /* nRF52840 fixtures use a flat version string. The nRF9151 manifest
     * contract nests the semver and image file under objects. The small
     * reader intentionally accepts both forms without binding this host
     * layer to a JSON library. */
    if(!json_string(json, "version", &metadata->version) &&
       !json_string(json, "semver", &metadata->version)) {
        *error = "manifest missing version";
        return false;
    }
    if(!json_string(json, "sha256", &metadata->sha256)) {
        *error = "manifest missing image hash";
        return false;
    }
    (void)json_string(json, "image", &metadata->image_name);
    if(metadata->image_name.empty()) (void)json_string(json, "file",
                                                        &metadata->image_name);
    if(json_int(json, "hardware_id", &metadata->hardware_id)) {}
    if(json_u64(json, "counter", &number) ||
       json_u64(json, "version_counter", &number)) metadata->version_counter = number;
    if(json_u64(json, "size", &number) ||
       json_u64(json, "image_size", &number)) metadata->image_size = number;
    if(!json_string(json, "algorithm", &metadata->signature_algorithm))
        (void)json_string(json, "signature_algorithm",
                          &metadata->signature_algorithm);
    if(!json_string(json, "key_id", &metadata->signature_key_id))
        (void)json_string(json, "signature_key_id", &metadata->signature_key_id);
    if(!json_string(json, "value", &metadata->signature_value))
        (void)json_string(json, "signature_value", &metadata->signature_value);
    if(metadata->build_commit.empty())
        (void)json_string(json, "commit", &metadata->build_commit);
    if(metadata->build_commit.empty())
        (void)json_string(json, "build_commit", &metadata->build_commit);
    if(metadata->image_name.empty()) metadata->image_name = manifest_path.filename().string();
    bool development_only = false;
    if(json_bool(json, "development_only", &development_only)) {
        metadata->development_only = development_only;
    }
    std::string release_class;
    if(json_string(json, "release_class", &release_class) &&
       lower(release_class) == "development_only") {
        metadata->development_only = true;
    }
    /* Older nRF9151 MTP manifests classify the package with the distribution
     * field only. Preserve the explicit development/test contract so the UI
     * selects the test-key fixture verifier instead of the production key. */
    std::string distribution;
    if(json_string(json, "distribution", &distribution) &&
       lower(distribution) == "development_only") {
        metadata->development_only = true;
    }
    return true;
}

static bool load_candidate(const fs::path &manifest_path,
                           ProviderKind provider,
                           const DiscoveryRequest &request,
                           PackageArtifact *artifact)
{
    PackageMetadata metadata;
    std::string error;
    if(!parse_metadata(manifest_path, &metadata, &error)) return false;
    if(metadata.channel != request.channel ||
       metadata.product_id != request.product_id ||
       (request.hardware_id >= 0 && metadata.hardware_id >= 0 &&
        metadata.hardware_id != request.hardware_id) ||
       metadata.version_counter < request.min_counter ||
       !semver_at_least(metadata.version, request.min_version)) return false;
    fs::path package = manifest_path.parent_path() / metadata.image_name;
    if(!fs::exists(package)) {
        package = manifest_path.parent_path() / "package.bin";
    }
    if(!fs::exists(package)) return false;
    artifact->id = manifest_path.stem().string();
    artifact->provider = provider;
    artifact->source_uri = manifest_path.string();
    artifact->manifest_path = manifest_path.string();
    artifact->package_path = package.string();
    artifact->metadata = std::move(metadata);
    return true;
}

static bool discover_root(const fs::path &root, ProviderKind provider,
                          const DiscoveryRequest &request,
                          std::vector<PackageArtifact> *artifacts,
                          std::string *error)
{
    if(!fs::exists(root)) {
        *error = "provider root does not exist";
        return false;
    }
    for(const fs::directory_entry &entry : fs::recursive_directory_iterator(root)) {
        if(!entry.is_regular_file() || entry.path().extension() != ".json") continue;
        PackageArtifact artifact;
        if(load_candidate(entry.path(), provider, request, &artifact)) {
            artifacts->push_back(std::move(artifact));
        }
    }
    std::sort(artifacts->begin(), artifacts->end(), [](const auto &a, const auto &b) {
        if(a.metadata.version_counter != b.metadata.version_counter)
            return a.metadata.version_counter > b.metadata.version_counter;
        return a.metadata.version > b.metadata.version;
    });
    return true;
}

} // namespace

const char *channel_name(Channel channel)
{
    return channel == Channel::Nrf9151 ? "nrf9151" : "nrf52840";
}

const char *provider_name(ProviderKind provider)
{
    return provider == ProviderKind::GithubRelease ? "github-release" : "mtp";
}

const char *verify_code_name(VerifyCode code)
{
    switch(code) {
    case VerifyCode::Ok: return "ok";
    case VerifyCode::InvalidArgument: return "invalid-argument";
    case VerifyCode::ManifestUnreadable: return "manifest-unreadable";
    case VerifyCode::PackageMissing: return "package-missing";
    case VerifyCode::PackageSizeMismatch: return "package-size-mismatch";
    case VerifyCode::HashMismatch: return "hash-mismatch";
    case VerifyCode::SignatureMissing: return "signature-missing";
    case VerifyCode::SignatureRejected: return "signature-rejected";
    case VerifyCode::ProductMismatch: return "product-mismatch";
    case VerifyCode::HardwareMismatch: return "hardware-mismatch";
    case VerifyCode::ChannelMismatch: return "channel-mismatch";
    case VerifyCode::ImageTypeMismatch: return "image-type-mismatch";
    case VerifyCode::VersionNotNewer: return "version-not-newer";
    case VerifyCode::VersionMalformed: return "version-malformed";
    case VerifyCode::DevelopmentOnly: return "development-only";
    }
    return "unknown";
}

const char *update_state_name(UpdateState state)
{
    switch(state) {
    case UpdateState::Idle: return "idle";
    case UpdateState::Discovering: return "discovering";
    case UpdateState::Validating: return "validating";
    case UpdateState::Ready: return "ready";
    case UpdateState::Running: return "running";
    case UpdateState::FallbackPending: return "fallback-pending";
    case UpdateState::Confirmed: return "confirmed";
    case UpdateState::Failed: return "failed";
    case UpdateState::RolledBack: return "rolled-back";
    }
    return "unknown";
}

MtpPackageProvider::MtpPackageProvider(std::string mounted_root)
    : root_(std::move(mounted_root)) {}
ProviderKind MtpPackageProvider::kind() const { return ProviderKind::Mtp; }
bool MtpPackageProvider::discover(const DiscoveryRequest &request,
                                  std::vector<PackageArtifact> *artifacts,
                                  std::string *error) const
{
    return discover_root(root_, kind(), request, artifacts, error);
}

GithubReleaseProvider::GithubReleaseProvider(std::string release_root)
    : root_(std::move(release_root)) {}
ProviderKind GithubReleaseProvider::kind() const
{
    return ProviderKind::GithubRelease;
}
bool GithubReleaseProvider::discover(const DiscoveryRequest &request,
                                     std::vector<PackageArtifact> *artifacts,
                                     std::string *error) const
{
    return discover_root(root_, kind(), request, artifacts, error);
}

namespace {
ChannelResult invoke_operation(ChannelOperation operation,
                               const PackageArtifact &artifact,
                               void *user,
                               const char *operation_name)
{
    if(!operation) {
        ChannelResult result;
        result.detail = std::string(operation_name) + " callback is not bound";
        return result;
    }
    return operation(artifact, user);
}
} // namespace

Nrf52840DfuAdapter::Nrf52840DfuAdapter(ChannelOperation update,
                                       ChannelOperation rollback, void *user)
    : update_(update), rollback_(rollback), user_(user) {}
Channel Nrf52840DfuAdapter::channel() const { return Channel::Nrf52840; }
ChannelResult Nrf52840DfuAdapter::update(const PackageArtifact &artifact)
{
    return invoke_operation(update_, artifact, user_, "nrf52840 update");
}
ChannelResult Nrf52840DfuAdapter::rollback(const PackageArtifact &artifact)
{
    return invoke_operation(rollback_, artifact, user_, "nrf52840 rollback");
}

Nrf9151XdfuAdapter::Nrf9151XdfuAdapter(ChannelOperation update,
                                       ChannelOperation rollback, void *user)
    : update_(update), rollback_(rollback), user_(user) {}
Channel Nrf9151XdfuAdapter::channel() const { return Channel::Nrf9151; }
ChannelResult Nrf9151XdfuAdapter::update(const PackageArtifact &artifact)
{
    return invoke_operation(update_, artifact, user_, "nrf9151 update");
}
ChannelResult Nrf9151XdfuAdapter::rollback(const PackageArtifact &artifact)
{
    return invoke_operation(rollback_, artifact, user_, "nrf9151 rollback");
}

VerifyResult verify_artifact(const PackageArtifact &artifact,
                             const TargetPolicy &policy,
                             SignatureVerifier signature_verifier,
                             void *signature_user)
{
    if(artifact.metadata.channel != policy.channel)
        return fail(VerifyCode::ChannelMismatch, "channel does not match target");
    if(artifact.metadata.product_id != policy.product_id)
        return fail(VerifyCode::ProductMismatch, "product does not match target");
    if(policy.hardware_id >= 0 && artifact.metadata.hardware_id != policy.hardware_id)
        return fail(VerifyCode::HardwareMismatch, "hardware does not match target");
    if(!policy.image_type.empty() && artifact.metadata.image_type != policy.image_type)
        return fail(VerifyCode::ImageTypeMismatch, "image type does not match target");
    if(artifact.metadata.development_only && !policy.allow_development_only)
        return fail(VerifyCode::DevelopmentOnly,
                    "DEVELOPMENT_ONLY package is blocked for production");
    if(artifact.metadata.version_counter <= policy.current_counter)
        return fail(VerifyCode::VersionNotNewer, "version counter is not newer");
    if(!semver_at_least(artifact.metadata.version, policy.minimum_version))
        return fail(VerifyCode::VersionMalformed, "version is below or malformed");
    if(!valid_hex(artifact.metadata.sha256))
        return fail(VerifyCode::ManifestUnreadable, "manifest hash is malformed");
    const fs::path package(artifact.package_path);
    if(!fs::exists(package)) return fail(VerifyCode::PackageMissing, "package is missing");
    bool hash_ok = false;
    VerifyResult result;
    result.digest = sha256_file(package, &hash_ok);
    if(!hash_ok) return fail(VerifyCode::PackageMissing, "package cannot be read");
    if(lower(result.digest) != lower(artifact.metadata.sha256))
        return fail(VerifyCode::HashMismatch, "package hash mismatch");
    if(artifact.metadata.image_size != 0 &&
       fs::file_size(package) != artifact.metadata.image_size)
        return fail(VerifyCode::PackageSizeMismatch, "package size mismatch");
    if(policy.require_signature && artifact.metadata.signature_value.empty())
        return fail(VerifyCode::SignatureMissing, "signature is missing");
    if(!policy.allowed_signature_key_id.empty() &&
       artifact.metadata.signature_key_id != policy.allowed_signature_key_id)
        return fail(VerifyCode::SignatureRejected, "signature key is not allow-listed");
    if(signature_verifier && !signature_verifier(artifact.metadata, signature_user))
        return fail(VerifyCode::SignatureRejected, "signature verifier rejected package");
    result.code = VerifyCode::Ok;
    result.detail = "verified";
    return result;
}

DualChannelUpdater::DualChannelUpdater(SignatureVerifier verifier,
                                       void *verifier_user)
    : verifier_(verifier), verifier_user_(verifier_user) {}

const UpdateStatus &DualChannelUpdater::status() const { return status_; }

bool DualChannelUpdater::run(const UpdateRequest &request)
{
    status_ = UpdateStatus{};
    status_.state = UpdateState::Discovering;
    std::vector<PackageArtifact> primary, fallback;
    std::string error;
    if(!request.primary_provider || !request.primary_updater ||
       (request.allow_fallback &&
        (!request.fallback_provider || !request.fallback_updater))) {
        status_.state = UpdateState::Failed;
        status_.detail = "both channel providers and updaters are required";
        status_.verify_code = VerifyCode::InvalidArgument;
        return false;
    }
    active_updater_ = nullptr;
    (void)request.primary_provider->discover(
        {request.primary_policy.channel, request.primary_policy.product_id,
         request.primary_policy.hardware_id,
         request.primary_policy.minimum_version,
         request.primary_policy.current_counter}, &primary, &error);
    if(request.allow_fallback) {
        (void)request.fallback_provider->discover(
            {request.fallback_policy.channel, request.fallback_policy.product_id,
             request.fallback_policy.hardware_id,
             request.fallback_policy.minimum_version,
             request.fallback_policy.current_counter}, &fallback, &error);
    }
    status_.state = UpdateState::Validating;
    auto verify_first = [&](const std::vector<PackageArtifact> &items,
                            const TargetPolicy &policy, PackageArtifact *chosen,
                            std::string *failure) {
        for(const auto &item : items) {
            VerifyResult result = verify_artifact(item, policy, verifier_, verifier_user_);
            if(result.code == VerifyCode::Ok) {
                *chosen = item;
                return true;
            }
            *failure = std::string(verify_code_name(result.code)) + ": " + result.detail;
            status_.verify_code = result.code;
        }
        return false;
    };
    std::string primary_failure, fallback_failure;
    const bool primary_ready = verify_first(primary, request.primary_policy,
                                            &primary_, &primary_failure);
    if(primary_ready) status_.primary_artifact_id = primary_.id;
    if(!primary_ready && !request.allow_fallback) {
        status_.state = UpdateState::Failed;
        status_.detail = primary_failure.empty() ? "primary package unavailable" : primary_failure;
        return false;
    }
    status_.state = UpdateState::Ready;
    if(primary_ready) {
        status_.state = UpdateState::Running;
        active_updater_ = request.primary_updater;
        ChannelResult run_result = active_updater_->update(primary_);
        if(run_result.success) {
            status_.state = UpdateState::Confirmed;
            status_.active_channel = request.primary_policy.channel;
            status_.detail = run_result.detail;
            active_updater_ = nullptr;
            return true;
        }
        status_.rollback_attempted = run_result.rollback_attempted;
        status_.rollback_success = run_result.rollback_success;
        if(!request.allow_fallback) {
            status_.state = run_result.rollback_success ? UpdateState::RolledBack : UpdateState::Failed;
            status_.detail = run_result.detail;
            return false;
        }
    }
    status_.state = UpdateState::FallbackPending;
    if(!verify_first(fallback, request.fallback_policy, &fallback_, &fallback_failure)) {
        status_.state = status_.rollback_success ? UpdateState::RolledBack : UpdateState::Failed;
        status_.detail = fallback_failure.empty() ? primary_failure : fallback_failure;
        return false;
    }
    status_.fallback_artifact_id = fallback_.id;
    status_.used_fallback = true;
    status_.state = UpdateState::Running;
    active_updater_ = request.fallback_updater;
    ChannelResult fallback_result = active_updater_->update(fallback_);
    status_.active_channel = request.fallback_policy.channel;
    status_.state = fallback_result.success ? UpdateState::Confirmed : UpdateState::Failed;
    status_.detail = fallback_result.success ? fallback_result.detail :
        (fallback_result.detail.empty() ? "fallback update failed" : fallback_result.detail);
    status_.rollback_attempted = status_.rollback_attempted || fallback_result.rollback_attempted;
    status_.rollback_success = status_.rollback_success || fallback_result.rollback_success;
    if(fallback_result.success) active_updater_ = nullptr;
    return fallback_result.success;
}

bool DualChannelUpdater::rollback_active()
{
    if(!active_updater_) return false;
    PackageArtifact *artifact = active_updater_->channel() == Channel::Nrf9151 ?
        &fallback_ : &primary_;
    ChannelResult result = active_updater_->rollback(*artifact);
    status_.rollback_attempted = true;
    status_.rollback_success = result.success;
    status_.state = result.success ? UpdateState::RolledBack : UpdateState::Failed;
    status_.detail = result.detail;
    if(result.success) active_updater_ = nullptr;
    return result.success;
}

} // namespace k230::dual_update
