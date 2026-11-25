#include "app/controller_update.hpp"
#include "hal/storage.hpp"
#include <picoos/stm32/updater.hpp>
#include <picoos/stm32/update_entry.hpp>
#include <picoos/stm32/protocol.h>
#include <hardware/i2c.h>
#include <algorithm>
#include <array>
#include <cstring>
#include <cstdlib>
#include <iostream>
#include <map>
#include <string>
#include <vector>
using namespace picoos::stm32::update;
namespace {
void require(bool ok, const char* text) { if (!ok) { std::cerr << text << '\n'; std::exit(1); } }
struct Halt {};
struct Fixture {
    std::array<std::uint8_t,65536> memory{};
    std::map<std::string,std::vector<std::uint8_t>> files;
    std::vector<std::uint8_t> payload, reply;
    std::uint64_t time{}; unsigned open_files{}, begins{}, enters{}, boots{}, mutations{}, mounts{}, unmounts{};
    bool resident{}, factory{}, mounted{}, fail_close{}, fail_sync{}, fail_data_read{}, fail_archive{}, lose_entry_reply{}, lose_boot_reply{}, boot_missing{}, slow_crc{}, lost_reply{}, halted{}, wrong_identity{}, late_app{}, absent{};
    std::uint64_t reply_ready{};
    std::string shown;
    static bool read(void* p,std::uint32_t at,std::uint8_t* out,std::size_t n) { auto& f=*static_cast<Fixture*>(p); std::copy_n(f.memory.data()+at-flash_base,n,out); return true; }
    static bool erase(void* p,std::uint32_t at) { auto& f=*static_cast<Fixture*>(p); require(at>=app_base && at<=manifest_base,"erase crossed resident"); ++f.mutations; std::fill_n(f.memory.data()+at-flash_base,1024,std::uint8_t{0xFF}); return true; }
    static bool program(void* p,std::uint32_t at,std::uint16_t v) { auto& f=*static_cast<Fixture*>(p); require(at>=app_base && at<manifest_base+32,"program crossed layout"); ++f.mutations; f.memory[at-flash_base]&=static_cast<std::uint8_t>(v); f.memory[at-flash_base+1]&=static_cast<std::uint8_t>(v>>8); return true; }
    Flash flash() { return {this,read,erase,program}; }
    Receiver receiver{flash()};
    ApplicationMaintenance app{0x53540104};
    Fixture() {
        memory.fill(0xFF); payload.assign(512,0x56); write32(payload.data(),0x20005000); write32(payload.data()+4,app_base+257);
        std::vector<std::uint8_t> package(40+payload.size());
        const Image image{512,crc32(payload.data(),payload.size())^0xFFFFFFFFU,0x53540104};
        require(encode_package_header(image,package.data(),40),"header"); std::copy(payload.begin(),payload.end(),package.begin()+40);
        files["0:/shared/controller-update.pcu"]=package;
    }
    void installed(bool current) {
        auto image=payload; if(!current)image[100]^=1;
        std::copy(image.begin(),image.end(),memory.begin()+8192);
        require(encode_committed_manifest({512,crc32(image.data(),image.size())^0xFFFFFFFFU,0x53540104},memory.data()+64512,32),"manifest");
    }
};
Fixture* f;
}
unsigned i2c_init(i2c_inst_t*,unsigned rate){return rate;}
unsigned i2c_set_baudrate(i2c_inst_t*,unsigned rate){return rate;}
std::uint64_t time_us_64(){return f->time;}
void sleep_ms(unsigned ms){f->time+=ms*1000ULL;f->receiver.poll();if(f->halted)throw Halt{}; require(f->time<200000000,"boot update never finished");}
int i2c_write_timeout_us(i2c_inst_t*,std::uint8_t,const std::uint8_t* request,std::size_t n,bool repeat,unsigned timeout){
    const bool crc_command = n==packet_bytes && (request[3]==static_cast<unsigned>(Command::installed) || request[3]==static_cast<unsigned>(Command::boot));
    require(!repeat && (timeout==500000 || (crc_command && timeout==3000000)),"unbounded/repeated-start transport"); f->reply.assign(32,0);
    f->reply_ready=f->time+(f->slow_crc && crc_command?750000U:0U);
    if(n==1 && request[0]==0x0F){
        if (f->absent || (f->late_app && f->time < 2'500'000U)) return -1;
        if(f->receiver.boot_requested() && !f->boot_missing)f->resident=false;
        if(!f->factory){f->reply[0]='P';f->reply[1]=f->resident?'U':'S';f->reply[2]=f->resident?1:PICOOS_STM32_PROTOCOL_MAJOR;f->reply[3]=f->resident?1:PICOOS_STM32_PROTOCOL_MINOR;
            write32(f->reply.data()+4,f->resident?0x50550101:(f->wrong_identity && f->boots?0x53540105:0x53540104));write32(f->reply.data()+8,f->resident?layout_id:updater_capability);}
        return 1;
    }
    require(!f->factory && n==packet_bytes,"framed request to factory");
    if(!f->resident){
        require(!f->mounted && f->open_files==0,"reset requested while SD owned"); ++f->enters;
        require(f->app.receive(request,n,f->reply.data(),static_cast<std::uint32_t>(f->time/1000)),"entry invalid");
        f->resident=true; f->receiver.hold(); f->lost_reply=f->lose_entry_reply; return static_cast<int>(n);
    }
    if(request[3]==static_cast<unsigned>(Command::begin))++f->begins;
    if(request[3]==static_cast<unsigned>(Command::commit))require(f->open_files==0,"commit before package close");
    if(request[3]==static_cast<unsigned>(Command::boot)){require(!f->mounted && f->open_files==0,"boot while SD owned");++f->boots;}
    require(exchange(f->receiver,request,n,f->reply.data()),"invalid update frame");
    if(request[3]==static_cast<unsigned>(Command::boot))f->lost_reply=f->lose_boot_reply;
    return static_cast<int>(n);
}
int i2c_read_timeout_us(i2c_inst_t*,std::uint8_t,std::uint8_t* bytes,std::size_t n,bool repeat,unsigned timeout){
    require(!repeat && n<=f->reply.size(),"bad read"); if(f->lost_reply){f->lost_reply=false;return -1;}
    if(f->reply_ready>f->time){const auto delay=f->reply_ready-f->time;f->time+=std::min<std::uint64_t>(delay,timeout);if(delay>timeout)return -1;}
    std::copy_n(f->reply.begin(),n,bytes);return static_cast<int>(n);
}
namespace calc::hal {
StorageStatus Storage::initialize(){require(f->open_files==0,"mount with open file");f->mounted=true;++f->mounts;return StorageStatus::ready;}
bool Storage::synchronize_and_unmount(bool drained){require(drained && f->open_files==0,"unsafe unmount");if(f->fail_sync)return false;f->mounted=false;++f->unmounts;return true;}
void Display::clear(Color){}
void Display::fill_rectangle(int,int,int,int,Color){}
void Display::draw_text(int,int,const char* text,Color,Color,int){f->shown=text;
    if(f->shown.find("CLOSE FAILED")!=std::string::npos || f->shown.find("SYNC FAILED")!=std::string::npos || f->shown.find("UNCERTAIN")!=std::string::npos || f->shown.find("IDENTITY FAILED")!=std::string::npos)f->halted=true;}
}
FRESULT f_open(FIL* file,const char* path,unsigned mode){require(f->mounted && mode==FA_READ,"unexpected filesystem write");if(!f->files.contains(path))return FR_NO_FILE;file->path=path;file->offset=0;++f->open_files;return FR_OK;}
FRESULT f_close(FIL*){if(f->fail_close)return FR_DISK_ERR;require(f->open_files!=0,"double close");--f->open_files;return FR_OK;}
FSIZE_t f_size(FIL* file){return static_cast<FSIZE_t>(f->files.at(file->path).size());}
FRESULT f_lseek(FIL* file,FSIZE_t offset){file->offset=offset;return FR_OK;}
FRESULT f_read(FIL* file,void* out,UINT n,UINT* got){
    require(f->mounted && f->open_files!=0,"read without owner");
    if(f->fail_data_read && f->begins){*got=0;return FR_DISK_ERR;}
    const auto& bytes=f->files.at(file->path);*got=static_cast<UINT>(std::min<std::size_t>(n,bytes.size()-file->offset));
    std::memcpy(out,bytes.data()+file->offset,*got);file->offset+=*got;return FR_OK;
}
FRESULT f_rename(const char* from,const char* to){require(f->mounted && f->open_files==0,"rename with live cursor");if(f->fail_archive)return FR_DISK_ERR;if(f->files.contains(to))return FR_EXIST;f->files[to]=f->files.at(from);f->files.erase(from);return FR_OK;}
int main(int argc,char** argv){
    require(argc==2,"case required");Fixture fixture;f=&fixture;const std::string test=argv[1];calc::hal::Display display;
    if(test=="factory")f->factory=true;
    else if(test=="late-app")f->late_app=true;
    else if(test=="absent")f->absent=true;
    else if(test=="normal"){f->resident=true;f->installed(true);f->files.clear();}
    else if(test=="resume")f->resident=true;
    else if(test=="current"){f->resident=true;f->installed(true);}
    else if(test=="slow-crc"){f->resident=true;f->installed(true);f->slow_crc=true;}
    else if(test=="bad"){f->resident=true;f->files.begin()->second.back()^=1;}
    else if(test=="source") {f->resident=true;f->fail_data_read=true;}
    else if(test=="close")f->fail_close=true;
    else if(test=="sync")f->fail_sync=true;
    else if(test=="archive"){f->resident=true;f->fail_archive=true;}
    else if(test=="lost-entry")f->lose_entry_reply=true;
    else if(test=="lost-boot")f->lose_boot_reply=true;
    else if(test=="lost-boot-identity"){f->lose_boot_reply=true;f->wrong_identity=true;}
    else if(test=="lost-boot-missing"){f->lose_boot_reply=true;f->boot_missing=true;}
    else if(test=="identity")f->wrong_identity=true;
    else require(test=="update","unknown case");
    calc::app::controller_update_early_hold();
    calc::hal::Storage storage;
    try{calc::app::controller_update_boot(display,storage);}catch(const Halt&){}
    if(test=="factory")require(!f->mounts && !f->enters && !f->mutations,"factory touched");
    else if(test=="absent")require(f->time>=4'000'000U && f->time<4'100'000U && !f->mounts && !f->enters && !f->mutations,"absent peer retry not bounded/untouched");
    else if(test=="normal")require(f->boots==1 && !f->begins && !f->mounted,"normal boot");
    else if(test=="close" || test=="sync")require(f->halted && !f->enters && !f->mutations,"uncertain teardown reset");
    else if(test=="bad")require(!f->enters && !f->mutations && !f->open_files && !f->mounted,"bad package mutated");
    else if(test=="source")require(f->begins && !f->boots && !bootable(f->flash()) && f->files.contains("0:/shared/controller-update.pcu") && !f->mounted,"source fault published");
    else if(test=="archive")require(bootable(f->flash()) && !f->boots && f->files.contains("0:/shared/controller-update.pcu") && !f->mounted,"archive failure lost intent");
    else if(test=="identity" || test=="lost-boot-identity" || test=="lost-boot-missing")require(f->halted && f->boots==1 && !f->mounted && !f->open_files,"unconfirmed controller admitted");
    else {require(bootable(f->flash()) && f->boots==1 && !f->mounted && !f->open_files && !f->files.contains("0:/shared/controller-update.pcu"),"update did not commit/archive/unmount/boot");
        require(std::equal(f->payload.begin(),f->payload.end(),f->memory.begin()+8192),"wrong installed bytes");
        require(!f->resident && !f->halted,"application identity was not confirmed after boot");
        if(test=="current" || test=="slow-crc")require(f->mutations==0 && f->begins==0,"current version rewritten");
        if(test=="update" || test=="lost-entry" || test=="late-app")require(f->enters==1 && f->mounts==2,"entry did not resume after reset");}
    std::cout<<"Boot maintenance "<<test<<" passed\n";
}
