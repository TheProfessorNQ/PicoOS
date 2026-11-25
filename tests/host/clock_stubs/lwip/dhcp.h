#pragma once
#include <array>
#include <cstdint>
using err_t = int;
using u8_t = std::uint8_t;
constexpr err_t ERR_OK = 0;
struct ip4_addr_t { std::array<std::uint8_t,4> bytes{}; };
struct ip_addr_t { ip4_addr_t ip{}; };
struct netif { ip4_addr_t ip{}, mask{}, gateway{}; bool dhcp{}; };
struct Cyw43State { struct netif netif[2]{}; };
#define IPADDR_TYPE_V4 0
#define IP_SET_TYPE_VAL(address, type) ((void)(address))
#define IP4_ADDR(out,a,b,c,d) (*(out)=ip4_addr_t{{a,b,c,d}})
inline ip4_addr_t* ip_2_ip4(ip_addr_t* address) { return &address->ip; }
inline const ip4_addr_t* netif_ip4_addr(const netif* interface) { return &interface->ip; }
void netif_set_addr(netif*,const ip4_addr_t*,const ip4_addr_t*,const ip4_addr_t*);
void dhcp_stop(netif*);
err_t dhcp_start(netif*);
char* ip4addr_ntoa_r(const ip4_addr_t*,char*,int);
