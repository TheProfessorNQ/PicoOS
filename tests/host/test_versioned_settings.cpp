#include <calc/versioned_settings.hpp>

#include <algorithm>
#include <array>
#include <cstdlib>
#include <cstring>
#include <iostream>

namespace {
void require(const bool condition, const char* message) {
    if (!condition) {
        std::cerr << "FAIL: " << message << '\n';
        std::exit(1);
    }
}

struct Backend {
    std::array<std::uint8_t, 128> bytes{};
    std::size_t size{};
    std::size_t position{};
    bool exists{};

    static Backend& self(void* context) { return *static_cast<Backend*>(context); }
    static CalcResult open(void* context, const char*, std::size_t, std::uint32_t,
                           CalcFileHandle* handle) {
        auto& backend = self(context);
        if (!backend.exists) return CALC_ERROR_NOT_FOUND;
        backend.position = 0U;
        *handle = 1U;
        return CALC_OK;
    }
    static CalcResult close(void*, CalcFileHandle handle) {
        return handle == 1U ? CALC_OK : CALC_ERROR_INVALID_ARGUMENT;
    }
    static CalcResult read(void* context, CalcFileHandle handle, void* destination,
                           std::size_t capacity, std::size_t* count) {
        if (handle != 1U || destination == nullptr || count == nullptr)
            return CALC_ERROR_INVALID_ARGUMENT;
        auto& backend = self(context);
        const std::size_t available = backend.size - backend.position;
        *count = std::min(capacity, available);
        std::memcpy(destination, backend.bytes.data() + backend.position, *count);
        backend.position += *count;
        return CALC_OK;
    }
    static CalcResult stat(void* context, const char*, std::size_t, CalcFileInfo* info) {
        auto& backend = self(context);
        if (!backend.exists) return CALC_ERROR_NOT_FOUND;
        info->flags = CALC_FILE_INFO_NONE;
        info->size = backend.size;
        return CALC_OK;
    }
    static CalcResult replace(void* context, const char*, std::size_t, const void* source,
                              std::size_t length) {
        auto& backend = self(context);
        if (length > backend.bytes.size()) return CALC_ERROR_NO_SPACE;
        std::memcpy(backend.bytes.data(), source, length);
        backend.size = length;
        backend.exists = true;
        return CALC_OK;
    }

    CalcFilesApi api() {
        return {sizeof(CalcFilesApi), this, open, close, read, nullptr, nullptr, nullptr, stat,
                nullptr, nullptr, nullptr, replace};
    }
};
}

int main() {
    Backend backend;
    CalcFilesApi api = backend.api();
    calc::sdk::VersionedSettings<16U> settings(&api, "settings.bin");
    require(settings.load().state == calc::sdk::SettingsLoadState::missing,
            "missing settings distinguished");

    constexpr std::array<std::uint8_t, 4> version_one{1U, 2U, 3U, 4U};
    require(settings.save(1U, version_one) == CALC_OK, "schema one saved recoverably");
    auto loaded = settings.load();
    require(loaded.state == calc::sdk::SettingsLoadState::loaded && loaded.schema == 1U &&
                std::equal(loaded.payload.begin(), loaded.payload.end(), version_one.begin()),
            "schema one loaded and validated");

    constexpr std::array<std::uint8_t, 5> version_two{1U, 2U, 3U, 4U, 9U};
    require(settings.save(2U, version_two) == CALC_OK, "migrated schema saved");
    loaded = settings.load();
    require(loaded.schema == 2U && loaded.payload.size() == version_two.size(),
            "new schema replaces old atomically");
    backend.bytes[17] ^= 0x40U;
    require(settings.load().state == calc::sdk::SettingsLoadState::corrupt,
            "payload corruption rejected by CRC");

    backend.exists = true;
    backend.size = 100U;
    require(settings.load().state == calc::sdk::SettingsLoadState::too_large,
            "oversized settings rejected before read");
    require(settings.save(0U, version_one) == CALC_ERROR_INVALID_ARGUMENT,
            "zero schema rejected");
    std::cout << "versioned settings tests passed\n";
    return 0;
}
