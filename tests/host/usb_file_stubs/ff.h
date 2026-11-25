#pragma once
#include <cstdint>
#include <string>
using UINT=unsigned;
using BYTE=std::uint8_t;
using FSIZE_t=std::uint32_t;
enum FRESULT { FR_OK,FR_DISK_ERR,FR_NO_FILE,FR_NO_PATH,FR_EXIST,
    FR_LOCKED,FR_TOO_MANY_OPEN_FILES,FR_TIMEOUT,FR_DENIED,FR_WRITE_PROTECTED,
    FR_NOT_ENOUGH_CORE,FR_INVALID_OBJECT,FR_INVALID_PARAMETER };
constexpr unsigned FA_READ=1,FA_WRITE=2,FA_CREATE_ALWAYS=4,FA_CREATE_NEW=8,AM_DIR=0x10,
    FA_OPEN_EXISTING=0,FA_OPEN_ALWAYS=16;
struct FIL { std::string path; std::uint32_t offset{}; };
struct DIR { std::string path; unsigned offset{}; };
struct FILINFO { char fname[256]{}; unsigned fattrib{}; FSIZE_t fsize{}; };
FRESULT f_open(FIL*,const char*,unsigned);
FRESULT f_close(FIL*);
FSIZE_t f_size(FIL*);
FSIZE_t f_tell(FIL*);
FRESULT f_lseek(FIL*,FSIZE_t);
FRESULT f_read(FIL*,void*,UINT,UINT*);
FRESULT f_write(FIL*,const void*,UINT,UINT*);
FRESULT f_sync(FIL*);
FRESULT f_stat(const char*,FILINFO*);
FRESULT f_mkdir(const char*);
FRESULT f_unlink(const char*);
FRESULT f_rename(const char*,const char*);
FRESULT f_opendir(DIR*,const char*);
FRESULT f_readdir(DIR*,FILINFO*);
FRESULT f_closedir(DIR*);
