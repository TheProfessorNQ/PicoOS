#ifndef CALC_PRINTER_HPP
#define CALC_PRINTER_HPP

#include <calc/api.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>

namespace calc::print {

enum class Language : std::uint32_t {
    automatic = 0,
    pdf = 1,
    postscript = 2,
    pcl5e = 3,
    plain_text = 4,
    pwg_raster = 5,
};

[[nodiscard]] constexpr std::uint32_t language_bit(const Language language) {
    return language == Language::automatic ? 0U : 1U << (static_cast<std::uint32_t>(language) - 1U);
}

enum Paper : std::uint32_t {
    paper_none = 0,
    paper_letter = 1U << 0U,
    paper_legal = 1U << 1U,
    paper_a4 = 1U << 2U,
};

enum Feature : std::uint32_t {
    feature_none = 0,
    feature_color = 1U << 0U,
    feature_duplex = 1U << 1U,
};

enum Evidence : std::uint32_t {
    evidence_none = 0,
    evidence_mdns = 1U << 0U,
    evidence_raw_port = 1U << 1U,
    evidence_ipp = 1U << 2U,
    evidence_pjl = 1U << 3U,
    evidence_snmp = 1U << 4U,
};

enum ProfileFlag : std::uint32_t {
    profile_none = 0,
    profile_user_name = 1U << 0U,
    profile_user_language = 1U << 1U,
    profile_user_paper = 1U << 2U,
};

inline constexpr std::uint16_t raw_tcp_port = 9100U;
inline constexpr std::size_t maximum_profiles = 8U;
inline constexpr std::size_t encoded_catalog_size = 4096U;

struct Profile {
    std::array<char, 33> id{};
    std::array<char, 65> display_name{};
    std::array<char, 254> host{};
    std::array<char, 65> model{};
    std::uint32_t flags{};
    std::uint32_t evidence{};
    std::uint32_t languages{};
    std::uint32_t paper_sizes{};
    std::uint32_t features{};
    Language preferred_language{Language::automatic};
    std::uint32_t default_paper{paper_none};
    std::uint32_t resolution_dpi{};
    std::uint16_t port{raw_tcp_port};
    std::uint16_t ipp_port{};
    std::uint16_t pwg_dpi{};
    bool pwg_gray{};
    // Discovered endpoints use a numeric IPv4 host. Its trailing storage
    // holds the queue path; raw-only profiles retain full DNS name capacity.
    bool set_ipp_endpoint(std::uint16_t service_port, std::string_view path);
    [[nodiscard]] std::string_view ipp_path() const;
    std::int64_t last_seen_unix_seconds{};

    [[nodiscard]] std::string_view id_text() const;
    [[nodiscard]] std::string_view name_text() const;
    [[nodiscard]] std::string_view host_text() const;
    [[nodiscard]] std::string_view model_text() const;
    // User alias first, then detected model, then advertised name.
    // Presentation only: discovery identity and stored fields are unchanged.
    [[nodiscard]] std::string_view label_text() const;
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

[[nodiscard]] bool valid(const Profile& profile);
[[nodiscard]] Language effective_language(const Profile& profile);
[[nodiscard]] CalcResult merge_discovery(Catalog& catalog, const Profile& observation,
                                         std::size_t& index);
[[nodiscard]] CalcResult set_default(Catalog& catalog, std::size_t index);
[[nodiscard]] std::array<std::uint8_t, encoded_catalog_size> encode(const Catalog& catalog);
[[nodiscard]] bool encode_into(const Catalog& catalog, std::span<std::uint8_t> bytes);
[[nodiscard]] CatalogError decode(std::span<const std::uint8_t> bytes, Catalog& catalog);

}  // namespace calc::print

#endif
