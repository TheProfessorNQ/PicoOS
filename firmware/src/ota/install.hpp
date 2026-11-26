#pragma once
#include "apps.hpp"
namespace picoos::ota {
template <class Program>
bool install(FIL &update_file, const Header &header, const Image &next, uint32_t new_receipt,
             const uint8_t *flash, uint8_t (&scratch)[4096], Program program_sector) {
    const auto read_exact = [&](void *out, unsigned n) { return apps::read(update_file, out, n); };
    if (f_size(&update_file) != header.size() + next.bytes + next.app_bytes)
        return false;
    calc::capp::Sha256 sha;
    for (uint32_t pos = 0; pos < next.bytes;) {
        const unsigned n = std::min<uint32_t>(sizeof(scratch), next.bytes - pos);
        if (!read_exact(scratch, n))
            return false;
        sha.update({scratch, n});
        pos += n;
    }
    if (sha.finish() != next.digest)
        return false;
    if (!apps::authenticate_archive(update_file, next, scratch) || !apps::install(update_file,scratch,true))
        return false;
    std::memset(scratch, 0xff, sizeof(scratch));
    std::memcpy(scratch, header.data(), header.size());
    if (!program_sector(intent_offset) || f_lseek(&update_file, header.size()) != FR_OK)
        return false;
    for (uint32_t pos = 0; pos < next.bytes; pos += sizeof(scratch)) {
        const unsigned n = std::min<uint32_t>(sizeof(scratch), next.bytes - pos);
        std::memset(scratch, 0xff, sizeof(scratch));
        if (!read_exact(scratch, n) || !program_sector(os_offset + pos))
            return false;
    }
    if (calc::capp::sha256({flash + os_offset, next.bytes}) != next.digest ||
        !apps::install(update_file, scratch,false))
        return false;
    std::memset(scratch, 0xff, sizeof(scratch));
    std::memcpy(scratch, header.data(), header.size());
    return program_sector(new_receipt);
}
} // namespace picoos::ota
