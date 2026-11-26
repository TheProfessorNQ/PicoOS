#include <calc/pwg_raster.hpp>
#include <calc/font5x7.hpp>
#include <algorithm>
#include <climits>
#include <cmath>
#include <cstring>

namespace calc::pwg {

unsigned Writer::pixels(unsigned points) const { return (points * dpi_ + 36) / 72; }

unsigned Writer::page_pixels(unsigned points, bool horizontal) const {
    if (page_.width_points == 595 && points == (horizontal ? page_.width_points : page_.height_points))
        return ((horizontal ? 2100U : 2970U) * dpi_ + 127) / 254;
    return pixels(points);
}

CalcResult Writer::emit(const uint8_t *data, size_t size) {
    if (error_ == CALC_OK)
        error_ = sink_.write(sink_.context, data, size);
    return error_;
}

CalcResult Writer::begin(pdf::Sink sink, unsigned dpi, bool grayscale) {
    if (!sink.write || dpi < 72 || dpi > 1200)
        return CALC_ERROR_UNSUPPORTED;
    sink_ = sink;
    dpi_ = dpi;
    gray_ = grayscale;
    constexpr uint8_t sync[]{'R', 'a', 'S', '2'};
    return emit(sync, sizeof(sync));
}

CalcResult Writer::begin_page(pdf::PageSize size) {
    if (!sink_.write || page_.width_points)
        return CALC_ERROR_INVALID_STATE;
    if (pages_ >= pdf::maximum_pages)
        return CALC_ERROR_NO_SPACE;
    const char *media = nullptr;
    if (size.width_points == 612 && size.height_points == 792)
        media = "na_letter_8.5x11in";
    if (size.width_points == 612 && size.height_points == 1008)
        media = "na_legal_8.5x14in";
    if (size.width_points == 595 && size.height_points == 842)
        media = "iso_a4_210x297mm";
    if (!media)
        return CALC_ERROR_UNSUPPORTED;
    page_ = size;
    marks_used_ = text_used_ = 0;
    // PWG 5102.4: 1796-byte network-order page header. Reuse the strip buffer.
    static_assert(sizeof(row_) >= 1796);
    auto *header = reinterpret_cast<uint8_t *>(row_.data());
    std::memset(header, 0, 1796);
    std::memcpy(header, "PwgRaster", 9);
    std::memcpy(header + 1732, media, std::strlen(media));
    const auto field = [&](unsigned at, unsigned value) {
        for (unsigned n = 0; n < 4; ++n)
            header[at + n] = static_cast<uint8_t>(value >> (24 - 8 * n));
    };
    const unsigned width = page_pixels(size.width_points, true),
                   height = page_pixels(size.height_points, false);
    field(276, dpi_);
    field(280, dpi_); // HWResolution
    field(340, 1);    // NumCopies
    field(352, size.width_points);
    field(356, size.height_points);
    field(372, width);
    field(376, height);
    field(384, 8);
    field(388, gray_ ? 8 : 24);
    field(392, width * (gray_ ? 1 : 3));
    field(400, gray_ ? 18 : 19); // sGray or sRGB
    field(420, gray_ ? 1 : 3);   // cupsNumColors
    field(456, 1);
    field(460, 1); // cross-feed / feed transform
    field(472, width);
    field(476, height); // full image box
    field(480, 0xffffff);
    return emit(header, 1796);
}

CalcResult Writer::add(Mark mark) {
    if (error_ != CALC_OK)
        return error_;
    if (!page_.width_points)
        return CALC_ERROR_INVALID_STATE;
    if (marks_used_ == marks_.size())
        return error_ = CALC_ERROR_NO_SPACE;
    marks_[marks_used_++] = mark;
    return CALC_OK;
}

CalcResult Writer::fill_rectangle(int x, int y, unsigned w, unsigned h, CalcColor color) {
    if (!w || !h || w > INT_MAX || h > INT_MAX)
        return CALC_ERROR_INVALID_ARGUMENT;
    return add({Kind::fill, x, y, static_cast<int>(w), static_cast<int>(h), 0, color});
}
CalcResult Writer::stroke_rectangle(int x, int y, unsigned w, unsigned h, unsigned weight,
                                    CalcColor color) {
    if (!w || !h || !weight || w > INT_MAX || h > INT_MAX)
        return CALC_ERROR_INVALID_ARGUMENT;
    return add({Kind::stroke, x, y, static_cast<int>(w), static_cast<int>(h), weight, color});
}
CalcResult Writer::line(int x, int y, int x2, int y2, unsigned weight, CalcColor color) {
    if (!weight)
        return CALC_ERROR_INVALID_ARGUMENT;
    return add({Kind::line, x, y, x2, y2, weight, color});
}
CalcResult Writer::text(int x, int y, std::string_view utf8, unsigned scale, CalcColor color) {
    if (!scale || scale > 64)
        return CALC_ERROR_INVALID_ARGUMENT;
    if (utf8.size() > strings_.size() - text_used_)
        return error_ = CALC_ERROR_NO_SPACE;
    const auto result = add(
        {Kind::text, x, y, static_cast<int>(text_used_), static_cast<int>(utf8.size()), scale, color});
    if (result == CALC_OK) {
        std::copy(utf8.begin(), utf8.end(), strings_.begin() + static_cast<ptrdiff_t>(text_used_));
        text_used_ += utf8.size();
    }
    return result;
}
void Writer::span(int64_t left, int64_t right, CalcColor color) {
    left = std::max<int64_t>(0, left);
    right = std::min<int64_t>(page_.width_points, right);
    if (right > left)
        std::fill(row_.begin() + static_cast<int>(left), row_.begin() + static_cast<int>(right), color);
}
void Writer::paint(const Mark &m, int y) {
    const int64_t dy = int64_t(y) - m.y;
    if (m.kind == Kind::fill || m.kind == Kind::stroke) {
        if (dy < 0 || dy >= m.b)
            return;
        const int64_t right = int64_t(m.x) + m.a;
        if (m.kind == Kind::fill || dy < m.weight || dy + m.weight >= m.b)
            span(m.x, right, m.color);
        else {
            span(m.x, std::min(right, int64_t(m.x) + m.weight), m.color);
            span(std::max<int64_t>(m.x, right - m.weight), right, m.color);
        }
    } else if (m.kind == Kind::line) {
        // Intersect the row with the stroke, clipping before interpolating.
        const int64_t half = m.weight / 2;
        const int64_t lo = std::max<int64_t>(std::min(m.y, m.b), int64_t(y) + half - m.weight + 1);
        const int64_t hi = std::min<int64_t>(std::max(m.y, m.b), int64_t(y) + half);
        if (lo > hi)
            return;
        if (m.y == m.b) {
            span(int64_t(std::min(m.x, m.a)) - half, int64_t(std::max(m.x, m.a)) - half + m.weight,
                 m.color);
            return;
        }
        const double slope = (double(m.a) - m.x) / (double(m.b) - m.y);
        const double left = m.x + (static_cast<double>(lo) - m.y - 0.5) * slope;
        const double right = m.x + (static_cast<double>(hi) - m.y + 0.5) * slope;
        span(std::max<int64_t>(std::min(m.x, m.a),
                               static_cast<int64_t>(std::round(std::min(left, right)))) -
                 half,
             std::min<int64_t>(std::max(m.x, m.a),
                               static_cast<int64_t>(std::round(std::max(left, right)))) -
                 half + m.weight,
             m.color);
    } else {
        if (dy < 0)
            return;
        int64_t x = m.x, top = m.y;
        size_t pos = static_cast<size_t>(m.a), end = pos + static_cast<size_t>(m.b);
        while (pos < end && top <= y) {
            auto ch = font5x7::decode_utf8(strings_.data() + pos, end - pos);
            pos += std::max<size_t>(1, ch.bytes);
            if (ch.codepoint == '\r')
                continue;
            if (ch.codepoint == '\n') {
                x = m.x;
                top += font5x7::line_advance * m.weight;
                continue;
            }
            const auto glyph_row = static_cast<size_t>((y - top) / m.weight);
            if (glyph_row < font5x7::glyph_height) {
                const auto bits =
                    font5x7::glyph(ch.valid ? ch.codepoint : font5x7::replacement_character)[glyph_row];
                for (unsigned col = 0; col < font5x7::glyph_width; ++col)
                    if (bits & (1U << (font5x7::glyph_width - 1 - col)))
                        span(x + col * m.weight, x + (col + 1) * m.weight, m.color);
            }
            x += font5x7::character_advance * m.weight;
        }
    }
}
CalcResult Writer::end_page() {
    if (!page_.width_points)
        return CALC_ERROR_INVALID_STATE;
    std::array<uint8_t, 256> buffer{};
    size_t used = 0;
    const auto byte = [&](uint8_t value) {
        buffer[used++] = value;
        if (used == buffer.size()) {
            emit(buffer.data(), used);
            used = 0;
        }
    };
    for (unsigned y = 0; y < page_.height_points && error_ == CALC_OK; ++y) {
        std::fill_n(row_.begin(), page_.width_points, 0xffffffU);
        for (size_t i = 0; i < marks_used_; ++i)
            paint(marks_[i], static_cast<int>(y));
        byte(static_cast<uint8_t>(page_pixels(y + 1, false) - pixels(y) -
                                  1)); // repeated physical scanlines
        for (unsigned x = 0; x < page_.width_points;) {
            const unsigned start = x;
            auto color = row_[x++];
            while (x < page_.width_points && row_[x] == color)
                ++x;
            const auto red = static_cast<uint8_t>(color >> 16);
            const auto green = static_cast<uint8_t>(color >> 8);
            const auto blue = static_cast<uint8_t>(color);
            for (auto remaining = page_pixels(x, true) - pixels(start); remaining;) {
                const auto count = std::min(128U, remaining);
                byte(static_cast<uint8_t>(count - 1));
                if (gray_)
                    byte(static_cast<uint8_t>((77U * red + 150U * green + 29U * blue + 128U) >> 8));
                else {
                    byte(red);
                    byte(green);
                    byte(blue);
                }
                remaining -= count;
            }
        }
    }
    if (used)
        emit(buffer.data(), used);
    page_ = {};
    ++pages_;
    return error_;
}
CalcResult Writer::finish() {
    if (page_.width_points || !pages_)
        return CALC_ERROR_INVALID_STATE;
    return error_;
}

} // namespace calc::pwg
