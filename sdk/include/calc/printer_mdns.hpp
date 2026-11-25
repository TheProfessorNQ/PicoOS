#ifndef CALC_PRINTER_MDNS_HPP
#define CALC_PRINTER_MDNS_HPP

#include <calc/mdns.hpp>
#include <calc/network_discovery.hpp>
#include <calc/printer.hpp>

#include <array>
#include <cstddef>

namespace calc::print::mdns_discovery {

inline constexpr std::size_t maximum_candidates = maximum_profiles;

struct Candidate {
    Profile profile{};
    network_discovery::Ipv4Address address{};
    std::array<char, calc::mdns::maximum_name_bytes + 1U> ipp_resource{};
};

struct ExtractionStats {
    std::size_t raw_instances{};
    std::size_t descriptive_matches{};
    std::size_t missing_capabilities{};
};

// Correlates PTR -> SRV -> A and TXT records. A candidate requires IPP/IPPS
// discovery and at least one recognized PDL. _pdl-datastream enriches it when
// present, but a live TCP 9100 probe supplies the required raw-print evidence
// before the platform may save the candidate.
[[nodiscard]] CalcResult extract_candidates(
    const calc::mdns::RecordSet& records,
    std::array<Candidate, maximum_candidates>& candidates,
    std::size_t& count, ExtractionStats& stats);

}  // namespace calc::print::mdns_discovery

#endif
