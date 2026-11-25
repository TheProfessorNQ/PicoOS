#pragma once
using BYTE=unsigned char;
enum DRESULT { RES_OK, RES_ERROR, RES_WRPRT, RES_NOTRDY, RES_PARERR };
constexpr BYTE CTRL_SYNC=0;
DRESULT disk_ioctl(BYTE drive, BYTE command, void* buffer);
