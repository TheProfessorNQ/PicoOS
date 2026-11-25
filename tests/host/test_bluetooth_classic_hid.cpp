#include "app/bluetooth_classic_hid.hpp"
#include "bluetooth_stubs/radio_fixture.hpp"
#include "bluetooth_stubs/classic_hid_fixture.hpp"
extern "C" std::uint8_t gap_encryption_key_size(hci_con_handle_t){return 16;}
int main(){
    using namespace calc::app::bluetooth;namespace bt=calc::bluetooth;namespace f=classic_fixture;
    Manager manager;require(manager.initialize(true,true),"initialize");event({BTSTACK_EVENT_STATE,0,HCI_STATE_WORKING});
    bt::PeerHandle peer{};require(manager.model().restore_peer({{0,0,0,0,0,2},bt::AddressKind::classic},"Computer","Desk PC",false,peer)==bt::Result::ok,"saved Classic peer");
    ClassicHidTransport transport(manager);bt::SessionHandle session{};
    require(transport.open(peer,session)==bt::Result::invalid_handle,"actual bond required");classic_key=true;
    require(transport.open(peer,session)==bt::Result::ok && f::published && f::listeners.size()==2,"selected outgoing profile");
    std::vector<std::uint8_t> incoming(16);incoming[0]=L2CAP_EVENT_INCOMING_CONNECTION;f::emit(incoming);require(f::declines==1,"inbound peer cannot seize profile");
    f::opened(64);f::opened(65);require(transport.owner()->state()==bt::hid::State::connected && transport.owner()->subscriptions()==15,"all report IDs admitted after authenticated channels");
    bt::hid::Keyboard keyboard{};keyboard.keys[0]=4;
    require(transport.owner()->keyboard(session,keyboard)==bt::hid::Result::ok,"keyboard queue");transport.poll();f::drain(65);
    require(f::sent.back().first==65 && f::sent.back().second==std::vector<std::uint8_t>({0xa1,1,0,0,4,0,0,0,0,0}),"checked HID interrupt report framing");
    f::command({0x41,1});f::drain(64);require(f::sent.back().second[4]==4,"GET_REPORT returns current keyboard state");
    f::command({0x60});f::drain(64);require(f::sent.back().second==std::vector<std::uint8_t>({0xa0,1}),"report protocol read");
    f::command({0x70});f::drain(64);require(f::sent.back().second==std::vector<std::uint8_t>({4}),"boot protocol rejected explicitly");
    for(unsigned i=0;i<16;++i)require(transport.owner()->pointer(session,{0,1,0,0})==bt::hid::Result::ok,"fill queue before synchronous can-send");
    f::inline_send=true;transport.poll();require(transport.owner()->queued()==0 && f::max_send_depth==1,"inline can-send drains iteratively without recursive radio stack growth");f::inline_send=false;
    transport.close();while(transport.owner() && transport.owner()->queued())f::drain(65);
    require(!manager.claim_profile(),"neutral delivery does not release live link");drop();require(!transport.owner() && !f::published && f::listeners.empty(),"disconnect retires SDP and channels");
    require(transport.open(peer,session)==bt::Result::ok,"reopen");f::opened(64);f::opened(65);
    require(transport.owner()->pointer(session,{0,1,0,0})==bt::hid::Result::ok,"relative motion");transport.poll();f::send_error=ERROR_CODE_COMMAND_DISALLOWED;f::drain(65);
    require(disconnected>0 && transport.owner()->state()!=bt::hid::State::connected,"send failure terminates instead of silently consuming/retrying motion");drop();f::send_error=0;
    require(transport.open(peer,session)==bt::Result::ok,"unanswered request setup");f::opened(64);f::opened(65);f::command({0x60});f::command({0x60});require(f::timer,"second unanswered request closes boundedly");drop();
    require(transport.open(peer,session)==bt::Result::ok,"cancel before link");transport.app_exit();require(!manager.claim_profile(),"cancel holds ownership");event({BTSTACK_EVENT_STATE,0,HCI_STATE_OFF});require(!transport.owner() && !manager.profile_owned(),"OFF cleans early outgoing attempt");
    std::cout<<"Classic HID explicit host, report protocol, checked sends, neutral close and cancellation passed\n";
}
