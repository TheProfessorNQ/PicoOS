// Compile the actual connect/test methods against deterministic radio/protocol
// boundaries. The extraction script fails closed when either method is absent.
#include <calc/share_catalog.hpp>
#include <algorithm>
#include <atomic>
#include <cassert>
#include <cstdio>
#include <cstring>
#include <string>
#define PICOOS_FREERTOS_RUNTIME 1
namespace calc::app {
struct smb2_context {};
struct smb2_stat_64 { int smb2_type{}; };
constexpr int SMB2_NEGOTIATE_SIGNING_ENABLED=1, SMB2_TYPE_DIRECTORY=1;
struct State {
    bool lease{},ready{},anonymous{},allocation_fail{},cancel_after_connect{};
    int acquires{},waits{},allocations{},destroys{},stats{},connections{};
    CalcResult ready_result{CALC_OK},connect_result{CALC_OK},stat_result{CALC_OK};
    int type{SMB2_TYPE_DIRECTORY},stat_start{};
    std::string root;
    std::atomic_bool* cancel{};
} state;
struct NetworkTime {
    CalcResult wait_ready(const std::atomic_bool*) {
        assert(state.lease); ++state.waits;
        state.ready=state.ready_result==CALC_OK; return state.ready_result;
    }
    struct Lease {
        bool acquire(NetworkTime&) { ++state.acquires;state.lease=true;return true; }
        void reset() { state.lease=false; }
    };
};
struct Reply {
    int status{};
    static void receive(smb2_context*,int status,void*,void* data) {
        static_cast<Reply*>(data)->status=status;
    }
};
smb2_context instance;
smb2_context* smb2_init_context() {
    assert(state.lease && state.ready);++state.allocations;
    return state.allocation_fail?nullptr:&instance;
}
void smb2_set_timeout(smb2_context*,int) {}
void smb2_set_security_mode(smb2_context*,int) {}
void smb2_set_user(smb2_context*,const char*) {}
void smb2_set_password(smb2_context*,const char* password) {state.anonymous=password==nullptr;}
void smb2_set_domain(smb2_context*,const char*) {}
int smb2_get_nterror(smb2_context*) {return 0;}
int make_timeout_time_ms(unsigned int value) {return static_cast<int>(value);}
CalcResult map_error(int) {return CALC_ERROR_IO;}
void destroy_session(smb2_context*) {++state.destroys;}
int smb2_connect_share_async(smb2_context*,const char*,const char*,const char* user,
                            decltype(&Reply::receive),void* data) {
    assert(user==nullptr && state.ready && state.lease);++state.connections;
    static_cast<Reply*>(data)->status=state.connect_result;
    if(state.cancel_after_connect)state.cancel->store(true);
    return 0;
}
CalcResult wait_for_reply(smb2_context*,const Reply& reply,const std::atomic_bool*,int) {
    return static_cast<CalcResult>(reply.status);
}
int smb2_stat_async(smb2_context*,const char* root,smb2_stat_64* details,
                   decltype(&Reply::receive),void* data) {
    assert(state.lease && state.ready);++state.stats;state.root=root;
    details->smb2_type=state.type;
    static_cast<Reply*>(data)->status=state.stat_result;
    return state.stat_start;
}
class SmbClient {
public:
    NetworkTime network_time_;
    NetworkTime::Lease radio_;
    void* context_{};
    std::array<char,129> root_{};
    bool connected() const {return context_!=nullptr;}
    CalcResult connect(const shares::Profile&,const std::atomic_bool*);
    CalcResult test(const shares::Profile&,const std::atomic_bool&);
    void disconnect() {
        if(context_)destroy_session(static_cast<smb2_context*>(context_));
        context_=nullptr;radio_.reset();
    }
};
#include "smb_session_extract.hpp"
}
int main() {
    using namespace calc::app;
    calc::shares::Profile profile;
    std::memcpy(profile.display_name.data(),"Open",5);
    std::memcpy(profile.server.data(),"192.168.2.250",13);
    std::memcpy(profile.share.data(),"Projects",9);
    std::memcpy(profile.root.data(),"Folder",7);
    std::atomic_bool cancelled{false};
    SmbClient client;
    assert(client.test(profile,cancelled)==CALC_OK);
    assert(state.acquires==1 && state.waits==1 && state.anonymous);
    assert(state.connections==1 && state.stats==1 && state.root=="Folder");
    assert(state.destroys==1 && !state.lease && !client.connected());
    state={};profile.user[0]='u';
    assert(client.test(profile,cancelled)==CALC_OK && !state.anonymous);
    state={};state.ready_result=CALC_ERROR_TIMEOUT;
    assert(client.test(profile,cancelled)==CALC_ERROR_TIMEOUT);
    assert(state.allocations==0 && !state.lease);
    state={};state.connect_result=CALC_ERROR_PERMISSION_DENIED;
    assert(client.test(profile,cancelled)==CALC_ERROR_PERMISSION_DENIED);
    assert(state.stats==0 && state.destroys==1 && !state.lease);
    state={};state.stat_result=CALC_ERROR_IO;
    assert(client.test(profile,cancelled)==CALC_ERROR_IO && state.destroys==1 && !state.lease);
    state={};state.stat_start=-1;
    assert(client.test(profile,cancelled)==CALC_ERROR_IO && state.destroys==1 && !state.lease);
    state={};state.type=2;
    assert(client.test(profile,cancelled)==CALC_ERROR_NOT_FOUND && !state.lease);
    state={};state.allocation_fail=true;
    assert(client.test(profile,cancelled)==CALC_ERROR_OUT_OF_MEMORY && !state.lease);
    state={};cancelled=true;
    assert(client.test(profile,cancelled)==CALC_ERROR_CANCELLED && state.acquires==0);
    state={};cancelled=false;state.cancel=&cancelled;state.cancel_after_connect=true;
    assert(client.test(profile,cancelled)==CALC_ERROR_CANCELLED);
    assert(state.stats==0 && state.destroys==1 && !state.lease);
    state={};cancelled=false;client.context_=&instance;state.lease=true;
    assert(client.test(profile,cancelled)==CALC_ERROR_RESOURCE_BUSY);
    assert(client.connected() && state.lease && state.destroys==0);
    client.disconnect();
    std::puts("SMB production connect/test: wake, authentication, root, failure, cancellation and ownership PASS");
}
