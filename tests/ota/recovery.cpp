#include <cstdio>
#include <cmath>
#include <ff.h>
#undef isnan
#undef isinf
#include <diskio.h>
#include <fstream>
#include <ota/install.hpp>
#include <ota/staged.hpp>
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
    check(argc == 2 || argc == 4, "usage: ota-test <signed.pup> [release.info controller-update.pcu]");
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
    if(argc==4){
        const auto load=[](const char* path){
            std::ifstream input(path,std::ios::binary);
            return std::vector<uint8_t>(std::istreambuf_iterator<char>(input),{});
        };
        auto envelope=load(argv[2]);
        const auto raw=load(argv[3]);
        check(envelope.size()==112 && raw.size()>40,"read controller release");
        const auto build=le32(envelope.data()+8);
        envelope.insert(envelope.end(),raw.begin(),raw.end());
        const char* staged="0:/data/f341a4518fc84176ae0af883f170cc1a/ready.ctl";
        const char* queue="0:/shared/controller-update.pcu";
        check(f_mkdir("0:/data")==FR_OK && f_mkdir("0:/data/f341a4518fc84176ae0af883f170cc1a")==FR_OK,"private staging folder");
        auto save=[&](){write_file(staged,envelope.data(),unsigned(envelope.size()));};
        uint32_t shown{};
        check(inspect_controller(build-1,shown)==Stage::missing,"empty controller stage");
        save();
        check(inspect_controller(build-1,shown)==Stage::ready && shown==build,"valid controller candidate");
        check(inspect_controller(0,shown)==Stage::unsupported && !arm_controller(0,build),"requires resident");
        check(inspect_controller(build,shown)==Stage::current && !arm_controller(build+1,build),"no replay or downgrade");
        envelope[52]^=1;save();
        check(inspect_controller(build-1,shown)==Stage::invalid && !arm_controller(build-1,build),"controller signature");
        envelope[52]^=1;envelope[112+20]^=1;save();
        check(inspect_controller(build-1,shown)==Stage::invalid,"controller destination");
        envelope[112+20]^=1;envelope.back()^=1;save();
        FILINFO info{};
        check(!arm_controller(build-1,build) && f_stat(queue,&info)==FR_NO_FILE,"reject altered payload before queuing");
        envelope.back()^=1;save();
        check(!arm_controller(build-1,build+1) && arm_controller(build-1,build),"confirm specific build");
        check(!arm_controller(build-1,build),"preserve pending install");
        FIL q{};UINT actual{};
        std::vector<uint8_t> received(raw.size());
        check(f_open(&q,queue,FA_READ)==FR_OK && f_size(&q)==raw.size() &&
            f_read(&q,received.data(),UINT(received.size()),&actual)==FR_OK && actual==raw.size() &&
            f_close(&q)==FR_OK && received==raw,"byte-exact boot package");
        puts("Controller signature, target, factory/upgrade/replay policy, corruption and boot handoff verified.");
    }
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
