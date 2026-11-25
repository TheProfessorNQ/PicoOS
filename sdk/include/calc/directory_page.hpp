#ifndef CALC_DIRECTORY_PAGE_HPP
#define CALC_DIRECTORY_PAGE_HPP

#include <calc/api.h>
#include <algorithm>
#include <array>
#include <cstddef>
#include <limits>
#include <span>
#include <string_view>

namespace calc::directory_page {

// Match the simulator: directories first, then ordinal UTF-8 name order.
template<class Entry>
bool less(const Entry& left, const Entry& right) {
    if (left.kind != right.kind) return left.kind == decltype(left.kind)::directory;
    return left.view() < right.view();
}

// Scan must restart enumeration and visit each eligible entry on every call.
// Select sorted windows using only the caller's page and one boundary entry.
// Later pages rescan rather than allocating an unbounded filename index.
template<class Entry>
struct Cursor {
    Entry boundary{};
    std::size_t next_offset{};
    bool valid{};
};

template<class Entry, class Scan>
CalcResult read(std::span<Entry> output, std::size_t offset,
                std::size_t& count, bool& more, Scan scan, Cursor<Entry>* cursor = nullptr) {
    count = 0;
    more = false;
    if (output.empty()) {
        if (cursor) cursor->valid = false;
        return CALC_ERROR_INVALID_ARGUMENT;
    }
    const auto requested_offset = offset;
    Entry boundary{};
    bool have_boundary = false;
    // Sequential pages need one scan, regardless of their offset or capacity.
    // Offset zero always refreshes. Random/backward requests rebuild the boundary.
    if (cursor) {
        if (cursor->valid && offset != 0 && offset == cursor->next_offset) {
            boundary = cursor->boundary;
            have_boundary = true;
            offset = 0;
        }
        cursor->valid = false; // No partial page/cancel/error may commit a cursor.
    }
    for (;;) {
        const auto capacity = offset == 0 ? output.size() : std::min(offset, output.size());
        count = 0;
        more = false;
        const CalcResult result = scan([&](const Entry& entry) {
            if (have_boundary && !less(boundary, entry)) return;
            std::size_t position = 0;
            while (position < count && less(output[position], entry)) ++position;
            if (count == capacity) more = true;
            if (position == capacity) return;
            const auto end = std::min(count, capacity - 1U);
            std::move_backward(output.begin() + static_cast<std::ptrdiff_t>(position),
                               output.begin() + static_cast<std::ptrdiff_t>(end),
                               output.begin() + static_cast<std::ptrdiff_t>(end + 1U));
            output[position] = entry;
            count = std::min(count + 1U, capacity);
        });
        if (result != CALC_OK) { count = 0; more = false; return result; }
        if (offset == 0) {
            if (cursor && count && requested_offset <= std::numeric_limits<std::size_t>::max() - count) {
                cursor->boundary = output[count - 1U];
                cursor->next_offset = requested_offset + count;
                cursor->valid = true;
            }
            return CALC_OK;
        }
        if (!more) { count = 0; return CALC_OK; }
        boundary = output[count - 1U];
        have_boundary = true;
        offset -= count;
    }
}

// Scope a continuation to an exact path/filter, without hashes or heap memory.
// Owner must invalidate on session/root changes and local namespace mutations.
// Concurrent server changes are not a snapshot: forward continuation follows
// the last sorted name; requesting offset zero explicitly refreshes the listing.
template<class Entry, std::size_t MaximumPath>
class ScopedCursor {
public:
    void invalidate() { cursor_.valid = false; }
    template<class Scan>
    CalcResult read(std::string_view path, bool directories_only, std::span<Entry> output,
                    std::size_t offset, std::size_t& count, bool& more, Scan scan) {
        if (path.size() > MaximumPath || path.find('\0') != std::string_view::npos) {
            invalidate(); count = 0; more = false;
            return CALC_ERROR_INVALID_ARGUMENT;
        }
        if (path != std::string_view(path_.data(), length_) || directories_only != directories_only_) {
            invalidate();
            std::copy(path.begin(), path.end(), path_.begin());
            length_ = path.size();
            directories_only_ = directories_only;
        }
        return directory_page::read(output, offset, count, more, scan, &cursor_);
    }
private:
    Cursor<Entry> cursor_{};
    std::array<char, MaximumPath> path_{};
    std::size_t length_{};
    bool directories_only_{};
};
} // namespace calc::directory_page
#endif
