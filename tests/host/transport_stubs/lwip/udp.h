#pragma once
#include "tcp.h"
using ip_addr_t=ip4_addr_t;
inline const ip4_addr_t* ip_2_ip4(const ip_addr_t* p){return p;}
inline std::uint8_t ip4_addr1(const ip4_addr_t* p){return static_cast<std::uint8_t>(p->addr>>24);}
inline std::uint8_t ip4_addr2(const ip4_addr_t* p){return static_cast<std::uint8_t>(p->addr>>16);}
inline std::uint8_t ip4_addr3(const ip4_addr_t* p){return static_cast<std::uint8_t>(p->addr>>8);}
inline std::uint8_t ip4_addr4(const ip4_addr_t* p){return static_cast<std::uint8_t>(p->addr);}
#define IP_ADDR4 IP4_ADDR
#define IP_ANY_TYPE nullptr
struct udp_pcb;
using udp_receive_fn=void(*)(void*,udp_pcb*,pbuf*,const ip_addr_t*,u16_t);
struct udp_pcb {void* context{};udp_receive_fn receive{};bool live{};};
udp_pcb* udp_new_ip_type(int);
err_t udp_bind(udp_pcb*,const ip_addr_t*,u16_t);
void udp_recv(udp_pcb*,udp_receive_fn,void*);
void udp_remove(udp_pcb*);
err_t udp_sendto(udp_pcb*,pbuf*,const ip_addr_t*,u16_t);
constexpr int PBUF_TRANSPORT=0,PBUF_RAM=0;
pbuf* pbuf_alloc(int,u16_t,int);
err_t pbuf_take(pbuf*,const void*,u16_t);
