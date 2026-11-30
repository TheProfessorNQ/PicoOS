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
    if (next.app_bytes && (!apps::authenticate_archive(update_file, next, scratch) || !apps::install(update_file,scratch,true)))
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
        (next.app_bytes && !apps::install(update_file, scratch,false)))
        return false;
    std::memset(scratch, 0xff, sizeof(scratch));
    std::memcpy(scratch, header.data(), header.size());
    return program_sector(new_receipt);
}

// Only an attempted install can change the receipt or intent on this boot.
template <class Program>
bool select_boot_image(FIL *candidate, const uint8_t *flash, uint8_t (&scratch)[4096],
                       Program program_sector, Image &installed) {
    auto receipt = latest_receipt(flash, installed);
    Header intent{};
    Image required{};
    auto read_intent = [&] {
        std::memcpy(intent.data(), flash + intent_offset, intent.size());
        return authenticate(intent, required);
    };
    bool pending = read_intent();
    Header header{};
    Image next{};
    if (candidate && apps::read(*candidate, header.data(), header.size()) &&
        (!receipt || le32(header.data() + 8) > installed.sequence) &&
        authenticate(header, next) && (!pending || next.sequence > required.sequence || header == intent)) {
        install(*candidate, header, next,
                receipt == receipt_offset ? alternate_receipt_offset : receipt_offset,
                flash, scratch, program_sector);
        // Even an interrupted install can have written a new intent or receipt.
        receipt = latest_receipt(flash, installed);
        pending = read_intent();
    }
    return receipt && (!pending || required.sequence <= installed.sequence) &&
           calc::capp::sha256({flash + os_offset, installed.bytes}) == installed.digest;
}
} // namespace picoos::ota
