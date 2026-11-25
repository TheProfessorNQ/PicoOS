#ifndef CALC_CLIPPED_CANVAS_HPP
#define CALC_CLIPPED_CANVAS_HPP

#include <calc/cpp.hpp>
#include <calc/font5x7.hpp>

namespace calc::sdk {

// Software scissor for bounded UI damage. Coordinates remain screen-relative.
// No framebuffer, allocation, ABI extension or global drawing state is needed.
class ClippedCanvas final {
public:
    ClippedCanvas(const Canvas& source, std::int32_t x, std::int32_t y,
                  std::uint32_t width, std::uint32_t height)
        : source_(source), left_(std::max<std::int64_t>(0, x)),
          top_(std::max<std::int64_t>(0, y)),
          right_(std::min<std::int64_t>(source.width(), static_cast<std::int64_t>(x) + width)),
          bottom_(std::min<std::int64_t>(source.height(), static_cast<std::int64_t>(y) + height)) {
        api_ = {sizeof(CalcDisplayApi), this, source.width(), source.height(),
            [](void* p, CalcColor color) { auto& self = *static_cast<ClippedCanvas*>(p);
                return self.fill(0, 0, self.source_.width(), self.source_.height(), color); },
            [](void* p, std::int32_t x0, std::int32_t y0, std::uint32_t w, std::uint32_t h,
               CalcColor color) { return static_cast<ClippedCanvas*>(p)->fill(x0, y0, w, h, color); },
            [](void* p, std::int32_t x0, std::int32_t y0, const char* text, std::size_t length,
               CalcColor color, std::uint32_t scale) {
                return static_cast<ClippedCanvas*>(p)->text(x0, y0, text, length, color, scale); },
            [](void*) -> CalcResult { return CALC_OK; },
            [](void* p, std::int32_t x0, std::int32_t y0, std::uint32_t w, std::uint32_t h,
               const CalcColor* palette, std::size_t count, const std::uint8_t* pixels,
               std::size_t length, std::int32_t transparent) {
                return static_cast<ClippedCanvas*>(p)->indexed(x0, y0, w, h, palette, count,
                                                              pixels, length, transparent); }};
    }
    ClippedCanvas(const ClippedCanvas&) = delete;
    ClippedCanvas& operator=(const ClippedCanvas&) = delete;
    [[nodiscard]] Canvas canvas() const { return Canvas(&api_); }
private:
    const Canvas& source_;
    std::int64_t left_, top_, right_, bottom_;
    CalcDisplayApi api_{};
    CalcResult fill(std::int64_t x, std::int64_t y, std::uint32_t w, std::uint32_t h,
                    CalcColor color) const {
        const auto l = std::max(x, left_), t = std::max(y, top_);
        const auto r = std::min(x + w, right_), b = std::min(y + h, bottom_);
        if (l >= r || t >= b) return CALC_OK;
        return source_.rectangle(static_cast<std::int32_t>(l), static_cast<std::int32_t>(t),
                                  static_cast<std::uint32_t>(r-l), static_cast<std::uint32_t>(b-t), color);
    }
    CalcResult text(std::int32_t x, std::int32_t y, const char* bytes, std::size_t length,
                    CalcColor color, std::uint32_t scale) const {
        if (bytes == nullptr || scale == 0U) return CALC_ERROR_INVALID_ARGUMENT;
        std::size_t characters{};
        bool single_line = true;
        for (std::size_t offset = 0; offset < length;) {
            const auto decoded = font5x7::decode_utf8(bytes + offset, length - offset);
            if (!decoded.valid) return CALC_ERROR_INVALID_ARGUMENT;
            single_line = single_line && decoded.codepoint != '\n';
            ++characters;
            offset += decoded.bytes;
        }
        if (single_line && x >= left_ && y >= top_ &&
            characters <= static_cast<std::uint64_t>(std::max<std::int64_t>(0, right_-x)) / (6ULL*scale) &&
            static_cast<std::int64_t>(y)+7LL*scale <= bottom_)
            return source_.text(x, y, {bytes, length}, color, scale);
        std::int64_t cx = x, cy = y;
        for (std::size_t offset = 0; offset < length;) {
            const auto decoded = font5x7::decode_utf8(bytes + offset, length - offset);
            if (!decoded.valid) return CALC_ERROR_INVALID_ARGUMENT;
            const auto start = offset;
            offset += decoded.bytes;
            if (decoded.codepoint == '\n') { cx = x; cy += 8LL * scale; continue; }
            const auto right = cx + 5LL * scale, bottom = cy + 7LL * scale;
            if (right > left_ && cx < right_ && bottom > top_ && cy < bottom_) {
                if (cx >= left_ && right <= right_ && cy >= top_ && bottom <= bottom_) {
                    const auto result = source_.text(static_cast<std::int32_t>(cx), static_cast<std::int32_t>(cy),
                        {bytes + start, decoded.bytes}, color, scale);
                    if (result != CALC_OK) return result;
                } else {
                    const auto glyph = font5x7::glyph(decoded.codepoint);
                    for (std::size_t row = 0; row < 7U; ++row)
                        for (std::size_t column = 0; column < 5U; ++column)
                            if ((glyph[row] & (1U << (4U-column))) != 0U) {
                                const auto result = fill(cx + static_cast<std::int64_t>(column)*scale,
                                    cy + static_cast<std::int64_t>(row)*scale, scale, scale, color);
                                if (result != CALC_OK) return result;
                            }
                }
            }
            cx += 6LL * scale;
        }
        return CALC_OK;
    }
    CalcResult indexed(std::int32_t x, std::int32_t y, std::uint32_t w, std::uint32_t h,
                       const CalcColor* palette, std::size_t count, const std::uint8_t* pixels,
                       std::size_t length, std::int32_t transparent) const {
        const std::uint64_t stride = (static_cast<std::uint64_t>(w) + 1U) / 2U;
        if (!palette || !pixels || count == 0U || count > 16U || stride * h > length)
            return CALC_ERROR_INVALID_ARGUMENT;
        if (x >= left_ && y >= top_ && static_cast<std::int64_t>(x)+w <= right_ &&
            static_cast<std::int64_t>(y)+h <= bottom_)
            return source_.indexed4(x, y, w, h, {palette, count}, {pixels, length}, transparent);
        const auto l = std::max<std::int64_t>(x, left_), t = std::max<std::int64_t>(y, top_);
        const auto r = std::min<std::int64_t>(static_cast<std::int64_t>(x)+w, right_);
        const auto b = std::min<std::int64_t>(static_cast<std::int64_t>(y)+h, bottom_);
        for (auto row = t; row < b; ++row) {
            for (auto column = l; column < r;) {
                const auto index_at = [&](std::int64_t at) {
                    const auto relative = static_cast<std::uint64_t>(at-x);
                    const auto packed = pixels[static_cast<std::uint64_t>(row-y)*stride + relative/2U];
                    return (relative & 1U) == 0U ? packed >> 4U : packed & 15U;
                };
                const auto index = index_at(column);
                const auto start = column++;
                while (column < r && index_at(column) == index) ++column;
                if (static_cast<std::int32_t>(index) == transparent) continue;
                if (index >= count) return CALC_ERROR_INVALID_ARGUMENT;
                const auto result = fill(start, row, static_cast<std::uint32_t>(column-start), 1U, palette[index]);
                if (result != CALC_OK) return result;
            }
        }
        return CALC_OK;
    }
};
} // namespace calc::sdk
#endif
