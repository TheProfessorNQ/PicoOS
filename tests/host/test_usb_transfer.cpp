#include "app/usb_transfer.hpp"
#include <algorithm>
#include <cstdlib>
#include <iostream>
#include <map>
#include <string>
#include <vector>
using namespace calc::usb_transfer;
namespace {
void require(bool ok,const char* message) { if(!ok) { std::cerr<<message<<'\n'; std::exit(1); } }
std::string encoded(std::string_view text) {
    std::string result(text.size()*2+1,'\0');
    hex({reinterpret_cast<const std::uint8_t*>(text.data()),text.size()},result);
    result.pop_back(); return result;
}
struct MemoryStore final : Store {
    std::map<std::string,std::vector<std::uint8_t>> files;
    std::vector<std::uint8_t> staged;
    bool fail_write{}, fail_commit{}, fail_recover{}, fail_abort{};
    unsigned writes{}, commits{}, aborts{};
    bool recover() override { staged.clear(); return !fail_recover; }
    bool stat(const char* p,std::uint32_t& size) override {
        if(!files.contains(p)) return false;
        size=static_cast<std::uint32_t>(files[p].size()); return true;
    }
    bool read(const char* p,std::uint32_t offset,std::span<std::uint8_t> data,std::size_t& count) override {
        if(!files.contains(p) || offset>files[p].size()) return false;
        count=std::min(data.size(),files[p].size()-offset);
        std::copy_n(files[p].begin()+offset,count,data.begin()); return true;
    }
    bool list(const char*,std::uint32_t i,Entry& e,bool& end) override {
        end=i!=0; e={}; std::copy_n("example",8,e.name.begin()); return true;
    }
    bool mkdir(const char*) override { return true; }
    bool remove_file(const char* p) override { return files.erase(p) == 1; }
    bool begin_upload() override { staged.clear(); return true; }
    bool write(std::uint32_t offset,std::span<const std::uint8_t> data) override {
        ++writes; if(fail_write || offset!=staged.size()) return false;
        staged.insert(staged.end(),data.begin(),data.end()); return true;
    }
    bool commit(const char* p,std::uint32_t size,const calc::capp::Sha256Digest& digest) override {
        ++commits;
        if(fail_commit || size!=staged.size() || calc::capp::sha256(staged)!=digest) return false;
        files[p]=staged; staged.clear(); return true;
    }
    bool abort() override { ++aborts; if(fail_abort)return false; staged.clear(); return true; }
};
struct Harness {
    MemoryStore store;
    std::string reply;
    Session session{store,[](void* p,const char* line){static_cast<Harness*>(p)->reply=line;},this};
    std::uint32_t seq{};
    void command(std::string body,bool can_enter=true,std::uint64_t now=100) {
        reply.clear();
        const auto line="PFT1 1234abcd "+std::to_string(seq++)+" "+body+"\n";
        for(char c:line) session.feed(c,now,can_enter);
    }
    bool ok() const { return reply.find(" OK ")!=std::string::npos; }
    void open() { seq=0; command("OPEN"); require(ok() && session.active(),"open"); }
    void put(std::string_view value,std::string_view path="/shared/test.bin") {
        const auto digest=calc::capp::sha256({reinterpret_cast<const std::uint8_t*>(value.data()),value.size()});
        std::array<char,65> hash{}; hex(digest,hash);
        command("PUT "+encoded(path)+" "+std::to_string(value.size())+" "+hash.data());
        require(ok(),"put begin");
    }
};
}
int main() {
    {
        Harness failed; failed.open(); failed.put("partial");
        failed.store.fail_abort=true;
        failed.command("CLOSE");
        require(!failed.ok() && failed.reply.ends_with("CLEANUP_PENDING") &&
            failed.session.active() && failed.session.cleanup_pending(),"close failure retains shell exclusion");
        const auto attempts=failed.store.aborts;
        failed.session.tick(999999,false); failed.session.tick(1000000,false);
        require(failed.store.aborts==attempts,"no disconnected close retry storm");
        failed.command("MKDIR "+encoded("/shared/ignored"));
        require(failed.reply.ends_with("CLEANUP_PENDING"),"pending cleanup rejects new operations");
        failed.command("CANCEL");
        require(!failed.ok() && failed.session.active(),"cancel cannot report success on failed cleanup");
        failed.store.fail_abort=false;
        failed.command("CLOSE");
        require(failed.ok() && !failed.session.active() && !failed.session.cleanup_pending(),"explicit close retry releases ownership");
        failed.open(); failed.store.fail_abort=true;
        require(!failed.session.cancel() && failed.session.active(),"physical Escape cannot escape failed close");
        failed.store.fail_abort=false;
        failed.open(); // A fresh host session has lost its old sequence/token.
        require(!failed.session.cleanup_pending(),"new OPEN recovers pending close before admission");
        failed.command("CLOSE");
        failed.store.fail_recover=true; failed.seq=0; failed.command("OPEN");
        require(!failed.ok() && failed.session.active() && failed.session.cleanup_pending(),"recovery failure blocks shell admission");
        failed.store.fail_recover=false; failed.command("CLOSE");
        require(failed.ok() && !failed.session.active(),"recovery retry can finish");
        Session diagnostic(failed.store,[](void* p,const char* line){static_cast<std::string*>(p)->assign(line);},
            &failed.reply,test_bit(Test::loader));
        for(char c:std::string("PFT1 76543210 0 OPEN\n")) diagnostic.feed(c,1,true);
        failed.store.fail_abort=true;
        for(char c:std::string("PFT1 76543210 1 TEST LOADER\n")) diagnostic.feed(c,2,true);
        require(!diagnostic.test_pending() && diagnostic.active() && failed.reply.ends_with("CLEANUP_PENDING"),
            "failed cleanup never queues a diagnostic app");
    }
    for(auto path : {"/apps/../picoos/wifi.cfg","/shared//x","/shared/x/..","/shared/x.",
                    "/shared/x ","/shared/x:1","/shared/x\\y","/shared/x.PICOOS-old","/apps/test.txt",
                    "/data/app/test","/picoos/wifi.cfg"})
        require(!allowed_path(path,true),"unsafe upload path rejected");
    require(allowed_path("/apps/Test folder/app.capp",true),"app path");
    require(allowed_path("/data/id/reports/test.pdf",false),"private output download");
    require(allowed_path("/picoos/printers.pprf",false),"printer evidence download");
    require(!allowed_path("/picoos/wifi.cfg",false),"credentials not exposed");
    Harness h; h.open();
    h.put("hello"); h.command("DATA 0 "+encoded("hello")); require(h.ok(),"write chunk");
    const auto writes=h.store.writes;
    --h.seq; h.command("DATA 0 "+encoded("hello"));
    require(!h.ok() && h.store.writes==writes,"replayed sequence cannot write twice");
    h.command("COMMIT"); require(h.ok() && h.store.commits==1,"complete checked publication");
    h.command("STAT "+encoded("/shared/test.bin")); require(h.ok() && h.reply.find(" 5 ")!=std::string::npos,"stat digest");
    h.command("READ "+encoded("/shared/test.bin")+" 0"); require(h.ok() && h.reply.ends_with(encoded("hello")),"exact read");
    h.put("new"); h.command("DATA 0 "+encoded("bad")); h.command("COMMIT");
    require(!h.ok() && h.store.commits==1 && h.store.files["/shared/test.bin"].size()==5,"bad checksum preserves old");
    h.put("replacement"); h.command("DATA 0 "+encoded("repl")); h.session.tick(20'101,true);
    require(!h.session.active() && h.store.staged.empty() && h.store.commits==1,"timeout aborts partial");
    h.open(); h.put("x"); h.store.fail_write=true; h.command("DATA 0 78");
    require(!h.ok() && h.store.staged.empty(),"write failure aborts upload");
    h.store.fail_write=false; h.put(""); h.command("COMMIT"); require(h.ok(),"empty file commits");
    h.put("x"); h.session.tick(102,false); require(!h.session.active() && h.store.staged.empty(),"disconnect abort");
    h.seq=0; h.command("OPEN",false); require(!h.ok() && !h.session.active(),"background work rejects entry");
    h.open(); h.command("LIST "+encoded("/apps")+" 0"); require(h.ok(),"list entry");
    h.command("LIST "+encoded("/apps")+" 1"); require(h.reply.ends_with(" END"),"bounded listing end");
    h.command("CLOSE"); require(h.ok() && !h.session.active(),"close");
    // An oversized frame is discarded as a whole; subsequent framed commands recover.
    for(char c:std::string(1500,'x')+"\n") h.session.feed(c,500,true);
    h.open(); h.put("new"); h.command("DATA 1 6e"); require(!h.ok(),"wrong offset rejected");
    h.command("CANCEL"); require(h.ok() && h.store.staged.empty(),"explicit cancel");
    h.store.fail_commit=true; h.put("new"); h.command("DATA 0 "+encoded("new")); h.command("COMMIT");
    require(!h.ok() && h.store.files["/shared/test.bin"].empty(),"commit failure keeps prior empty file");
    h.command("TEST PDF"); require(!h.ok() && !h.session.test_pending(),"ordinary firmware locks tests");
    h.command("TEST CONTROLLER_RTC"); require(!h.ok() && !h.session.test_pending(),"ordinary firmware locks controller admission");
    for(const auto command : {"CONTROLLER_POWER", "CONTROLLER_SLEEP", "SHUTDOWN"}) {
        h.command(std::string("TEST ")+command);
        require(!h.ok() && !h.session.test_pending(),"ordinary firmware locks power commands");
        Session admitted(h.store,[](void* p,const char* line){static_cast<std::string*>(p)->assign(line);},
            &h.reply,test_bit(Test::controller_power)|test_bit(Test::controller_sleep)|test_bit(Test::shutdown));
        for(char c:std::string("PFT1 13572469 0 OPEN\nPFT1 13572469 1 TEST ")+command+"\n") admitted.feed(c,100,true);
        require(h.reply.ends_with("QUEUED") && !admitted.active() && admitted.test_pending(),"power command drains USB ownership");
    }
    Session rtc_admission(h.store,[](void* p,const char* line){static_cast<std::string*>(p)->assign(line);},
                         &h.reply,test_bit(Test::controller_rtc));
    for(char c:std::string("PFT1 13572469 0 OPEN\nPFT1 13572469 1 TEST CONTROLLER_RTC\n"))
        rtc_admission.feed(c,100,true);
    require(h.reply.ends_with("QUEUED") && !rtc_admission.active() &&
            rtc_admission.take_test().test==Test::controller_rtc,"explicit RTC admission releases file session");
    for (const auto input : {"946684799", "4102444800", "4294967296", "-1", "abc"}) {
        Session candidate(h.store,[](void* p,const char* line){static_cast<std::string*>(p)->assign(line);},
            &h.reply,test_bit(Test::controller_rtc));
        for(char c:std::string("PFT1 13572469 0 OPEN\nPFT1 13572469 1 TEST CONTROLLER_RTC ")+input+"\n") candidate.feed(c,100,true);
        require(h.reply.ends_with("ARGUMENT") && !candidate.test_pending(),"invalid RTC seed admitted");
    }
    Session seeded(h.store,[](void* p,const char* line){static_cast<std::string*>(p)->assign(line);},
        &h.reply,test_bit(Test::controller_rtc));
    for(char c:std::string("PFT1 13572469 0 OPEN\nPFT1 13572469 1 TEST CONTROLLER_RTC 1795435200\n")) seeded.feed(c,100,true);
    require(h.reply.ends_with("QUEUED") && !seeded.active() && seeded.take_test().utc_seconds==1795435200U,"RTC seed not preserved/drained");
    Session test_session(h.store,[](void* p,const char* line){static_cast<std::string*>(p)->assign(line);},
                         &h.reply,test_bit(Test::pdf));
    const auto feed = [&](std::string_view line) { for(char c:line) test_session.feed(c,100,true); };
    feed("PFT1 87654321 0 OPEN\n");
    feed("PFT1 87654321 1 TEST LOADER\n");
    require(h.reply.ends_with("TEST_LOCKED") && !test_session.test_pending(),"disabled named test denied");
    const auto before_test_close=h.store.aborts;
    feed("PFT1 87654321 2 TEST PDF\n");
    require(h.reply.ends_with("QUEUED") && !test_session.active(),"test closes transfer before execution");
    require(h.store.aborts==before_test_close+1,"named test releases all store cursors before execution");
    feed("PFT1 87654321 3 TEST PDF\n");
    const auto request=test_session.take_test();
    require(request.test==Test::pdf && request.token==0x87654321U && request.sequence==2,
            "one correlated test only; no replay queue");
    require(!test_session.test_pending() && test_session.take_test().test==Test::none,"test consumed once");
    Session clock_session(h.store,[](void* p,const char* line){static_cast<std::string*>(p)->assign(line);},
                          &h.reply,test_bit(Test::clock));
    for(char c:std::string("PFT1 13572468 0 OPEN\nPFT1 13572468 1 TEST CLOCK\n"))
        clock_session.feed(c,100,true);
    require(h.reply.ends_with("QUEUED") && !clock_session.active() &&
            clock_session.take_test().test==Test::clock,"restricted clock test decoded and transfer closed");
    Session wifi_session(h.store,[](void* p,const char* line){static_cast<std::string*>(p)->assign(line);},
                         &h.reply,test_bit(Test::wifi_recover));
    for(char c:std::string("PFT1 24681357 0 OPEN\nPFT1 24681357 1 TEST WIFI_RECOVER\n"))
        wifi_session.feed(c,100,true);
    require(h.reply.ends_with("QUEUED") && !wifi_session.active() &&
            wifi_session.take_test().test==Test::wifi_recover,"restricted Wi-Fi test decoded and transfer closed");
    Session transport_session(h.store,[](void* p,const char* line){static_cast<std::string*>(p)->assign(line);},
                         &h.reply,test_bit(Test::transport));
    for(char c:std::string("PFT1 24681358 0 OPEN\nPFT1 24681358 1 TEST TRANSPORT\n"))
        transport_session.feed(c,100,true);
    require(h.reply.ends_with("QUEUED") && !transport_session.active() &&
            transport_session.take_test().test==Test::transport,"controlled transport test decoded and transfer closed");
    Session shared_session(h.store,[](void* p,const char* line){static_cast<std::string*>(p)->assign(line);},
                         &h.reply,test_bit(Test::shared));
    for(char c:std::string("PFT1 24681359 0 OPEN\nPFT1 24681359 1 TEST SHARED\n"))
        shared_session.feed(c,100,true);
    require(h.reply.ends_with("QUEUED") && !shared_session.active() &&
            shared_session.take_test().test==Test::shared,"shared backend test decoded and transfer closed");
    Session radio_session(h.store,[](void* p,const char* line){static_cast<std::string*>(p)->assign(line);},
                         &h.reply,test_bit(Test::smb));
    for(char c:std::string("PFT1 24681361 0 OPEN\nPFT1 24681361 1 TEST SMB\n"))
        radio_session.feed(c,100,true);
    require(h.reply.ends_with("QUEUED") && !radio_session.active() &&
            radio_session.take_test().test==Test::smb,"SMB test needs explicit permission and releases USB ownership");
    Session locked_smb(h.store,[](void* p,const char* line){static_cast<std::string*>(p)->assign(line);},
                       &h.reply,0);
    for(char c:std::string("PFT1 24681362 0 OPEN\nPFT1 24681362 1 TEST SMB\n"))
        locked_smb.feed(c,100,true);
    require(h.reply.ends_with("TEST_LOCKED") && !locked_smb.test_pending(),
            "ordinary firmware refuses SMB diagnostics");
    Session fast_session(h.store,[](void* p,const char* line){static_cast<std::string*>(p)->assign(line);},
                         &h.reply,test_bit(Test::transport_fast));
    for(char c:std::string("PFT1 24681360 0 OPEN\nPFT1 24681360 1 TEST TRANSPORT_FAST\n"))
        fast_session.feed(c,100,true);
    require(h.reply.ends_with("QUEUED") && !fast_session.active() &&
            fast_session.take_test().test==Test::transport_fast,"temporary radio experiment decoded and transfer closed");
    Session capture_session(h.store,[](void* p,const char* line){static_cast<std::string*>(p)->assign(line);},
                            &h.reply,test_bit(Test::print_capture));
    for(char c : std::string("PFT1 12345678 0 OPEN\nPFT1 12345678 1 TEST PRINT_CAPTURE\n"))
        capture_session.feed(c,100,true);
    require(h.reply.ends_with("QUEUED") && !capture_session.active() &&
            capture_session.take_test().test==Test::print_capture,"paper-free print capture decoded and transfer closed");
    h.store.fail_commit=false; h.put("x"); h.command("TEST PDF");
    require(h.reply.ends_with("UPLOAD_ACTIVE"),"test cannot interrupt an upload");
    h.command("CANCEL");
    h.command("REMOVE "+encoded("/shared/test.bin")+" "+std::string(64,'0'));
    require(!h.ok() && h.store.files.contains("/shared/test.bin"),"wrong deletion hash preserves file");
    h.command("REMOVE "+encoded("/shared/test.bin")+" e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
    require(h.ok() && !h.store.files.contains("/shared/test.bin"),"matching exact deletion hash");
    h.command("CLOSE"); h.open();
    h.session.finish_poll(50'000); // A valid request completed after long synchronous SD work.
    h.session.tick(69'999,true);
    require(h.session.active(),"long command's completion starts idle timer");
    for(char c:std::string("garbage\n")) h.session.feed(c,69'999,true);
    h.session.finish_poll(69'999);
    h.session.tick(70'000,true);
    require(!h.session.active(),"malformed input cannot refresh completed-command timeout");
    for (const auto* command : {"FILES", "RESOURCES", "LOADER", "PDF", "PRINT",
                                "SMB", "PSRAM", "PSRAM_SHARED", "CLOCK", "/apps/arbitrary.capp"}) {
        Session storage(h.store,[](void* p,const char* line){static_cast<std::string*>(p)->assign(line);},
                        &h.reply,storage_test_mask);
        const std::string storage_request=std::string("PFT1 12345679 0 OPEN\nPFT1 12345679 1 TEST ")+command+"\n";
        for (char c:storage_request) storage.feed(c,100,true);
        const bool admitted=std::string_view(command)=="FILES" ||
            std::string_view(command)=="RESOURCES" || std::string_view(command)=="LOADER";
        require(storage.test_pending()==admitted &&
                    h.reply.ends_with(admitted ? "QUEUED" : "TEST_LOCKED"),
                "storage test mask admits only its three named fixtures");
    }
    for (const auto* command : {"FILES", "RESOURCES", "LOADER", "CLOCK", "WIFI_RECOVER",
                                "SHARED", "SMB", "PDF", "PRINT", "PRINT_CANCEL",
                                "PRINT_CAPTURE", "TRANSPORT", "TRANSPORT_FAST",
                                "PSRAM_ISOLATED", "PSRAM_SHARED", "PSRAM_OFF", "PSRAM", "/apps/arbitrary.capp"}) {
        Session exchange(h.store,[](void* p,const char* line){static_cast<std::string*>(p)->assign(line);},
                         &h.reply,file_exchange_test_mask);
        const std::string exchange_request=std::string("PFT1 12345679 0 OPEN\nPFT1 12345679 1 TEST ")+command+"\n";
        for (char c:exchange_request) exchange.feed(c,100,true);
        const std::string_view name(command);
        const bool admitted=name=="FILES" || name=="RESOURCES" || name=="LOADER" ||
            name=="CLOCK" || name=="WIFI_RECOVER" || name=="SHARED" || name=="SMB";
        require(exchange.test_pending()==admitted &&
                    h.reply.ends_with(admitted ? "QUEUED" : "TEST_LOCKED"),
                "file exchange admits only its fixtures; printing and accessories stay locked");
    }
    std::cout<<"USB transfer protocol checks passed\n";
    for (const auto& command : {"PSRAM_ISOLATED", "PSRAM_SHARED", "PSRAM_OFF", "PSRAM"}) {
        Session locked(h.store,[](void* p,const char* line){static_cast<std::string*>(p)->assign(line);},&h.reply,0);
        const std::string memory_request=std::string("PFT1 12345679 0 OPEN\nPFT1 12345679 1 TEST ")+command+"\n";
        for(char c:memory_request) locked.feed(c,100,true);
        require(h.reply.ends_with("TEST_LOCKED") && !locked.test_pending(),"ordinary image cannot activate/test memory");
        const auto test=std::string_view(command)=="PSRAM_ISOLATED" ? Test::psram_isolated :
            std::string_view(command)=="PSRAM_SHARED" ? Test::psram_shared :
            std::string_view(command)=="PSRAM_OFF" ? Test::psram_off : Test::psram;
        Session allowed(h.store,[](void* p,const char* line){static_cast<std::string*>(p)->assign(line);},&h.reply,test_bit(test));
        for(char c:memory_request) allowed.feed(c,100,true);
        require(h.reply.ends_with("QUEUED") && !allowed.active() && allowed.take_test().test==test,"only exact allowed memory command queued, USB ownership released");
        for(char c:memory_request.substr(memory_request.find('\n')+1)) allowed.feed(c,100,true);
        require(!allowed.test_pending(),"closed-session replay cannot readmit memory profile");
    }
}
