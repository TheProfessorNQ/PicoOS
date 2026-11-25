#include "host_share_store.hpp"

#include <calc/share_catalog.hpp>

#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <string_view>

namespace {

void require(const bool condition, const char* message) {
    if (!condition) {
        std::cerr << "FAIL: " << message << '\n';
        std::exit(1);
    }
}

template <std::size_t Size>
void assign(std::array<char, Size>& destination, const std::string_view value) {
    require(value.size() < Size, "test profile text fits");
    std::copy(value.begin(), value.end(), destination.begin());
    destination[value.size()] = '\0';
}

calc::shares::Profile profile(const std::string_view name, const std::string_view server,
                              const std::string_view share, const std::string_view root) {
    calc::shares::Profile value{};
    assign(value.display_name, name);
    assign(value.server, server);
    assign(value.share, share);
    assign(value.user, "picoos");
    assign(value.password, "plain-text-password");
    assign(value.domain, "WORKGROUP");
    assign(value.root, root);
    return value;
}

}  // namespace

int main() {
    using namespace calc::shares;
    Catalog catalog{};
    catalog.profiles[0] = profile("Shop NAS", "192.168.2.20", "Shop", "Reports");
    catalog.profiles[1] = profile("Home NAS", "nas.home", "Files", {});
    catalog.count = 2U;
    catalog.has_default = true;
    catalog.default_index = 1U;
    catalog.sequence = 9U;
    require(valid(catalog.profiles[0]), "complete SMB profile is valid");
    auto anonymous=profile("U-Drive","192.168.2.250","Projects",{});
    anonymous.user={}; anonymous.password={}; anonymous.domain={};
    require(valid(anonymous) && anonymous.anonymous(),"open-access profile needs no invented username");
    auto bad_anonymous=anonymous; assign(bad_anonymous.password,"secret");
    require(validate(bad_anonymous)==ProfileError::anonymous_credentials,
            "anonymous does not silently discard a supplied password");
    auto empty_password=anonymous; assign(empty_password.user,"account");
    require(valid(empty_password) && !empty_password.anonymous(),"named empty-password account is not anonymous");
    auto bad_path=anonymous; assign(bad_path.share,"Projects/Folder");
    require(validate(bad_path)==ProfileError::share &&
            validation_message(validate(bad_path))=="SHARE: NAME ONLY, WITHOUT SLASHES",
            "invalid path reports actual field, not missing credentials");
    Catalog guest_catalog{}; guest_catalog.count=1; guest_catalog.profiles[0]=anonymous;
    Catalog guest_decoded{};
    require(decode(encode(guest_catalog),guest_decoded)==CatalogError::none &&
            guest_decoded.profiles[0].anonymous() && guest_decoded.profiles[0].share_text()=="Projects",
            "anonymous profile survives catalog encoding/reload");
    auto bytes = encode(catalog);
    std::array<std::uint8_t, encoded_catalog_size> direct{};
    require(encode_into(catalog, direct) && direct == bytes,
            "resident-buffer encoding preserves the catalog format");
    direct.fill(0xa5U);
    require(!encode_into(catalog, std::span<std::uint8_t>(direct).first(16U)) &&
                direct.front() == 0xa5U && direct.back() == 0xa5U,
            "wrong-sized output is rejected without writing");
    Catalog decoded{};
    require(decode(bytes, decoded) == CatalogError::none && decoded.count == 2U &&
                decoded.has_default && decoded.default_index == 1U &&
                decoded.profiles[0].name_text() == "Shop NAS" &&
                decoded.profiles[0].root_text() == "Reports",
            "catalog round-trips through fixed little-endian storage");
    bytes[100U] ^= 0x80U;
    require(decode(bytes, decoded) == CatalogError::crc,
            "catalog corruption is rejected by CRC");
    auto invalid = catalog.profiles[0];
    assign(invalid.root, "../escape");
    require(!valid(invalid), "share root traversal is rejected");

    const auto base = std::filesystem::temp_directory_path() / "picoos-share-catalog-tests";
    std::error_code error;
    std::filesystem::remove_all(base, error);
    require(!error, "old share-catalog fixture removed");
    picoos::sim::HostShareStore store;
    require(store.begin(base) == CALC_OK, "host share store begins");
    Manager manager;
    require(manager.begin(store.backend()) == CALC_OK &&
                manager.state() == ManagerState::empty,
            "missing catalog begins empty");
    std::size_t index{};
    require(manager.upsert(catalog.profiles[0], index) == CALC_OK && index == 0U &&
                manager.upsert(catalog.profiles[1], index) == CALC_OK && index == 1U &&
                manager.make_default(1U) == CALC_OK,
            "several mapped shares persist with a default");
    Manager reloaded;
    require(reloaded.begin(store.backend()) == CALC_OK &&
                reloaded.catalog().count == 2U && reloaded.catalog().default_index == 1U,
            "mapped shares survive manager restart");
    auto changed = catalog.profiles[0];
    assign(changed.password, "new-password");
    require(reloaded.upsert(changed, index) == CALC_OK && index == 0U &&
                reloaded.catalog().count == 2U &&
                reloaded.catalog().profiles[0].password_text() == "new-password",
            "upsert updates credentials without duplicating the share");
    auto renamed = changed;
    assign(renamed.display_name, "Machine Shop");
    assign(renamed.server, "192.168.2.21");
    assign(renamed.share, "Metrology");
    require(reloaded.update(0U, renamed) == CALC_OK &&
                reloaded.catalog().count == 2U &&
                reloaded.catalog().profiles[0].name_text() == "Machine Shop" &&
                reloaded.catalog().profiles[0].server_text() == "192.168.2.21",
            "indexed update permits changing the profile identity");
    auto duplicate = renamed;
    assign(duplicate.server, "nas.home");
    assign(duplicate.share, "Files");
    assign(duplicate.root, "");
    require(reloaded.update(0U, duplicate) == CALC_ERROR_ALREADY_EXISTS &&
                reloaded.catalog().profiles[0].server_text() == "192.168.2.21",
            "indexed update rejects another profile's identity without mutation");
    require(reloaded.remove(1U) == CALC_OK && reloaded.catalog().count == 1U &&
                !reloaded.catalog().has_default,
            "removing the default clears the default selection");
    std::filesystem::remove_all(base, error);
    require(!error, "share-catalog fixture cleaned up");
    std::cout << "share catalog tests passed\n";
    return 0;
}
