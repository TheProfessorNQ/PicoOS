#pragma once
// App/test example only. No resident transport depends on this Nordic UART definition.
#include <calc/ble_data_server.hpp>
#include <algorithm>
namespace calc::bluetooth::data {
inline CalcBleGattProfile example_profile(){
    CalcBleGattProfile p{};p.struct_size=sizeof(p);p.service_count=1;p.characteristic_count=2;
    const std::uint8_t uuid[]{0x6e,0x40,0,1,0xb5,0xa3,0xf3,0x93,0xe0,0xa9,0xe5,0x0e,0x24,0xdc,0xca,0x9e};
    std::copy_n(uuid,16,p.services[0]);
    for(unsigned i=0;i<2;++i){std::copy_n(uuid,16,p.characteristics[i].uuid);p.characteristics[i].uuid[3]=static_cast<std::uint8_t>(2+i);}
    p.characteristics[0].properties=CALC_BLE_GATT_WRITE|CALC_BLE_GATT_WRITE_COMMAND;
    p.characteristics[1].properties=CALC_BLE_GATT_READ|CALC_BLE_GATT_NOTIFY;
    return p;
}
inline Advertising example_advertising() {
    Advertising a{};
    constexpr std::uint8_t bytes[]{2,1,6,17,7,0x9e,0xca,0xdc,0x24,0x0e,0xe5,0xa9,0xe0,0x93,0xf3,0xa3,0xb5,1,0,0x40,0x6e};
    constexpr char name[]="PicoOS Data Lab";
    std::copy(std::begin(bytes),std::end(bytes),a.data.begin());a.data_size=sizeof(bytes);
    std::copy(std::begin(name),std::end(name),a.name.begin());a.name_size=sizeof(name)-1;
    a.response[0]=static_cast<std::uint8_t>(a.name_size+1);a.response[1]=9;
    std::copy_n(a.name.begin(),a.name_size,a.response.begin()+2);a.response_size=static_cast<std::uint8_t>(a.name_size+2);
    return a;
}
}
