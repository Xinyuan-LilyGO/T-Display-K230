#include "k230_dual_channel_updater.h"

#include <openssl/sha.h>

#include <cassert>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>

namespace fs = std::filesystem;
using namespace k230::dual_update;

namespace {

std::string sha256_file(const fs::path &path)
{
    std::ifstream input(path, std::ios::binary);
    SHA256_CTX context;
    SHA256_Init(&context);
    char buffer[4096];
    while(input) {
        input.read(buffer, sizeof(buffer));
        const std::streamsize count = input.gcount();
        if(count > 0) SHA256_Update(&context, buffer,
                                    static_cast<size_t>(count));
    }
    unsigned char digest[SHA256_DIGEST_LENGTH];
    SHA256_Final(digest, &context);
    std::ostringstream result;
    result << std::hex;
    for(unsigned char byte : digest) {
        result.width(2);
        result.fill('0');
        result << static_cast<unsigned int>(byte);
    }
    return result.str();
}

void write_file(const fs::path &path, const std::string &contents)
{
    fs::create_directories(path.parent_path());
    std::ofstream output(path, std::ios::binary);
    output << contents;
    assert(output.good());
}

void write_nrf52840_fixture(const fs::path &root)
{
    const fs::path image = root / "nrf52840" / "firmware.zip";
    write_file(image, "nrf52840 fixture image v2026.12.18\n");
    const auto digest = sha256_file(image);
    std::ostringstream manifest;
    manifest << "{\n"
             << "  \"schema\": 1,\n"
             << "  \"channel\": \"nrf52840\",\n"
             << "  \"product_id\": \"k230-nrf52840\",\n"
             << "  \"hardware_id\": 52840,\n"
             << "  \"image_type\": \"application-zip\",\n"
             << "  \"version\": \"2026.12.18\",\n"
             << "  \"version_counter\": 8,\n"
             << "  \"image\": \"firmware.zip\",\n"
             << "  \"image_size\": " << fs::file_size(image) << ",\n"
             << "  \"sha256\": \"" << digest << "\",\n"
             << "  \"signature_algorithm\": \"fixture\",\n"
             << "  \"signature_key_id\": \"release-key\",\n"
             << "  \"signature_value\": \"fixture-signature\"\n"
             << "}\n";
    write_file(root / "nrf52840" / "release.json", manifest.str());
}

void write_nrf9151_fixture(const fs::path &root)
{
    const fs::path image = root / "nrf9151" / "application.bin";
    write_file(image, "nrf9151 fixture image 1.2.3\n");
    const auto digest = sha256_file(image);
    std::ostringstream manifest;
    manifest << "{\n"
             << "  \"schema\": 1,\n"
             << "  \"channel\": \"nrf9151\",\n"
             << "  \"product_id\": \"t-display-k230\",\n"
             << "  \"hardware_id\": 91,\n"
             << "  \"image_type\": \"application\",\n"
             << "  \"version\": {\"semver\": \"1.2.3\", \"counter\": 10},\n"
             << "  \"image\": {\"file\": \"application.bin\", \"size\": "
             << fs::file_size(image) << ", \"sha256\": \"" << digest << "\"},\n"
             << "  \"signature\": {\"algorithm\": \"fixture\", "
             << "\"key_id\": \"release-key\", \"value\": \"fixture-signature\"}\n"
             << "}\n";
    write_file(root / "nrf9151" / "release.json", manifest.str());
}

bool verify_fixture_signature(const PackageMetadata &metadata, void *)
{
    return metadata.signature_key_id == "release-key" &&
           metadata.signature_value == "fixture-signature";
}

ChannelResult callback_update(const PackageArtifact &, void *user)
{
    auto *calls = static_cast<int *>(user);
    (*calls)++;
    return {true, false, false, "callback update confirmed"};
}

ChannelResult callback_rollback(const PackageArtifact &, void *user)
{
    auto *calls = static_cast<int *>(user);
    (*calls)++;
    return {true, true, true, "callback rollback confirmed"};
}

class RecordingUpdater final : public ChannelUpdater {
public:
    RecordingUpdater(Channel channel, bool update_success, bool rollback_success)
        : channel_(channel), update_success_(update_success),
          rollback_success_(rollback_success) {}

    Channel channel() const override { return channel_; }

    ChannelResult update(const PackageArtifact &artifact) override
    {
        update_calls++;
        last_artifact = artifact.id;
        ChannelResult result;
        result.success = update_success_;
        result.rollback_attempted = !update_success_;
        result.rollback_success = !update_success_ && rollback_success_;
        result.detail = result.success ? "channel confirmed" : "channel rejected image";
        return result;
    }

    ChannelResult rollback(const PackageArtifact &artifact) override
    {
        rollback_calls++;
        last_artifact = artifact.id;
        return {rollback_success_, true, rollback_success_,
                rollback_success_ ? "rollback confirmed" : "rollback failed"};
    }

    Channel channel_;
    bool update_success_;
    bool rollback_success_;
    int update_calls = 0;
    int rollback_calls = 0;
    std::string last_artifact;
};

TargetPolicy nrf52840_policy()
{
    TargetPolicy policy;
    policy.channel = Channel::Nrf52840;
    policy.product_id = "k230-nrf52840";
    policy.hardware_id = 52840;
    policy.image_type = "application-zip";
    policy.minimum_version = "2026.12.1";
    policy.current_counter = 7;
    policy.allowed_signature_key_id = "release-key";
    return policy;
}

TargetPolicy nrf9151_policy()
{
    TargetPolicy policy;
    policy.channel = Channel::Nrf9151;
    policy.product_id = "t-display-k230";
    policy.hardware_id = 91;
    policy.image_type = "application";
    policy.minimum_version = "1.2.0";
    policy.current_counter = 9;
    policy.allowed_signature_key_id = "release-key";
    return policy;
}

void test_discovery_and_gates(const fs::path &root)
{
    MtpPackageProvider mtp((root / "mtp").string());
    GithubReleaseProvider github((root / "github").string());
    DiscoveryRequest request;
    request.channel = Channel::Nrf52840;
    request.product_id = "k230-nrf52840";
    request.hardware_id = 52840;
    request.min_version = "2026.12.1";
    request.min_counter = 7;

    std::vector<PackageArtifact> artifacts;
    std::string error;
    assert(mtp.discover(request, &artifacts, &error));
    assert(artifacts.size() == 1);
    assert(artifacts[0].provider == ProviderKind::Mtp);
    assert(provider_name(artifacts[0].provider) == std::string("mtp"));
    const VerifyResult verified = verify_artifact(artifacts[0], nrf52840_policy(),
                                                  verify_fixture_signature, nullptr);
    assert(verified.code == VerifyCode::Ok);
    assert(verified.digest == artifacts[0].metadata.sha256);

    TargetPolicy stale = nrf52840_policy();
    stale.current_counter = 8;
    assert(verify_artifact(artifacts[0], stale).code == VerifyCode::VersionNotNewer);
    TargetPolicy wrong_key = nrf52840_policy();
    wrong_key.allowed_signature_key_id = "old-key";
    assert(verify_artifact(artifacts[0], wrong_key).code == VerifyCode::SignatureRejected);

    request.channel = Channel::Nrf9151;
    request.product_id = "t-display-k230";
    request.hardware_id = 91;
    request.min_version = "1.2.0";
    request.min_counter = 9;
    artifacts.clear();
    assert(github.discover(request, &artifacts, &error));
    assert(artifacts.size() == 1);
    assert(artifacts[0].provider == ProviderKind::GithubRelease);
    assert(provider_name(artifacts[0].provider) == std::string("github-release"));
    assert(verify_artifact(artifacts[0], nrf9151_policy(),
                           verify_fixture_signature, nullptr).code == VerifyCode::Ok);
    TargetPolicy stale_nrf91 = nrf9151_policy();
    stale_nrf91.current_counter = 10;
    assert(verify_artifact(artifacts[0], stale_nrf91).code ==
           VerifyCode::VersionNotNewer);
    TargetPolicy wrong_product = nrf9151_policy();
    wrong_product.product_id = "other-product";
    assert(verify_artifact(artifacts[0], wrong_product).code ==
           VerifyCode::ProductMismatch);
    TargetPolicy wrong_hardware = nrf9151_policy();
    wrong_hardware.hardware_id = 92;
    assert(verify_artifact(artifacts[0], wrong_hardware).code ==
           VerifyCode::HardwareMismatch);
    PackageArtifact malformed = artifacts[0];
    malformed.metadata.sha256 = "bad";
    assert(verify_artifact(malformed, nrf9151_policy()).code ==
           VerifyCode::ManifestUnreadable);
    PackageArtifact bad_hash = artifacts[0];
    bad_hash.metadata.sha256[0] = bad_hash.metadata.sha256[0] == '0' ? '1' : '0';
    assert(verify_artifact(bad_hash, nrf9151_policy()).code ==
           VerifyCode::HashMismatch);
    PackageArtifact missing_signature = artifacts[0];
    missing_signature.metadata.signature_value.clear();
    assert(verify_artifact(missing_signature, nrf9151_policy()).code ==
           VerifyCode::SignatureMissing);
    PackageArtifact wrong_channel = artifacts[0];
    wrong_channel.metadata.channel = Channel::Nrf52840;
    assert(verify_artifact(wrong_channel, nrf9151_policy()).code ==
           VerifyCode::ChannelMismatch);
    PackageArtifact wrong_image_type = artifacts[0];
    wrong_image_type.metadata.image_type = "modem-zip";
    assert(verify_artifact(wrong_image_type, nrf9151_policy()).code ==
           VerifyCode::ImageTypeMismatch);
    PackageArtifact development = artifacts[0];
    development.metadata.development_only = true;
    assert(verify_artifact(development, nrf9151_policy()).code ==
           VerifyCode::DevelopmentOnly);
    TargetPolicy development_policy = nrf9151_policy();
    development_policy.allow_development_only = true;
    assert(verify_artifact(development, development_policy,
                           verify_fixture_signature, nullptr).code ==
           VerifyCode::Ok);
    MtpPackageProvider missing_provider((root / "missing-provider").string());
    artifacts.clear();
    assert(!missing_provider.discover(request, &artifacts, &error));
}

void test_primary_success_and_fallback(const fs::path &root)
{
    MtpPackageProvider mtp((root / "mtp").string());
    GithubReleaseProvider github((root / "github").string());
    RecordingUpdater primary(Channel::Nrf52840, true, false);
    RecordingUpdater fallback(Channel::Nrf9151, true, false);
    UpdateRequest request;
    request.primary_policy = nrf52840_policy();
    request.fallback_policy = nrf9151_policy();
    request.primary_provider = &mtp;
    request.fallback_provider = &github;
    request.primary_updater = &primary;
    request.fallback_updater = &fallback;

    DualChannelUpdater updater(verify_fixture_signature, nullptr);
    assert(updater.run(request));
    assert(updater.status().state == UpdateState::Confirmed);
    assert(updater.status().active_channel == Channel::Nrf52840);
    assert(!updater.status().used_fallback);
    assert(primary.update_calls == 1);
    assert(fallback.update_calls == 0);

    primary = RecordingUpdater(Channel::Nrf52840, false, true);
    fallback = RecordingUpdater(Channel::Nrf9151, true, false);
    request.primary_updater = &primary;
    request.fallback_updater = &fallback;
    assert(updater.run(request));
    assert(updater.status().state == UpdateState::Confirmed);
    assert(updater.status().active_channel == Channel::Nrf9151);
    assert(updater.status().used_fallback);
    assert(updater.status().rollback_attempted);
    assert(updater.status().rollback_success);
    assert(primary.update_calls == 1);
    assert(fallback.update_calls == 1);
}

void test_channel_adapters(const fs::path &root)
{
    MtpPackageProvider mtp((root / "mtp").string());
    DiscoveryRequest request;
    request.channel = Channel::Nrf52840;
    request.product_id = "k230-nrf52840";
    request.hardware_id = 52840;
    request.min_version = "2026.12.1";
    request.min_counter = 7;
    std::vector<PackageArtifact> artifacts;
    std::string error;
    assert(mtp.discover(request, &artifacts, &error));
    assert(artifacts.size() == 1);
    int update_calls = 0;
    int rollback_calls = 0;
    Nrf52840DfuAdapter nrf52(callback_update, callback_rollback, &update_calls);
    Nrf9151XdfuAdapter nrf91(callback_update, callback_rollback, &rollback_calls);
    assert(nrf52.channel() == Channel::Nrf52840);
    assert(nrf91.channel() == Channel::Nrf9151);
    assert(nrf52.update(artifacts[0]).success);
    assert(nrf91.rollback(artifacts[0]).success);
    assert(update_calls == 1);
    assert(rollback_calls == 1);
}

void test_fallback_failure(const fs::path &root)
{
    MtpPackageProvider mtp((root / "mtp").string());
    GithubReleaseProvider github((root / "github").string());
    RecordingUpdater primary(Channel::Nrf52840, false, true);
    RecordingUpdater fallback(Channel::Nrf9151, false, false);
    UpdateRequest request;
    request.primary_policy = nrf52840_policy();
    request.fallback_policy = nrf9151_policy();
    request.primary_provider = &mtp;
    request.fallback_provider = &github;
    request.primary_updater = &primary;
    request.fallback_updater = &fallback;

    DualChannelUpdater updater(verify_fixture_signature, nullptr);
    assert(!updater.run(request));
    assert(updater.status().state == UpdateState::Failed);
    assert(updater.status().used_fallback);
    assert(updater.status().rollback_attempted);
    assert(updater.status().rollback_success);
    assert(updater.status().active_channel == Channel::Nrf9151);
}

} // namespace

int main()
{
    const char *root_env = std::getenv("K230_DUAL_UPDATE_TEST_ROOT");
    const fs::path root = root_env ? root_env : "/tmp/k230-dual-update-host-test";
    fs::remove_all(root);
    fs::create_directories(root);
    write_nrf52840_fixture(root / "mtp");
    write_nrf9151_fixture(root / "github");
    write_file(root / "mtp" / "bad" / "missing-fields.json", "{}\n");
    write_file(root / "mtp" / "bad" / "broken.json", "{\"channel\":\n");

    test_discovery_and_gates(root);
    test_primary_success_and_fallback(root);
    test_channel_adapters(root);
    test_fallback_failure(root);
    std::cout << "dual-channel updater host fixtures: PASS\n";
    return 0;
}
