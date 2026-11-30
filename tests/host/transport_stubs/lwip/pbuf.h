#pragma once
#include <cstdint>
using u16_t=std::uint16_t;
struct pbuf { u16_t tot_len{}; const void* payload{}; pbuf* next{}; u16_t len{tot_len}; };
u16_t pbuf_copy_partial(const pbuf*,void*,u16_t,u16_t);
unsigned pbuf_free(pbuf*);
void pbuf_cat(pbuf*,pbuf*);
pbuf* pbuf_free_header(pbuf*,u16_t);
