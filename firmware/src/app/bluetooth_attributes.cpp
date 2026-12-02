#include "app/bluetooth_attributes.hpp"
#include "picoos_profiles.h"
#include <ble/att_server.h>
#include <algorithm>
#include <btstack_tlv.h>
#include <ble/le_device_db.h>
#include <calc/bluetooth_hid.hpp>
namespace calc::app::bluetooth {
namespace {
Manager* owner{};
std::array<std::uint8_t,32> name{'P','i','c','o','O','S'};
std::uint16_t name_size{6},appearance{};
std::uint8_t battery_level=255;
constexpr std::uint16_t changed_value=ATT_CHARACTERISTIC_2A05_01_VALUE_HANDLE;
constexpr std::uint16_t changed_ccc=ATT_CHARACTERISTIC_2A05_01_CLIENT_CONFIGURATION_HANDLE;
att_service_handler_t cache_service{};
hci_con_handle_t subscriber=HCI_CON_HANDLE_INVALID;
bool dirty{}, outstanding{};
// Bonded clients cache both handles. Keep these stable across future schema changes.
static_assert(changed_value==0x001f && changed_ccc==0x0020);
// Store the peer identity along with the schema to tolerate recycled bond slots.
using Stamp=std::array<std::uint8_t,11>;
Stamp pending_stamp{};
std::uint32_t pending_tag{};
std::uint32_t schema_fingerprint(){
    std::uint32_t hash=2166136261U;
    for(auto byte:profile_data)hash=(hash^byte)*16777619U;
    for(auto byte:calc::bluetooth::hid::descriptor())hash=(hash^byte)*16777619U;
    return hash;
}
void cache_event(std::uint8_t type,std::uint16_t,std::uint8_t* event,std::uint16_t size){
    if(type!=HCI_EVENT_PACKET || size<2)return;
    if(event[0]==ATT_EVENT_DISCONNECTED && size==4 && att_event_disconnected_get_handle(event)==subscriber){
        subscriber=HCI_CON_HANDLE_INVALID;dirty=outstanding=false;
    }else if(event[0]==ATT_EVENT_HANDLE_VALUE_INDICATION_COMPLETE && size==7 && outstanding &&
             att_event_handle_value_indication_complete_get_conn_handle(event)==subscriber &&
             att_event_handle_value_indication_complete_get_attribute_handle(event)==changed_value){
        outstanding=false;
        // ATT timeouts require a new bearer. A restored subscription retries on reconnect.
        dirty=false;
        if(att_event_handle_value_indication_complete_get_status(event)!=ERROR_CODE_SUCCESS)return;
        const btstack_tlv_t* tlv{};void* ctx{};btstack_tlv_get_instance(&tlv,&ctx);
        if(tlv)tlv->store_tag(ctx,pending_tag,pending_stamp.data(),static_cast<std::uint32_t>(pending_stamp.size()));
    }
}
std::uint16_t read(hci_con_handle_t,std::uint16_t attribute,std::uint16_t offset,std::uint8_t* out,std::uint16_t capacity){
    if(attribute==changed_ccc)
        return att_read_callback_handle_little_endian_16(subscriber!=HCI_CON_HANDLE_INVALID?2:0,offset,out,capacity);
    if(attribute==ATT_CHARACTERISTIC_2A19_01_VALUE_HANDLE){
        if(battery_level>100)return ATT_READ_ERROR_CODE_OFFSET+ATT_ERROR_UNLIKELY_ERROR;
        return att_read_callback_handle_blob(&battery_level,1,offset,out,capacity);
    }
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
int write(hci_con_handle_t connection,std::uint16_t attribute,std::uint16_t mode,std::uint16_t offset,std::uint8_t* data,std::uint16_t length){
    if(attribute!=changed_ccc)return ATT_ERROR_WRITE_NOT_PERMITTED;
    if(mode!=ATT_TRANSACTION_MODE_NONE || offset || length!=2)return ATT_ERROR_INVALID_ATTRIBUTE_VALUE_LENGTH;
    const auto value=little_endian_read_16(data,0);
    if(value!=0 && value!=2)return ATT_ERROR_VALUE_NOT_ALLOWED;
    subscriber=value?connection:HCI_CON_HANDLE_INVALID;
    dirty=value!=0;
    if(!value)outstanding=false;
    return ATT_ERROR_SUCCESS;
}
}
void attribute_battery_level(std::uint8_t percent){battery_level=percent;}
void poll_attribute_changes(){
    if(!dirty || outstanding || subscriber==HCI_CON_HANDLE_INVALID || !gap_authenticated(subscriber))return;
    const int index=sm_le_device_index(subscriber);
    if(index<0 || index>=le_device_db_max_count())return;
    int type{};bd_addr_t address{};
    le_device_db_info(index,&type,address,nullptr);
    if(type!=BD_ADDR_TYPE_LE_PUBLIC && type!=BD_ADDR_TYPE_LE_RANDOM)return;
    pending_stamp[0]=static_cast<std::uint8_t>(type);
    std::copy_n(address,6,pending_stamp.begin()+1);
    static const auto hash=schema_fingerprint();
    little_endian_store_32(pending_stamp.data(),7,hash);
    pending_tag=hid_schema_tag_base+static_cast<unsigned>(index);
    const btstack_tlv_t* tlv{};void* ctx{};btstack_tlv_get_instance(&tlv,&ctx);
    Stamp saved{};
    if(!tlv)return;
    const auto length=tlv->get_tag(ctx,pending_tag,saved.data(),static_cast<std::uint32_t>(saved.size()));
    if(length==0){
        // The first subscription follows discovery of this service. Establish a baseline
        // without interrupting that host's initial service discovery with an indication.
        dirty=tlv->store_tag(ctx,pending_tag,pending_stamp.data(),static_cast<std::uint32_t>(pending_stamp.size()))!=0;
        return;
    }
    if(length==static_cast<int>(saved.size()) && saved==pending_stamp){
        dirty=false;return;
    }
    const std::uint8_t range[]{1,0,255,255};
    if(att_server_indicate(subscriber,changed_value,range,sizeof(range))==ERROR_CODE_SUCCESS)outstanding=true;
}
bool initialize_attributes(Manager& manager){
    if(owner)return owner==&manager;
    if(manager.status()!=Status::ready)return false;
    att_server_init(profile_data,read,write);
    cache_service.start_handle=changed_value;
    cache_service.end_handle=changed_ccc;
    cache_service.read_callback=read;cache_service.write_callback=write;cache_service.packet_handler=cache_event;
    att_server_register_service_handler(&cache_service);
    owner=&manager;return true;
}
std::span<const std::uint8_t> default_attributes(){return profile_data;}
void attribute_identity(std::string_view text,std::uint16_t value){
    // Internal callers supply already validated, bounded text.
    if(text.empty() || text.size()>=name.size())return;
    std::copy(text.begin(),text.end(),name.begin());name_size=static_cast<std::uint16_t>(text.size());appearance=value;
}
}
