#pragma once
#include <cstdint>
#define MEMP_NUM_SYS_TIMEOUT 2
#define LWIP_NUM_SYS_TIMEOUT_INTERNAL 1
#define SNTP_OPMODE_POLL 0
void sntp_setoperatingmode(std::uint8_t);
void sntp_setservername(std::uint8_t,char*);
void sntp_init();
void sntp_stop();
