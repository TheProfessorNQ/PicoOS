#include <calc/printer.hpp>

#include <calc/font5x7.hpp>

#include <algorithm>
#include <cstring>
#include <limits>

namespace calc::print {
namespace {

constexpr std::array<std::uint8_t, 4> magic{'P', 'P', 'R', 'F'};
constexpr std::uint16_t format_version = 1U;
constexpr std::size_t header_size = 32U;
constexpr std::size_t record_size = 480U;
constexpr std::size_t records_end = header_size + maximum_profiles * record_size;
constexpr std::uint32_t known_languages = language_bit(Language::pdf) |
                                          language_bit(Language::postscript) |
                                          language_bit(Language::pcl5e) |
                                          language_bit(Language::plain_text) | language_bit(Language::pwg_raster);
constexpr std::uint32_t known_papers = paper_letter | paper_legal | paper_a4;
constexpr std::uint32_t known_features = feature_color | feature_duplex;
constexpr std::uint32_t known_evidence = evidence_mdns | evidence_raw_port | evidence_ipp |
                                         evidence_pjl | evidence_snmp;
constexpr std::uint32_t known_flags = profile_user_name | profile_user_language |
                                      profile_user_paper;

template <std::size_t Size>
std::string_view text(const std::array<char, Size>& value) {
    const auto end = std::find(value.begin(), value.end(), '\0');
    return {value.data(), static_cast<std::size_t>(end - value.begin())};
}

template <std::size_t Size>
bool terminated(const std::array<char, Size>& value) {
    return std::find(value.begin(), value.end(), '\0') != value.end();
}

bool safe_ascii(const std::string_view value) {
    return std::all_of(value.begin(), value.end(), [](const unsigned char character) {
        return character >= 0x20U && character <= 0x7eU;
    });
}

bool safe_utf8_text(const std::string_view value, const bool allow_empty) {
    if (value.empty()) return allow_empty;
    std::size_t offset{};
    while (offset < value.size()) {
        const auto decoded = font5x7::decode_utf8(value.data() + offset, value.size() - offset);
        if (!decoded.valid || decoded.bytes == 0U || decoded.codepoint < 0x20U ||
            decoded.codepoint == 0x7fU) return false;
        offset += decoded.bytes;
    }
    return true;
}

bool safe_id(const std::string_view value) {
    if (value.empty()) return false;
    return std::all_of(value.begin(), value.end(), [](const unsigned char character) {
        return (character >= 'a' && character <= 'z') ||
               (character >= 'A' && character <= 'Z') ||
               (character >= '0' && character <= '9') || character == '.' ||
               character == '_' || character == ':' || character == '-';
    });
}

bool valid_language(const Language language) {
    return language == Language::automatic || language == Language::pdf ||
           language == Language::postscript || language == Language::pcl5e ||
           language == Language::plain_text || language == Language::pwg_raster;
}

void u16(const std::span<std::uint8_t> out, const std::size_t offset,
         const std::uint16_t value) {
    out[offset] = static_cast<std::uint8_t>(value);
    out[offset + 1U] = static_cast<std::uint8_t>(value >> 8U);
}

void u32(const std::span<std::uint8_t> out, const std::size_t offset,
         const std::uint32_t value) {
    for (std::size_t index = 0U; index < 4U; ++index)
        out[offset + index] = static_cast<std::uint8_t>(value >> (index * 8U));
}

void u64(const std::span<std::uint8_t> out, const std::size_t offset,
         const std::uint64_t value) {
    for (std::size_t index = 0U; index < 8U; ++index)
        out[offset + index] = static_cast<std::uint8_t>(value >> (index * 8U));
}

std::uint16_t read16(const std::span<const std::uint8_t> in, const std::size_t offset) {
    return static_cast<std::uint16_t>(in[offset]) |
           static_cast<std::uint16_t>(static_cast<std::uint16_t>(in[offset + 1U]) << 8U);
}

std::uint32_t read32(const std::span<const std::uint8_t> in, const std::size_t offset) {
    std::uint32_t value{};
    for (std::size_t index = 0U; index < 4U; ++index)
        value |= static_cast<std::uint32_t>(in[offset + index]) << (index * 8U);
    return value;
}

std::uint64_t read64(const std::span<const std::uint8_t> in, const std::size_t offset) {
    std::uint64_t value{};
    for (std::size_t index = 0U; index < 8U; ++index)
        value |= static_cast<std::uint64_t>(in[offset + index]) << (index * 8U);
    return value;
}

std::uint32_t crc(const std::span<const std::uint8_t> bytes) {
    std::uint32_t value = 0xffff'ffffU;
    for (std::size_t index = 0U; index < bytes.size(); ++index) {
        const std::uint8_t byte = index >= 12U && index < 16U ? 0U : bytes[index];
        value ^= byte;
        for (int bit = 0; bit < 8; ++bit)
            value = (value >> 1U) ^ (0xedb8'8320U & (0U - (value & 1U)));
    }
    return ~value;
}

template <std::size_t Size>
void write_text(const std::span<std::uint8_t> out, const std::size_t offset,
                const std::array<char, Size>& value) {
    const auto value_text = text(value);
    std::copy(value_text.begin(), value_text.end(),
              out.begin() + static_cast<std::ptrdiff_t>(offset));
}

template <std::size_t Size>
bool read_text(const std::span<const std::uint8_t> in, const std::size_t offset,
               std::array<char, Size>& value) {
    const auto begin = in.begin() + static_cast<std::ptrdiff_t>(offset);
    const auto end = begin + static_cast<std::ptrdiff_t>(Size);
    const auto terminator = std::find(begin, end, std::uint8_t{0U});
    if (terminator == end || !std::all_of(terminator, end,
            [](const std::uint8_t byte) { return byte == 0U; })) return false;
    std::copy(begin, end, value.begin());
    return true;
}

}  // namespace

std::string_view Profile::id_text() const { return text(id); }
std::string_view Profile::name_text() const { return text(display_name); }
std::string_view Profile::host_text() const { return text(host); }
std::string_view Profile::model_text() const { return text(model); }
std::string_view Profile::label_text() const {
    if ((flags & profile_user_name) != 0U || model_text().empty()) return name_text();
    return model_text();
}

std::string_view Profile::ipp_path() const {
    if (ipp_port == 0) return {};
    const auto begin = host_text().size() + 1;
    if (begin >= host.size()) return {};
    const auto first = host.begin() + static_cast<std::ptrdiff_t>(begin);
    const auto end = std::find(first, host.end(), '\0');
    if (end == host.end()) return {};
    return {&*first, static_cast<std::size_t>(end - first)};
}

bool Profile::set_ipp_endpoint(std::uint16_t service_port, std::string_view path) {
    if (!service_port || path.empty() || path.front() != '/' ||
        !std::all_of(path.begin(), path.end(), [](unsigned char c) {
            return c > 0x20 && c < 0x7f && c != '#';
        })) return false;
    const auto offset = host_text().size() + 1;
    if (offset >= host.size() || path.size() >= host.size() - offset) return false;
    if (path.data() != host.data() + offset)
        std::memmove(host.data() + offset, path.data(), path.size());
    std::fill(host.begin() + static_cast<std::ptrdiff_t>(offset + path.size()), host.end(), '\0');
    ipp_port = service_port;
    return true;
}

bool valid(const Profile& profile) {
    if (!terminated(profile.id) || !terminated(profile.display_name) ||
        !terminated(profile.host) || !terminated(profile.model)) return false;
    if (!safe_id(profile.id_text()) || !safe_utf8_text(profile.name_text(), false) ||
        profile.host_text().empty() || !safe_ascii(profile.host_text()) ||
        !safe_utf8_text(profile.model_text(), true)) return false;
    if (profile.ipp_port && profile.host_text().find_first_not_of(
            "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz.-") != std::string_view::npos)
        return false;
    if (profile.port != raw_tcp_port || (profile.languages == 0U && !(profile.evidence & evidence_mdns)) ||
        (profile.ipp_port && (profile.ipp_path().empty() || profile.ipp_path().front() != '/' ||
         !std::all_of(profile.ipp_path().begin(), profile.ipp_path().end(), [](unsigned char c) {
             return c > 0x20 && c < 0x7f && c != '#';
         }))) ||
        ((profile.languages & language_bit(Language::pwg_raster)) && (!profile.ipp_port || profile.pwg_dpi < 72 || profile.pwg_dpi > 1200)) ||
        (profile.languages & ~known_languages) != 0U ||
        (profile.paper_sizes & ~known_papers) != 0U ||
        (profile.features & ~known_features) != 0U ||
        (profile.evidence & ~known_evidence) != 0U ||
        (profile.flags & ~known_flags) != 0U || !valid_language(profile.preferred_language) ||
        (profile.preferred_language != Language::automatic &&
         (profile.languages & language_bit(profile.preferred_language)) == 0U) ||
        (profile.default_paper != paper_none &&
         (profile.default_paper & (profile.default_paper - 1U)) != 0U) ||
        (profile.default_paper & ~known_papers) != 0U ||
        (profile.default_paper != paper_none &&
         (profile.paper_sizes & profile.default_paper) == 0U) ||
        profile.resolution_dpi > 100'000U || profile.last_seen_unix_seconds < 0) return false;
    return true;
}

Language effective_language(const Profile& profile) {
    if (!valid(profile)) return Language::automatic;
    if (profile.preferred_language != Language::automatic)
        return profile.preferred_language;
    constexpr std::array order{Language::pdf, Language::postscript,
                               Language::pwg_raster, Language::pcl5e, Language::plain_text};
    for (const Language candidate : order)
        if ((profile.languages & language_bit(candidate)) != 0U) return candidate;
    return Language::automatic;
}

CalcResult merge_discovery(Catalog& catalog, const Profile& observation, std::size_t& index) {
    if (!valid(observation) || catalog.count > maximum_profiles ||
        (catalog.has_default && catalog.default_index >= catalog.count)) {
        return CALC_ERROR_INVALID_ARGUMENT;
    }
    for (index = 0U; index < catalog.count; ++index)
        if (catalog.profiles[index].id_text() == observation.id_text()) break;
    if (index == catalog.count) {
        if (catalog.count == maximum_profiles) return CALC_ERROR_NO_SPACE;
        catalog.profiles[catalog.count] = observation;
        index = catalog.count++;
        ++catalog.sequence;
        return CALC_OK;
    }

    Profile& stored = catalog.profiles[index];
    const auto saved_name = stored.display_name;
    const Language saved_language = stored.preferred_language;
    const std::uint32_t saved_paper = stored.default_paper;
    const std::uint32_t user_flags = stored.flags & known_flags;
    stored = observation;
    stored.flags |= user_flags;
    if ((user_flags & profile_user_name) != 0U) stored.display_name = saved_name;
    if ((user_flags & profile_user_language) != 0U &&
        (stored.languages & language_bit(saved_language)) != 0U) {
        stored.preferred_language = saved_language;
    }
    if ((user_flags & profile_user_paper) != 0U &&
        (stored.paper_sizes & saved_paper) != 0U) {
        stored.default_paper = saved_paper;
    }
    if (!stored.languages && catalog.has_default && catalog.default_index == index) catalog.has_default = false;
    ++catalog.sequence;
    return CALC_OK;
}

CalcResult set_default(Catalog& catalog, const std::size_t index) {
    if (index >= catalog.count || catalog.count > maximum_profiles)
        return CALC_ERROR_INVALID_ARGUMENT;
    if (!catalog.profiles[index].languages) return CALC_ERROR_UNSUPPORTED;
    catalog.default_index = index;
    catalog.has_default = true;
    ++catalog.sequence;
    return CALC_OK;
}

std::array<std::uint8_t, encoded_catalog_size> encode(const Catalog& catalog) {
    std::array<std::uint8_t, encoded_catalog_size> bytes{};
    static_cast<void>(encode_into(catalog, bytes));
    return bytes;
}

bool encode_into(const Catalog& catalog, const std::span<std::uint8_t> bytes) {
    if (bytes.size() != encoded_catalog_size) return false;
    std::fill(bytes.begin(), bytes.end(), std::uint8_t{});
    if (catalog.count > maximum_profiles ||
        (catalog.has_default && catalog.default_index >= catalog.count)) return false;
    for (std::size_t index = 0U; index < catalog.count; ++index)
        if (!valid(catalog.profiles[index])) return false;
    std::copy(magic.begin(), magic.end(), bytes.begin());
    u16(bytes, 4U, format_version);
    u16(bytes, 6U, static_cast<std::uint16_t>(header_size));
    u32(bytes, 8U, encoded_catalog_size);
    u16(bytes, 16U, static_cast<std::uint16_t>(catalog.count));
    u16(bytes, 18U, static_cast<std::uint16_t>(maximum_profiles));
    u16(bytes, 20U, catalog.has_default ? static_cast<std::uint16_t>(catalog.default_index)
                                        : std::numeric_limits<std::uint16_t>::max());
    u32(bytes, 24U, catalog.sequence);
    for (std::size_t index = 0U; index < catalog.count; ++index) {
        const Profile& profile = catalog.profiles[index];
        const std::size_t base = header_size + index * record_size;
        u16(bytes, base, format_version);
        u16(bytes, base + 2U, static_cast<std::uint16_t>(record_size));
        u32(bytes, base + 4U, profile.flags);
        u32(bytes, base + 8U, profile.evidence);
        u32(bytes, base + 12U, profile.languages);
        u32(bytes, base + 16U, profile.paper_sizes);
        u32(bytes, base + 20U, profile.features);
        u32(bytes, base + 24U, static_cast<std::uint32_t>(profile.preferred_language));
        u32(bytes, base + 28U, profile.default_paper);
        u32(bytes, base + 32U, profile.resolution_dpi);
        u16(bytes, base + 36U, profile.port);
        u64(bytes, base + 40U, static_cast<std::uint64_t>(profile.last_seen_unix_seconds));
        write_text(bytes, base + 48U, profile.id);
        write_text(bytes, base + 81U, profile.display_name);
        write_text(bytes, base + 146U, profile.host);
        if (profile.ipp_port) {
            u16(bytes, base + 38U, profile.ipp_port);
            const auto queue = profile.ipp_path();
            std::copy(queue.begin(), queue.end(), bytes.begin() +
                static_cast<std::ptrdiff_t>(base + 147U + profile.host_text().size()));
        }
        write_text(bytes, base + 400U, profile.model);
        if (profile.languages & language_bit(Language::pwg_raster)) {
            u16(bytes, base + 466U, profile.pwg_dpi);
            bytes[base + 468U] = profile.pwg_gray ? 1 : 0;
        }
    }
    u32(bytes, 12U, crc(bytes));
    return true;
}

CatalogError decode(const std::span<const std::uint8_t> bytes, Catalog& catalog) {
    if (bytes.size() != encoded_catalog_size) return CatalogError::size;
    if (!std::equal(magic.begin(), magic.end(), bytes.begin())) return CatalogError::magic;
    if (read16(bytes, 4U) != format_version || read16(bytes, 6U) != header_size ||
        read32(bytes, 8U) != encoded_catalog_size || read16(bytes, 18U) != maximum_profiles)
        return CatalogError::version;
    if (read32(bytes, 12U) != crc(bytes)) return CatalogError::crc;
    if (read16(bytes, 22U) != 0U || read32(bytes, 28U) != 0U)
        return CatalogError::reserved;
    const std::size_t count = read16(bytes, 16U);
    const std::uint16_t default_index = read16(bytes, 20U);
    if (count > maximum_profiles ||
        (default_index != std::numeric_limits<std::uint16_t>::max() && default_index >= count))
        return CatalogError::value;
    Catalog decoded{};
    decoded.count = count;
    decoded.has_default = default_index != std::numeric_limits<std::uint16_t>::max();
    decoded.default_index = decoded.has_default ? default_index : 0U;
    decoded.sequence = read32(bytes, 24U);
    for (std::size_t index = 0U; index < count; ++index) {
        const std::size_t base = header_size + index * record_size;
        if (read16(bytes, base) != format_version || read16(bytes, base + 2U) != record_size ||

            bytes[base + 465U] != 0 || bytes[base + 468U] > 1 ||
            !std::all_of(bytes.begin() + static_cast<std::ptrdiff_t>(base + 469U),
                         bytes.begin() + static_cast<std::ptrdiff_t>(base + record_size),
                         [](const std::uint8_t value) { return value == 0U; }))
            return CatalogError::reserved;
        Profile& profile = decoded.profiles[index];
        profile.flags = read32(bytes, base + 4U);
        profile.evidence = read32(bytes, base + 8U);
        profile.languages = read32(bytes, base + 12U);
        profile.paper_sizes = read32(bytes, base + 16U);
        profile.features = read32(bytes, base + 20U);
        profile.preferred_language = static_cast<Language>(read32(bytes, base + 24U));
        profile.default_paper = read32(bytes, base + 28U);
        profile.resolution_dpi = read32(bytes, base + 32U);
        profile.port = read16(bytes, base + 36U);
        profile.last_seen_unix_seconds = static_cast<std::int64_t>(read64(bytes, base + 40U));
        profile.pwg_dpi = read16(bytes, base + 466U);
        profile.pwg_gray = bytes[base + 468U] != 0;
        profile.ipp_port = read16(bytes, base + 38U);
        if (profile.ipp_port) {
            std::copy_n(bytes.begin() + static_cast<std::ptrdiff_t>(base + 146U),
                        profile.host.size(), profile.host.begin());
            const auto end = profile.host_text().size() + 1 + profile.ipp_path().size();
            if (end >= profile.host.size() || !std::all_of(profile.host.begin() +
                static_cast<std::ptrdiff_t>(end), profile.host.end(), [](char c) { return c == '\0'; }))
                return CatalogError::value;
        } else if (!read_text(bytes, base + 146U, profile.host)) return CatalogError::value;
        if (!read_text(bytes, base + 48U, profile.id) ||
            !read_text(bytes, base + 81U, profile.display_name) ||
            !read_text(bytes, base + 400U, profile.model)) return CatalogError::value;
        if (!valid(profile)) return CatalogError::value;
    }
    if (!std::all_of(bytes.begin() + static_cast<std::ptrdiff_t>(header_size + count * record_size),
                     bytes.begin() + static_cast<std::ptrdiff_t>(records_end),
                     [](const std::uint8_t value) { return value == 0U; }) ||
        !std::all_of(bytes.begin() + static_cast<std::ptrdiff_t>(records_end), bytes.end(),
                     [](const std::uint8_t value) { return value == 0U; }))
        return CatalogError::reserved;
    catalog = decoded;
    return CatalogError::none;
}

}  // namespace calc::print
