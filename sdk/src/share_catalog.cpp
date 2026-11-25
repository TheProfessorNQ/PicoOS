#include <calc/share_catalog.hpp>

#include <algorithm>
#include <limits>

namespace calc::shares {
namespace {

constexpr std::array<std::uint8_t, 4> magic{'P', 'S', 'H', 'R'};
constexpr std::uint16_t format_version = 1U;
constexpr std::size_t header_size = 32U;
constexpr std::size_t record_size = 576U;
constexpr std::size_t records_end = header_size + maximum_profiles * record_size;

template <std::size_t Size>
std::string_view text(const std::array<char, Size>& value) {
    const auto end = std::find(value.begin(), value.end(), '\0');
    return {value.data(), static_cast<std::size_t>(end - value.begin())};
}

template <std::size_t Size>
bool terminated(const std::array<char, Size>& value) {
    return std::find(value.begin(), value.end(), '\0') != value.end();
}

bool safe_text(const std::string_view value, const bool allow_empty) {
    return (allow_empty || !value.empty()) &&
           std::all_of(value.begin(), value.end(), [](const unsigned char byte) {
               return byte >= 0x20U && byte != 0x7fU;
           });
}

bool safe_component(const std::string_view value) {
    return safe_text(value, false) && value != "." && value != ".." &&
           value.find('/') == value.npos && value.find('\\') == value.npos;
}

bool safe_root(const std::string_view value) {
    if (value.empty()) return true;
    if (value.front() == '/' || value.back() == '/' || value.find('\\') != value.npos)
        return false;
    std::size_t offset{};
    while (offset < value.size()) {
        const std::size_t end = value.find('/', offset);
        const std::string_view component = value.substr(
            offset, end == value.npos ? value.size() - offset : end - offset);
        if (!safe_component(component)) return false;
        if (end == value.npos) break;
        offset = end + 1U;
    }
    return true;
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
    const auto source = text(value);
    std::copy(source.begin(), source.end(),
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

bool same_identity(const Profile& left, const Profile& right) {
    return left.server_text() == right.server_text() &&
           left.share_text() == right.share_text() && left.root_text() == right.root_text();
}

}  // namespace

std::string_view Profile::name_text() const { return text(display_name); }
std::string_view Profile::server_text() const { return text(server); }
std::string_view Profile::share_text() const { return text(share); }
std::string_view Profile::user_text() const { return text(user); }
std::string_view Profile::password_text() const { return text(password); }
std::string_view Profile::domain_text() const { return text(domain); }
std::string_view Profile::root_text() const { return text(root); }

ProfileError validate(const Profile& profile) {
    if (!terminated(profile.display_name) || !safe_text(profile.name_text(),false)) return ProfileError::name;
    if (!terminated(profile.server) || !safe_text(profile.server_text(),false) ||
        profile.server_text().find('/')!=std::string_view::npos ||
        profile.server_text().find('\\')!=std::string_view::npos) return ProfileError::server;
    if (!terminated(profile.share) || !safe_component(profile.share_text())) return ProfileError::share;
    if (!terminated(profile.user) || !safe_text(profile.user_text(),true)) return ProfileError::user;
    if (!terminated(profile.password) || !safe_text(profile.password_text(),true)) return ProfileError::password;
    if (!terminated(profile.domain) || !safe_text(profile.domain_text(),true)) return ProfileError::domain;
    if (!terminated(profile.root) || !safe_root(profile.root_text())) return ProfileError::root;
    if (profile.anonymous() && (!profile.password_text().empty() || !profile.domain_text().empty()))
        return ProfileError::anonymous_credentials;
    return ProfileError::none;
}

std::string_view validation_message(ProfileError error) {
    switch(error) {
        case ProfileError::name: return "ENTER A VALID NAME";
        case ProfileError::server: return "SERVER: HOST OR IP, WITHOUT SLASHES";
        case ProfileError::share: return "SHARE: NAME ONLY, WITHOUT SLASHES";
        case ProfileError::user: return "USER CONTAINS INVALID TEXT";
        case ProfileError::password: return "PASSWORD CONTAINS INVALID TEXT";
        case ProfileError::domain: return "DOMAIN CONTAINS INVALID TEXT";
        case ProfileError::root: return "ROOT: RELATIVE FOLDER, NO .. OR BACKSLASH";
        case ProfileError::anonymous_credentials: return "NO USER: CLEAR PASSWORD AND DOMAIN";
        default: return "SHARE SETTING IS INVALID";
    }
}

bool valid(const Profile& profile) {
    return validate(profile)==ProfileError::none;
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
        write_text(bytes, base + 8U, profile.display_name);
        write_text(bytes, base + 57U, profile.server);
        write_text(bytes, base + 186U, profile.share);
        write_text(bytes, base + 251U, profile.user);
        write_text(bytes, base + 316U, profile.password);
        write_text(bytes, base + 413U, profile.domain);
        write_text(bytes, base + 446U, profile.root);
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
            read32(bytes, base + 4U) != 0U || bytes[base + 575U] != 0U)
            return CatalogError::reserved;
        Profile& profile = decoded.profiles[index];
        if (!read_text(bytes, base + 8U, profile.display_name) ||
            !read_text(bytes, base + 57U, profile.server) ||
            !read_text(bytes, base + 186U, profile.share) ||
            !read_text(bytes, base + 251U, profile.user) ||
            !read_text(bytes, base + 316U, profile.password) ||
            !read_text(bytes, base + 413U, profile.domain) ||
            !read_text(bytes, base + 446U, profile.root) || !valid(profile))
            return CatalogError::value;
    }
    if (!std::all_of(bytes.begin() + static_cast<std::ptrdiff_t>(header_size + count * record_size),
                     bytes.begin() + static_cast<std::ptrdiff_t>(records_end),
                     [](const std::uint8_t byte) { return byte == 0U; }) ||
        !std::all_of(bytes.begin() + static_cast<std::ptrdiff_t>(records_end), bytes.end(),
                     [](const std::uint8_t byte) { return byte == 0U; }))
        return CatalogError::reserved;
    catalog = decoded;
    return CatalogError::none;
}

bool Manager::ready() const {
    return state_ == ManagerState::empty || state_ == ManagerState::loaded;
}

CalcResult Manager::begin(const CatalogStore& store) {
    store_ = store;
    catalog_ = {};
    candidate_ = {};
    encoded_.fill(0U);
    catalog_error_ = CatalogError::none;
    state_ = ManagerState::uninitialized;
    if (store_.load == nullptr || store_.replace == nullptr)
        return CALC_ERROR_INVALID_ARGUMENT;
    std::size_t bytes_read{};
    const CalcResult loaded = store_.load(store_.context, encoded_.data(), encoded_.size(),
                                          bytes_read);
    if (loaded == CALC_ERROR_NOT_FOUND) {
        state_ = ManagerState::empty;
        return CALC_OK;
    }
    if (loaded != CALC_OK) {
        state_ = ManagerState::io_error;
        return loaded;
    }
    if (bytes_read != encoded_.size()) {
        catalog_error_ = CatalogError::size;
        state_ = ManagerState::corrupt;
        return CALC_ERROR_IO;
    }
    catalog_error_ = decode(encoded_, catalog_);
    if (catalog_error_ != CatalogError::none) {
        catalog_ = {};
        state_ = ManagerState::corrupt;
        return CALC_ERROR_IO;
    }
    state_ = catalog_.count == 0U ? ManagerState::empty : ManagerState::loaded;
    return CALC_OK;
}

CalcResult Manager::commit() {
    if (!encode_into(candidate_, encoded_)) return CALC_ERROR_INVALID_ARGUMENT;
    const CalcResult result = store_.replace(store_.context, encoded_.data(), encoded_.size());
    if (result != CALC_OK) return result;
    catalog_ = candidate_;
    catalog_error_ = CatalogError::none;
    state_ = catalog_.count == 0U ? ManagerState::empty : ManagerState::loaded;
    return CALC_OK;
}

CalcResult Manager::upsert(const Profile& profile, std::size_t& index) {
    if (!ready()) return CALC_ERROR_INVALID_STATE;
    if (!valid(profile)) return CALC_ERROR_INVALID_ARGUMENT;
    candidate_ = catalog_;
    for (index = 0U; index < candidate_.count; ++index)
        if (same_identity(candidate_.profiles[index], profile)) break;
    if (index == candidate_.count) {
        if (candidate_.count == maximum_profiles) return CALC_ERROR_NO_SPACE;
        candidate_.profiles[candidate_.count++] = profile;
    } else {
        candidate_.profiles[index] = profile;
    }
    ++candidate_.sequence;
    return commit();
}

CalcResult Manager::update(const std::size_t index, const Profile& profile) {
    if (!ready()) return CALC_ERROR_INVALID_STATE;
    if (index >= catalog_.count || !valid(profile)) return CALC_ERROR_INVALID_ARGUMENT;
    for (std::size_t candidate = 0U; candidate < catalog_.count; ++candidate) {
        if (candidate != index && same_identity(catalog_.profiles[candidate], profile))
            return CALC_ERROR_ALREADY_EXISTS;
    }
    candidate_ = catalog_;
    candidate_.profiles[index] = profile;
    ++candidate_.sequence;
    return commit();
}

CalcResult Manager::make_default(const std::size_t index) {
    if (!ready()) return CALC_ERROR_INVALID_STATE;
    if (index >= catalog_.count) return CALC_ERROR_INVALID_ARGUMENT;
    candidate_ = catalog_;
    candidate_.has_default = true;
    candidate_.default_index = index;
    ++candidate_.sequence;
    return commit();
}

CalcResult Manager::remove(const std::size_t index) {
    if (!ready()) return CALC_ERROR_INVALID_STATE;
    if (index >= catalog_.count) return CALC_ERROR_INVALID_ARGUMENT;
    candidate_ = catalog_;
    for (std::size_t position = index + 1U; position < candidate_.count; ++position)
        candidate_.profiles[position - 1U] = candidate_.profiles[position];
    candidate_.profiles[candidate_.count - 1U] = {};
    --candidate_.count;
    if (candidate_.has_default) {
        if (candidate_.default_index == index) {
            candidate_.has_default = false;
            candidate_.default_index = 0U;
        } else if (candidate_.default_index > index) {
            --candidate_.default_index;
        }
    }
    ++candidate_.sequence;
    return commit();
}

CalcResult Manager::reset() {
    if (store_.load == nullptr || store_.replace == nullptr)
        return CALC_ERROR_INVALID_STATE;
    candidate_ = {};
    candidate_.sequence = catalog_.sequence + 1U;
    return commit();
}

}  // namespace calc::shares
