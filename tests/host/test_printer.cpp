#include <calc/printer.hpp>

#include <algorithm>
#include <cstdlib>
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
void assign(std::array<char, Size>& destination, const std::string_view source) {
    require(source.size() < Size, "test string fits");
    std::copy(source.begin(), source.end(), destination.begin());
    destination[source.size()] = '\0';
}

calc::print::Profile printer(const std::string_view id, const std::string_view name,
                             const std::string_view host) {
    calc::print::Profile profile{};
    assign(profile.id, id);
    assign(profile.display_name, name);
    assign(profile.host, host);
    assign(profile.model, "Laser Printer 4000");
    profile.evidence = calc::print::evidence_mdns | calc::print::evidence_raw_port |
                       calc::print::evidence_ipp;
    profile.languages = calc::print::language_bit(calc::print::Language::pdf) |
                        calc::print::language_bit(calc::print::Language::postscript) |
                        calc::print::language_bit(calc::print::Language::pcl5e);
    profile.paper_sizes = calc::print::paper_letter | calc::print::paper_a4;
    profile.features = calc::print::feature_duplex;
    profile.default_paper = calc::print::paper_letter;
    profile.resolution_dpi = 600U;
    profile.last_seen_unix_seconds = 1'794'000'000;
    return profile;
}

}  // namespace

int main() {
    using namespace calc::print;
    Catalog catalog{};
    Profile first = printer("printer.office", "Office Laser", "192.168.1.44");
    require(first.label_text() == "Laser Printer 4000", "detected model labels discovered printer");
    first.flags |= profile_user_name;
    require(first.label_text() == "Office Laser", "explicit user alias overrides model label");
    first.flags = profile_none;
    auto unknown_model = first;
    unknown_model.model.fill('\0');
    require(unknown_model.label_text() == "Office Laser", "missing model falls back to advertised name");
    require(valid(first) && effective_language(first) == Language::pdf,
            "valid discovered printer prefers direct PDF");
    std::size_t index{};
    require(merge_discovery(catalog, first, index) == CALC_OK && index == 0U &&
                catalog.count == 1U,
            "first discovery creates profile");
    require(set_default(catalog, 0U) == CALC_OK && catalog.has_default,
            "stored default printer");

    catalog.profiles[0].flags = profile_user_name | profile_user_language | profile_user_paper;
    assign(catalog.profiles[0].display_name, "Inspection Room");
    catalog.profiles[0].preferred_language = Language::pcl5e;
    catalog.profiles[0].default_paper = paper_a4;
    Profile refreshed = first;
    assign(refreshed.display_name, "Vendor Default Name");
    assign(refreshed.host, "printer-office.local");
    refreshed.features |= feature_color;
    refreshed.last_seen_unix_seconds += 300;
    require(merge_discovery(catalog, refreshed, index) == CALC_OK && index == 0U &&
                catalog.profiles[0].name_text() == "Inspection Room" &&
                catalog.profiles[0].host_text() == "printer-office.local" &&
                catalog.profiles[0].preferred_language == Language::pcl5e &&
                catalog.profiles[0].default_paper == paper_a4 &&
                (catalog.profiles[0].features & feature_color) != 0U,
            "rediscovery refreshes facts and preserves explicit preferences");

    Profile second = printer("printer.shipping", "Shipping", "192.168.1.45");
    second.languages = language_bit(Language::plain_text) | language_bit(Language::pcl5e);
    second.default_paper = paper_letter;
    require(merge_discovery(catalog, second, index) == CALC_OK && index == 1U &&
                effective_language(catalog.profiles[1]) == Language::pcl5e,
            "fallback language policy prefers PCL over plain text");

    const auto encoded = encode(catalog);
    std::array<std::uint8_t, encoded_catalog_size> direct{};
    require(encode_into(catalog, direct) && direct == encoded,
            "resident-buffer encoding preserves the catalog format");
    direct.fill(0xa5U);
    require(!encode_into(catalog, std::span<std::uint8_t>(direct).first(16U)) &&
                direct.front() == 0xa5U && direct.back() == 0xa5U,
            "wrong-sized output is rejected without writing");
    require(std::string_view(reinterpret_cast<const char*>(encoded.data()), 4U) == "PPRF",
            "catalog encoded with printer magic");
    Catalog decoded{};
    require(decode(encoded, decoded) == CatalogError::none && decoded.count == 2U &&
                decoded.has_default && decoded.default_index == 0U &&
                decoded.profiles[0].name_text() == "Inspection Room" &&
                decoded.profiles[1].host_text() == "192.168.1.45",
            "profile catalog round trip");

    auto unsupported = first;
    unsupported.languages = 0;
    Catalog found{};
    require(merge_discovery(found, unsupported, index)==CALC_OK &&
            set_default(found,index)==CALC_ERROR_UNSUPPORTED, "unprintable discoveries remain visible");
    unsupported.languages = language_bit(Language::pwg_raster);
    unsupported.pwg_dpi = 600;
    require(unsupported.set_ipp_endpoint(8631,"/printers/canon") &&
            !unsupported.set_ipp_endpoint(631,"/queue\\r\\nBad: x") &&
            merge_discovery(found,unsupported,index)==CALC_OK &&
            decode(encode(found),decoded)==CatalogError::none && decoded.profiles[0].ipp_port==8631 &&
            decoded.profiles[0].ipp_path()=="/printers/canon" && decoded.profiles[0].pwg_dpi==600,
            "validated IPP endpoint and raster settings survive catalog reload");
    auto damaged = encoded;
    damaged[400] ^= 0x80U;
    require(decode(damaged, decoded) == CatalogError::crc,
            "catalog corruption detected before parsing");
    damaged = encoded;
    damaged[32U + 465U] = 1U;
    std::uint32_t crc = 0xffff'ffffU;
    for (std::size_t byte_index = 0U; byte_index < damaged.size(); ++byte_index) {
        const std::uint8_t byte = byte_index >= 12U && byte_index < 16U ? 0U : damaged[byte_index];
        crc ^= byte;
        for (int bit = 0; bit < 8; ++bit)
            crc = (crc >> 1U) ^ (0xedb8'8320U & (0U - (crc & 1U)));
    }
    crc = ~crc;
    for (std::size_t byte_index = 0U; byte_index < 4U; ++byte_index)
        damaged[12U + byte_index] = static_cast<std::uint8_t>(crc >> (byte_index * 8U));
    require(decode(damaged, decoded) == CatalogError::reserved,
            "nonzero future fields rejected even with valid checksum");

    Profile invalid = first;
    invalid.port = 515U;
    require(!valid(invalid), "non-9100 transport is outside the printing contract");
    std::cout << "printer profile tests passed\n";
    return 0;
}
