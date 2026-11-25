#include "hal/accessory_gpio.hpp"
#include "hal/expansion_bus.hpp"
#include <hardware/gpio.h>
#include <hardware/adc.h>
#include <pico/stdlib.h>
#include <cstdio>

namespace calc::hal {
namespace {
constexpr std::array<unsigned,6> numbers{2,3,4,5,21,28};
void input(unsigned pin) {
    gpio_set_dir(pin,GPIO_IN); // Remove drive before switching peripheral mux.
    gpio_set_function(pin,GPIO_FUNC_SIO);
    gpio_disable_pulls(pin);
    gpio_set_input_enabled(pin,true); // ADC mode disabled this digital buffer.
}
}
AccessoryGpio::AccessoryGpio() {
    for (unsigned i=0;i<pins_.size();++i) {
        pins_[i]={this,numbers[i],0};
        accessory::EndpointBackend backend{};
        backend.context=&pins_[i];backend.acquire=acquire;backend.release=release;
        backend.gpio_configure=configure;backend.gpio_read=read;backend.gpio_write=write;
        CalcAccessoryEndpointDescriptor descriptor{};
        descriptor.struct_size=sizeof(descriptor);descriptor.endpoint_id=0x7030U+i;
        descriptor.profile_revision=1;descriptor.flags=CALC_ACCESSORY_ENDPOINT_CONFIGURED;
        descriptor.operations=CALC_ACCESSORY_OPERATION_DIGITAL_INPUT|CALC_ACCESSORY_OPERATION_DIGITAL_OUTPUT;
        if(numbers[i]==28)descriptor.operations|=CALC_ACCESSORY_OPERATION_ANALOG_INPUT;
        descriptor.maximum_logic_millivolts=3300;descriptor.queue_depth=1;
        std::snprintf(descriptor.name,sizeof(descriptor.name),"Header %c",'A'+static_cast<int>(i));
        if(broker_.add_endpoint(descriptor,true,backend)!=CALC_OK)return;
    }
    ready_=true;
}
CalcResult AccessoryGpio::acquire(void* context,CalcAccessoryOperation operation) {
    auto& pin=*static_cast<Pin*>(context);auto& owner=*pin.owner;
    if(owner.users_==0) {
        auto result=expansion_bus().acquire(expansion::Client::generic_gpio,owner.lease_);
        if(result!=CALC_OK)return result;
        result=expansion_bus().begin(owner.lease_,owner.ticket_);
        if(result!=CALC_OK){static_cast<void>(expansion_bus().release(owner.lease_));owner.lease_=0;return result;}
    }
    input(pin.number);
    pin.mode=operation;++owner.users_;
    return CALC_OK;
}
CalcResult AccessoryGpio::release(void* context) {
    auto& pin=*static_cast<Pin*>(context);auto& owner=*pin.owner;
    input(pin.number);
    if(owner.users_==1) {
        if(owner.ticket_!=0) {
            const auto ended=expansion_bus().end(owner.ticket_);
            if(ended!=CALC_OK)return ended;
            owner.ticket_=0;
        }
        const auto closed=expansion_bus().release(owner.lease_);
        if(closed!=CALC_OK)return closed;
        owner.lease_=0;
    }
    pin.mode=0;--owner.users_;return CALC_OK;
}
CalcResult AccessoryGpio::configure(void* context,const CalcGpioConfiguration& config) {
    auto& pin=*static_cast<Pin*>(context);
    input(pin.number);
    if(pin.mode==CALC_ACCESSORY_OPERATION_DIGITAL_OUTPUT) {
        gpio_put(pin.number,config.initial_value!=0);
        gpio_set_drive_strength(pin.number,GPIO_DRIVE_STRENGTH_2MA);
        gpio_set_dir(pin.number,GPIO_OUT);
    } else if(pin.mode==CALC_ACCESSORY_OPERATION_ANALOG_INPUT) {
        adc_init();adc_gpio_init(pin.number);
    } else if(config.pull==CALC_GPIO_PULL_UP)gpio_pull_up(pin.number);
    else if(config.pull==CALC_GPIO_PULL_DOWN)gpio_pull_down(pin.number);
    return CALC_OK;
}
CalcResult AccessoryGpio::read(void* context,std::uint32_t& value) {
    auto& pin=*static_cast<Pin*>(context);
    if(pin.mode==CALC_ACCESSORY_OPERATION_ANALOG_INPUT) {
        // Single bounded conversion, no free-running ADC, DMA or borrowed buffer.
        adc_select_input(2);
        adc_hw->cs = adc_hw->cs | ADC_CS_START_ONCE_BITS;
        const auto deadline=time_us_64()+1000U;
        while(!(adc_hw->cs & ADC_CS_READY_BITS)) {
            if(time_us_64()>=deadline)return CALC_ERROR_TIMEOUT;
            tight_loop_contents();
        }
        if(adc_hw->cs & ADC_CS_ERR_BITS)return CALC_ERROR_IO;
        value=adc_hw->result & 4095U;
    } else value=gpio_get(pin.number)?1U:0U;
    return CALC_OK;
}
CalcResult AccessoryGpio::write(void* context,std::uint32_t value) {
    gpio_put(static_cast<Pin*>(context)->number,value!=0);return CALC_OK;
}
}
