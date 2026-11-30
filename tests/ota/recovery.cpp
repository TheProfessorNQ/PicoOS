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
LBA_t watched_sector{};
unsigned watched_reads{};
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
    if (watched_sector && watched_sector >= block && watched_sector - block < n)
        ++watched_reads;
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
        const char* staged="0:/picoos/updates/ready.ctl";
        const char* queue="0:/shared/controller-update.pcu";
        check(f_mkdir("0:/picoos/updates")==FR_OK,"system staging folder");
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
    if (!image.app_bytes) {
        check(bytes.size() == header.size() + image.bytes, "no app bytes in firmware-only update");
        // Make /apps an ordinary file. Any app inventory or install pass would fail.
        check(f_rename("0:/apps", "0:/original-apps") == FR_OK, "move app directory");
        write_file("0:/apps", header.data(), header.size());
        auto boot = [&](bool interrupt, unsigned& writes) {
            FIL file{};
            check(f_open(&file, "0:/picoos/armed.pup", FA_READ) == FR_OK, "open firmware update");
            Image installed{};
            auto program = [&](uint32_t offset) {
                ++writes;
                if (interrupt && offset == os_offset + sizeof(scratch)) {
                    memcpy(flash.data() + offset, scratch, 64);
                    return false;
                }
                memcpy(flash.data() + offset, scratch, sizeof(scratch));
                return true;
            };
            const bool ok = select_boot_image(&file, flash.data(), scratch, program, installed);
            check(f_close(&file) == FR_OK, "close firmware update");
            return ok && installed.sequence == image.sequence;
        };
        unsigned writes{};
        bytes.back() ^= 1;
        write_file("0:/picoos/armed.pup", bytes.data(), unsigned(bytes.size()));
        check(!boot(false,writes) && !writes, "reject corrupt firmware before writing");
        bytes.back() ^= 1;
        write_file("0:/picoos/armed.pup", bytes.data(), unsigned(bytes.size()) - 1);
        check(!boot(false,writes) && !writes, "reject truncated firmware before writing");
        write_file("0:/picoos/armed.pup", bytes.data(), unsigned(bytes.size()));
        check(!boot(true,writes) && writes, "interrupt firmware-only update");
        check(boot(false,writes), "recover without scanning or installing apps");
        writes = 0;
        check(boot(false,writes) && !writes, "boot current firmware without reinstalling");
        FIL marker{};
        Header contents{};
        check(f_open(&marker,"0:/apps",FA_READ)==FR_OK && f_size(&marker)==header.size() &&
              apps::read(marker,contents.data(),contents.size()) && contents==header && f_close(&marker)==FR_OK,
              "app storage untouched");
        puts("Firmware-only signature, corruption, truncation, interrupted write, resume and replay passed with no app directory.");
        return 0;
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
    // Count reads of an interior data sector (outside all identity/metadata).
    FIL existing{};
    UINT got{};
    uint8_t value{};
    const char *renamed = "0:/apps/Custom/renamed.capp";
    check(first_length>4096 && f_open(&existing,renamed,FA_READ)==FR_OK &&
          f_lseek(&existing,4096)==FR_OK && f_read(&existing,&value,1,&got)==FR_OK && got==1,
          "locate installed payload sector");
    watched_sector=existing.sect;
    check(watched_sector && f_close(&existing)==FR_OK,"close tracked app");
    auto previous = writes;
    check(attempt(0) && writes == previous, "idempotent replay");
    check(watched_reads==1,"unchanged app payload verified exactly once during installation");
    watched_sector=0;
    write_file("0:/apps/Custom/duplicate.capp",first_data,44);
    check(!attempt(0) && writes==previous,"fresh preflight rejects duplicate identity before writing");
    check(f_unlink("0:/apps/Custom/duplicate.capp")==FR_OK,"remove test duplicate");
    auto damaged=std::vector<uint8_t>(first_data,first_data+first_length);
    damaged.back()^=1;
    write_file(renamed,damaged.data(),first_length);
    check(attempt(0) && apps::digest_file(renamed,first_length,first+22,scratch),
          "new attempt rechecks and repairs same-length changed app");
    auto no_write=[](uint32_t){throw std::runtime_error("unexpected flash programming");return false;};
    Image chosen{};
    check(select_boot_image(nullptr,flash.data(),scratch,no_write,chosen) && chosen.sequence==le32(header.data()+8),
          "ordinary boot authenticates installed image");
    FIL stale{};
    check(f_open(&stale,"0:/picoos/armed.pup",FA_READ)==FR_OK &&
          select_boot_image(&stale,flash.data(),scratch,no_write,chosen) && f_close(&stale)==FR_OK,
          "completed package still on SD does not reinstall");
    flash[os_offset+512]^=1;
    check(!select_boot_image(nullptr,flash.data(),scratch,no_write,chosen),"damaged OS still blocked at boot");
    std::fill(flash.begin(),flash.end(),0xff);
    auto boot_from_card = [&](bool interrupt){
        FIL update{};
        check(f_open(&update,"0:/picoos/armed.pup",FA_READ)==FR_OK,"reopen boot candidate");
        auto program=[&](uint32_t offset){
            if(interrupt && offset==os_offset+sizeof(scratch)) return false;
            memcpy(flash.data()+offset,scratch,sizeof(scratch));
            return true;
        };
        bool launched=select_boot_image(&update,flash.data(),scratch,program,chosen);
        check(f_close(&update)==FR_OK,"close boot candidate");
        return launched;
    };
    check(!boot_from_card(true) && !select_boot_image(nullptr,flash.data(),scratch,no_write,chosen),
          "partial install cannot boot with or without its package");
    check(boot_from_card(false) && chosen.sequence==le32(header.data()+8),
          "resumed install boots using the new receipt");
    puts("One data-sector read for unchanged app, duplicate ID rejection, retry repair and cold boot checks passed.");
    printf("Verified signature, both tamper cases, torn sector, FAT app replacement, preserved paths, "
           "receipt and replay (%u apps).\n",
           apps::count);
    return 0;
} catch (const std::exception &e) {
    fprintf(stderr, "%s\n", e.what());
    return 1;
}
