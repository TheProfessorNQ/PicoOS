#include "app/bluetooth_hid_events.hpp"
#include <array>
#include <cstdlib>
#include <iostream>
namespace {
void require(bool value,const char* why){if(!value){std::cerr<<why<<'\n';std::exit(1);}}
}
int main() {
    using calc::app::bluetooth::hid_encryption_lost;
    std::array<std::uint8_t,6> event{0x08,4,0,0x23,0x01,0};
    require(hid_encryption_lost(event,0x123),"encryption disabled matches handle at byte 3, not SM offset 2");
    require(!hid_encryption_lost(event,0x2300),"status/handle overlap cannot select another connection");
    event[5]=1;
    require(!hid_encryption_lost(event,0x123),"successful enabled encryption is not lost");
    event[2]=5;
    require(hid_encryption_lost(event,0x123),"controller error fails closed even with enabled flag");
    require(!hid_encryption_lost(event,0x124),"unrelated connection is ignored");
    require(!hid_encryption_lost(std::span(event).first(5),0x123),"truncated event cannot read past bounds");
    event[1]=3;
    require(!hid_encryption_lost(event,0x123),"mismatched event length is rejected");
    event[1]=4;event[0]=0xd8;
    require(!hid_encryption_lost(event,0x123),"SM event cannot be decoded as HCI");
    std::cout<<"HID encryption-loss routing passed\n";
}
