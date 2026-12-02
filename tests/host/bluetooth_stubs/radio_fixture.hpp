#pragma once
// Shared host-only radio/clock replacement; real Manager and ATT code remain under test.
#include "app/bluetooth.hpp"
#include <btstack_tlv.h>
#include <ble/le_device_db.h>
#include <algorithm>
#include <array>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <vector>
#include <map>
namespace {
std::uint64_t clock_ms{};
std::vector<btstack_packet_callback_registration_t*> hci;
std::vector<btstack_packet_callback_registration_t*> security;
int advertising{},bondable{},disconnected{},confirmed{},pairing{};
std::uint16_t interval{},interval_max{};
std::uint8_t advert_type{255},filter{255},channels{};
std::vector<std::uint8_t> adv;
bool stored_bond{},valid_security=true,mitm=true;
std::vector<std::uint8_t> metadata;
std::map<std::uint32_t,std::vector<std::uint8_t>> classic_metadata;
std::map<std::uint32_t,std::vector<std::uint8_t>> schema_stamps;
bool classic_key{};
link_key_type_t classic_key_type=AUTHENTICATED_COMBINATION_KEY_GENERATED_FROM_P256;
unsigned classic_confirmation{},classic_rejection{},classic_pair_attempts{};
bd_addr_t classic_address{0,0,0,0,0,2};
void require(bool ok,const char* why){if(!ok){std::cerr<<why<<'\n';std::exit(1);}}
void event(std::vector<std::uint8_t> p,bool sm=false){p[1]=static_cast<std::uint8_t>(p.size()-2);{auto handlers=sm?security:hci;for(auto* handler:handlers)handler->callback(HCI_EVENT_PACKET,0,p.data(),static_cast<std::uint16_t>(p.size()));}}
void connect(){std::vector<std::uint8_t> p(36);p[0]=HCI_EVENT_META_GAP;p[2]=GAP_SUBEVENT_LE_CONNECTION_COMPLETE;p[4]=42;p[6]=1;p[8]=1;event(p);}
void drop(){event({HCI_EVENT_DISCONNECTION_COMPLETE,0,0,42,0,0});}
void compare(){std::vector<std::uint8_t> p(16);p[0]=SM_EVENT_NUMERIC_COMPARISON_REQUEST;p[2]=42;p[11]=1;little_endian_store_32(p.data(),12,123456);event(p,true);}
void paired(){stored_bond=true;std::vector<std::uint8_t> p(14);p[0]=SM_EVENT_PAIRING_COMPLETE;p[2]=42;event(p,true);}
const btstack_tlv_t tlv{
    [](void*,std::uint32_t tag,std::uint8_t* out,std::uint32_t size)->int{const auto& value=(tag&0xffffff00U)==0x50424300U?classic_metadata[tag]:(tag&0xffffff00U)==0x50485300U?schema_stamps[tag]:metadata;if(out && size>=value.size())std::copy(value.begin(),value.end(),out);return static_cast<int>(value.size());},
    [](void*,std::uint32_t tag,const std::uint8_t* bytes,std::uint32_t size)->int{auto& value=(tag&0xffffff00U)==0x50424300U?classic_metadata[tag]:(tag&0xffffff00U)==0x50485300U?schema_stamps[tag]:metadata;value.assign(bytes,bytes+size);return 0;},
    [](void*,std::uint32_t tag){if((tag&0xffffff00U)==0x50424300U)classic_metadata.erase(tag);else if((tag&0xffffff00U)==0x50485300U)schema_stamps.erase(tag);else metadata.clear();}};
}
std::uint64_t get_absolute_time(){return clock_ms;}
void cyw43_arch_lwip_begin(){} void cyw43_arch_lwip_end(){}
extern "C" {
void l2cap_init(){} void sm_init(){}
void sm_set_io_capabilities(io_capability_t){} void sm_set_authentication_requirements(std::uint8_t){}
void sm_set_secure_connections_only_mode(bool){}
void gap_set_bondable_mode(int value){bondable=value;}
void gap_ssp_set_io_capability(int){} void gap_ssp_set_authentication_requirement(int){}
void gap_ssp_set_auto_accept(int value){require(value==0,"SSP requires explicit confirmation");}
void gap_set_security_level(gap_security_level_t){}
int gap_pin_code_negative(bd_addr_t){return 0;}
int gap_ssp_confirmation_negative(const bd_addr_t){++classic_rejection;return 0;}
int gap_ssp_confirmation_response(const bd_addr_t){++classic_confirmation;return 0;}
int gap_dedicated_bonding(bd_addr_t,int){++classic_pair_attempts;return 0;}
bool gap_get_link_key_for_bd_addr(bd_addr_t address,link_key_t,link_key_type_t* type){*type=classic_key_type;return classic_key && std::equal(std::begin(classic_address),std::end(classic_address),address);}
void gap_drop_link_key_for_bd_addr(bd_addr_t address){if(std::equal(std::begin(classic_address),std::end(classic_address),address))classic_key=false;}
int gap_link_key_iterator_init(btstack_link_key_iterator_t* it){it->context=nullptr;return 1;}
int gap_link_key_iterator_get_next(btstack_link_key_iterator_t* it,bd_addr_t address,link_key_t,link_key_type_t* type){if(it->context || !classic_key)return 0;it->context=it;std::copy_n(classic_address,6,address);*type=classic_key_type;return 1;}
void gap_link_key_iterator_done(btstack_link_key_iterator_t*){}
void gap_discoverable_control(std::uint8_t){} void gap_connectable_control(std::uint8_t){}
void hci_add_event_handler(btstack_packet_callback_registration_t* p){hci.push_back(p);}
void sm_add_event_handler(btstack_packet_callback_registration_t* p){security.push_back(p);}
void hci_remove_event_handler(btstack_packet_callback_registration_t* p){std::erase(hci,p);}
void sm_remove_event_handler(btstack_packet_callback_registration_t* p){std::erase(security,p);}
int power_on{},power_off{};
int hci_power_control(HCI_POWER_MODE mode){if(mode==HCI_POWER_ON)++power_on;else ++power_off;return 0;}
bd_addr_t physical_address{0x02,1,2,3,4,5};
bd_addr_t random_address{};
gap_random_address_type_t address_mode=GAP_RANDOM_ADDRESS_TYPE_OFF;
void gap_random_address_set_mode(gap_random_address_type_t mode){address_mode=mode;}
void gap_local_bd_addr(bd_addr_t out){std::copy_n(physical_address,6,out);}
void gap_random_address_set(const bd_addr_t address){address_mode=GAP_RANDOM_ADDRESS_TYPE_STATIC;std::copy_n(address,6,random_address);}
void gap_set_scan_parameters(std::uint8_t,std::uint16_t,std::uint16_t){} void gap_start_scan(){} void gap_stop_scan(){}
int gap_inquiry_start(std::uint8_t){return 1;} int gap_inquiry_stop(){return 0;}
std::uint8_t gap_connect(const bd_addr_t,bd_addr_type_t){return 0;} std::uint8_t gap_connect_cancel(){return 1;}
std::uint8_t gap_disconnect(hci_con_handle_t){++disconnected;return 0;}
void gap_advertisements_set_params(std::uint16_t min,std::uint16_t max,std::uint8_t type,std::uint8_t,bd_addr_t,std::uint8_t channel,std::uint8_t policy){interval=min;interval_max=max;advert_type=type;channels=channel;filter=policy;}
void gap_advertisements_set_data(std::uint8_t size,std::uint8_t* data){adv.assign(data,data+size);}
void gap_advertisements_enable(int value){advertising=value;}
void sm_request_pairing(hci_con_handle_t){++pairing;} void sm_bonding_decline(hci_con_handle_t){}
unsigned button_pair_confirmations{};
void sm_just_works_confirm(hci_con_handle_t){++button_pair_confirmations;}
void sm_numeric_comparison_confirm(hci_con_handle_t){++confirmed;} int sm_le_device_index(hci_con_handle_t){return 0;}
int le_device_db_max_count(){return 1;}
void le_device_db_info(int,int* type,bd_addr_t address,sm_key_t){*type=stored_bond?BD_ADDR_TYPE_LE_PUBLIC:BD_ADDR_TYPE_UNKNOWN;std::memset(address,0,6);address[5]=1;}
void le_device_db_encryption_get(int,std::uint16_t*,std::uint8_t*,sm_key_t,int* size,int* auth,int*,int* secure){*size=16;*auth=valid_security && mitm;*secure=valid_security;}
void le_device_db_remove(int){stored_bond=false;}
void gap_delete_bonding(bd_addr_type_t type,bd_addr_t address){
    bd_addr_t expected{};expected[5]=1;
    if(type==BD_ADDR_TYPE_LE_PUBLIC && !std::memcmp(expected,address,6))stored_bond=false;
}
void btstack_tlv_get_instance(const btstack_tlv_t** out,void** context){*out=&tlv;*context=nullptr;}
}
