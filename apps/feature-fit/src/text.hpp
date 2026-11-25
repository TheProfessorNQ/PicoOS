#pragma once
#include "math.hpp"
#include <array>
#include <cstdint>
#include <string_view>
namespace feature {
template <std::size_t N = 128> struct Text {
  std::array<char, N> b{};
  std::size_t size{};
  void add(std::string_view s) {
    for (char c : s)
      if (size + 1 < N)
        b[size++] = c;
    b[size] = 0;
  }
  void integer(std::uint64_t n) {
    char a[24]{};
    unsigned i = 0;
    do {
      a[i++] = static_cast<char>('0' + n % 10);
      n /= 10;
    } while (n);
    while (i) {
      const char c = a[--i];
      add({&c, 1});
    }
  }
  void number(double v) {
    if (!math::isfinite(v)) {
      add("--");
      return;
    }
    if (v == 0) {
      add("0");
      return;
    }
    if (v < 0) {
      add("-");
      v = -v;
    }
    int exponent = static_cast<int>(math::floor(math::log10(v)));
    double normalized = v / math::pow(10., exponent);
    auto mantissa =
        static_cast<std::uint64_t>(math::floor(normalized * 1e8 + .5));
    if (mantissa >= 1000000000ULL) {
      mantissa /= 10;
      ++exponent;
    }
    char digits[9]{};
    for (int i = 8; i >= 0; --i) {
      digits[i] = static_cast<char>('0' + mantissa % 10);
      mantissa /= 10;
    }
    unsigned end = 9;
    while (end > 1 && digits[end - 1] == '0')
      --end;
    const bool scientific = exponent > 7 || exponent < -5;
    const int decimal = scientific ? 1 : exponent + 1;
    if (decimal <= 0) {
      add("0.");
      for (int i = 0; i < -decimal; ++i)
        add("0");
    }
    for (unsigned i = 0; i < end; ++i) {
      if (decimal > 0 && static_cast<int>(i) == decimal)
        add(".");
      add({&digits[i], 1});
    }
    for (int i = static_cast<int>(end); i < decimal; ++i)
      add("0");
    if (scientific) {
      add("e");
      if (exponent < 0) {
        add("-");
        exponent = -exponent;
      } else
        add("+");
      integer(static_cast<unsigned>(exponent));
    }
  }
  std::string_view view() const { return {b.data(), size}; }
};
} // namespace feature
