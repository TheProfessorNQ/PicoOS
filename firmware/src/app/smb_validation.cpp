#include "app/smb_validation.hpp"
#include "app/trampoline.h"
#include <calc/capp_format.h>
#include <calc/sha256.hpp>
#include <hardware/watchdog.h>
#include <pico/stdlib.h>
#include <algorithm>
#include <cstdio>
#include <cstring>

namespace calc::app {
namespace {
// A named validation command, not a general remote filesystem interface.
// Both a local profile selector and a remote marker are required before writes.
constexpr std::string_view selector = "usb-transfer-test/smb-profile.txt";
constexpr std::string_view marker_path = "Automation/PICOOS-TEST.txt";
constexpr std::string_view marker = "PicoOS-SMB-TEST\n";
constexpr std::array<std::uint8_t,16> owner{
    0x9b,0xa3,0x91,0x5b,0x16,0xa9,0x48,0xea,0x89,0xef,0xb9,0x6e,0x60,0x5d,0x16,0x03};
struct Context {
    Files* files; SdExchangeProvider* shared; SmbClient* smb; shares::Manager* shares;
    DeviceExchange* exchange; NetworkWorker* worker;
    NetworkTime* network;
    std::size_t profile{};
    std::uint64_t deadline{};
    bool reconnect_verified{};
};
Context current{};

CalcResult work(NetworkWorker::Operation operation, void* context, bool reconnect=false) {
    if (time_us_64()>=current.deadline) return CALC_ERROR_TIMEOUT;
    auto& worker = *current.worker;
    auto result = worker.start(operation, context);
    if (result != CALC_OK) return result;
    const auto started = time_us_64();
    const auto disconnected=current.network->disconnect_count();
    const auto synchronized=current.network->synchronization_count();
    bool requested{},observed_down{};
    current.reconnect_verified=false;
    while (!worker.take_result(result)) {
        const auto elapsed = time_us_64() - started;
        if (reconnect && !requested) {
            const auto progress=current.exchange->progress();
            if (progress.state==network_export::State::transferring && progress.bytes_transferred>=65536U) {
                current.network->request_reconnect(); requested=true;
                std::printf("smb_test wifi_loss requested bytes=%llu\n",
                    static_cast<unsigned long long>(progress.bytes_transferred));
            }
        }
        if (requested && current.network->disconnect_count()!=disconnected && !current.network->wifi_ready())
            observed_down=true;
        if (elapsed >= 120'000'000U || time_us_64()>=current.deadline) worker.cancel();
        // Retain stack/context ownership until the worker returns. A wedged
        // teardown gets watchdog recovery, never a dangling callback context.
        if (elapsed < 135'000'000U && time_us_64()<current.deadline+15'000'000U) watchdog_update();
        sleep_ms(10);
    }
    if (reconnect) {
        const auto recover_started=time_us_64();
        while (requested && time_us_64()-recover_started<60'000'000U && time_us_64()<current.deadline) {
            if (current.network->disconnect_count()!=disconnected && !current.network->wifi_ready()) observed_down=true;
            if (observed_down && current.network->wifi_ready() && current.network->synchronization_count()!=synchronized) {
                current.reconnect_verified=true; break;
            }
            watchdog_update(); sleep_ms(20);
        }
        std::printf("smb_test wifi_loss observed_down=%u recovered=%u transfer_result=%ld\n",
            static_cast<unsigned>(observed_down),static_cast<unsigned>(current.reconnect_verified),static_cast<long>(result));
    }
    std::printf("smb_test operation result=%ld elapsed_ms=%llu\n", static_cast<long>(result),
        static_cast<unsigned long long>((time_us_64()-started)/1000U));
    return result;
}

CalcResult read_small(const network_transfer::Endpoint& endpoint, std::string_view path,
                      std::span<std::byte> bytes, std::size_t& length) {
    network_transfer::FileHandle file{};
    auto result = endpoint.open_read(endpoint.context, path, file);
    if (result != CALC_OK) return result;
    length = 0;
    while (length < bytes.size()) {
        std::size_t count{};
        result = endpoint.read(endpoint.context, file, bytes.subspan(length), count);
        if (result != CALC_OK || count == 0) break;
        if (count > bytes.size()-length) { result = CALC_ERROR_IO; break; }
        length += count;
    }
    const auto closed = endpoint.close(endpoint.context, file);
    return result != CALC_OK ? result : closed;
}

CalcResult select_profile() {
    std::array<std::byte,50> text{};
    std::size_t length{};
    auto result = read_small(current.shared->endpoint(), selector, text, length);
    if (result != CALC_OK) return result;
    if (length == text.size()) return CALC_ERROR_INVALID_ARGUMENT;
    while (length && (text[length-1] == std::byte{'\n'} || text[length-1] == std::byte{'\r'})) --length;
    const std::string_view name(reinterpret_cast<const char*>(text.data()), length);
    if (name.empty()) return CALC_ERROR_INVALID_ARGUMENT;
    std::size_t matches{};
    for (std::size_t i=0; i<current.shares->catalog().count; ++i) {
        if (current.shares->catalog().profiles[i].name_text() == name) {
            current.profile=i; ++matches;
        }
    }
    return matches == 1 ? CALC_OK : CALC_ERROR_NOT_FOUND;
}

CalcResult activate(const std::atomic_bool& cancelled) {
    return current.exchange->activate({ExchangeProviderKind::smb,current.profile}, cancelled);
}

CalcResult check_marker(void*, const std::atomic_bool& cancelled) {
    auto result = activate(cancelled);
    if (result == CALC_OK) {
        // Exercise the same initial root enumeration that intermittently stalls
        // in the picker; the trace separates it from session establishment.
        std::array<SmbClient::Entry,1> entries{};
        std::size_t count{}; bool more{};
        result=current.smb->list("",0,entries,count,more,true,&cancelled);
        if (result!=CALC_OK) { static_cast<void>(current.exchange->reclaim()); return result; }
        std::array<std::byte,marker.size()+1> bytes{};
        std::size_t length{};
        result = read_small(current.smb->exchange_endpoint(), marker_path, bytes, length);
        if (result == CALC_OK && (length != marker.size() ||
            std::memcmp(bytes.data(),marker.data(),marker.size()) != 0))
            result = CALC_ERROR_PERMISSION_DENIED;
    }
    { const auto cleanup=current.exchange->reclaim(); if(result==CALC_OK)result=cleanup; }
    return result;
}

CalcResult create_source(std::string_view path, std::size_t size, capp::Sha256Digest& expected) {
    const auto endpoint = current.files->exchange_endpoint();
    network_transfer::FileHandle file{};
    auto result = endpoint.open_write_new(endpoint.context,path,file);
    if (result != CALC_OK) return result;
    capp::Sha256 hash;
    std::array<std::byte,512> bytes{};
    for (std::size_t offset=0; result==CALC_OK && offset<size;) {
        const auto amount=std::min(bytes.size(),size-offset);
        for (std::size_t i=0;i<amount;++i) {
            const auto position=offset+i;
            bytes[i]=static_cast<std::byte>((position*37U+position/256U+11U)%256U);
        }
        hash.update({reinterpret_cast<const std::uint8_t*>(bytes.data()),amount});
        std::size_t written{};
        while (written<amount && result==CALC_OK) {
            std::size_t count{};
            result=endpoint.write(endpoint.context,file,std::span(bytes).first(amount).subspan(written),count);
            if (result==CALC_OK && (count==0 || count>amount-written)) result=CALC_ERROR_IO;
            written+=count;
        }
        offset+=amount;
        watchdog_update();
    }
    if (result==CALC_OK) result=endpoint.flush(endpoint.context,file);
    const auto closed=endpoint.close(endpoint.context,file);
    expected=hash.finish();
    return result!=CALC_OK ? result : closed;
}

CalcResult verify_local(std::string_view path, std::size_t size, const capp::Sha256Digest& expected) {
    const auto endpoint=current.files->exchange_endpoint();
    network_transfer::FileHandle file{};
    auto result=endpoint.open_read(endpoint.context,path,file);
    if (result!=CALC_OK) return result;
    capp::Sha256 hash;
    std::array<std::byte,512> bytes{};
    std::size_t total{};
    for (;;) {
        std::size_t count{};
        result=endpoint.read(endpoint.context,file,bytes,count);
        if (result!=CALC_OK || !count) break;
        if (count>bytes.size() || total>size || count>size-total) { result=CALC_ERROR_IO; break; }
        total+=count;
        hash.update({reinterpret_cast<const std::uint8_t*>(bytes.data()),count});
        watchdog_update();
    }
    const auto closed=endpoint.close(endpoint.context,file);
    if (result!=CALC_OK) return result;
    if (closed!=CALC_OK) return closed;
    return total==size && hash.finish()==expected ? CALC_OK : CALC_ERROR_IO;
}

struct Transfer {
    const char* source; const char* directory; const char* name;
    std::size_t size; bool importing; bool conflict; bool seed_staging{};
};
struct Listing { const char* name; std::size_t size; };
CalcResult check_listing(void* context,const std::atomic_bool& cancelled) {
    const auto& wanted=*static_cast<Listing*>(context);
    auto result=activate(cancelled);
    bool found{};
    if (result==CALC_OK) {
        std::array<SmbClient::Entry,1> entries{};
        for (std::size_t offset=0;offset<256;++offset) {
            std::size_t count{}; bool more{};
            result=current.smb->list("Automation",offset,entries,count,more,false,&cancelled);
            if (result!=CALC_OK) break;
            if (count && entries[0].view()==wanted.name) {
                found=entries[0].kind==SmbClient::EntryKind::file && entries[0].size==wanted.size;
                break;
            }
            if (!more) break;
        }
    }
    { const auto cleanup=current.exchange->reclaim(); if(result==CALC_OK)result=cleanup; }
    if (result!=CALC_OK) return result;
    return found ? CALC_OK : CALC_ERROR_NOT_FOUND;
}
CalcResult transfer(void* context,const std::atomic_bool& cancelled) {
    const auto& request=*static_cast<Transfer*>(context);
    auto& exchange=*current.exchange;
    auto result=activate(cancelled);
    if (result==CALC_OK) {
        if (request.seed_staging) {
            std::array<char,224> temporary{};
            std::snprintf(temporary.data(),temporary.size(),"Automation/.picoos-%s.part",request.name);
            const auto endpoint=current.smb->exchange_endpoint();
            network_transfer::FileHandle file{};
            result=endpoint.open_write_new(endpoint.context,temporary.data(),file);
            if (result==CALC_OK) {
                const std::array<std::byte,1> sentinel{std::byte{0xee}};
                std::size_t count{};
                result=endpoint.write(endpoint.context,file,sentinel,count);
                if (result==CALC_OK && count!=1) result=CALC_ERROR_IO;
                if (result==CALC_OK) result=endpoint.flush(endpoint.context,file);
                const auto closed=endpoint.close(endpoint.context,file);
                if (result==CALC_OK) result=closed;
            }
            if (result!=CALC_OK) { static_cast<void>(exchange.reclaim()); return result; }
        }
        result=request.importing ? exchange.start_import(request.source,request.directory)
                                 : exchange.start_export(request.source,request.directory,request.name);
        if (request.conflict) {
            result=result==CALC_ERROR_ALREADY_EXISTS ? CALC_OK : CALC_ERROR_IO;
        } else if (result==CALC_OK) {
            result=exchange.run_copy(cancelled);
            const auto status=exchange.status();
            if (result==CALC_OK && (status.bytes_total!=request.size ||
                status.bytes_transferred!=request.size || status.state!=network_export::State::completed))
                result=CALC_ERROR_IO;
        }
    }
    const auto reclaimed=exchange.reclaim();
    if(result==CALC_OK)result=reclaimed;
    return result;
}

struct Cancel { const char* source; const char* name; bool before_publish; };
CalcResult cancel_export(void* context,const std::atomic_bool& cancelled) {
    const auto& request=*static_cast<Cancel*>(context);
    auto& exchange=*current.exchange;
    auto result=activate(cancelled);
    if (result==CALC_OK) result=exchange.start_export(request.source,"Automation",request.name);
    bool reached{};
    for (std::size_t step=0;result==CALC_OK && step<64;++step) {
        if (cancelled.load(std::memory_order_acquire)) { result=CALC_ERROR_CANCELLED; break; }
        const auto status=exchange.status();
        reached=request.before_publish ? status.state==network_export::State::publishing
            : status.bytes_transferred>0 && status.bytes_transferred<status.bytes_total;
        if (reached) break;
        result=exchange.poll();
    }
    if (result==CALC_OK && !reached) result=CALC_ERROR_IO;
    if (result==CALC_OK) result=exchange.cancel();
    if (result==CALC_OK && exchange.status().state!=network_export::State::cancelled) result=CALC_ERROR_IO;
    const auto reclaimed=exchange.reclaim();
    if(result==CALC_OK)result=reclaimed;
    if (result==CALC_OK) result=activate(cancelled);
    if (result==CALC_OK) {
        std::array<char,224> final{},temporary{};
        std::snprintf(final.data(),final.size(),"Automation/%s",request.name);
        std::snprintf(temporary.data(),temporary.size(),"Automation/.picoos-%s.part",request.name);
        const auto endpoint=current.smb->exchange_endpoint();
        network_transfer::FileInfo info{};
        result=endpoint.stat(endpoint.context,final.data(),info);
        if (result==CALC_OK && info.exists) result=CALC_ERROR_IO;
        if (result==CALC_OK) result=endpoint.stat(endpoint.context,temporary.data(),info);
        if (result==CALC_OK && info.exists) result=CALC_ERROR_IO;
    }
    const auto ended=exchange.reclaim();
    if(result==CALC_OK)result=ended;
    return result;
}

CalcResult staging_directory(void* source,const std::atomic_bool& cancelled) {
    constexpr std::string_view temporary="Automation/.picoos-staging-directory.bin.part";
    auto& exchange=*current.exchange;
    auto result=activate(cancelled);
    if (result==CALC_OK) {
        const auto endpoint=current.smb->exchange_endpoint();
        network_transfer::FileInfo info{};
        result=endpoint.stat(endpoint.context,temporary,info);
        if (result==CALC_OK && (!info.exists || !info.directory)) result=CALC_ERROR_NOT_FOUND;
        if (result==CALC_OK) {
            result=exchange.start_export(static_cast<const char*>(source),"Automation","staging-directory.bin");
            result=result==CALC_ERROR_PERMISSION_DENIED ? CALC_OK : CALC_ERROR_IO;
        }
        if (result==CALC_OK) result=endpoint.stat(endpoint.context,temporary,info);
        if (result==CALC_OK && (!info.exists || !info.directory)) result=CALC_ERROR_IO;
        if (result==CALC_OK) result=endpoint.stat(endpoint.context,"Automation/staging-directory.bin",info);
        if (result==CALC_OK && info.exists) result=CALC_ERROR_IO;
    }
    const auto reclaimed=exchange.reclaim();
    if(result==CALC_OK)result=reclaimed;
    return result;
}

struct RemoteState { const char* final; const char* temporary; std::size_t size; bool published{}; bool staged{}; };
CalcResult import_directory_conflict(void* context,const std::atomic_bool& cancelled) {
    const auto& request=*static_cast<Transfer*>(context);
    auto result=activate(cancelled);
    if (result==CALC_OK) {
        result=current.exchange->start_import(request.source,request.directory);
        result=result==CALC_ERROR_PERMISSION_DENIED ? CALC_OK : CALC_ERROR_IO;
    }
    { const auto cleanup=current.exchange->reclaim(); if(result==CALC_OK)result=cleanup; }
    return result;
}
CalcResult inspect_after_loss(void* context,const std::atomic_bool& cancelled) {
    auto& state=*static_cast<RemoteState*>(context);
    auto result=activate(cancelled);
    if (result==CALC_OK) {
        const auto endpoint=current.smb->exchange_endpoint();
        network_transfer::FileInfo info{};
        result=endpoint.stat(endpoint.context,state.final,info);
        if (result==CALC_OK) {
            state.published=info.exists;
            if (info.exists && (info.directory || info.size!=state.size)) result=CALC_ERROR_IO;
        }
        if (result==CALC_OK) result=endpoint.stat(endpoint.context,state.temporary,info);
        if (result==CALC_OK) {
            state.staged=info.exists;
            if (info.exists && info.directory) result=CALC_ERROR_IO;
        }
    }
    { const auto cleanup=current.exchange->reclaim(); if(result==CALC_OK)result=cleanup; }
    return result;
}

CalcResult reject_login(void*,const std::atomic_bool& cancelled) {
    // One synthetic nonexistent account, never a wrong password attempt against
    // the user's real account. The saved profile and its credentials are untouched.
    auto profile=current.shares->catalog().profiles[current.profile];
    profile.user.fill('\0'); profile.password.fill('\0');
    std::snprintf(profile.user.data(),profile.user.size(),"picoos-missing-%016llx",
        static_cast<unsigned long long>(time_us_64()));
    std::snprintf(profile.password.data(),profile.password.size(),"PicoOS-invalid-test");
    auto result=current.smb->connect(profile,&cancelled);
    if (result==CALC_OK) {
        bool exists{}; SmbClient::EntryKind kind{}; std::uint64_t size{};
        result=current.smb->stat(marker_path,exists,kind,size);
        std::printf("smb_test invalid_account_share_access result=%ld exists=%u\n",
            static_cast<long>(result),static_cast<unsigned>(exists));
        if (result==CALC_OK) {
            // Leave this anomalous session visible briefly for a read-only
            // server-side identity check. No files are written as this account.
            std::printf("smb_test unexpected_account_access holding_ms=30000\n");
            sleep_ms(30000);
        }
    }
    current.smb->disconnect();
    std::printf("smb_test rejected_login result=%ld\n",static_cast<long>(result));
    return result==CALC_ERROR_PERMISSION_DENIED ? CALC_OK : CALC_ERROR_IO;
}

CalcResult smb_entry(const CalcApi*,const CalcLaunchInfo*) {
    current.deadline=time_us_64()+540'000'000U;
    auto result=select_profile();
    if (result!=CALC_OK) return result;
    result=work(check_marker,nullptr);
    if (result!=CALC_OK) return result;
    if ((result=work(reject_login,nullptr))!=CALC_OK) return result;
    if ((result=work(check_marker,nullptr))!=CALC_OK) return result;
    std::printf("smb_test authentication_recovery=PASS saved_profile=unchanged\n");
    result=current.files->begin(owner.data());
    if (result!=CALC_OK) return result;
    const auto* files=current.files->api();
    std::array<char,48> directory{};
    std::array<char,64> received{};
    std::snprintf(directory.data(),directory.size(),"smb-auto-%016llx",
        static_cast<unsigned long long>(time_us_64()));
    std::snprintf(received.data(),received.size(),"%s/in",directory.data());
    result=files->make_directory(files->context,directory.data(),std::strlen(directory.data()));
    if (result!=CALC_OK) return result;
    result=files->make_directory(files->context,received.data(),std::strlen(received.data()));
    if (result!=CALC_OK) return result;
    constexpr std::array<std::size_t,9> sizes{0,1,4095,4096,4097,65537,2097153,257,258};
    capp::Sha256Digest cancellation_source_hash{};
    capp::Sha256Digest large_source_hash{};
    capp::Sha256Digest one_source_hash{};
    for (const auto size:sizes) {
        std::array<char,network_import::maximum_entry_name+1> name{};
        std::array<char,80> local{};
        std::array<char,192> remote{};
        std::array<char,256> imported{};
        std::snprintf(name.data(),name.size(),"%s-%lu.bin",directory.data(),static_cast<unsigned long>(size));
        if (size==257) std::snprintf(name.data(),name.size(),"%s-tolerance \xc2\xb1 \xe2\x8c\x96.bin",directory.data());
        if (size==258) {
            const auto prefix=std::strlen(directory.data());
            std::copy_n(directory.data(),prefix,name.begin());
            std::fill(name.begin()+static_cast<std::ptrdiff_t>(prefix),name.end()-5,'a');
            std::memcpy(name.data()+name.size()-5,".bin",5);
        }
        std::snprintf(local.data(),local.size(),"%s/%lu.bin",directory.data(),static_cast<unsigned long>(size));
        std::snprintf(remote.data(),remote.size(),"Automation/%s",name.data());
        std::snprintf(imported.data(),imported.size(),"%s/%s",received.data(),name.data());
        capp::Sha256Digest expected{};
        std::printf("smb_test case bytes=%lu phase=create\n",static_cast<unsigned long>(size));
        if ((result=create_source(local.data(),size,expected))!=CALC_OK) return result;
        if (size==65537) cancellation_source_hash=expected;
        if (size==2097153) large_source_hash=expected;
        if (size==1) one_source_hash=expected;
        Transfer request{local.data(),"Automation",name.data(),size,false,false,size==1};
        std::printf("smb_test phase=export\n");
        if ((result=work(transfer,&request))!=CALC_OK) return result;
        request.conflict=true;
        request.seed_staging=false;
        std::printf("smb_test phase=export-conflict\n");
        if ((result=work(transfer,&request))!=CALC_OK) return result;
        request={remote.data(),received.data(),nullptr,size,true,false};
        std::printf("smb_test phase=import\n");
        if ((result=work(transfer,&request))!=CALC_OK) return result;
        request.conflict=true;
        std::printf("smb_test phase=import-conflict\n");
        if ((result=work(transfer,&request))!=CALC_OK ||
            (result=verify_local(imported.data(),size,expected))!=CALC_OK ||
            (result=verify_local(local.data(),size,expected))!=CALC_OK) return result;
        std::printf("smb_test PASS bytes=%lu export=%s import=/data/9ba3915b16a948ea89efb96e605d1603/%s sha256=",
            static_cast<unsigned long>(size),remote.data(),imported.data());
        for (const auto byte:expected) std::printf("%02x",static_cast<unsigned>(byte));
        std::printf("\n");
        if (size==257 || size==258) {
            Listing wanted{name.data(),size};
            if ((result=work(check_listing,&wanted))!=CALC_OK) return result;
            std::printf("smb_test name_roundtrip bytes=%lu name_bytes=%lu exact=yes\n",
                static_cast<unsigned long>(size),static_cast<unsigned long>(std::strlen(name.data())));
        }
        watchdog_update();
    }
    // Both incomplete regular staging files and staging directories are tested
    // on the SD import side, in freshly created directories owned by this run.
    std::array<char,96> import_directory{};
    std::array<char,80> one_name{};
    std::array<char,96> one_remote{};
    std::array<char,224> import_temporary{},import_final{};
    std::snprintf(one_name.data(),one_name.size(),"%s-1.bin",directory.data());
    std::snprintf(one_remote.data(),one_remote.size(),"Automation/%s",one_name.data());
    for (const bool directory_collision:{false,true}) {
        std::snprintf(import_directory.data(),import_directory.size(),"%s/staging-%u",directory.data(),directory_collision?1U:0U);
        result=files->make_directory(files->context,import_directory.data(),std::strlen(import_directory.data()));
        if (result!=CALC_OK) return result;
        std::snprintf(import_temporary.data(),import_temporary.size(),"%s/.picoos-import-%s.part",import_directory.data(),one_name.data());
        std::snprintf(import_final.data(),import_final.size(),"%s/%s",import_directory.data(),one_name.data());
        if (directory_collision) {
            result=files->make_directory(files->context,import_temporary.data(),std::strlen(import_temporary.data()));
        } else {
            capp::Sha256Digest unused{};
            result=create_source(import_temporary.data(),2,unused);
        }
        if (result!=CALC_OK) return result;
        Transfer request{one_remote.data(),import_directory.data(),nullptr,1,true,false};
        std::printf("smb_test phase=import-staging-%s\n",directory_collision?"directory":"regular");
        result=work(directory_collision?import_directory_conflict:transfer,&request);
        if (result!=CALC_OK) return result;
        const auto endpoint=current.files->exchange_endpoint();
        network_transfer::FileInfo info{};
        if ((result=endpoint.stat(endpoint.context,import_temporary.data(),info))!=CALC_OK) return result;
        if (directory_collision) {
            if (!info.exists || !info.directory) return CALC_ERROR_IO;
            if ((result=endpoint.stat(endpoint.context,import_final.data(),info))!=CALC_OK) return result;
            if (info.exists) return CALC_ERROR_IO;
        } else {
            if (info.exists) return CALC_ERROR_IO;
            if ((result=verify_local(import_final.data(),1,one_source_hash))!=CALC_OK) return result;
        }
    }
    std::array<char,80> source{},cancel_name{};
    std::snprintf(source.data(),source.size(),"%s/65537.bin",directory.data());
    for (const bool publishing:{false,true}) {
        std::snprintf(cancel_name.data(),cancel_name.size(),"%s-cancel-%u.bin",directory.data(),publishing?1U:0U);
        Cancel request{source.data(),cancel_name.data(),publishing};
        std::printf("smb_test phase=cancel-%s\n",publishing?"publication":"partial-write");
        if ((result=work(cancel_export,&request))!=CALC_OK ||
            (result=verify_local(source.data(),65537,cancellation_source_hash))!=CALC_OK) return result;
    }
    std::printf("smb_test phase=staging-directory\n");
    if ((result=work(staging_directory,source.data()))!=CALC_OK) return result;
    std::printf("smb_test cancellations=clean source=preserved staging_directory=preserved\n");
    std::snprintf(source.data(),source.size(),"%s/2097153.bin",directory.data());
    std::snprintf(cancel_name.data(),cancel_name.size(),"%s-link-loss.bin",directory.data());
    Transfer loss{source.data(),"Automation",cancel_name.data(),2097153,false,false};
    const auto interrupted=work(transfer,&loss,true);
    if (!current.reconnect_verified) return CALC_ERROR_TIMEOUT;
    std::array<char,128> final{},temporary{};
    std::snprintf(final.data(),final.size(),"Automation/%s",cancel_name.data());
    std::snprintf(temporary.data(),temporary.size(),"Automation/.picoos-%s.part",cancel_name.data());
    RemoteState state{final.data(),temporary.data(),2097153};
    if ((result=work(inspect_after_loss,&state))!=CALC_OK) return result;
    std::printf("smb_test after_loss result=%ld published=%u staged=%u\n",static_cast<long>(interrupted),
        static_cast<unsigned>(state.published),static_cast<unsigned>(state.staged));
    // A lost rename acknowledgement may leave a complete final. Never overwrite
    // it: import and hash it. Otherwise retry exactly our unique name once so
    // stale regular staging reclamation is exercised after connectivity returns.
    if (!state.published && (result=work(transfer,&loss))!=CALC_OK) return result;
    if ((result=work(inspect_after_loss,&state))!=CALC_OK) return result;
    if (!state.published || state.staged) return CALC_ERROR_IO;
    loss={final.data(),received.data(),nullptr,2097153,true,false};
    if ((result=work(transfer,&loss))!=CALC_OK) return result;
    std::array<char,160> recovered{};
    std::snprintf(recovered.data(),recovered.size(),"%s/%s",received.data(),cancel_name.data());
    if ((result=verify_local(recovered.data(),2097153,large_source_hash))!=CALC_OK ||
        (result=verify_local(source.data(),2097153,large_source_hash))!=CALC_OK) return result;
    std::printf("smb_test wifi_loss_recovery=PASS source=preserved final=complete staging=absent\n");

    // Repeat the link-loss test while reading the server source. The SD must
    // never expose the partial download as a final and can clean it while offline.
    std::array<char,96> loss_directory{};
    std::array<char,128> loss_remote{};
    std::array<char,224> loss_final{},loss_temporary{};
    std::snprintf(loss_directory.data(),loss_directory.size(),"%s/loss-in",directory.data());
    if ((result=files->make_directory(files->context,loss_directory.data(),std::strlen(loss_directory.data())))!=CALC_OK)
        return result;
    std::snprintf(loss_remote.data(),loss_remote.size(),"Automation/%s-2097153.bin",directory.data());
    std::snprintf(loss_final.data(),loss_final.size(),"%s/%s-2097153.bin",loss_directory.data(),directory.data());
    std::snprintf(loss_temporary.data(),loss_temporary.size(),"%s/.picoos-import-%s-2097153.bin.part",loss_directory.data(),directory.data());
    Transfer download{loss_remote.data(),loss_directory.data(),nullptr,2097153,true,false};
    std::printf("smb_test phase=download-wifi-loss\n");
    const auto download_result=work(transfer,&download,true);
    if (!current.reconnect_verified) return CALC_ERROR_TIMEOUT;
    const auto endpoint=current.files->exchange_endpoint();
    network_transfer::FileInfo info{};
    if ((result=endpoint.stat(endpoint.context,loss_temporary.data(),info))!=CALC_OK) return result;
    if (info.exists) return CALC_ERROR_IO;
    if ((result=endpoint.stat(endpoint.context,loss_final.data(),info))!=CALC_OK) return result;
    std::printf("smb_test download_after_loss result=%ld published=%u staged=0\n",
        static_cast<long>(download_result),static_cast<unsigned>(info.exists));
    if (!info.exists && (result=work(transfer,&download))!=CALC_OK) return result;
    if ((result=verify_local(loss_final.data(),2097153,large_source_hash))!=CALC_OK) return result;
    std::printf("smb_test download_loss_recovery=PASS import=/data/9ba3915b16a948ea89efb96e605d1603/%s\n",loss_final.data());
    return CALC_OK;
}
}
CalcResult run_smb_validation(Files& files,SdExchangeProvider& shared,SmbClient& smb,
                             shares::Manager& shares,DeviceExchange& exchange,
                             NetworkWorker& worker,NetworkTime& network,const CalcApi* api) {
    if (worker.busy()) return CALC_ERROR_RESOURCE_BUSY;
    current={&files,&shared,&smb,&shares,&exchange,&worker,&network};
    const PicoOsAppCall call{
        static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(&smb_entry)),
        CALC_CAPP_APP_RAM_LIMIT_V0-16'384U,CALC_CAPP_APP_RAM_LIMIT_V0,api,nullptr};
    const auto result=picoos_call_with_stack(&call);
    const auto reclaimed=exchange.reclaim();
    const auto closed=reclaimed==CALC_OK ? files.end() : reclaimed;
    const auto shared_closed=shared.reset(); current={};
    if(closed!=CALC_OK) return closed;
    if(shared_closed!=CALC_OK) return shared_closed;
    std::printf("smb_test finished result=%ld\n",static_cast<long>(result));
    return result;
}
}
