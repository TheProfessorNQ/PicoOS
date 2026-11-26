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
};

struct ExtractionStats {
    std::size_t raw_instances{};
    std::size_t descriptive_matches{};
    std::size_t missing_capabilities{};
};

// Assemble named IPv4 printer endpoints from advertised services. The platform
// probes each candidate and may retain it even when it cannot render a job.
[[nodiscard]] CalcResult extract_candidates(
    const calc::mdns::RecordSet& records,
    std::array<Candidate, maximum_candidates>& candidates,
    std::size_t& count, ExtractionStats& stats);

}  // namespace calc::print::mdns_discovery

#endif
