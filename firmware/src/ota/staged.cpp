#include "ota/staged.hpp"
#include "ota/format.hpp"
#include <ff.h>
#include <hardware/regs/addressmap.h>
#include <hardware/watchdog.h>
namespace picoos::ota {
// Files are downloaded in the updater app's ordinary private file namespace.
constexpr char candidate[] = "0:/data/f341a4518fc84176ae0af883f170cc1a/ready.pup";
constexpr char pending[] = "0:/picoos/armed.pup";
uint32_t installed_sequence() {
    Image current{};
    return latest_receipt(reinterpret_cast<const uint8_t *>(XIP_BASE),current) ? current.sequence : 0;
}
Stage inspect(uint32_t &sequence) {
    FIL file{};
    const auto rc = f_open(&file, candidate, FA_READ);
    if (rc == FR_NO_FILE || rc == FR_NO_PATH)
        return Stage::missing;
    if (rc != FR_OK)
        return Stage::io;
    Header header{};
    Image image{};
    UINT got{};
    const bool ok = f_read(&file, header.data(), header.size(), &got) == FR_OK && got == header.size() &&
                    authenticate(header, image) &&
                    f_size(&file) == header.size() + image.bytes + image.app_bytes;
    if (f_close(&file) != FR_OK)
        return Stage::io;
    if (!ok)
        return Stage::invalid;
    sequence = image.sequence;
    const auto current=installed_sequence();
    if (!current)
        return Stage::invalid;
    return current < sequence ? Stage::ready : Stage::current;
}
bool arm(uint32_t sequence) {
    uint32_t actual{};
    if (inspect(actual) != Stage::ready || actual != sequence)
        return false;
    const auto removed = f_unlink(pending);
    if (removed != FR_NO_FILE && removed != FR_OK)
        return false;
    return f_rename(candidate, pending) == FR_OK;
}
} // namespace picoos::ota
