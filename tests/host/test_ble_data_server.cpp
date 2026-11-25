#include <calc/ble_example_profile.hpp>
#include <calc/ble_data_server.hpp>
#include <cstdlib>
#include <iostream>
using namespace calc::bluetooth::data;
void check(bool ok,const char* why){if(!ok){std::cerr<<why<<'\n';std::exit(1);}}
struct Fixture {
    Server s;std::uint32_t session{};std::uint16_t conn{7};Event e{};
    Fixture(){check(s.open(example_advertising(),example_profile(),session)==Result::ok,"open");check(s.advertise(session,true)==Result::ok && s.connected(conn),"connect");
        check(s.event(session,e)==Result::ok && e.kind==Kind::connected,"connect event");}
    void subscribe(){check(s.subscription(conn,1,true)==Result::ok,"subscribe");check(s.event(session,e)==Result::ok && e.kind==Kind::subscription && e.value.bytes[0]==1,"subscription distinct from connection");}
};
int main(){
    {
        auto profile=example_profile();profile.characteristic_count=3;
        profile.characteristics[2]=profile.characteristics[1];profile.characteristics[2].uuid[3]=4;
        Server s;std::uint32_t session{};Packet p{};
        auto invalid=profile;invalid.characteristics[2].service=4;
        check(!valid_profile(invalid),"reject invalid service reference");
        invalid=profile;invalid.characteristic_count=9;check(!valid_profile(invalid),"bounded characteristic count");
        invalid=profile;invalid.characteristics[2].properties=0x80;check(!valid_profile(invalid),"reject unsupported properties");
        check(s.open(example_advertising(),profile,session)==Result::ok,"app-defined third characteristic");
        profile.characteristics[2].properties=0;
        check(s.advertise(session,true)==Result::ok && s.connected(7),"generic connect");
        check(s.subscription(7,1,true)==Result::ok && s.subscription(7,2,true)==Result::ok,"independent CCCDs");
        const std::uint8_t one=1,two=2;
        check(s.notify(session,s.link(),1,{&one,1})==Result::ok && s.notify(session,s.link(),2,{&two,1})==Result::ok,"separate notification destinations");
        check(s.subscription(7,1,false)==Result::ok && s.front(p) && p.characteristic==2 && p.bytes[0]==2,"unsubscribe does not discard another characteristic's queue");
        check(s.notify(session,s.link(),0,{&one,1})==Result::invalid,"non-notifying characteristic rejected");
        check(s.set_value(session,s.link(),2,{&two,1})==Result::ok && s.readable(2)[0]==2,"copied profile independent of app memory");
    }
    auto a=example_advertising();check(valid_advertising(a) && a.interval_units==160,"100ms config");
    auto bad=a;bad.data_size=32;check(!valid_advertising(bad),"oversize advertising");
    bad=a;bad.response_size=32;check(!valid_advertising(bad),"oversize response");
    bad=a;bad.data[0]=31;check(!valid_advertising(bad),"truncated field");
    bad=a;bad.data[0]=0;check(!valid_advertising(bad),"embedded terminator");
    bad=a;bad.name[0]=0;check(!valid_advertising(bad),"embedded name NUL");
    for(auto interval:{31,16385}){bad=a;bad.interval_units=static_cast<std::uint16_t>(interval);check(!valid_advertising(bad),"invalid interval");}
    bad=a;bad.data.fill(0);bad.data[0]=30;bad.data[1]=0xff;bad.data_size=31;check(valid_advertising(bad),"maximum manufacturer field");
    bad.data[0]=1;bad.data_size=2;check(!valid_advertising(bad),"manufacturer ID missing");
    bad=a;bad.data[3]=16;--bad.data_size;check(!valid_advertising(bad),"partial UUID");
    {
        Fixture f;std::uint32_t other{};check(f.s.open(a,example_profile(),other)==Result::busy && other==0,"one owner");
        check(!f.s.connected(8),"second central refused");
        check(f.s.configure(f.session,a)==Result::busy,"no live identity rewrite");
        check(f.s.notify(f.session,f.s.link(),1,{})==Result::unsubscribed,"no notification without CCCD");f.subscribe();
        std::array<std::uint8_t,21> bytes{};
        check(f.s.notify(f.session,f.s.link(),1,bytes)==Result::invalid,"no TX truncation");
        for(unsigned i=0;i<tx_capacity;++i){bytes[0]=static_cast<std::uint8_t>(i);check(f.s.notify(f.session,f.s.link(),1,std::span(bytes).first(20))==Result::ok,"queue notification");}
        check(f.s.notify(f.session,f.s.link(),1,{})==Result::busy,"TX backpressure");
        for(unsigned i=0;i<tx_capacity;++i){Packet p{};check(f.s.front(p) && p.size==20 && p.bytes[0]==i,"TX FIFO and copied storage");f.s.sent(true);}
        Packet p{};check(!f.s.front(p),"TX drained");
        check(f.s.notify(f.session,f.s.link(),1,{})==Result::ok && f.s.front(p) && p.size==0,"zero-byte notification preserved");f.s.sent(true);
        check(f.s.set_value(f.session,f.s.link(),1,std::span(bytes).first(1))==Result::ok,"read snapshot");
        check(f.s.readable(1).size()==1 && !f.s.front(p),"read independent of TX queue");
        check(f.s.notify(f.session,f.s.link(),1,std::span(bytes).first(1))==Result::ok,"queue before unsubscribe");
        check(f.s.subscription(f.conn,1,false)==Result::ok && !f.s.front(p),"unsubscribe revokes queued TX");
        check(f.s.subscription(f.conn,1,true)==Result::ok && !f.s.front(p),"resubscribe does not replay");
    }
    {
        Fixture f;std::array<std::uint8_t,20> bytes{};
        for(unsigned i=0;i<event_capacity;++i){bytes[0]=static_cast<std::uint8_t>(i);check(f.s.received(f.conn,0,std::span(bytes).first(i%21))==Result::ok,"RX accepts entire write");}
        // App/display has not consumed anything, but radio accepted all writes.
        for(unsigned i=0;i<event_capacity;++i){check(f.s.event(f.session,f.e)==Result::ok && f.e.kind==Kind::received && f.e.value.size==i%21,"RX boundaries and lengths");if(f.e.value.size)check(f.e.value.bytes[0]==i,"RX copied, ordered");}
        check(f.s.event(f.session,f.e)==Result::busy,"empty queue");
        for(unsigned i=0;i<event_capacity;++i)check(f.s.received(f.conn,0,bytes)==Result::ok,"fill RX queue");
        check(f.s.received(f.conn,0,bytes)==Result::overflow && f.s.needs_disconnect(),"overflow disconnect");
        check(f.s.event(f.session,f.e)==Result::ok && f.e.kind==Kind::overflow,"overflow survives full queue");
        check(f.s.event(f.session,f.e)==Result::busy,"invalid partial stream not released as commands");
        f.s.disconnected(f.conn);check(f.s.state()==State::failed && f.s.advertise(f.session,true)==Result::busy,"fault requires close/reopen");
        const auto old=f.session;check(f.s.close(old)==Result::ok && f.s.open(a,example_profile(),f.session)==Result::ok && old!=f.session,"fresh session");
        check(f.s.event(old,f.e)==Result::stale,"old token revoked");
    }
    {
        Fixture f;f.subscribe();const auto oldlink=f.s.link();
        const std::uint8_t byte=42;
        check(f.s.set_value(f.session,oldlink,1,{&byte,1})==Result::ok,"read setup");
        check(f.s.notify(f.session,oldlink,1,{&byte,1})==Result::ok,"TX setup");
        f.s.disconnected(99);check(f.s.state()==State::connected,"unrelated disconnect ignored");
        f.s.disconnected(f.conn);check(f.s.state()==State::idle && f.s.readable(1).size()==1,"disconnect preserves app-owned readable value");
        check(f.s.event(f.session,f.e)==Result::ok && f.e.kind==Kind::disconnected,"link-down event");
        check(!f.s.connected(f.conn),"no implicit advertising/reconnect");
        check(f.s.advertise(f.session,true)==Result::ok && f.s.connected(f.conn),"explicit reconnect reused numeric radio handle");
        check(f.s.link()!=oldlink && !f.s.subscribed(),"fresh link token and CCCD");
        check(f.s.notify(f.session,oldlink,1,{&byte,1})==Result::stale,"old-link send cannot reach new central");
        Packet p{};check(!f.s.front(p),"no replay on new connection");
        check(f.s.close(f.session)==Result::ok && f.s.needs_disconnect(),"app exit retains disconnect ownership");
        check(f.s.event(f.session,f.e)==Result::stale,"app exit immediately revokes delivery");
        std::uint32_t next{};check(f.s.open(a,example_profile(),next)==Result::busy,"no new owner during async close");
        f.s.disconnected(f.conn);check(f.s.open(a,example_profile(),next)==Result::ok,"reuse after disconnect");
        check(f.s.configure(next,bad)==Result::invalid,"bad runtime config rejected");
        check(f.s.advertise(next,true)==Result::ok && f.s.configure(next,a)==Result::ok && f.s.advertise(next,false)==Result::ok,"runtime config/start/stop");
    }
    {
        Fixture f;f.subscribe();std::uint8_t byte=3;
        check(f.s.notify(f.session,f.s.link(),1,{&byte,1})==Result::ok,"failure setup");f.s.sent(false);
        check(f.s.needs_disconnect() && f.s.event(f.session,f.e)==Result::ok && f.e.kind==Kind::transport_error,"uncertain TX never replayed");
        f.s.radio_off();check(f.s.connection()==no_connection && f.s.state()==State::failed,"radio loss retains fault");
        check(f.s.close(f.session)==Result::ok,"close failed service");
    }
    {
        Fixture f;std::array<std::uint8_t,21> over{};
        check(f.s.received(f.conn,0,over)==Result::invalid && f.s.needs_disconnect(),"oversized RX is explicit failure, not truncation");
    }
    std::cout<<"BLE data server ordering, backpressure, boundaries and lifecycle passed; bytes="<<sizeof(Server)<<'\n';
}
