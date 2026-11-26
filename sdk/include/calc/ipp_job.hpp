#pragma once
#include <calc/printer.hpp>

namespace calc::ipp {
struct JobRequest {
    std::array<uint8_t, 1024> bytes{};
    size_t size{};
    CalcResult build(const print::Profile &profile, uint64_t document_bytes);
};

// Incrementally consume the HTTP envelope and IPP attributes. TCP segmentation
// and HTTP chunk boundaries are independent of IPP attribute boundaries.
class JobReply {
  public:
    void feed(std::span<const uint8_t> bytes);
    CalcResult result() const { return result_; }

  private:
    enum class Phase { status, headers, body, chunk_size, chunk, chunk_cr, chunk_lf, trailers };
    void finish_line();
    void body_byte(uint8_t byte);
    Phase phase_{Phase::status};
    std::array<char, 256> line_{};
    size_t line_size_{};
    bool long_line_{}, chunked_{};
    uint32_t chunk_left_{};
    unsigned ipp_bytes_{}, attr_step_{}, remaining_{};
    bool ipp_group_{}, ipp_done_{}, has_length_{};
    uint32_t body_left_{};
    CalcResult result_{CALC_ERROR_WOULD_BLOCK};
};
} // namespace calc::ipp
