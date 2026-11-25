#pragma once
#include <cstdint>
using UINT=unsigned;
using FSIZE_t=std::uint32_t;
enum FRESULT { FR_OK,FR_DISK_ERR,FR_NO_FILE,FR_NO_PATH,FR_EXIST,FR_DENIED };
constexpr unsigned FA_READ=1,FA_WRITE=2,FA_CREATE_ALWAYS=4;
struct FIL { FSIZE_t offset{}; };
FRESULT f_open(FIL*,const char*,unsigned);
FRESULT f_close(FIL*);
FSIZE_t f_size(FIL*);
FRESULT f_read(FIL*,void*,UINT,UINT*);
FRESULT f_write(FIL*,const void*,UINT,UINT*);
FRESULT f_mkdir(const char*);
FRESULT f_unlink(const char*);
FRESULT f_sync(FIL*);
FRESULT f_lseek(FIL*,FSIZE_t);
