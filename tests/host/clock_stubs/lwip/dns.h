#pragma once
#include "dhcp.h"
constexpr u8_t DNS_MAX_SERVERS = 2;
void dns_setserver(u8_t,const ip_addr_t*);
