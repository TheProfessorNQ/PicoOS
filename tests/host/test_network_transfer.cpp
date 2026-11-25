#include <calc/network_transfer.hpp>

#include <algorithm>
#include <array>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <map>
#include <string>
#include <vector>

namespace {

void require(const bool condition, const char* message) {
    if (!condition) {
        std::cerr << "FAIL: " << message << '\n';
        std::exit(1);
    }
}

struct MemoryFiles {
    struct OpenFile {
        MemoryFiles* owner{};
        std::string path;
        std::size_t offset{};
        bool writing{};
        bool used{};
    };

    std::map<std::string, std::vector<std::byte>> files;
    std::array<OpenFile, 4U> open{};
    std::size_t maximum_write{SIZE_MAX};
    bool fail_write{};
    bool fail_close{}, fail_remove{};
    unsigned close_calls{}, remove_calls{};

    static MemoryFiles& self(void* context) {
        return *static_cast<MemoryFiles*>(context);
    }

    static CalcResult stat(void* context, const std::string_view path,
                           calc::network_transfer::FileInfo& info) {
        const auto& files = self(context).files;
        const auto found = files.find(std::string(path));
        info = {};
        if (found != files.end()) {
            info.exists = true;
            info.size = found->second.size();
        }
        return CALC_OK;
    }

    OpenFile* allocate(const std::string_view path, const bool writing) {
        const auto available = std::find_if(open.begin(), open.end(),
                                            [](const OpenFile& file) { return !file.used; });
        if (available == open.end()) return nullptr;
        *available = {this, std::string(path), 0U, writing, true};
        return &*available;
    }

    static CalcResult open_read(void* context, const std::string_view path,
                                calc::network_transfer::FileHandle& handle) {
        auto& owner = self(context);
        if (!owner.files.contains(std::string(path))) return CALC_ERROR_NOT_FOUND;
        handle = owner.allocate(path, false);
        return handle == nullptr ? CALC_ERROR_OUT_OF_MEMORY : CALC_OK;
    }

    static CalcResult open_write_new(void* context, const std::string_view path,
                                     calc::network_transfer::FileHandle& handle) {
        auto& owner = self(context);
        const std::string key(path);
        if (owner.files.contains(key)) return CALC_ERROR_ALREADY_EXISTS;
        owner.files.emplace(key, std::vector<std::byte>{});
        handle = owner.allocate(path, true);
        if (handle == nullptr) {
            owner.files.erase(key);
            return CALC_ERROR_OUT_OF_MEMORY;
        }
        return CALC_OK;
    }

    static CalcResult read(void*, const calc::network_transfer::FileHandle handle,
                           const std::span<std::byte> destination, std::size_t& count) {
        auto& file = *static_cast<OpenFile*>(handle);
        if (!file.used || file.writing) return CALC_ERROR_INVALID_ARGUMENT;
        const auto& bytes = file.owner->files.at(file.path);
        count = std::min(destination.size(), bytes.size() - file.offset);
        std::copy_n(bytes.begin() + static_cast<std::ptrdiff_t>(file.offset), count,
                    destination.begin());
        file.offset += count;
        return CALC_OK;
    }

    static CalcResult write(void*, const calc::network_transfer::FileHandle handle,
                            const std::span<const std::byte> source, std::size_t& count) {
        auto& file = *static_cast<OpenFile*>(handle);
        if (!file.used || !file.writing) return CALC_ERROR_INVALID_ARGUMENT;
        if (file.owner->fail_write) return CALC_ERROR_IO;
        count = std::min(source.size(), file.owner->maximum_write);
        auto& bytes = file.owner->files.at(file.path);
        bytes.insert(bytes.end(), source.begin(), source.begin() +
                     static_cast<std::ptrdiff_t>(count));
        file.offset += count;
        return CALC_OK;
    }

    static CalcResult flush(void*, const calc::network_transfer::FileHandle handle) {
        const auto& file = *static_cast<OpenFile*>(handle);
        return file.used && file.writing ? CALC_OK : CALC_ERROR_INVALID_ARGUMENT;
    }

    static CalcResult close(void*, calc::network_transfer::FileHandle& handle) {
        if (handle == nullptr) return CALC_ERROR_INVALID_ARGUMENT;
        auto& file = *static_cast<OpenFile*>(handle);
        if (!file.used) return CALC_ERROR_INVALID_ARGUMENT;
        ++file.owner->close_calls;
        if (file.owner->fail_close) return CALC_ERROR_IO;
        file = {};
        handle = nullptr;
        return CALC_OK;
    }

    static CalcResult rename(void* context, const std::string_view old_path,
                             const std::string_view new_path) {
        auto& files = self(context).files;
        const std::string old_key(old_path);
        const std::string new_key(new_path);
        const auto source = files.find(old_key);
        if (source == files.end()) return CALC_ERROR_NOT_FOUND;
        if (files.contains(new_key)) return CALC_ERROR_ALREADY_EXISTS;
        files.emplace(new_key, std::move(source->second));
        files.erase(source);
        return CALC_OK;
    }

    static CalcResult remove(void* context, const std::string_view path) {
        ++self(context).remove_calls;
        if (self(context).fail_remove) return CALC_ERROR_IO;
        return self(context).files.erase(std::string(path)) == 1U
            ? CALC_OK : CALC_ERROR_NOT_FOUND;
    }

    [[nodiscard]] calc::network_transfer::Endpoint endpoint() {
        return {this, stat, open_read, open_write_new, read, write, flush, close,
                rename, remove};
    }
};

std::vector<std::byte> pattern(const std::size_t size) {
    std::vector<std::byte> bytes(size);
    for (std::size_t index = 0U; index < bytes.size(); ++index)
        bytes[index] = static_cast<std::byte>(index * 37U + 11U);
    return bytes;
}

}  // namespace

int main() {
    using calc::network_export::State;
    using calc::network_transfer::CopyJob;

    require(calc::network_transfer::reserved_staging_name(".picoos-report.pdf.part") &&
                calc::network_transfer::reserved_staging_name(
                    ".picoos-import-report.pdf.part") &&
                !calc::network_transfer::reserved_staging_name("report.pdf.part") &&
                !calc::network_transfer::reserved_staging_name(".picoos-.part") &&
                !calc::network_transfer::reserved_staging_name(".picoos-report.pdf"),
            "reserved staging namespace is exact and does not hide ordinary names");

    MemoryFiles source;
    MemoryFiles destination;
    source.files["input.bin"] = pattern(10'000U);
    destination.files[".report.part"] = pattern(3U);
    destination.maximum_write = 733U;
    CopyJob copy;
    require(copy.start(source.endpoint(), "input.bin", destination.endpoint(),
                       "report.bin", ".report.part") == CALC_OK,
            "copy accepts confined endpoint paths and removes a stale temporary");
    for (std::size_t steps = 0U; steps < 100U && copy.status().state != State::completed;
         ++steps)
        require(copy.poll() == CALC_OK, "partial endpoint writes are resumed");
    require(copy.status().state == State::completed &&
                copy.status().bytes_transferred == 10'000U &&
                destination.files["report.bin"] == source.files["input.bin"] &&
                !destination.files.contains(".report.part"),
            "complete copy is flushed and atomically published");
    require(copy.release() == CALC_OK, "completed copy releases for reuse");

    destination.files["report.bin"] = pattern(1U);
    require(copy.start(source.endpoint(), "input.bin", destination.endpoint(),
                       "report.bin", ".report.part") == CALC_ERROR_ALREADY_EXISTS,
            "an existing final destination is never overwritten");

    destination.files.erase("report.bin");
    destination.maximum_write = SIZE_MAX;
    require(copy.start(source.endpoint(), "input.bin", destination.endpoint(),
                       "cancel.bin", ".cancel.part") == CALC_OK &&
                copy.poll() == CALC_OK && copy.poll() == CALC_OK,
            "cancellable copy opens and transfers a chunk");
    require(copy.cancel() == CALC_OK && copy.status().state == State::cancelled &&
                !destination.files.contains(".cancel.part") &&
                !destination.files.contains("cancel.bin"),
            "cancellation closes handles and removes only the temporary file");
    require(copy.release() == CALC_OK, "cancelled copy releases");

    destination.fail_write = true;
    require(copy.start(source.endpoint(), "input.bin", destination.endpoint(),
                       "failed.bin", ".failed.part") == CALC_OK &&
                copy.poll() == CALC_OK && copy.poll() == CALC_ERROR_IO &&
                copy.status().state == State::failed &&
                !destination.files.contains(".failed.part"),
            "endpoint failure becomes a terminal result and cleans the temporary");
    require(copy.release() == CALC_OK, "failed copy releases");

    destination.fail_write = false;
    require(copy.start(source.endpoint(), "input.bin", destination.endpoint(),
                       "race.bin", ".race.part") == CALC_OK,
            "preflight completes before a competing creator");
    const auto competing_data = pattern(17U);
    destination.files[".race.part"] = competing_data;
    require(copy.poll() == CALC_ERROR_ALREADY_EXISTS &&
                destination.files.at(".race.part") == competing_data,
            "failed exclusive open preserves another writer's staging file");
    require(copy.reclaim() == CALC_OK, "reclaim completes");
    require(destination.files.at(".race.part") == competing_data,
            "reclaim preserves staging this job never owned");

    source.files["empty.bin"] = {};
    require(copy.start(source.endpoint(), "empty.bin", destination.endpoint(),
                       "empty.bin", ".empty.part") == CALC_OK,
            "zero-byte source starts");
    for (std::size_t steps = 0U; steps < 4U && copy.status().state != State::completed;
         ++steps)
        require(copy.poll() == CALC_OK, "zero-byte copy advances");
    require(copy.status().state == State::completed &&
                destination.files.contains("empty.bin") &&
                destination.files["empty.bin"].empty(),
            "zero-byte copy publishes an empty file");

    require(copy.release()==CALC_OK,"release empty transfer");
    require(copy.start(source.endpoint(),"input.bin",destination.endpoint(),"close.bin",".close.part")==CALC_OK &&
            copy.poll()==CALC_OK,"prepare close failure");
    destination.fail_close=true;
    const auto removed=destination.remove_calls;
    require(copy.cancel()==CALC_ERROR_IO && copy.status().state==State::failed,
            "cancel reports failed close instead of successful teardown");
    require(destination.remove_calls==removed && destination.files.contains(".close.part"),
            "never remove staging with its write handle still open");
    require(copy.release()==CALC_ERROR_IO && copy.reclaim()==CALC_ERROR_IO,
            "release and app-exit reclaim retain failed handles");
    require(copy.start(source.endpoint(),"input.bin",destination.endpoint(),"new.bin",".new.part")==CALC_ERROR_INVALID_STATE,
            "new transfer cannot overwrite unresolved ownership");
    const auto source_closed=source.close_calls;
    destination.fail_close=false;
    require(copy.reclaim()==CALC_OK && copy.status().state==State::idle &&
            !destination.files.contains(".close.part") && source.close_calls==source_closed,
            "retry closes only remaining owner before removing its temporary file");
    require(copy.start(source.endpoint(),"input.bin",destination.endpoint(),"lost.bin",".lost.part")==CALC_OK &&
            copy.poll()==CALC_OK,"prepare remote staging cleanup failure");
    destination.fail_remove=true;
    require(copy.reclaim()==CALC_OK && destination.files.contains(".lost.part"),
            "unreachable staging deletion does not retain already closed handles");
    destination.fail_remove=false;
    require(copy.start(source.endpoint(),"input.bin",destination.endpoint(),"lost.bin",".lost.part")==CALC_OK &&
            !destination.files.contains(".lost.part"),"next preflight removes leftover incomplete file");
    require(copy.reclaim()==CALC_OK,"final cleanup");
    std::cout << "network transfer tests passed\n";
    return 0;
}
