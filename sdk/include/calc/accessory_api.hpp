#pragma once
#include <calc/accessory_io.hpp>

namespace calc::accessory {
// Resident facade shared by device and tests. Never exposes board registers.
class Api final {
public:
    explicit Api(Broker& broker) : broker_(broker) {}
    const CalcAccessoryIoApi* get() const { return &api_; }
private:
    static Broker& b(void* p) { return static_cast<Api*>(p)->broker_; }
    Broker& broker_;
    CalcAccessoryIoApi api_{sizeof(CalcAccessoryIoApi),this,
        [](void* p,uint32_t* n)->CalcResult{if(!n)return CALC_ERROR_INVALID_ARGUMENT;*n=b(p).endpoint_count();return CALC_OK;},
        [](void* p,uint32_t i,CalcAccessoryEndpointDescriptor* d)->CalcResult{
            return d && d->struct_size>=sizeof(*d)?b(p).describe(i,*d):static_cast<CalcResult>(CALC_ERROR_INVALID_ARGUMENT);},
        [](void* p,CalcAccessoryEndpointId id,CalcAccessoryOperation op,CalcAccessoryLease* l)->CalcResult{
            return l?b(p).acquire(id,op,*l):static_cast<CalcResult>(CALC_ERROR_INVALID_ARGUMENT);},
        [](void* p,CalcAccessoryLease l){return b(p).release_lease(l);},
        [](void* p,CalcAccessoryLease l,const CalcAccessoryJobRequest* r,CalcAccessoryJobHandle* h)->CalcResult{
            return r && h?b(p).request(l,*r,*h):static_cast<CalcResult>(CALC_ERROR_INVALID_ARGUMENT);},
        [](void* p,CalcAccessoryJobHandle h,CalcAccessoryJobStatus* s)->CalcResult{
            return s && s->struct_size>=sizeof(*s)?b(p).status(h,*s):static_cast<CalcResult>(CALC_ERROR_INVALID_ARGUMENT);},
        [](void* p,CalcAccessoryJobHandle h,void* d,size_t c,size_t* n)->CalcResult{
            return n?b(p).read_result(h,d,c,*n):static_cast<CalcResult>(CALC_ERROR_INVALID_ARGUMENT);},
        [](void* p,CalcAccessoryJobHandle h){return b(p).cancel(h);},
        [](void* p,CalcAccessoryJobHandle h){return b(p).release_job(h);},
        [](void* p,CalcAccessoryEndpointId e,CalcAccessoryI2cLimits* l)->CalcResult{
            return l && l->struct_size>=sizeof(*l)?b(p).query_i2c_limits(e,*l):static_cast<CalcResult>(CALC_ERROR_INVALID_ARGUMENT);},
        [](void* p,CalcAccessoryLease l,const CalcAccessoryI2cTransfer* t)->CalcResult{
            return t?b(p).i2c_transfer(l,*t):static_cast<CalcResult>(CALC_ERROR_INVALID_ARGUMENT);},
        [](void* p,CalcAccessoryEndpointId e,CalcAccessorySpiLimits* l)->CalcResult{
            return l && l->struct_size>=sizeof(*l)?b(p).query_spi_limits(e,*l):static_cast<CalcResult>(CALC_ERROR_INVALID_ARGUMENT);},
        [](void* p,CalcAccessoryLease l,const CalcAccessorySpiTransfer* t)->CalcResult{
            return t?b(p).spi_transfer(l,*t):static_cast<CalcResult>(CALC_ERROR_INVALID_ARGUMENT);},
        [](void* p,CalcAccessoryLease l,const CalcGpioConfiguration* c)->CalcResult{
            return c?b(p).gpio_configure(l,*c):static_cast<CalcResult>(CALC_ERROR_INVALID_ARGUMENT);},
        [](void* p,CalcAccessoryLease l,uint32_t* v)->CalcResult{
            return v?b(p).gpio_read(l,*v):static_cast<CalcResult>(CALC_ERROR_INVALID_ARGUMENT);},
        [](void* p,CalcAccessoryLease l,uint32_t v){return b(p).gpio_write(l,v);}};
};
}
