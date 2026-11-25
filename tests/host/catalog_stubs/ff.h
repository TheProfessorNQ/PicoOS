#pragma once
#include <cstddef>
#include <cstdint>
using UINT = unsigned;
using FSIZE_t = std::uint32_t;
enum FRESULT { FR_OK, FR_DISK_ERR, FR_NO_FILE, FR_NO_PATH, FR_NOT_READY, FR_NO_FILESYSTEM, FR_LOCKED };
struct FATFS {};
FRESULT f_mount(FATFS*, const char*, unsigned);
constexpr unsigned FA_READ = 1;
constexpr unsigned AM_DIR = 0x10;
struct FIL { const void* bytes{}; std::size_t offset{}; };
struct DIR { const void* entries{}; std::size_t offset{}; };
struct FILINFO { char fname[256]{}; unsigned fattrib{}; };
FRESULT f_open(FIL*, const char*, unsigned);
FRESULT f_close(FIL*);
FSIZE_t f_size(FIL*);
FRESULT f_lseek(FIL*, FSIZE_t);
FRESULT f_read(FIL*, void*, UINT, UINT*);
FRESULT f_opendir(DIR*, const char*);
FRESULT f_closedir(DIR*);
FRESULT f_readdir(DIR*, FILINFO*);
