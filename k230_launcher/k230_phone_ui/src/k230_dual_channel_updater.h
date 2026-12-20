#ifndef K230_DUAL_CHANNEL_UPDATER_H
#define K230_DUAL_CHANNEL_UPDATER_H

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace k230::dual_update {

enum class Channel {
    Nrf52840,
    Nrf9151,
};

enum class ProviderKind {
    Mtp,
    GithubRelease,
};

enum class VerifyCode {
    Ok = 0,
    InvalidArgument,
    ManifestUnreadable,
    PackageMissing,
    PackageSizeMismatch,
    HashMismatch,
    SignatureMissing,
    SignatureRejected,
    ProductMismatch,
    HardwareMismatch,
    ChannelMismatch,
    ImageTypeMismatch,
    VersionNotNewer,
    VersionMalformed,
    DevelopmentOnly,
};

enum class UpdateState {
    Idle = 0,
    Discovering,
    Validating,
    Ready,
    Running,
    FallbackPending,
    Confirmed,
    Failed,
    RolledBack,
};

struct PackageMetadata {
    unsigned schema = 1;
    Channel channel = Channel::Nrf52840;
    std::string product_id;
    int hardware_id = -1;
    std::string image_type;
    std::string version;
    std::uint64_t version_counter = 0;
    std::uint64_t image_size = 0;
    std::string sha256;
    std::string signature_algorithm;
    std::string signature_key_id;
    std::string signature_value;
    std::string image_name;
    std::string build_commit;
    bool development_only = false;
};

struct PackageArtifact {
    std::string id;
    ProviderKind provider = ProviderKind::Mtp;
    std::string source_uri;
    std::string manifest_path;
    std::string package_path;
    PackageMetadata metadata;
};

struct DiscoveryRequest {
    Channel channel = Channel::Nrf52840;
    std::string product_id;
    int hardware_id = -1;
    std::string min_version;
    std::uint64_t min_counter = 0;
};

class PackageProvider {
public:
    virtual ~PackageProvider() = default;
    virtual ProviderKind kind() const = 0;
    virtual bool discover(const DiscoveryRequest &request,
                          std::vector<PackageArtifact> *artifacts,
                          std::string *error) const = 0;
};

/* MTP and GitHub providers intentionally share the same local fixture
 * contract. Production transport code can mount/download into the root and
 * keep this host layer independent from libmtp, HTTP and credentials. */
class MtpPackageProvider final : public PackageProvider {
public:
    explicit MtpPackageProvider(std::string mounted_root);
    ProviderKind kind() const override;
    bool discover(const DiscoveryRequest &request,
                  std::vector<PackageArtifact> *artifacts,
                  std::string *error) const override;

private:
    std::string root_;
};

class GithubReleaseProvider final : public PackageProvider {
public:
    explicit GithubReleaseProvider(std::string release_root);
    ProviderKind kind() const override;
    bool discover(const DiscoveryRequest &request,
                  std::vector<PackageArtifact> *artifacts,
                  std::string *error) const override;

private:
    std::string root_;
};

struct TargetPolicy {
    Channel channel = Channel::Nrf52840;
    std::string product_id;
    int hardware_id = -1;
    std::string image_type;
    std::string minimum_version;
    std::uint64_t current_counter = 0;
    std::string allowed_signature_key_id;
    bool require_signature = true;
    bool allow_development_only = false;
};

using SignatureVerifier = bool (*)(const PackageMetadata &, void *user);

struct VerifyResult {
    VerifyCode code = VerifyCode::Ok;
    std::string detail;
    std::string digest;
};

VerifyResult verify_artifact(const PackageArtifact &artifact,
                             const TargetPolicy &policy,
                             SignatureVerifier signature_verifier = nullptr,
                             void *signature_user = nullptr);

struct ChannelResult {
    bool success = false;
    bool rollback_attempted = false;
    bool rollback_success = false;
    std::string detail;
};

class ChannelUpdater {
public:
    virtual ~ChannelUpdater() = default;
    virtual Channel channel() const = 0;
    virtual ChannelResult update(const PackageArtifact &artifact) = 0;
    virtual ChannelResult rollback(const PackageArtifact &artifact) = 0;
};

/* These adapters keep the host contract independent from serial, MTP and
 * modem libraries. Existing nRF52840 DFU and nRF9151 XDFU code supplies the
 * callbacks when the application wires the contract to a device. */
using ChannelOperation = ChannelResult (*)(const PackageArtifact &artifact,
                                           void *user);

class Nrf52840DfuAdapter final : public ChannelUpdater {
public:
    Nrf52840DfuAdapter(ChannelOperation update, ChannelOperation rollback,
                       void *user = nullptr);
    Channel channel() const override;
    ChannelResult update(const PackageArtifact &artifact) override;
    ChannelResult rollback(const PackageArtifact &artifact) override;

private:
    ChannelOperation update_ = nullptr;
    ChannelOperation rollback_ = nullptr;
    void *user_ = nullptr;
};

class Nrf9151XdfuAdapter final : public ChannelUpdater {
public:
    Nrf9151XdfuAdapter(ChannelOperation update, ChannelOperation rollback,
                       void *user = nullptr);
    Channel channel() const override;
    ChannelResult update(const PackageArtifact &artifact) override;
    ChannelResult rollback(const PackageArtifact &artifact) override;

private:
    ChannelOperation update_ = nullptr;
    ChannelOperation rollback_ = nullptr;
    void *user_ = nullptr;
};

struct UpdateRequest {
    TargetPolicy primary_policy;
    TargetPolicy fallback_policy;
    const PackageProvider *primary_provider = nullptr;
    const PackageProvider *fallback_provider = nullptr;
    ChannelUpdater *primary_updater = nullptr;
    ChannelUpdater *fallback_updater = nullptr;
    bool allow_fallback = true;
};

struct UpdateStatus {
    UpdateState state = UpdateState::Idle;
    Channel active_channel = Channel::Nrf52840;
    VerifyCode verify_code = VerifyCode::Ok;
    bool used_fallback = false;
    bool rollback_attempted = false;
    bool rollback_success = false;
    std::string detail;
    std::string primary_artifact_id;
    std::string fallback_artifact_id;
};

class DualChannelUpdater {
public:
    explicit DualChannelUpdater(SignatureVerifier verifier = nullptr,
                                void *verifier_user = nullptr);

    const UpdateStatus &status() const;
    bool run(const UpdateRequest &request);
    bool rollback_active();

private:
    SignatureVerifier verifier_ = nullptr;
    void *verifier_user_ = nullptr;
    UpdateStatus status_;
    PackageArtifact primary_;
    PackageArtifact fallback_;
    ChannelUpdater *active_updater_ = nullptr;
};

const char *channel_name(Channel channel);
const char *provider_name(ProviderKind provider);
const char *verify_code_name(VerifyCode code);
const char *update_state_name(UpdateState state);

} // namespace k230::dual_update

#endif
