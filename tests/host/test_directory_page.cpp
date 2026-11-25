#include <calc/directory_page.hpp>
#include <calc/network_import.hpp>
#include <array>
#include <cstdio>
#include <cstdlib>
#include <iostream>
#include <vector>

namespace {
void require(bool value, const char* message) {
    if (!value) { std::cerr << message << '\n'; std::exit(1); }
}
}
int main() {
    using Entry = calc::network_import::Entry;
    using Kind = calc::network_import::EntryKind;
    std::vector<Entry> source;
    for (int index = 35; index >= 0; --index) {
        Entry entry{};
        const int length = std::snprintf(entry.name.data(), entry.name.size(), "item%02d", index);
        entry.length = static_cast<std::size_t>(length);
        entry.size = static_cast<std::uint64_t>(index);
        entry.kind = index % 3 == 0 ? Kind::file : Kind::directory;
        source.push_back(entry);
    }
    auto expected = source;
    std::sort(expected.begin(), expected.end(), [](const Entry& a, const Entry& b) {
        if (a.kind != b.kind) return a.kind == Kind::directory;
        return a.view() < b.view();
    });
    // Check every offset, including non-page-aligned offsets, under multiple
    // server enumeration orders. Sorting only each input page must fail here.
    for (unsigned order = 0; order < 3; ++order) {
        for (std::size_t capacity = 1; capacity <= 8; ++capacity) {
            for (std::size_t offset = 0; offset <= source.size() + 1U; ++offset) {
                std::array<Entry, 8> output{};
                std::size_t count{};
                bool more{};
                const auto result = calc::directory_page::read(std::span(output).first(capacity),
                    offset, count, more, [&](auto visit) -> CalcResult {
                        for (const auto& entry : source) visit(entry);
                        return CALC_OK;
                    });
                const auto wanted = offset < source.size()
                    ? std::min(capacity, source.size() - offset) : 0U;
                require(result == CALC_OK && count == wanted, "sorted page size mismatch");
                require(more == (offset < source.size() && count < source.size() - offset),
                        "Next page availability mismatch");
                for (std::size_t i = 0; i < count; ++i)
                    require(output[i].view() == expected[offset + i].view() &&
                            output[i].kind == expected[offset + i].kind &&
                            output[i].size == expected[offset + i].size,
                            "global ordering skipped, duplicated or corrupted an entry");
            }
        }
        std::rotate(source.begin(), source.begin() + 11, source.end());
        std::reverse(source.begin(), source.end());
    }
    std::array<Entry, 8> output{};
    std::size_t count = 99;
    bool more = true;
    require(calc::directory_page::read(std::span<Entry>(output), 0, count, more,
        [](auto) -> CalcResult { return CALC_OK; }) == CALC_OK && count == 0 && !more,
        "empty directory should return an empty page");
    require(calc::directory_page::read(std::span<Entry>(output), 0, count, more,
        [&](auto visit) -> CalcResult { visit(source[0]); return CALC_ERROR_CANCELLED; }) ==
            CALC_ERROR_CANCELLED && count == 0 && !more, "cancel must not publish partial results");
    require(calc::directory_page::read(std::span<Entry>{}, 0, count, more,
        [](auto) -> CalcResult { return CALC_OK; }) == CALC_ERROR_INVALID_ARGUMENT,
        "empty output buffer is rejected");
    calc::directory_page::ScopedCursor<Entry, 240> cursor;
    std::size_t scans{};
    auto scan = [&](auto visit) -> CalcResult {
        ++scans;
        for (const auto& entry : source) visit(entry);
        return CALC_OK;
    };
    for (std::size_t offset = 0; offset < source.size(); ++offset) {
        scans = 0;
        require(cursor.read("first", false, std::span(output).first(1), offset,
                            count, more, scan) == CALC_OK && count == 1 &&
                output[0].view() == expected[offset].view() && scans == 1,
                "sequential single-entry pages must use exactly one scan");
    }
    auto scoped = [&](std::string_view path, bool dirs, std::size_t offset, std::size_t capacity) {
        scans = 0;
        require(cursor.read(path, dirs, std::span(output).first(capacity), offset,
                            count, more, scan) == CALC_OK, "scoped cursor page failed");
        for (std::size_t i = 0; i < count; ++i)
            require(output[i].view() == expected[offset+i].view(), "cursor selected wrong page");
    };
    scoped("first", false, 5, 2); require(scans == 4, "backward page did not rebuild");
    scoped("first", false, 7, 8); require(scans == 1, "changed capacity lost continuation");
    scoped("second", false, 15, 8); require(scans == 3, "path change reused stale boundary");
    scoped("second", true, 23, 8); require(scans == 4, "filter change reused stale boundary");
    cursor.invalidate();
    scoped("second", true, 31, 8); require(scans == 5, "session invalidation did not rebuild");
    scoped("second", true, 0, 8); require(scans == 1, "refresh failed");
    require(cursor.read("second", true, std::span(output), 8, count, more,
        [&](auto visit) -> CalcResult { visit(source[0]); return CALC_ERROR_TIMEOUT; }) ==
            CALC_ERROR_TIMEOUT && !count && !more, "failed cursor page published partial output");
    scoped("second", true, 8, 8); require(scans == 2, "failed cursor was reused");
    std::cout << "Globally sorted bounded directory pages passed\n";
}
