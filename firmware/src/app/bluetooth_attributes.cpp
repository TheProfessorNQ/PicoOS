#include "app/bluetooth_attributes.hpp"
#include "picoos_profiles.h"
#include <ble/att_server.h>
#include <algorithm>
#include <calc/bluetooth_hid.hpp>
namespace calc::app::bluetooth {
namespace {
Manager* owner{};
std::array<std::uint8_t,32> name{'P','i','c','o','O','S'};
std::uint16_t name_size{6},appearance{};
std::uint16_t read(hci_con_handle_t,std::uint16_t attribute,std::uint16_t offset,std::uint8_t* out,std::uint16_t capacity){
    if(attribute==ATT_CHARACTERISTIC_GAP_DEVICE_NAME_01_VALUE_HANDLE)
        return att_read_callback_handle_blob(name.data(),name_size,offset,out,capacity);
    if(attribute==ATT_CHARACTERISTIC_GAP_APPEARANCE_01_VALUE_HANDLE)
        return att_read_callback_handle_little_endian_16(appearance,offset,out,capacity);
    // Keep discoverable static HID identity valid even in the data-only shell
    // candidate, before a HID transport registers its range handler.
    if(attribute==ATT_CHARACTERISTIC_ORG_BLUETOOTH_CHARACTERISTIC_REPORT_MAP_01_VALUE_HANDLE){
        const auto descriptor=calc::bluetooth::hid::descriptor();
        return att_read_callback_handle_blob(descriptor.data(),static_cast<std::uint16_t>(descriptor.size()),offset,out,capacity);
    }
    return ATT_READ_ERROR_CODE_OFFSET+ATT_ERROR_READ_NOT_PERMITTED;
}
int write(hci_con_handle_t,std::uint16_t,std::uint16_t,std::uint16_t,std::uint8_t*,std::uint16_t){return ATT_ERROR_WRITE_NOT_PERMITTED;}
}
bool initialize_attributes(Manager& manager){
    if(owner)return owner==&manager;
    if(manager.status()!=Status::ready)return false;
    att_server_init(profile_data,read,write);owner=&manager;return true;
}
std::span<const std::uint8_t> default_attributes(){return profile_data;}
void attribute_identity(std::string_view text,std::uint16_t value){
    // Internal callers supply already validated, bounded text.
    if(text.empty() || text.size()>=name.size())return;
    std::copy(text.begin(),text.end(),name.begin());name_size=static_cast<std::uint16_t>(text.size());appearance=value;
}
}
