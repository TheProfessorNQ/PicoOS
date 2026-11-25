#pragma once
#include "fit.hpp"
#include <bit>
#include <calc/versioned_settings.hpp>
#include <cstdint>

namespace feature {
struct Document {
  std::array<char, 32> name{};
  bool three{}, inch{};
  Kind requested{};
  std::size_t count{};
  std::array<Vec, max_points> points{};
};
constexpr std::size_t encoded_capacity = 40 + 24 * max_points;
inline std::size_t encode(const Document &d, std::span<std::uint8_t> b) {
  if (d.count > max_points || static_cast<unsigned>(d.requested) > 9 ||
      (d.requested != Kind::automatic && is3(d.requested) != d.three) ||
      d.name[31] != 0)
    return 0;
  for (char c : d.name)
    if (c != 0 && (c < 32 || c > 126))
      return 0;
  for (std::size_t i = 0; i < d.count; ++i) {
    const auto p = d.points[i];
    if (!math::isfinite(p.x) || !math::isfinite(p.y) || !math::isfinite(p.z) ||
        math::abs(p.x) > 1e9 || math::abs(p.y) > 1e9 || math::abs(p.z) > 1e9 ||
        (!d.three && p.z != 0))
      return 0;
  }
  const auto size = 40 + d.count * 24;
  if (d.count > max_points || b.size() < size)
    return 0;
  std::fill(b.begin(), b.end(), std::uint8_t{0});
  b[0] = d.three ? 1 : 0;
  b[1] = d.inch ? 1 : 0;
  b[2] = static_cast<std::uint8_t>(d.requested);
  calc::sdk::detail::write_u32(b, 4, static_cast<std::uint32_t>(d.count));
  for (unsigned i = 0; i < 31; ++i)
    b[8 + i] = static_cast<std::uint8_t>(d.name[i]);
  for (std::size_t i = 0; i < d.count; ++i) {
    const double v[]{d.points[i].x, d.points[i].y, d.points[i].z};
    for (unsigned j = 0; j < 3; ++j) {
      const auto bits = std::bit_cast<std::uint64_t>(v[j]);
      for (unsigned k = 0; k < 8; ++k)
        b[40 + i * 24 + j * 8 + k] = static_cast<std::uint8_t>(bits >> (k * 8));
    }
  }
  return size;
}
inline bool decode(std::span<const std::uint8_t> b, Document &d) {
  if (b.size() < 40 || b[0] > 1 || b[1] > 1 || b[2] > 9 || b[3] != 0 ||
      b[39] != 0)
    return false;
  const auto n = calc::sdk::detail::read_u32(b, 4);
  if (n > max_points || b.size() != 40 + n * 24)
    return false;
  const auto k = static_cast<Kind>(b[2]);
  if (k != Kind::automatic && is3(k) != (b[0] != 0))
    return false;
  for (unsigned i = 0; i < 31; ++i)
    if (b[8 + i] != 0 && (b[8 + i] < 32 || b[8 + i] > 126))
      return false;
  for (std::size_t i = 0; i < n; ++i)
    for (unsigned j = 0; j < 3; ++j) {
      std::uint64_t bits{};
      for (unsigned z = 0; z < 8; ++z)
        bits |= static_cast<std::uint64_t>(b[40 + i * 24 + j * 8 + z])
                << (z * 8);
      const double value = std::bit_cast<double>(bits);
      if (!math::isfinite(value) || math::abs(value) > 1e9 ||
          (b[0] == 0 && j == 2 && value != 0))
        return false;
    }
  d = {};
  d.count = n;
  d.three = b[0] != 0;
  d.inch = b[1] != 0;
  d.requested = k;
  for (unsigned i = 0; i < 31; ++i)
    d.name[i] = static_cast<char>(b[8 + i]);
  for (std::size_t i = 0; i < n; ++i) {
    double v[3]{};
    for (unsigned j = 0; j < 3; ++j) {
      std::uint64_t bits{};
      for (unsigned z = 0; z < 8; ++z)
        bits |= static_cast<std::uint64_t>(b[40 + i * 24 + j * 8 + z])
                << (z * 8);
      v[j] = std::bit_cast<double>(bits);
    }
    d.points[i] = {v[0], v[1], v[2]};
  }
  return true;
}
inline bool number(std::string_view text, double &value) {
  if (text.empty() || text.size() > 31)
    return false;
  // Strict decimal/scientific notation; no NaN, infinity or libc hex literals.
  std::size_t i = 0;
  if (text[i] == '+' || text[i] == '-')
    ++i;
  bool digit = false;
  while (i < text.size() && text[i] >= '0' && text[i] <= '9') {
    ++i;
    digit = true;
  }
  if (i < text.size() && text[i] == '.') {
    ++i;
    while (i < text.size() && text[i] >= '0' && text[i] <= '9') {
      ++i;
      digit = true;
    }
  }
  if (!digit)
    return false;
  if (i < text.size() && (text[i] == 'e' || text[i] == 'E')) {
    ++i;
    if (i < text.size() && (text[i] == '+' || text[i] == '-'))
      ++i;
    const auto start = i;
    while (i < text.size() && text[i] >= '0' && text[i] <= '9')
      ++i;
    if (i == start)
      return false;
  }
  if (i != text.size())
    return false;
  bool negative = text[0] == '-';
  i = (text[0] == '-' || text[0] == '+') ? 1 : 0;
  value = 0;
  int decimals = 0;
  bool fraction = false;
  for (; i < text.size() && text[i] != 'e' && text[i] != 'E'; ++i) {
    if (text[i] == '.') {
      fraction = true;
      continue;
    }
    value = value * 10 + (text[i] - '0');
    if (fraction)
      ++decimals;
  }
  int exponent = 0;
  if (i < text.size()) {
    ++i;
    bool minus = text[i] == '-';
    if (text[i] == '+' || text[i] == '-')
      ++i;
    for (; i < text.size(); ++i) {
      exponent = exponent * 10 + (text[i] - '0');
      if (exponent > 300)
        return false;
    }
    if (minus)
      exponent = -exponent;
  }
  value *= math::pow(10., exponent - decimals);
  if (negative)
    value = -value;
  return math::isfinite(value) && math::abs(value) <= 1e9;
}
class Store {
  const CalcFilesApi *files_;
  std::array<std::uint8_t, encoded_capacity> bytes_{};
  static void path(std::uint32_t id, char (&out)[24]) {
    out[0] = 'f';
    for (unsigned i = 0; i < 8; ++i) {
      out[8 - i] = "0123456789abcdef"[id & 15U];
      id >>= 4;
    }
    std::copy_n(".fit", 5, out + 9);
  }
  CalcResult write_index() {
    std::array<std::uint8_t, 4> b{};
    calc::sdk::detail::write_u32(b, 0, count);
    calc::sdk::VersionedSettings<4> s(files_, "library.idx");
    return s.save(1, b);
  }

public:
  std::uint32_t count{};
  bool writable{};
  explicit Store(const CalcFilesApi *f) : files_(f) {}
  CalcResult load(std::uint32_t id, Document &d) {
    char p[24]{};
    path(id, p);
    calc::sdk::VersionedSettings<encoded_capacity> s(files_, p);
    auto r = s.load();
    if (r.state == calc::sdk::SettingsLoadState::missing)
      return CALC_ERROR_NOT_FOUND;
    if (r.state != calc::sdk::SettingsLoadState::loaded || r.schema != 1 ||
        !decode(r.payload, d))
      return CALC_ERROR_IO;
    return CALC_OK;
  }
  CalcResult init() {
    calc::sdk::VersionedSettings<4> s(files_, "library.idx");
    const auto r = s.load();
    if (r.state == calc::sdk::SettingsLoadState::loaded && r.schema == 1 &&
        r.payload.size() == 4)
      count = calc::sdk::detail::read_u32(r.payload, 0);
    else if (r.state != calc::sdk::SettingsLoadState::missing)
      return CALC_ERROR_IO;
    // Complete a feature-first/index-second interrupted creation, never
    // overwrite it.
    bool recovered = false;
    Document d;
    for (;;) {
      if (count == 0xffffffffU)
        return CALC_ERROR_NO_SPACE;
      const auto result = load(count + 1, d);
      if (result == CALC_ERROR_NOT_FOUND)
        break;
      if (result != CALC_OK)
        return result;
      ++count;
      recovered = true;
    }
    if (recovered) {
      const auto result = write_index();
      if (result != CALC_OK)
        return result;
    }
    writable = true;
    return CALC_OK;
  }
  CalcResult save(std::uint32_t &id, const Document &d) {
    if (!writable)
      return CALC_ERROR_IO;
    if (id == 0 && count == 0xffffffffU)
      return CALC_ERROR_NO_SPACE;
    const auto target = id ? id : count + 1;
    char p[24]{};
    path(target, p);
    const auto size = encode(d, bytes_);
    if (!size)
      return CALC_ERROR_INVALID_ARGUMENT;
    calc::sdk::VersionedSettings<encoded_capacity> s(files_, p);
    auto result = s.save(1, {bytes_.data(), size});
    if (result != CALC_OK)
      return result;
    if (id == 0) {
      id = target;
      count = target;
      result = write_index();
      if (result != CALC_OK)
        writable = false;
    }
    return result;
  }
};
} // namespace feature
