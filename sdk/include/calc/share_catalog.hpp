#ifndef CALC_SHARE_CATALOG_HPP
#define CALC_SHARE_CATALOG_HPP

#include <calc/api.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>

namespace calc::shares {

inline constexpr std::size_t maximum_profiles = 8U;
inline constexpr std::size_t encoded_catalog_size = 6'144U;

struct Profile {
    std::array<char, 49> display_name{};
    std::array<char, 129> server{};
    std::array<char, 65> share{};
    std::array<char, 65> user{};
    std::array<char, 97> password{};
    std::array<char, 33> domain{};
    std::array<char, 129> root{};

    [[nodiscard]] std::string_view name_text() const;
    [[nodiscard]] std::string_view server_text() const;
    [[nodiscard]] std::string_view share_text() const;
    [[nodiscard]] std::string_view user_text() const;
    [[nodiscard]] std::string_view password_text() const;
    [[nodiscard]] std::string_view domain_text() const;
    [[nodiscard]] std::string_view root_text() const;
    // Blank USER explicitly requests anonymous SMB; named users may still use
    // an empty password, which is a different authentication exchange.
    [[nodiscard]] bool anonymous() const { return user_text().empty(); }
};

struct Catalog {
    std::array<Profile, maximum_profiles> profiles{};
    std::size_t count{};
    std::size_t default_index{};
    bool has_default{};
    std::uint32_t sequence{};
};

enum class CatalogError {
    none,
    size,
    magic,
    version,
    crc,
    reserved,
    value,
};

struct CatalogStore {
    void* context{};
    CalcResult (*load)(void* context, void* destination, std::size_t capacity,
                       std::size_t& bytes_read){};
    CalcResult (*replace)(void* context, const void* data, std::size_t size){};
};

enum class ManagerState {
    uninitialized,
    empty,
    loaded,
    corrupt,
    io_error,
};

enum class ProfileError { none, name, server, share, user, password, domain, root, anonymous_credentials };
[[nodiscard]] ProfileError validate(const Profile& profile);
[[nodiscard]] std::string_view validation_message(ProfileError error);
[[nodiscard]] bool valid(const Profile& profile);
[[nodiscard]] std::array<std::uint8_t, encoded_catalog_size> encode(const Catalog& catalog);
[[nodiscard]] bool encode_into(const Catalog& catalog, std::span<std::uint8_t> bytes);
[[nodiscard]] CatalogError decode(std::span<const std::uint8_t> bytes, Catalog& catalog);

class Manager final {
public:
    CalcResult begin(const CatalogStore& store);
    CalcResult upsert(const Profile& profile, std::size_t& index);
    CalcResult update(std::size_t index, const Profile& profile);
    CalcResult make_default(std::size_t index);
    CalcResult remove(std::size_t index);
    CalcResult reset();

    [[nodiscard]] ManagerState state() const { return state_; }
    [[nodiscard]] CatalogError catalog_error() const { return catalog_error_; }
    [[nodiscard]] const Catalog& catalog() const { return catalog_; }

private:
    [[nodiscard]] bool ready() const;
    CalcResult commit();

    CatalogStore store_{};
    Catalog catalog_{};
    Catalog candidate_{};
    std::array<std::uint8_t, encoded_catalog_size> encoded_{};
    ManagerState state_{ManagerState::uninitialized};
    CatalogError catalog_error_{CatalogError::none};
};

}  // namespace calc::shares

#endif
