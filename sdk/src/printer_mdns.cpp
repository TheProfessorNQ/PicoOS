#include <calc/printer_mdns.hpp>

#include <algorithm>
#include <array>
#include <string_view>

namespace calc::print::mdns_discovery {
namespace {

constexpr std::string_view canon_service = "_canon-chmp._tcp.local";
constexpr std::string_view raw_service = "_pdl-datastream._tcp.local";
constexpr std::string_view ipp_service = "_ipp._tcp.local";
constexpr std::string_view ipps_service = "_ipps._tcp.local";

template <std::size_t Size>
bool assign(std::array<char, Size>& destination, const std::string_view source) {
    if (source.empty() || source.size() >= Size) return false;
    destination.fill('\0');
    std::copy(source.begin(), source.end(), destination.begin());
    return true;
}

char lower(const char value) {
    return value >= 'A' && value <= 'Z' ? static_cast<char>(value - 'A' + 'a') : value;
}

bool equal_case_insensitive(const std::string_view left,
                            const std::string_view right) {
    if (left.size() != right.size()) return false;
    for (std::size_t index = 0U; index < left.size(); ++index)
        if (lower(left[index]) != lower(right[index])) return false;
    return true;
}

bool has_pdl(const std::string_view value, const std::string_view wanted) {
    std::size_t start{};
    while (start <= value.size()) {
        const std::size_t comma = value.find(',', start);
        std::string_view token = value.substr(
            start, comma == std::string_view::npos ? value.size() - start : comma - start);
        while (!token.empty() && (token.front() == ' ' || token.front() == '\t'))
            token.remove_prefix(1U);
        while (!token.empty() && (token.back() == ' ' || token.back() == '\t'))
            token.remove_suffix(1U);
        if (equal_case_insensitive(token, wanted)) return true;
        if (comma == std::string_view::npos) break;
        start = comma + 1U;
    }
    return false;
}

const calc::mdns::Record* find_service(const calc::mdns::RecordSet& records,
                                       const std::string_view instance) {
    for (std::size_t index = 0U; index < records.count(); ++index) {
        const calc::mdns::Record* record = records.record(index);
        if (record != nullptr && record->type == calc::mdns::RecordType::service &&
            calc::mdns::equal_name(record->owner_text(), instance)) return record;
    }
    return nullptr;
}

const calc::mdns::Record* find_address(const calc::mdns::RecordSet& records,
                                       const std::string_view hostname) {
    for (std::size_t index = 0U; index < records.count(); ++index) {
        const calc::mdns::Record* record = records.record(index);
        if (record != nullptr && record->type == calc::mdns::RecordType::address_v4 &&
            calc::mdns::equal_name(record->owner_text(), hostname)) return record;
    }
    return nullptr;
}

std::uint32_t languages_from_txt(const calc::mdns::RecordSet& records,
                                 const std::string_view instance) {
    std::uint32_t languages{};
    for (std::size_t index = 0U; index < records.count(); ++index) {
        const calc::mdns::Record* record = records.record(index);
        if (record == nullptr || record->type != calc::mdns::RecordType::text ||
            !calc::mdns::equal_name(record->owner_text(), instance)) continue;
        const std::string_view pdl = calc::mdns::text_value(*record, "pdl");
        if (has_pdl(pdl, "application/pdf"))
            languages |= language_bit(Language::pdf);
        if (has_pdl(pdl, "application/postscript") ||
            has_pdl(pdl, "application/vnd.cups-postscript"))
            languages |= language_bit(Language::postscript);
        if (has_pdl(pdl, "application/vnd.hp-pcl") ||
            has_pdl(pdl, "application/pcl") || has_pdl(pdl, "application/x-pcl"))
            languages |= language_bit(Language::pcl5e);
        if (has_pdl(pdl, "text/plain"))
            languages |= language_bit(Language::plain_text);
    }
    return languages;
}

std::string_view value_from_txt(const calc::mdns::RecordSet& records,
                                const std::string_view instance,
                                const std::string_view key) {
    for (std::size_t index = 0U; index < records.count(); ++index) {
        const calc::mdns::Record* record = records.record(index);
        if (record != nullptr && record->type == calc::mdns::RecordType::text &&
            calc::mdns::equal_name(record->owner_text(), instance)) {
            const std::string_view value = calc::mdns::text_value(*record, key);
            if (!value.empty()) return value;
        }
    }
    return {};
}

std::string_view model_from_txt(const calc::mdns::RecordSet& records,
                                const std::string_view first,
                                const std::string_view second) {
    constexpr std::array<std::string_view, 3U> keys{"ty", "product", "note"};
    for (const std::string_view key : keys) {
        for (const std::string_view instance : {first, second}) {
            for (std::size_t index = 0U; index < records.count(); ++index) {
                const calc::mdns::Record* record = records.record(index);
                if (record == nullptr || record->type != calc::mdns::RecordType::text ||
                    !calc::mdns::equal_name(record->owner_text(), instance)) continue;
                std::string_view value = calc::mdns::text_value(*record, key);
                if (value.size() >= 2U && value.front() == '(' && value.back() == ')')
                    value = value.substr(1U, value.size() - 2U);
                if (!value.empty()) return value;
            }
        }
    }
    return {};
}

std::string_view display_name(const std::string_view instance) {
    for (const std::string_view suffix : {raw_service, ipp_service, ipps_service, canon_service}) {
        if (instance.size() > suffix.size() + 1U &&
            instance[instance.size() - suffix.size() - 1U] == '.' &&
            calc::mdns::equal_name(instance.substr(instance.size() - suffix.size()), suffix))
            return instance.substr(0U, instance.size() - suffix.size() - 1U);
    }
    return instance;
}

std::uint64_t identity_hash(const std::string_view first,
                            const std::string_view second) {
    std::uint64_t hash = 14'695'981'039'346'656'037ULL;
    for (const std::string_view value : {first, second}) {
        for (const char character : value) {
            hash ^= static_cast<std::uint8_t>(lower(character));
            hash *= 1'099'511'628'211ULL;
        }
        hash ^= 0xffU;
        hash *= 1'099'511'628'211ULL;
    }
    return hash;
}

bool make_id(std::array<char, 33U>& destination, const std::uint64_t hash) {
    constexpr std::array<char, 16U> hex{
        '0', '1', '2', '3', '4', '5', '6', '7',
        '8', '9', 'a', 'b', 'c', 'd', 'e', 'f'};
    destination.fill('\0');
    constexpr std::string_view prefix = "mdns-";
    std::copy(prefix.begin(), prefix.end(), destination.begin());
    for (std::size_t index = 0U; index < 16U; ++index) {
        const std::size_t shift = (15U - index) * 4U;
        destination[prefix.size() + index] = hex[(hash >> shift) & 0x0fU];
    }
    return true;
}

bool make_host(std::array<char, 254U>& destination,
               const std::array<std::uint8_t, 4U>& address) {
    destination.fill('\0');
    std::size_t position{};
    for (std::size_t octet = 0U; octet < address.size(); ++octet) {
        std::array<char, 3U> reverse{};
        std::size_t digits{};
        std::uint32_t value = address[octet];
        do {
            reverse[digits++] = static_cast<char>('0' + value % 10U);
            value /= 10U;
        } while (value != 0U);
        while (digits != 0U) destination[position++] = reverse[--digits];
        if (octet + 1U < address.size()) destination[position++] = '.';
    }
    return true;
}

bool same_address(const std::array<std::uint8_t, 4U>& left,
                  const std::array<std::uint8_t, 4U>& right) {
    return left == right;
}

}  // namespace

CalcResult extract_candidates(const calc::mdns::RecordSet& records,
                              std::array<Candidate, maximum_candidates>& candidates,
                              std::size_t& count, ExtractionStats& stats) {
    candidates = {};
    count = 0U;
    stats = {};
    for (std::size_t index = 0U; index < records.count(); ++index) {
        const calc::mdns::Record* record = records.record(index);
        if (record != nullptr && record->type == calc::mdns::RecordType::pointer &&
            calc::mdns::equal_name(record->owner_text(), raw_service))
            ++stats.raw_instances;
    }
    // Prefer a directly usable IPP endpoint when one device has multiple services.
    for (const auto browse_type : {ipp_service, ipps_service, canon_service, raw_service}) {
        for (std::size_t desc_index = 0U; desc_index < records.count(); ++desc_index) {
            const calc::mdns::Record* descriptive_ptr = records.record(desc_index);
            if (descriptive_ptr == nullptr ||
                descriptive_ptr->type != calc::mdns::RecordType::pointer ||
                !calc::mdns::equal_name(descriptive_ptr->owner_text(), browse_type)) continue;
            const calc::mdns::Record* descriptive_srv =
                find_service(records, descriptive_ptr->target_text());
            if (descriptive_srv == nullptr) continue;
            const calc::mdns::Record* descriptive_address =
                find_address(records, descriptive_srv->target_text());
            if (descriptive_address == nullptr) continue;
            bool duplicate{};
            for (std::size_t existing = 0U; existing < count; ++existing)
                duplicate = duplicate ||
                    candidates[existing].address.bytes == descriptive_address->address;
            if (duplicate) continue;
            ++stats.descriptive_matches;

            const calc::mdns::Record* raw_ptr{};
            for (std::size_t raw_index = 0U; raw_index < records.count(); ++raw_index) {
                const calc::mdns::Record* candidate = records.record(raw_index);
                if (candidate == nullptr || candidate->type != calc::mdns::RecordType::pointer ||
                    !calc::mdns::equal_name(candidate->owner_text(), raw_service)) continue;
                const calc::mdns::Record* service =
                    find_service(records, candidate->target_text());
                if (service == nullptr || service->port != raw_tcp_port) continue;
                const calc::mdns::Record* address =
                    find_address(records, service->target_text());
                if (address != nullptr &&
                    same_address(address->address, descriptive_address->address)) {
                    raw_ptr = candidate;
                    break;
                }
            }

            std::uint32_t languages = languages_from_txt(
                records, descriptive_ptr->target_text());
            if (raw_ptr != nullptr)
                languages |= languages_from_txt(records, raw_ptr->target_text());
            if (languages == 0U) {
                ++stats.missing_capabilities;
            }
            if (count == candidates.size()) return CALC_ERROR_NO_SPACE;

            Candidate candidate{};
            candidate.address.bytes = descriptive_address->address;
            const std::string_view resource = value_from_txt(
                records, descriptive_ptr->target_text(), "rp");

            Profile& profile = candidate.profile;
            std::string_view stable_identity = value_from_txt(
                records, descriptive_ptr->target_text(), "UUID");
            if (stable_identity.empty())
                stable_identity = value_from_txt(
                    records, descriptive_ptr->target_text(), "printer-uuid");
            if (stable_identity.empty()) stable_identity = descriptive_srv->target_text();
            static_cast<void>(make_id(profile.id,
                identity_hash(stable_identity, {})));
            std::string_view name = display_name(descriptive_ptr->target_text());
            if (!assign(profile.display_name, name)) {
                name = descriptive_srv->target_text();
                if (!assign(profile.display_name, name)) continue;
            }
            static_cast<void>(make_host(profile.host, descriptive_address->address));
            const std::string_view model = model_from_txt(
                records, descriptive_ptr->target_text(),
                raw_ptr == nullptr ? std::string_view{} : raw_ptr->target_text());
            if (!model.empty()) static_cast<void>(assign(profile.model, model));
            profile.evidence = evidence_mdns;
            if (browse_type == ipp_service || browse_type == ipps_service) profile.evidence |= evidence_ipp;
            if (browse_type == ipp_service) {
                std::array<char, 130> path{};
                if (resource.empty()) profile.set_ipp_endpoint(descriptive_srv->port, "/ipp/print");
                else if (resource.front() == '/') profile.set_ipp_endpoint(descriptive_srv->port, resource);
                else if (resource.size() + 1 < path.size()) {
                    path[0] = '/';
                    std::copy(resource.begin(), resource.end(), path.begin() + 1);
                    profile.set_ipp_endpoint(descriptive_srv->port, path.data());
                }
            } else if (browse_type == canon_service || browse_type == raw_service) {
                profile.set_ipp_endpoint(631, "/ipp/print");
            }
            profile.languages = languages;
            profile.port = raw_tcp_port;
            if (!valid(profile)) {
                profile.model.fill('\0');
                if (!valid(profile)) continue;
            }
            candidates[count++] = candidate;
        }
    }
    return CALC_OK;
}

}  // namespace calc::print::mdns_discovery
