#include <cstdio>
#include <cmath>
#include <ff.h>
#undef isnan
#undef isinf
#include <diskio.h>
#include <fstream>
#include <ota/install.hpp>
#include <stdexcept>
#include <vector>
using namespace picoos::ota;
namespace {
std::vector<uint8_t> disk(96 * 1024 * 1024), flash(4 * 1024 * 1024, 0xff);
uint8_t scratch[4096];
void check(bool ok, const char *message) {
    if (!ok)
        throw std::runtime_error(message);
}
void write_file(const char *path, const uint8_t *data, unsigned size) {
    FIL f{};
    UINT n{};
    check(f_open(&f, path, FA_WRITE | FA_CREATE_ALWAYS) == FR_OK &&
              f_write(&f, data, size, &n) == FR_OK && n == size && f_close(&f) == FR_OK,
          "write fixture");
}
} // namespace
extern "C" DSTATUS disk_initialize(BYTE) { return 0; }
extern "C" DSTATUS disk_status(BYTE) { return 0; }
extern "C" DRESULT disk_read(BYTE, BYTE *out, LBA_t block, UINT n) {
    if (uint64_t(block) + n > disk.size() / 512)
        return RES_PARERR;
    memcpy(out, disk.data() + size_t(block) * 512, size_t(n) * 512);
    return RES_OK;
}
extern "C" DRESULT disk_write(BYTE, const BYTE *in, LBA_t block, UINT n) {
    if (uint64_t(block) + n > disk.size() / 512)
        return RES_PARERR;
    memcpy(disk.data() + size_t(block) * 512, in, size_t(n) * 512);
    return RES_OK;
}
extern "C" DRESULT disk_ioctl(BYTE, BYTE cmd, void *arg) {
    if (cmd == GET_SECTOR_COUNT)
        *static_cast<LBA_t *>(arg) = LBA_t(disk.size() / 512);
    else if (cmd == GET_BLOCK_SIZE)
        *static_cast<DWORD *>(arg) = 1;
    else if (cmd == GET_SECTOR_SIZE)
        *static_cast<WORD *>(arg) = 512;
    else if (cmd != CTRL_SYNC)
        return RES_PARERR;
    return RES_OK;
}
int main(int argc, char **argv) try {
    check(argc == 2, "usage: ota-test <signed.pup>");
    std::ifstream input(argv[1], std::ios::binary);
    std::vector<uint8_t> bytes((std::istreambuf_iterator<char>(input)), {});
    Header header{};
    Image image{};
    check(bytes.size() > header.size(), "empty package");
    memcpy(header.data(), bytes.data(), header.size());
    check(authenticate(header, image), "signed release");
    auto invalid = header;
    invalid[88] ^= 128;
    check(!authenticate(invalid, image), "signature rejection");
    FATFS fs{};
    MKFS_PARM fmt{};
    fmt.fmt = FM_FAT32 | FM_SFD;
    check(f_mkfs("0:", &fmt, scratch, sizeof(scratch)) == FR_OK && f_mount(&fs, "0:", 1) == FR_OK,
          "format RAM card");
    check(f_mkdir("0:/picoos") == FR_OK && f_mkdir("0:/apps") == FR_OK &&
              f_mkdir("0:/apps/Custom") == FR_OK,
          "make test folders");
    const auto index = header.size() + image.bytes + 2;
    const uint8_t *first = bytes.data() + index;
    auto first_length = le32(first + 2);
    auto first_data = first + 54 + first[1];
    write_file("0:/apps/Custom/renamed.capp.old", first_data, 44);
    write_file("0:/keep.txt", first_data, 64);
    unsigned writes = 0;
    auto attempt = [&](unsigned stop_at) {
        FIL f{};
        check(f_open(&f, "0:/picoos/armed.pup", FA_READ) == FR_OK, "open package");
        check(f_lseek(&f, header.size()) == FR_OK, "start package payload");
        auto program = [&](uint32_t pos) {
            check((pos >= os_offset && pos < os_limit) || pos == intent_offset || pos == receipt_offset,
                  "flash boundary");
            if (!memcmp(flash.data() + pos, scratch, sizeof(scratch)))
                return true;
            ++writes;
            if (writes == stop_at) {
                memset(flash.data() + pos, 0xff, sizeof(scratch));
                memcpy(flash.data() + pos, scratch, 64);
                return false;
            }
            memcpy(flash.data() + pos, scratch, sizeof(scratch));
            return true;
        };
        bool result = install(f, header, image, receipt_offset, flash.data(), scratch, program);
        check(f_close(&f) == FR_OK, "close package");
        return result;
    };
    auto package = [&]() { write_file("0:/picoos/armed.pup", bytes.data(), unsigned(bytes.size())); };
    bytes.back() ^= 1;
    package();
    check(!attempt(0) && writes == 0, "bad archive before any mutation");
    bytes.back() ^= 1;
    bytes[header.size() + 512] ^= 1;
    package();
    check(!attempt(0) && writes == 0, "bad resident before any mutation");
    bytes[header.size() + 512] ^= 1;
    package();
    check(!attempt(6) && !latest_receipt(flash.data(), image),
          "interrupted write never commits receipt");
    check(attempt(0) && latest_receipt(flash.data(), image) == receipt_offset, "resume and commit");
    check(apps::digest_file("0:/apps/Custom/renamed.capp", first_length, first + 22, scratch),
          "restore custom path from backup");
    FILINFO info{};
    check(f_stat("0:/apps/Custom/renamed.capp.old", &info) == FR_NO_FILE &&
              f_stat("0:/keep.txt", &info) == FR_OK && info.fsize == 64,
          "cleanup and user file");
    auto previous = writes;
    check(attempt(0) && writes == previous, "idempotent replay");
    printf("Verified signature, both tamper cases, torn sector, FAT app replacement, preserved paths, "
           "receipt and replay (%u apps).\n",
           apps::count);
    return 0;
} catch (const std::exception &e) {
    fprintf(stderr, "%s\n", e.what());
    return 1;
}
