#pragma once
#include <classic/hid_device.h>
#include <classic/sdp_server.h>
#include <classic/sdp_util.h>
#include <map>
namespace classic_fixture {
btstack_packet_handler_t handler{};
btstack_timer_source_t* timer{};
std::map<std::uint16_t,btstack_packet_handler_t> listeners;
std::vector<std::pair<std::uint16_t,std::vector<std::uint8_t>>> sent;
std::vector<std::uint16_t> waiting;
std::uint8_t send_error{};
unsigned declines{};
bool published{};
bool inline_send{};
unsigned send_depth{},max_send_depth{};
gap_security_level_t security=LEVEL_3;
void emit(std::vector<std::uint8_t> p){p[1]=static_cast<std::uint8_t>(p.size()-2);handler(HCI_EVENT_PACKET,0,p.data(),static_cast<std::uint16_t>(p.size()));}
void opened(std::uint16_t cid){std::vector<std::uint8_t> p(26);p[0]=L2CAP_EVENT_CHANNEL_OPENED;p[3]=2;p[9]=42;little_endian_store_16(p.data(),13,cid);p[19]=100;emit(p);}
void drain(std::uint16_t cid){std::erase(waiting,cid);emit({L2CAP_EVENT_CAN_SEND_NOW,0,static_cast<std::uint8_t>(cid),static_cast<std::uint8_t>(cid>>8)});}
void command(std::vector<std::uint8_t> p){handler(L2CAP_DATA_PACKET,64,p.data(),static_cast<std::uint16_t>(p.size()));}
}
extern "C" {
gap_security_level_t gap_security_level(hci_con_handle_t){return classic_fixture::security;}
void sdp_init(){}
std::uint8_t sdp_register_service(const std::uint8_t*){classic_fixture::published=true;return 0;}
void sdp_unregister_service(std::uint32_t){classic_fixture::published=false;}
void hid_create_sdp_record(std::uint8_t* out,std::uint32_t,const hid_sdp_record_t* record){require(record->hid_descriptor_size<=256 && !record->hid_boot_device,"bounded report-mode SDP");out[0]=0x35;out[1]=0;}
std::uint32_t de_get_len(const std::uint8_t*){return 2;}
std::uint8_t l2cap_register_service(btstack_packet_handler_t cb,std::uint16_t psm,std::uint16_t,gap_security_level_t level){require(level==LEVEL_3,"authenticated HID channels");classic_fixture::listeners[psm]=cb;return 0;}
std::uint8_t l2cap_unregister_service(std::uint16_t psm){classic_fixture::listeners.erase(psm);return 0;}
std::uint8_t l2cap_create_channel(btstack_packet_handler_t cb,bd_addr_t,std::uint16_t psm,std::uint16_t,std::uint16_t* cid){classic_fixture::handler=cb;*cid=psm==PSM_HID_CONTROL?64:65;return 0;}
void l2cap_decline_connection(std::uint16_t){++classic_fixture::declines;}
std::uint8_t l2cap_request_can_send_now_event(std::uint16_t cid){namespace f=classic_fixture;f::waiting.push_back(cid);if(f::inline_send){++f::send_depth;f::max_send_depth=std::max(f::max_send_depth,f::send_depth);f::drain(cid);--f::send_depth;}return 0;}
std::uint8_t l2cap_send(std::uint16_t cid,const std::uint8_t* data,std::uint16_t size){if(classic_fixture::send_error)return classic_fixture::send_error;classic_fixture::sent.emplace_back(cid,std::vector<std::uint8_t>(data,data+size));return 0;}
void btstack_run_loop_set_timer(btstack_timer_source_t*,std::uint32_t){}
void btstack_run_loop_add_timer(btstack_timer_source_t* timer){classic_fixture::timer=timer;}
int btstack_run_loop_remove_timer(btstack_timer_source_t* timer){if(classic_fixture::timer==timer)classic_fixture::timer=nullptr;return 1;}
}
