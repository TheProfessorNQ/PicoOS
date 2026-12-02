#pragma once
#include "engine.hpp"
#include <calc/cpp.hpp>
#include <calc/versioned_settings.hpp>

namespace companion {
using Byte = std::uint8_t;
inline std::uint32_t le32(const Byte* p) {
    return p[0] | (std::uint32_t(p[1]) << 8) | (std::uint32_t(p[2]) << 16) | (std::uint32_t(p[3]) << 24);
}
inline std::string_view field(const Byte* p, unsigned width) {
    unsigned n = 0;
    while (n < width && p[n]) ++n;
    return {reinterpret_cast<const char*>(p), n};
}
inline bool title_matches(std::string_view title, std::string_view query) {
    return std::search(title.begin(), title.end(), query.begin(), query.end(),
        [](char a, char b) { return dice::upper(a) == dice::upper(b); }) != title.end() || query.empty();
}

inline std::uint32_t current_article_id(std::uint32_t id) {
    static constexpr struct { std::uint32_t column, table; } redirects[] = {
#include "slot_bookmarks.inc"
    };
    for (const auto& entry : redirects)
        if (entry.column == id) return entry.table;
    return id;
}

class Bookmarks {
    static constexpr unsigned capacity = 256;
    calc::sdk::VersionedSettings<capacity * 4> store_;
    std::array<Byte, capacity * 4> ids_{};
    unsigned used_{};
    bool writable_{true};
public:
    explicit Bookmarks(const CalcFilesApi* files) : store_(files, "articles.pset") {
        const auto result = store_.load();
        if (result.state == calc::sdk::SettingsLoadState::missing) return;
        writable_ = result.state == calc::sdk::SettingsLoadState::loaded &&
                    result.schema == 1 && result.payload.size() % 4 == 0;
        if (writable_) {
            for (unsigned pos = 0; pos < result.payload.size(); pos += 4) {
                const auto id = current_article_id(le32(result.payload.data() + pos));
                if (!contains(id))
                    for (unsigned i = 0; i < 4; ++i) ids_[used_++] = static_cast<Byte>(id >> (8*i));
            }
        }
    }
    bool available() const { return writable_; }
    unsigned locate(std::uint32_t key) const {
        for (unsigned i = 0; i < used_; i += 4)
            if (le32(ids_.data() + i) == key) return i;
        return used_;
    }
    bool contains(std::uint32_t key) const { return locate(key) < used_; }
    std::string_view toggle(std::uint32_t key) {
        if (!writable_) return "Bookmarks unavailable";
        const auto pos = locate(key);
        auto next = ids_;
        unsigned bytes = used_;
        if (pos < used_) {
            std::copy(next.begin() + pos + 4, next.begin() + used_, next.begin() + pos);
            bytes -= 4;
        } else {
            if (used_ == ids_.size()) return "Bookmark list full";
            for (unsigned i = 0; i < 4; ++i) next[bytes++] = static_cast<Byte>(key >> (8*i));
        }
        if (store_.save(1, {next.data(), bytes}) != CALC_OK) return "Could not save bookmark";
        ids_ = next;
        used_ = bytes;
        return {};
    }
};

struct Article {
    std::uint32_t id{}, start{}, bytes{};
    unsigned pages{}, year{};
    dice::Text<97> title;
    dice::Text<17> category;
};

class Catalog {
    calc::sdk::Resources resources_;
    CalcResourceHandle titles_{}, articles_{};
    unsigned count_{};
    std::uint64_t book_size_{};
    bool read(CalcResourceHandle handle, std::uint64_t offset, std::span<Byte> bytes) const {
        std::size_t n{};
        return resources_.read_at(handle, offset, bytes, n) == CALC_OK && n == bytes.size();
    }
public:
    static constexpr unsigned maximum = 8192, record = 128;
    explicit Catalog(const CalcApi* api) : resources_(api) {}
    ~Catalog() {
        if (titles_) resources_.close(titles_);
        if (articles_) resources_.close(articles_);
    }
    bool open() {
        std::uint64_t size{};
        if (resources_.open("titles.bin", titles_) != CALC_OK ||
            resources_.open("articles.bin", articles_) != CALC_OK ||
            resources_.size(titles_, size) != CALC_OK || resources_.size(articles_, book_size_) != CALC_OK ||
            !size || size % record || size / record > maximum) return false;
        count_ = static_cast<unsigned>(size / record);
        return true;
    }
    bool search(std::string_view query, const Bookmarks* bookmarks, std::span<std::uint16_t, maximum> matches,
                unsigned& found, unsigned edition = 0, std::string_view category = {}) const {
        found = 0;
        if (query.empty() && !bookmarks && !edition && category.empty()) {
            for (unsigned i = 0; i < count_; ++i) matches[found++] = static_cast<std::uint16_t>(i);
            return true;
        }
        std::array<Byte, CALC_RESOURCE_MAX_READ_BYTES> batch;
        for (unsigned i = 0; i < count_;) {
            const unsigned n = std::min(count_ - i, static_cast<unsigned>(batch.size()/record));
            if (!read(titles_, i*record, {batch.data(), n*record})) return false;
            for (unsigned j = 0; j < n; ++j) {
                const auto* p = batch.data() + j*record;
                const unsigned year = p[14] | (p[15]<<8);
                if ((!edition || year == edition) && (category.empty() || category == field(p+112,16)) &&
                    (!bookmarks || bookmarks->contains(le32(p))) &&
                    title_matches(field(p+16,96), query))
                    matches[found++] = static_cast<std::uint16_t>(i+j);
            }
            i += n;
        }
        return true;
    }
    bool get(unsigned index, Article& a) const {
        std::array<Byte, record> p;
        if (index >= count_ || !read(titles_, index*record, p)) return false;
        a = {};
        a.id = le32(p.data()); a.start = le32(p.data()+4); a.bytes = le32(p.data()+8);
        a.pages = p[12] | (p[13]<<8); a.year = p[14] | (p[15]<<8);
        a.title.add(field(p.data()+16,96)); a.category.add(field(p.data()+112,16));
        return a.pages && (a.pages+1)*4 <= a.bytes && std::uint64_t(a.start)+a.bytes <= book_size_;
    }
    bool page(const Article& a, unsigned number, std::span<Byte> buffer, unsigned& length) const {
        std::array<Byte,8> bounds;
        if (number >= a.pages || !read(articles_, std::uint64_t(a.start)+number*4, bounds)) return false;
        const auto start = le32(bounds.data()), end = le32(bounds.data()+4);
        if (start < (a.pages+1)*4 || end < start || end > a.bytes || end-start > buffer.size()) return false;
        std::array<Byte, 1000> packed;
        const auto count = end-start;
        if (count > packed.size() || !read(articles_, std::uint64_t(a.start)+start, {packed.data(),count}))
            return false;
        length = 0;
        for (unsigned i=0; i<count;) {
            const unsigned token = packed[i++];
            if (token < 128) {
                if (length == buffer.size()) return false;
                buffer[length++] = static_cast<Byte>(token);
            } else {
                if (i == count) return false;
                const unsigned distance = ((token & 3U)<<8) + packed[i++] + 1;
                const unsigned run = ((token & 127U)>>2) + 3;
                if (distance > length || run > buffer.size()-length) return false;
                for (unsigned j=0; j<run; ++j) {
                    buffer[length] = buffer[length-distance];
                    ++length;
                }
            }
        }
        return true;
    }
};
}
