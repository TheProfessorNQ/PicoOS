#include "hal/accessory_gpio.hpp"
#include "hal/expansion_bus.hpp"
#include <calc/virtual_gpio.hpp>
#include <hardware/gpio.h>
#include <hardware/adc.h>
#include <cstdlib>
#include <iostream>

static void require(bool okay,const char* text) {
    if(!okay){std::cerr<<text<<'\n';std::exit(1);}
}
int main() {
    calc::hal::AccessoryGpio gpio;
    const auto* api=gpio.api();require(api,"API bound");
    auto& bus=calc::hal::expansion_bus();
    std::uint32_t count{};require(api->endpoint_count(api->context,&count)==CALC_OK && count==6,"six pins");
    CalcAccessoryLease a{},b{},bad{};
    require(api->acquire(api->context,0x7030,CALC_ACCESSORY_OPERATION_DIGITAL_OUTPUT,&a)==CALC_ERROR_PROFILE_RESTRICTION,"default denied");
    require(expansion_stub::count==0,"rejected request never touches hardware");
    require(bus.configure(calc::expansion::Profile::external_only)==CALC_OK,"GPIO profile");
    calc::expansion::Lease spi{};
    require(bus.acquire(calc::expansion::Client::generic_spi,spi)==CALC_OK,"SPI active");
    require(api->acquire(api->context,0x7030,CALC_ACCESSORY_OPERATION_DIGITAL_OUTPUT,&a)==CALC_ERROR_RESOURCE_BUSY,"GPIO excludes SPI");
    require(bus.release(spi)==CALC_OK,"SPI closed");
    require(api->acquire(api->context,0x7030,CALC_ACCESSORY_OPERATION_ANALOG_INPUT,&bad)==CALC_ERROR_INVALID_ARGUMENT,"no ADC on header A");
    require(api->acquire(api->context,0x7030,CALC_ACCESSORY_OPERATION_DIGITAL_OUTPUT,&a)==CALC_OK,"output claimed");
    require(api->acquire(api->context,0x7030,CALC_ACCESSORY_OPERATION_DIGITAL_INPUT,&bad)==CALC_ERROR_RESOURCE_BUSY,"same pin exclusive");
    require(api->gpio_write(api->context,a,1)==CALC_ERROR_INVALID_STATE,"must configure before drive");
    require(bus.configure(calc::expansion::Profile::aligned_memory_w5500)==CALC_ERROR_RESOURCE_BUSY,"cannot steal header");
    CalcGpioConfiguration config{sizeof(config),CALC_GPIO_PULL_UP,1,0};
    require(api->gpio_configure(api->context,a,&config)==CALC_ERROR_INVALID_ARGUMENT,"output pull rejected");
    config.pull=CALC_GPIO_PULL_NONE;const auto start=expansion_stub::count;
    require(api->gpio_configure(api->context,a,&config)==CALC_OK,"configure output");
    unsigned latched=999,driven=999;
    for(unsigned i=start;i<expansion_stub::count;++i){const auto e=expansion_stub::events[i];
        if(e.operation==1 && e.value)latched=i;
        if(e.operation==2 && e.value)driven=i;
    }
    require(latched<driven,"initial level before output enable");
    require(api->gpio_write(api->context,a,2)==CALC_ERROR_INVALID_ARGUMENT,"no silent bit truncation");
    require(api->gpio_write(api->context,a,0)==CALC_OK,"write low");
    std::uint32_t value{};
    require(api->gpio_read(api->context,a,&value)==CALC_ERROR_INVALID_STATE,"output not input");
    require(api->acquire(api->context,0x7035,CALC_ACCESSORY_OPERATION_ANALOG_INPUT,&b)==CALC_OK,"multiple GPIO leases");
    config.initial_value=0;
    require(api->gpio_configure(api->context,b,&config)==CALC_OK && adc_pin==28,"ADC pin 28");
    require(api->gpio_read(api->context,b,&value)==CALC_OK && value==2048 && adc_selected==2,"ADC raw channel2");
    adc_hw->cs=ADC_CS_READY_BITS|ADC_CS_ERR_BITS;
    require(api->gpio_read(api->context,b,&value)==CALC_ERROR_IO,"ADC error propagated");
    adc_hw->cs=0;
    require(api->gpio_read(api->context,b,&value)==CALC_ERROR_TIMEOUT,"ADC deadline");
    require(api->release_lease(api->context,a)==CALC_OK,"release first pin");
    require(bus.can_acquire(calc::expansion::Client::generic_i2c)==CALC_ERROR_RESOURCE_BUSY,"other pin keeps header");
    require(gpio.reclaim()==CALC_OK,"app exit cleanup");
    require(api->gpio_read(api->context,b,&value)==CALC_ERROR_NOT_FOUND,"stale handle rejected");
    require(bus.can_acquire(calc::expansion::Client::generic_i2c)==CALC_OK,"bus released after last pin");
    require(api->acquire(api->context,0x7035,CALC_ACCESSORY_OPERATION_DIGITAL_INPUT,&a)==CALC_OK && a!=b,"new identity");
    config.pull=CALC_GPIO_PULL_UP;
    require(api->gpio_configure(api->context,a,&config)==CALC_OK,"ADC back to digital");
    require(api->gpio_read(api->context,a,&value)==CALC_OK && value==1,"digital input");
    require(gpio.reclaim()==CALC_OK && gpio.reclaim()==CALC_OK,"idempotent cleanup");
    require(bus.configure(calc::expansion::Profile::aligned_memory_w5500)==CALC_OK,"Ethernet profile");
    require(api->acquire(api->context,0x7030,CALC_ACCESSORY_OPERATION_DIGITAL_OUTPUT,&a)==CALC_ERROR_PROFILE_RESTRICTION,"GPIO never drives Ethernet profile");
    calc::accessory::Broker broker;calc::accessory::VirtualGpio simulator;
    require(simulator.bind(broker),"simulator bound");
    require(broker.acquire(0x7035,CALC_ACCESSORY_OPERATION_ANALOG_INPUT,a)==CALC_OK,"simulated analog lease");
    config.pull=CALC_GPIO_PULL_NONE;
    require(broker.gpio_configure(a,config)==CALC_OK && broker.gpio_read(a,value)==CALC_OK && value==2048,"simulator same raw contract");
    require(broker.reset()==CALC_OK && simulator.pins[5].mode==0,"simulator cleanup");
    // A failed backend cleanup must retain ownership for retry, never silently
    // free the pin to the next app.
    bool fail_close=true;
    calc::accessory::EndpointBackend backend{};backend.context=&fail_close;
    backend.release=[](void* p)->CalcResult{return *static_cast<bool*>(p)?CALC_ERROR_IO:CALC_OK;};
    CalcAccessoryEndpointDescriptor d{};d.struct_size=sizeof(d);d.endpoint_id=900;
    d.operations=CALC_ACCESSORY_OPERATION_DIGITAL_OUTPUT;d.queue_depth=1;d.name[0]='T';
    require(broker.add_endpoint(d,true,backend)==CALC_OK,"cleanup fixture");
    require(broker.acquire(900,CALC_ACCESSORY_OPERATION_DIGITAL_OUTPUT,a)==CALC_OK,"cleanup lease");
    require(broker.reset()==CALC_ERROR_IO && broker.has_active_lease(900),"failed cleanup retains lease");
    fail_close=false;
    require(broker.reset()==CALC_OK && !broker.has_active_lease(900),"cleanup retry releases lease");
    std::cout<<"GPIO broker, actual HAL, bus conflicts, bounded ADC and simulator pass\n";
}
