#include "app/shutdown_transaction.hpp"
#include "app/quiescence.hpp"
#include "hal/controller_keys.hpp"
#include <picoos/stm32/transport.hpp>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <string>

namespace {
using namespace calc;
using namespace picoos::stm32;
using S = app::ShutdownStage;
void require(bool ok, const char* why) {
    if (!ok) { std::cerr << "FAIL: " << why << '\n'; std::exit(1); }
}
struct Fixture {
    TransportEndpoint endpoint;
    hal::ControllerKeys keys{{this, exchange}};
    std::uint64_t now{100};
    unsigned prepare_count{}, commit_count{}, power_traffic{};
    std::uint8_t drop_command{};
    bool malformed_prepare{}, allow_save{true}, allow_close{true}, allow_unmount{true}, allow_mount{true};
    bool blocked{}, mounted{true};
    app::ShutdownDrain drain{app::ShutdownDrain::complete};
    std::string order;
    explicit Fixture(ControllerProfile profile = ControllerProfile::full) : endpoint(profile, 123) {
        keys.configure(123);
        hal::ControllerKeySample sample{};
        for (int i=0;i<8;++i) static_cast<void>(keys.poll((now+i)*1000, sample));
        require(keys.ready(), "input/controller session negotiates");
    }
    static bool exchange(void* context, const std::uint8_t* request, std::size_t size,
                         std::uint8_t* response, std::size_t capacity) {
        auto& f=*static_cast<Fixture*>(context);
        const auto command=request[3];
        if(command>=0x30 && command<=0x33) ++f.power_traffic;
        if(command==PICOOS_STM32_COMMAND_POWER_PREPARE) ++f.prepare_count;
        if(command==PICOOS_STM32_COMMAND_POWER_COMMIT) ++f.commit_count;
        static_cast<void>(f.endpoint.receive(request,size,f.now));
        if(f.drop_command==command) return false; // Executed, but acknowledgement lost.
        std::memset(response,0,capacity);
        std::memcpy(response,f.endpoint.response_data(),f.endpoint.response_size());
        if(f.malformed_prepare && command==PICOOS_STM32_COMMAND_POWER_PREPARE) {
            PicoOsStm32Frame frame{};std::size_t written{};
            require(picoos_stm32_frame_decode(response,capacity,&frame)==PICOOS_STM32_CODEC_OK,"decode response");
            frame.payload[1]=frame.payload[2]=frame.payload[3]=frame.payload[4]=0;
            require(picoos_stm32_frame_encode(&frame,response,capacity,&written)==PICOOS_STM32_CODEC_OK,"encode response");
        }
        return true;
    }
    app::ShutdownHooks hooks() {
        return {this,
            [](void* p){auto& f=*static_cast<Fixture*>(p);f.blocked=true;f.order+='B';return true;},
            [](void* p){auto& f=*static_cast<Fixture*>(p);f.order+='D';return f.drain;},
            [](void* p){auto& f=*static_cast<Fixture*>(p);f.order+='S';return f.allow_save;},
            [](void* p){auto& f=*static_cast<Fixture*>(p);f.order+='C';return f.allow_close;},
            [](void* p){auto& f=*static_cast<Fixture*>(p);f.order+='U';if(!f.allow_unmount)return false;f.mounted=false;return true;},
            [](void* p){auto& f=*static_cast<Fixture*>(p);f.order+='M';if(!f.allow_mount)return false;f.mounted=true;return true;},
            [](void* p){auto& f=*static_cast<Fixture*>(p);f.order+='R';f.blocked=false;}};
    }
    template<class T> void step(T& job) { now+=10;job.poll(now); }
    template<class T> void until(T& job,S desired) {
        for(int i=0;i<15 && job.stage()!=desired;++i)step(job);
        require(job.stage()==desired,"transaction reached expected stage");
    }
};

void admission_and_success() {
    Fixture stock(ControllerProfile::diagnostic);
    app::ShutdownTransaction unavailable(stock.keys,stock.hooks());
    std::uint32_t token=99;std::uint16_t ttl=99;
    require(!unavailable.start(true,stock.now) && !stock.keys.prepare_soft_off(token,ttl) &&
            !stock.keys.commit_soft_off(1) && !stock.keys.cancel_soft_off() &&
            stock.power_traffic==0 && token==0 && ttl==0 && !stock.blocked,
            "stock/input-only controller never receives power commands");
    Fixture f;app::ShutdownTransaction job(f.keys,f.hooks());
    require(!job.start(false,f.now) && !f.blocked,"physical admission remains required");
    require(job.start(true,f.now),"admitted transaction begins");
    require(!job.start(true,f.now),"duplicate request cannot start another shutdown");
    f.drain=app::ShutdownDrain::pending;f.step(job);
    require(f.prepare_count==0 && f.mounted,"work must drain before storage or power action");
    f.drain=app::ShutdownDrain::complete;f.until(job,S::preparing);
    require(f.order=="BDDSCU" && !f.mounted && f.prepare_count==0,"save then close then unmount before prepare");
    f.until(job,S::committed);
    require(f.endpoint.server().model().power().state()==PowerState::soft_off &&
            f.commit_count==1 && f.blocked && !f.mounted,"acknowledged commit leaves all writers excluded");
    job.cancel();f.step(job);require(f.commit_count==1,"no second commit after terminal state");
}
void failures_and_cancel() {
    for(unsigned which=0;which<3;++which) {
        Fixture f;app::ShutdownTransaction job(f.keys,f.hooks());
        if(which==0)f.allow_save=false;
        if(which==1)f.allow_close=false;
        if(which==2)f.allow_unmount=false;
        require(job.start(true,f.now),"start failure case");
        f.until(job,which==0 ? S::failed : S::recovery_required);
        require(f.prepare_count==0 && f.commit_count==0 && f.mounted,"no power acknowledgement on storage/cleanup failure");
    }
    Fixture f;app::ShutdownTransaction job(f.keys,f.hooks());
    require(job.start(true,f.now),"cancel setup");
    f.until(job,S::committing);job.cancel();f.until(job,S::cancelled);
    require(f.order=="BDSCUMR" && f.mounted && !f.blocked && f.keys.power_running() && f.commit_count==0,
            "cancel confirms controller running before remount and resume");
    Fixture stuck;app::ShutdownTransaction wait(stuck.keys,stuck.hooks());
    stuck.drain=app::ShutdownDrain::pending;require(wait.start(true,stuck.now),"drain timeout setup");
    stuck.now+=30000;wait.poll(stuck.now);
    require(wait.stage()==S::recovery_required && stuck.blocked && stuck.power_traffic==0,
            "timeout does not kill worker or acknowledge unsafe shutdown");
}
void ambiguous_wire_and_expiry() {
    for(auto lost : {PICOOS_STM32_COMMAND_POWER_PREPARE,PICOOS_STM32_COMMAND_POWER_COMMIT}) {
        Fixture f;f.drop_command=static_cast<std::uint8_t>(lost);
        app::ShutdownTransaction job(f.keys,f.hooks());require(job.start(true,f.now),"lost reply setup");
        f.until(job,lost==PICOOS_STM32_COMMAND_POWER_COMMIT ? S::recovery_required : S::failed);
        if(lost==PICOOS_STM32_COMMAND_POWER_COMMIT) {
            require(f.blocked && !f.mounted && f.endpoint.server().model().power().state()==PowerState::soft_off &&
                    f.endpoint.server().model().power().diagnostics().soft_off_count==1,
                    "lost commit reply never reopens files; wire replay commits exactly once");
        } else require(f.keys.power_running() && f.mounted && !f.blocked && f.commit_count==0,
                       "lost prepare response cancelled and running verified");
    }
    Fixture bad;bad.malformed_prepare=true;app::ShutdownTransaction malformed(bad.keys,bad.hooks());
    require(malformed.start(true,bad.now),"malformed response setup");bad.until(malformed,S::failed);
    require(bad.commit_count==0 && bad.mounted,"zero token rejected and controller preparation cancelled");
    Fixture expired;app::ShutdownTransaction expiry(expired.keys,expired.hooks());
    require(expiry.start(true,expired.now),"expiry setup");expired.until(expiry,S::committing);
    expired.now+=5000;expiry.poll(expired.now);expired.until(expiry,S::failed);
    require(expired.commit_count==0 && expired.mounted,"expired token not sent");
    Fixture mount;mount.allow_mount=false;app::ShutdownTransaction recovery(mount.keys,mount.hooks());
    require(recovery.start(true,mount.now),"remount failure setup");mount.until(recovery,S::committing);
    recovery.cancel();mount.until(recovery,S::recovery_required);
    require(mount.blocked && !mount.mounted,"failed remount cannot reenable writers");
    Fixture uncertain;app::ShutdownTransaction unknown(uncertain.keys,uncertain.hooks());
    require(unknown.start(true,uncertain.now),"cancel status failure setup");uncertain.until(unknown,S::committing);
    uncertain.drop_command=PICOOS_STM32_COMMAND_STATUS;unknown.cancel();uncertain.until(unknown,S::recovery_required);
    require(uncertain.blocked && !uncertain.mounted && uncertain.commit_count==0,
            "unverified controller state keeps storage detached even when cancel was sent");
    Fixture cancelled;app::ShutdownTransaction pending(cancelled.keys,cancelled.hooks());
    cancelled.drain=app::ShutdownDrain::pending;require(pending.start(true,cancelled.now),"cancel while worker active setup");
    pending.cancel();cancelled.step(pending);
    require(cancelled.blocked && pending.stage()==S::draining,"cancel still waits for the worker to relinquish buffers");
    cancelled.drain=app::ShutdownDrain::complete;cancelled.until(pending,S::cancelled);
    require(!cancelled.blocked && cancelled.power_traffic==0,"drained cancellation resumes without power traffic");
}
}
int main() {
    app::Quiescence gate;
    require(gate.enter(),"maintenance starts");gate.request();gate.resume();
    require(!gate.paused() && !gate.enter(),"pause does not acknowledge active owner or resume it early");
    gate.leave();require(gate.paused() && !gate.enter(),"drain acknowledges and blocks new polls");
    gate.resume();gate.request();require(gate.paused() && !gate.enter(),"idle pause atomic with entry");
    gate.resume();require(gate.enter(),"maintenance resumes");gate.leave();
    require(gate.enter(),"poll active before quick standby wake");gate.request();gate.cancel_pause();
    require(!gate.enter() && !gate.paused(),"cancel leaves current poll as sole owner");
    gate.leave();require(gate.enter(),"early wake cannot strand maintenance in paused state");gate.leave();
    gate.request();gate.cancel_pause();require(gate.enter(),"idle cancellation reopens gate");gate.leave();
    admission_and_success();failures_and_cancel();ambiguous_wire_and_expiry();
    std::cout<<"resident shutdown transaction and controller wire tests passed\n"; }
