#include <calc/print_job.hpp>

#include <algorithm>
#include <array>
#include <cstdlib>
#include <iostream>
#include <vector>

namespace {

void require(const bool condition, const char* message) {
    if (!condition) {
        std::cerr << "FAIL: " << message << '\n';
        std::exit(1);
    }
}

struct Fixture {
    std::vector<std::uint8_t> source;
    std::vector<std::uint8_t> received;
    std::size_t maximum_write{137U};
    unsigned read_would_block{};
    unsigned write_would_block{};
    bool zero_write{};
};

CalcResult read_source(void* context, const std::uint64_t offset, void* destination,
                       const std::size_t capacity, std::size_t* bytes_read) {
    auto& fixture = *static_cast<Fixture*>(context);
    *bytes_read = 0U;
    if (fixture.read_would_block != 0U) {
        --fixture.read_would_block;
        return CALC_ERROR_WOULD_BLOCK;
    }
    if (offset > fixture.source.size()) return CALC_ERROR_IO;
    const std::size_t count = std::min(capacity, fixture.source.size() -
        static_cast<std::size_t>(offset));
    std::copy_n(fixture.source.data() + static_cast<std::size_t>(offset), count,
                static_cast<std::uint8_t*>(destination));
    *bytes_read = count;
    return CALC_OK;
}

CalcResult write_transport(void* context, const void* data, const std::size_t size,
                           std::size_t* bytes_written) {
    auto& fixture = *static_cast<Fixture*>(context);
    *bytes_written = 0U;
    if (fixture.write_would_block != 0U) {
        --fixture.write_would_block;
        return CALC_ERROR_WOULD_BLOCK;
    }
    if (fixture.zero_write) return CALC_OK;
    const std::size_t count = std::min(size, fixture.maximum_write);
    const auto* bytes = static_cast<const std::uint8_t*>(data);
    fixture.received.insert(fixture.received.end(), bytes, bytes + count);
    *bytes_written = count;
    return CALC_OK;
}

}  // namespace

int main() {
    Fixture fixture;
    fixture.source.resize(25'123U);
    for (std::size_t index = 0U; index < fixture.source.size(); ++index)
        fixture.source[index] = static_cast<std::uint8_t>((index * 29U + 7U) & 0xffU);
    fixture.read_would_block = 2U;
    fixture.write_would_block = 3U;
    calc::print::Job job;
    require(job.begin(fixture.source.size(), {&fixture, read_source},
                      {&fixture, write_transport}) == CALC_OK,
            "bounded print job begins");
    std::size_t attempts{};
    while (job.active() && attempts++ < 100'000U) {
        const CalcResult result = job.pump();
        require(result == CALC_OK || result == CALC_ERROR_WOULD_BLOCK,
                "backpressure is nonfatal");
    }
    const auto completed = job.status();
    require(completed.state == calc::print::JobState::completed &&
                completed.result == CALC_OK &&
                completed.bytes_sent == fixture.source.size() &&
                fixture.received == fixture.source,
            "short writes stream exact bytes without loading full job");
    require(job.release() == CALC_OK && job.status().state == calc::print::JobState::idle,
            "terminal print job releases");

    require(job.begin(8U, {&fixture, read_source}, {&fixture, write_transport}) == CALC_OK &&
                job.cancel() == CALC_OK &&
                job.status().state == calc::print::JobState::cancelled &&
                job.status().result == CALC_ERROR_CANCELLED &&
                job.release() == CALC_OK,
            "active print job cancels and releases");
    fixture.received.clear();
    fixture.zero_write = true;
    require(job.begin(8U, {&fixture, read_source}, {&fixture, write_transport}) == CALC_OK &&
                job.pump() == CALC_ERROR_IO &&
                job.status().state == calc::print::JobState::failed &&
                job.release() == CALC_OK,
            "zero-progress transport fails instead of spinning");
    require(job.begin(0U, {&fixture, read_source}, {&fixture, write_transport}) ==
                CALC_ERROR_INVALID_ARGUMENT,
            "empty print job rejected");
    std::cout << "print spool job tests passed\n";
    return 0;
}
