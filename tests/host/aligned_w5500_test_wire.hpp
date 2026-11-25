#pragma once
#include "w5500_test_chip.hpp"
#include "hal/aligned_w5500_spi.hpp"
#include "hal/serial_psram.hpp"
#include "hal/expansion_bus.hpp"
#include <hardware/gpio.h>
#include <cstdlib>
#include <iostream>

namespace calc::test {
inline void require(bool ok,const char* message) { if(!ok) {std::cerr<<message<<'\n';std::exit(1);} }
struct Wire {
    calc::test::FakeW5500 chip;
    calc::network::w5500::SpiTransport chip_transport=chip.transport();
    std::array<std::uint8_t,3> header{};
    unsigned count{},frames{},common_write_frames{};
    bool selected{},check_operation{};
    bool reset_low{};
    calc::expansion::Lease memory{};
    static inline Wire* instance{};
    static void select(unsigned pin,bool high) {
        auto& wire=*instance;
        if(pin==28U) {
            if(!high) wire.reset_low=true;
            else if(wire.reset_low) {
                wire.chip=calc::test::FakeW5500{};
                wire.chip_transport=wire.chip.transport();
                wire.reset_low=false;
            }
            return;
        }
        if(pin!=5U) return;
        if(!high) {
            require(!wire.selected && wire.chip_transport.begin(wire.chip_transport.context)==CALC_OK,"one chip select per frame");
            wire.selected=true;wire.count=0;
        } else {
            if(wire.selected) {
                if(wire.count>=3U) require(wire.chip_transport.end(wire.chip_transport.context)==CALC_OK,"complete chip frame");
                else wire.chip_transport.abort(wire.chip_transport.context);
                wire.selected=false;++wire.frames;
                if(wire.check_operation) {
                    calc::expansion::Ticket turn{};
                    require(calc::hal::expansion_bus().begin(wire.memory,turn)==CALC_ERROR_RESOURCE_BUSY,
                        "memory cannot acquire between register/pointer/command frames");
                }
            }
            expansion_stub::count=0; // bounded event trace; chip tracks complete traffic
        }
    }
    static std::uint8_t byte(std::uint8_t value) {
        auto& wire=*instance;
        require(wire.selected,"clocked byte requires asserted chip select");
        if(wire.count<3U) {
            wire.header[wire.count++]=value;
            if(wire.count==3U) {
                if((wire.header[2]>>3U)==0U && (wire.header[2]&4U))++wire.common_write_frames;
                require(wire.chip_transport.transfer(wire.chip_transport.context,
                    wire.header.data(),nullptr,3)==CALC_OK,"wire header parses");
            }
            return 0;
        }
        ++wire.count;
        std::uint8_t received{};
        const bool writing=(wire.header[2]&4U)!=0U;
        require(wire.chip_transport.transfer(wire.chip_transport.context,
            writing?&value:nullptr,writing?nullptr:&received,1)==CALC_OK,"wire payload parses");
        return received;
    }
};
}
