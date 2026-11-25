#pragma once
#include <calc/accessory_io.hpp>
#include <cstdio>

namespace calc::accessory {
// Deterministic simulator inputs. Host tests/tools may set digital/analog
// samples explicitly; these are never measurements of the PC's hardware.
class VirtualGpio final {
public:
    struct Pin { CalcAccessoryOperation mode{}; std::uint32_t digital{}, analog{2048}; bool driving{}; };
    std::array<Pin,6> pins{};
    bool bind(Broker& broker) {
        for(unsigned i=0;i<pins.size();++i) {
            EndpointBackend backend{};backend.context=&pins[i];
            backend.acquire=[](void* p,CalcAccessoryOperation op)->CalcResult {
                static_cast<Pin*>(p)->mode=op;return CALC_OK;};
            backend.release=[](void* p)->CalcResult {
                auto& pin=*static_cast<Pin*>(p);pin.mode=0;pin.driving=false;return CALC_OK;};
            backend.gpio_configure=[](void* p,const CalcGpioConfiguration& c)->CalcResult {
                auto& pin=*static_cast<Pin*>(p);
                pin.driving=pin.mode==CALC_ACCESSORY_OPERATION_DIGITAL_OUTPUT;
                if(pin.driving)pin.digital=c.initial_value;
                else if(c.pull!=CALC_GPIO_PULL_NONE)pin.digital=c.pull==CALC_GPIO_PULL_UP?1U:0U;
                return CALC_OK;};
            backend.gpio_read=[](void* p,std::uint32_t& value)->CalcResult {
                const auto& pin=*static_cast<Pin*>(p);
                value=pin.mode==CALC_ACCESSORY_OPERATION_ANALOG_INPUT?pin.analog:pin.digital;return CALC_OK;};
            backend.gpio_write=[](void* p,std::uint32_t value)->CalcResult {
                static_cast<Pin*>(p)->digital=value;return CALC_OK;};
            CalcAccessoryEndpointDescriptor d{};d.struct_size=sizeof(d);d.endpoint_id=0x7030U+i;
            d.profile_revision=1;d.flags=CALC_ACCESSORY_ENDPOINT_SIMULATED;
            d.operations=CALC_ACCESSORY_OPERATION_DIGITAL_INPUT|CALC_ACCESSORY_OPERATION_DIGITAL_OUTPUT;
            if(i==5)d.operations|=CALC_ACCESSORY_OPERATION_ANALOG_INPUT;
            d.maximum_logic_millivolts=3300;d.queue_depth=1;
            std::snprintf(d.name,sizeof(d.name),"Header %c",'A'+static_cast<int>(i));
            if(broker.add_endpoint(d,true,backend)!=CALC_OK)return false;
        }
        return true;
    }
};
}
