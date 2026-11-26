#pragma once
#include <ota/format.hpp>
#include <calc/store_files.h>
#include <calc/store_version.hpp>
#include <array>
#include <cstring>
#include <span>

namespace app_store {
constexpr unsigned maximum_apps = 128, maximum_publishers = 8, descriptor_size = 104, record_size = 168;
constexpr unsigned max_bytes = 12 + 128 * maximum_publishers + record_size * maximum_apps;
using Bytes = std::span<const uint8_t>;
inline void hex(Bytes bytes, char *out) {
    constexpr char digits[] = "0123456789abcdef";
    for (auto b : bytes) {
        *out++ = digits[b >> 4];
        *out++ = digits[b & 15];
    }
    *out = 0;
}
inline bool verify(Bytes key, const char (&domain)[9], Bytes body, Bytes signature) {
    calc::capp::Sha256 sha;
    sha.update({reinterpret_cast<const uint8_t *>(domain), 8});
    sha.update(body);
    return uECC_verify(key.data(), sha.finish().data(), signature.data()) != 0;
}
struct Record {
    const uint8_t *data;
    const uint8_t *id() const { return data; }
    Bytes digest() const { return {data + 16, 32}; }
    uint32_t size() const { return picoos::ota::le32(data + 48); }
    uint8_t diagnostic() const { return data[52]; }
    const char *name() const { return reinterpret_cast<const char *>(data + 53); }
    const char *version() const { return reinterpret_cast<const char *>(data + 86); }
    unsigned publisher() const { return data[103]; }
};
class Catalog {
  public:
    std::array<uint8_t, max_bytes> bytes{};
    std::array<CalcStoreItem, maximum_apps> installed{};
    unsigned count{}, publishers{};
    Record get(unsigned i) const { return {bytes.data() + 12 + publishers * 128 + i * record_size}; }
    bool decode(size_t size) {
        count = 0;
        if (size < 12 || memcmp(bytes.data(), "PCASDB01", 8))
            return false;
        const unsigned entries = bytes[8] + (bytes[9] << 8);
        publishers = bytes[10] + (bytes[11] << 8);
        if (!entries || entries > maximum_apps || !publishers || publishers > maximum_publishers ||
            size != 12 + publishers * 128 + entries * record_size)
            return false;
        for (unsigned i = 0; i < publishers; ++i) {
            auto key = Bytes(bytes).subspan(12 + i * 128, 64);
            if (!verify(picoos::ota::public_key, "PCASPUB1", key, Bytes(key.data() + 64, 64)))
                return false;
        }
        for (unsigned i = 0; i < entries; ++i) {
            const auto r = get(i);
            calc::store::Version v{};
            if (r.publisher() >= publishers || !r.size() || r.size() > 4194304 || r.diagnostic() > 1 ||
                !r.name()[0] || !memchr(r.name(), 0, 33) || !memchr(r.version(), 0, 17) ||
                !calc::store::parse_version(r.version(), v))
                return false;
            for (unsigned j = 0; j < i; ++j)
                if (!memcmp(r.id(), get(j).id(), 16))
                    return false;
            memcpy(installed[i].id, r.id(), 16);
            installed[i].installed[0] = 0;
        }
        count = entries;
        return true;
    }
    bool authentic(unsigned i) const {
        const auto r = get(i);
        return verify(Bytes(bytes).subspan(12 + r.publisher() * 128, 64), "PCASAPP1", {r.data, 103},
                      {r.data + descriptor_size, 64});
    }
    enum class State { available, update, current, newer, unknown };
    State state(unsigned i) const {
        if (!installed[i].installed[0])
            return State::available;
        calc::store::Version local{}, remote{};
        if (!calc::store::parse_version(installed[i].installed, local) ||
            !calc::store::parse_version(get(i).version(), remote))
            return State::unknown;
        return local < remote ? State::update : local > remote ? State::newer : State::current;
    }
};
} // namespace app_store
