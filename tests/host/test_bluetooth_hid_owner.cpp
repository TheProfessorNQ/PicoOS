#include <calc/bluetooth_hid_owner.hpp>
#include <cstdlib>
#include <iostream>
namespace {
namespace bt=calc::bluetooth;
namespace hid=bt::hid;
void require(bool ok,const char* why) {if(!ok){std::cerr<<why<<'\n';std::exit(1);}}
constexpr bt::Address home{{1,2,3,4,5,6},bt::AddressKind::le_public};
constexpr bt::Address work{{7,8,9,10,11,12},bt::AddressKind::le_random};
constexpr hid::Keyboard key{0,{4,0,0,0,0,0}};
void attach(hid::Owner& owner,bt::SessionHandle token,const bt::Address& identity) {
    require(owner.accept(token,42,20),"explicit session accepts one link");
    require(owner.subscribe(42,1,true),"subscription may precede authentication");
    require(owner.keyboard(token,key)==hid::Result::not_ready,"no input before security");
    require(owner.secure(42,identity,true,true,16),"resolved selected bond authenticates");
}
}
int main() {
    bt::Model model;
    bt::PeerHandle a{},b{};
    require(model.restore_peer(home,"Computer","Home PC",false,a)==bt::Result::ok &&
        model.restore_peer(work,"Computer","Work PC",false,b)==bt::Result::ok,"restore same-name bonded hosts with aliases");
    hid::Owner owner(model);
    bt::SessionHandle token{},other{};
    require(owner.select(a,0,token)==bt::Result::radio_off,"radio permission enforced");
    model.set_radio_enabled(true);
    require(owner.select(a,0,token)==bt::Result::ok && owner.advertising_allowed(),
        "computer without HID service UUID can be our keyboard host");
    bt::Address target{};
    require(owner.selected_address(target) && target==home && owner.select(b,0,other)==bt::Result::busy,
        "target fixed until previous link closes");
    require(!owner.accept({},42,1) && owner.accept(token,42,2) && !owner.accept(token,43,3),"stale tokens and second link rejected");
    require(!owner.secure(42,work,true,true,16) && owner.disconnect_required(3) &&
        owner.keyboard(token,key)==hid::Result::not_ready,"different saved host cannot steal session");
    owner.disconnected(43);
    require(model.session_count()==1,"unrelated disconnect cannot release live target");
    owner.disconnected(42);
    require(model.session_count()==0 && !owner.advertising_allowed(),"disconnect does not automatically advertise/reconnect");
    const auto old=token;
    require(owner.select(b,10,token)==bt::Result::ok && token!=old,"new target receives new session generation");
    attach(owner,token,work);
    require(owner.keyboard(old,key)==hid::Result::invalid_handle && owner.keyboard(token,key)==hid::Result::ok,
        "old app handle revoked, selected host accepts input");
    hid::Report report{};
    require(owner.front(42,report) && report.bytes[2]==4,"one press queued");
    owner.sent(42,true);
    owner.app_exit(100);
    model.app_exit();
    require(owner.keyboard(token,key)!=hid::Result::ok && !owner.advertising_allowed() &&
        owner.front(42,report) && report.bytes[2]==0,"F10 revokes app immediately but preserves neutral-release cleanup");
    owner.sent(42,true);
    require(owner.disconnect_required(101),"release acceptance requests disconnect");
    require(owner.select(a,102,other)==bt::Result::busy,"radio link must finish before next app selects host");
    owner.disconnected(42);
    require(model.saved_count()==2 && model.saved_peer(a)->display_name()=="Home PC","app cleanup preserves aliases and bonds");
    for(unsigned insecure=0;insecure<3;++insecure) {
        require(owner.select(a,0,token)==bt::Result::ok && owner.accept(token,42,1),"security rejection setup");
        require(!owner.secure(42,home,insecure!=0,insecure!=1,insecure==2?15:16) && owner.disconnect_required(2),
            "authenticated SC and full key length all mandatory");
        owner.disconnected(42);
    }
    require(owner.select(a,0xfffffff0U,token)==bt::Result::ok,"wrapped deadline setup");
    owner.poll(0xfffffff0U+hid::Owner::connection_timeout_ms);
    require(owner.handle()==token && owner.advertising_allowed(),"selected LE host remains available across timer wrap");
    owner.close(token,30);
    require(owner.select(a,0,token)==bt::Result::ok && owner.accept(token,42,1),"security timeout setup");
    owner.poll(30'001);
    require(owner.disconnect_required(30'001),"unauthenticated link cannot wait forever");
    owner.disconnected(42);
    require(owner.select(a,0,token)==bt::Result::ok,"lost send setup");attach(owner,token,home);
    require(owner.keyboard(token,key)==hid::Result::ok,"queue before failed delivery");owner.sent(42,false);
    require(!owner.front(42,report) && owner.disconnect_required(21),"uncertain transport delivery is never replayed");owner.disconnected(42);
    require(owner.select(a,0,token)==bt::Result::ok,"close deadline setup");attach(owner,token,home);
    owner.app_exit(0xfffffff0U);
    require(!owner.disconnect_required(0xfffffff0U+249U) && owner.disconnect_required(0xfffffff0U+250U),
        "neutral report timeout remains bounded across wrap");owner.disconnected(42);
    require(owner.select(a,0,token)==bt::Result::ok,"radio off cleanup setup");attach(owner,token,home);
    model.set_radio_enabled(false);owner.poll(30);
    require(owner.keyboard(token,key)!=hid::Result::ok && owner.disconnect_required(280),"radio revocation cannot leave app input live");
    owner.disconnected(42);
    std::cout<<"Selected-host HID ownership, bond resolution, security, timeout and exit cleanup passed (no radio)\n";
}
