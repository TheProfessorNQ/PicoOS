#pragma once
#include "pbuf.h"
using err_t=int;
constexpr unsigned TCP_WND = 4 * 1460;
constexpr err_t ERR_OK=0,ERR_MEM=-1,ERR_ABRT=-13,ERR_RTE=-4;
constexpr int IPADDR_TYPE_V4=0,TCP_WRITE_FLAG_COPY=1;
struct ip4_addr_t { std::uint32_t addr{}; };
inline void IP4_ADDR(ip4_addr_t* p,unsigned a,unsigned b,unsigned c,unsigned d){p->addr=(a<<24)|(b<<16)|(c<<8)|d;}
int ip4addr_aton(const char*,ip4_addr_t*);
struct tcp_pcb;
using connected_fn=err_t(*)(void*,tcp_pcb*,err_t);
using receive_fn=err_t(*)(void*,tcp_pcb*,pbuf*,err_t);
using sent_fn=err_t(*)(void*,tcp_pcb*,u16_t);
using error_fn=void(*)(void*,err_t);
struct tcp_pcb {
    void* context{}; connected_fn connected{}; receive_fn receive{};
    sent_fn sent{}; error_fn error{}; bool live{};
};
tcp_pcb* tcp_new_ip_type(int);
void tcp_arg(tcp_pcb*,void*);
void tcp_err(tcp_pcb*,error_fn);
void tcp_recv(tcp_pcb*,receive_fn);
void tcp_sent(tcp_pcb*,sent_fn);
err_t tcp_connect(tcp_pcb*,const ip4_addr_t*,std::uint16_t,connected_fn);
err_t tcp_close(tcp_pcb*);
void tcp_abort(tcp_pcb*);
u16_t tcp_sndbuf(tcp_pcb*);
err_t tcp_write(tcp_pcb*,const void*,u16_t,int);
err_t tcp_output(tcp_pcb*);
void tcp_recved(tcp_pcb*,u16_t);
