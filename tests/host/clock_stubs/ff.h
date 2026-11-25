#pragma once
#include <cstdint>
using UINT=unsigned;
using FSIZE_t=std::uint32_t;
enum FRESULT { FR_OK, FR_DISK_ERR, FR_NO_FILE, FR_NO_PATH };
constexpr unsigned FA_READ=1;
struct FIL {};
FRESULT f_open(FIL*,const char*,unsigned);
FRESULT f_close(FIL*);
FSIZE_t f_size(FIL*);
FRESULT f_read(FIL*,void*,UINT,UINT*);
