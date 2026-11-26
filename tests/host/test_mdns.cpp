#include <calc/mdns.hpp>
#include <calc/printer_mdns.hpp>

#include <array>
#include <cstdlib>
#include <iostream>
#include <span>
#include <string_view>
#include <vector>

namespace {

void require(const bool condition, const char* message) {
    if (!condition) {
        std::cerr << "FAIL: " << message << '\n';
        std::exit(1);
    }
}

void u16(std::vector<std::uint8_t>& bytes, const std::uint16_t value) {
    bytes.push_back(static_cast<std::uint8_t>(value >> 8U));
    bytes.push_back(static_cast<std::uint8_t>(value));
}

void u32(std::vector<std::uint8_t>& bytes, const std::uint32_t value) {
    bytes.push_back(static_cast<std::uint8_t>(value >> 24U));
    bytes.push_back(static_cast<std::uint8_t>(value >> 16U));
    bytes.push_back(static_cast<std::uint8_t>(value >> 8U));
    bytes.push_back(static_cast<std::uint8_t>(value));
}

void name(std::vector<std::uint8_t>& bytes, std::string_view value) {
    while (!value.empty()) {
        const std::size_t separator = value.find('.');
        const std::string_view label = value.substr(0U, separator);
        require(!label.empty() && label.size() <= 63U, "fixture DNS label fits");
        bytes.push_back(static_cast<std::uint8_t>(label.size()));
        bytes.insert(bytes.end(), label.begin(), label.end());
        value = separator == std::string_view::npos
            ? std::string_view{} : value.substr(separator + 1U);
    }
    bytes.push_back(0U);
}

void record_header(std::vector<std::uint8_t>& bytes, const std::string_view owner,
                   const std::uint16_t type, const std::uint16_t data_size,
                   const std::uint32_t ttl = 120U) {
    name(bytes, owner);
    u16(bytes, type);
    u16(bytes, 0x8001U);
    u32(bytes, ttl);
    u16(bytes, data_size);
}

std::vector<std::uint8_t> encoded_name(const std::string_view value) {
    std::vector<std::uint8_t> bytes;
    name(bytes, value);
    return bytes;
}

void ptr(std::vector<std::uint8_t>& bytes, const std::string_view owner,
         const std::string_view target) {
    const auto data = encoded_name(target);
    record_header(bytes, owner, 12U, static_cast<std::uint16_t>(data.size()));
    bytes.insert(bytes.end(), data.begin(), data.end());
}

void srv(std::vector<std::uint8_t>& bytes, const std::string_view owner,
         const std::uint16_t port, const std::string_view target) {
    const auto host = encoded_name(target);
    record_header(bytes, owner, 33U,
                  static_cast<std::uint16_t>(6U + host.size()));
    u16(bytes, 0U);
    u16(bytes, 0U);
    u16(bytes, port);
    bytes.insert(bytes.end(), host.begin(), host.end());
}

void txt(std::vector<std::uint8_t>& bytes, const std::string_view owner,
         const std::span<const std::string_view> entries) {
    std::size_t size{};
    for (const std::string_view entry : entries) size += 1U + entry.size();
    record_header(bytes, owner, 16U, static_cast<std::uint16_t>(size));
    for (const std::string_view entry : entries) {
        bytes.push_back(static_cast<std::uint8_t>(entry.size()));
        bytes.insert(bytes.end(), entry.begin(), entry.end());
    }
}

void address(std::vector<std::uint8_t>& bytes, const std::string_view owner,
             const std::array<std::uint8_t, 4U>& value) {
    record_header(bytes, owner, 1U, 4U);
    bytes.insert(bytes.end(), value.begin(), value.end());
}

std::vector<std::uint8_t> printer_response() {
    constexpr std::string_view raw_instance =
        "Inspection Lab._pdl-datastream._tcp.local";
    constexpr std::string_view ipp_instance = "Inspection Lab._ipp._tcp.local";
    std::vector<std::uint8_t> bytes;
    u16(bytes, 0U);
    u16(bytes, 0x8400U);
    u16(bytes, 0U);
    u16(bytes, 7U);
    u16(bytes, 0U);
    u16(bytes, 0U);
    ptr(bytes, "_pdl-datastream._tcp.local", raw_instance);
    ptr(bytes, "_ipp._tcp.local", ipp_instance);
    srv(bytes, raw_instance, 9100U, "lab-printer.local");
    srv(bytes, ipp_instance, 631U, "lab-printer.local");
    constexpr std::array raw_txt{
        std::string_view{"pdl=application/pdf,application/postscript,application/vnd.hp-PCL"},
        std::string_view{"ty=Precision Color 500"}};
    txt(bytes, raw_instance, raw_txt);
    constexpr std::array ipp_txt{std::string_view{"note=Inspection Room"}};
    txt(bytes, ipp_instance, ipp_txt);
    address(bytes, "lab-printer.local", {192U, 168U, 2U, 55U});
    return bytes;
}

std::vector<std::uint8_t> ipp_only_response() {
    constexpr std::string_view instance = "Office Printer._ipp._tcp.local";
    std::vector<std::uint8_t> bytes;
    u16(bytes, 0U);
    u16(bytes, 0x8400U);
    u16(bytes, 0U);
    u16(bytes, 4U);
    u16(bytes, 0U);
    u16(bytes, 0U);
    ptr(bytes, "_ipp._tcp.local", instance);
    srv(bytes, instance, 631U, "office-printer.local");
    constexpr std::array entries{std::string_view{"pdl=application/pdf"}};
    txt(bytes, instance, entries);
    address(bytes, "office-printer.local", {192U, 168U, 2U, 56U});
    return bytes;
}

std::vector<std::uint8_t> ipps_alias_response() {
    constexpr std::string_view instance = "Inspection Lab._ipps._tcp.local";
    std::vector<std::uint8_t> bytes;
    u16(bytes, 0U);
    u16(bytes, 0x8400U);
    u16(bytes, 0U);
    u16(bytes, 3U);
    u16(bytes, 0U);
    u16(bytes, 0U);
    ptr(bytes, "_ipps._tcp.local", instance);
    srv(bytes, instance, 443U, "lab-printer.local");
    constexpr std::array entries{std::string_view{"pdl=application/pdf"}};
    txt(bytes, instance, entries);
    return bytes;
}

}  // namespace

int main() {
    using calc::mdns::DecodeError;

    calc::mdns::RecordSet records;
    const std::vector<std::uint8_t> response = printer_response();
    require(records.append_response(response) == DecodeError::none &&
                records.count() == 7U,
            "bounded decoder retains the printer DNS-SD records");
    require(calc::mdns::text_value(*records.record(4U), "PDL") ==
                "application/pdf,application/postscript,application/vnd.hp-PCL" &&
                calc::mdns::text_value(*records.record(4U), "ty") ==
                "Precision Color 500",
            "TXT keys are found case-insensitively without allocation");

    std::array<calc::print::mdns_discovery::Candidate,
               calc::print::mdns_discovery::maximum_candidates> candidates{};
    calc::print::mdns_discovery::ExtractionStats stats{};
    std::size_t count{};
    require(calc::print::mdns_discovery::extract_candidates(
                records, candidates, count, stats) == CALC_OK && count == 1U &&
                stats.raw_instances == 1U && stats.descriptive_matches == 1U &&
                stats.missing_capabilities == 0U,
            "raw plus IPP evidence creates one qualified candidate");
    const calc::print::Profile& profile = candidates[0].profile;
    require(profile.name_text() == "Inspection Lab" &&
                profile.host_text() == "192.168.2.55" &&
                profile.model_text() == "Precision Color 500" &&
                (profile.evidence & calc::print::evidence_mdns) != 0U &&
                (profile.evidence & calc::print::evidence_ipp) != 0U &&
                (profile.evidence & calc::print::evidence_raw_port) == 0U &&
                (profile.languages & calc::print::language_bit(
                    calc::print::Language::pdf)) != 0U &&
                (profile.languages & calc::print::language_bit(
                    calc::print::Language::postscript)) != 0U &&
                (profile.languages & calc::print::language_bit(
                    calc::print::Language::pcl5e)) != 0U,
            "candidate contains stable identity, address, model, and advertised PDLs");
    const auto first_id = profile.id;
    const std::vector<std::uint8_t> ipps_alias = ipps_alias_response();
    require(records.append_response(ipps_alias) == DecodeError::none &&
                calc::print::mdns_discovery::extract_candidates(
                    records, candidates, count, stats) == CALC_OK && count == 1U &&
                candidates[0].profile.id == first_id,
            "IPP and IPPS aliases for one hostname retain one durable identity");

    calc::mdns::RecordSet ipp_only_records;
    const std::vector<std::uint8_t> ipp_only = ipp_only_response();
    require(ipp_only_records.append_response(ipp_only) == DecodeError::none &&
                calc::print::mdns_discovery::extract_candidates(
                    ipp_only_records, candidates, count, stats) == CALC_OK &&
                count == 1U && stats.raw_instances == 0U &&
                stats.descriptive_matches == 1U,
            "IPP discovery can nominate a candidate for the required live raw-port probe");

    calc::mdns::RecordSet canon;
    std::vector<uint8_t> beacon{0,0,0x84,0,0,0,0,3,0,0,0,0};
    const auto instance = "Canon TR7000 series._canon-chmp._tcp.local";
    ptr(beacon,"_canon-chmp._tcp.local",instance);
    srv(beacon,instance,80,"canon.local");
    address(beacon,"canon.local",{10,0,0,142});
    require(canon.append_response(beacon)==DecodeError::none &&
            calc::print::mdns_discovery::extract_candidates(canon,candidates,count,stats)==CALC_OK &&
            count==1 && candidates[0].profile.label_text()=="Canon TR7000 series" &&
            candidates[0].profile.ipp_port==631 && candidates[0].profile.ipp_path()=="/ipp/print" &&
            candidates[0].profile.languages==0 && valid(candidates[0].profile),
            "Canon management beacon supplies a visible name and a separate IPP probe target");

    std::vector<std::uint8_t> compressed;
    u16(compressed, 0U);
    u16(compressed, 0x8400U);
    u16(compressed, 0U);
    u16(compressed, 2U);
    u16(compressed, 0U);
    u16(compressed, 0U);
    address(compressed, "compressed.local", {10U, 0U, 0U, 4U});
    compressed.push_back(0xc0U);
    compressed.push_back(0x0cU);
    u16(compressed, 1U);
    u16(compressed, 1U);
    u32(compressed, 120U);
    u16(compressed, 4U);
    compressed.insert(compressed.end(), {10U, 0U, 0U, 4U});
    calc::mdns::RecordSet compressed_records;
    require(compressed_records.append_response(compressed) == DecodeError::none &&
                compressed_records.count() == 1U,
            "compressed names decode safely and duplicate records collapse");

    std::vector<std::uint8_t> query(12U, 0U);
    require(records.append_response(query) == DecodeError::not_response,
            "queries are not mistaken for discovery responses");
    std::vector<std::uint8_t> loop{0U, 0U, 0x84U, 0U, 0U, 0U, 0U, 1U,
                                  0U, 0U, 0U, 0U, 0xc0U, 0x0cU};
    require(records.append_response(loop) == DecodeError::truncated,
            "compression loops and truncated records fail closed");

    std::cout << "mDNS and printer DNS-SD tests passed\n";
    return 0;
}
