#include "app/usb_file_store.hpp"
#include "app/store_install.hpp"
#include <calc/store_filename.hpp>
#include "capp_reader.hpp"
#include <filesystem>
#include <fstream>
#include "app/package_file.hpp"
#include "app/package_resources.hpp"
#include <calc/api.h>
#include "fixture_writer.hpp"
#include <ff.h>
#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <map>
#include <set>
#include <string>
#include <vector>
namespace {
using Bytes=std::vector<std::uint8_t>;
std::map<std::string,Bytes> disk;
std::set<std::string> dirs;
int mutations{}, cut_at{}, opens{}, seeks{}, closes{};
bool corrupt_copy{},fail_sync{},short_write{};
std::string fail_close_path;
bool fail_directory_close{};
FIL* failed_cursor{};
struct PowerLoss {};
void changed() { if(++mutations==cut_at) { cut_at=0; throw PowerLoss{}; } }
void require(bool ok,const char* why) { if(!ok) { std::cerr<<why<<'\n'; std::exit(1); } }
constexpr char target[]="0:/shared/test.bin";
constexpr char stage[]="0:/picoos/usb-stage.bin";
Bytes original{1,2,3};
Bytes replacement(1500,0x5a);
void reset() { disk.clear(); dirs={"0:/shared","0:/apps","0:/picoos"}; mutations=0; cut_at=0; corrupt_copy=false; fail_sync=false; short_write=false; }
void staged(calc::app::UsbFileStore& store) {
    require(store.begin_upload(),"begin stage");
    for(std::size_t at=0;at<replacement.size();at+=512)
        require(store.write(static_cast<std::uint32_t>(at),std::span(replacement).subspan(at,std::min<std::size_t>(512,replacement.size()-at))),"write stage");
}
}
FRESULT f_open(FIL* file,const char* path,unsigned mode) {
    ++opens;
    if(dirs.contains(path)) return FR_DISK_ERR;
    if((mode&FA_CREATE_NEW) && disk.contains(path)) return FR_EXIST;
    if(mode&(FA_CREATE_NEW|FA_CREATE_ALWAYS)) { disk[path]={}; changed(); }
    if(!disk.contains(path)) return FR_NO_FILE;
    file->path=path; file->offset=0; return FR_OK;
}
FRESULT f_close(FIL* file) {
    ++closes;
    if(!fail_close_path.empty() && file->path==fail_close_path) { failed_cursor=file; return FR_DISK_ERR; }
    return FR_OK;
}
FSIZE_t f_size(FIL* f) { return static_cast<FSIZE_t>(disk[f->path].size()); }
FSIZE_t f_tell(FIL* f) { return f->offset; }
FRESULT f_lseek(FIL* f,FSIZE_t at) { ++seeks; f->offset=at; return FR_OK; }
FRESULT f_read(FIL* f,void* out,UINT size,UINT* count) {
    auto& b=disk[f->path];
    if(f->offset>b.size()) return FR_DISK_ERR;
    *count=static_cast<UINT>(std::min<std::size_t>(size,b.size()-f->offset));
    std::copy_n(b.data()+f->offset,*count,static_cast<std::uint8_t*>(out)); f->offset+=*count; return FR_OK;
}
FRESULT f_write(FIL* f,const void* data,UINT size,UINT* written) {
    if(short_write && size) --size; // FAT can report FR_OK plus a short write on a full card.
    auto& b=disk[f->path]; b.resize(f->offset+size);
    if(size) std::memcpy(b.data()+f->offset,data,size);
    if(corrupt_copy && f->path==std::string(target)+".picoos-new" && size) b[f->offset]^=1;
    f->offset+=size; *written=size; changed(); return FR_OK;
}
FRESULT f_sync(FIL*) { if(fail_sync) return FR_DISK_ERR; changed(); return FR_OK; }
FRESULT f_stat(const char* path,FILINFO* info) {
    *info={};
    if(dirs.contains(path)) { info->fattrib=AM_DIR; return FR_OK; }
    if(!disk.contains(path)) return FR_NO_FILE;
    info->fsize=static_cast<FSIZE_t>(disk[path].size()); return FR_OK;
}
FRESULT f_mkdir(const char* path) { if(dirs.contains(path)) return FR_EXIST; dirs.insert(path); changed(); return FR_OK; }
FRESULT f_unlink(const char* path) { if(!disk.erase(path)) return FR_NO_FILE; changed(); return FR_OK; }
FRESULT f_rename(const char* from,const char* to) {
    if(!disk.contains(from) || disk.contains(to) || dirs.contains(to)) return FR_DISK_ERR;
    disk[to]=disk[from]; disk.erase(from); changed(); return FR_OK;
}
FRESULT f_opendir(DIR* d,const char* path) { d->path=path; d->offset=0; return dirs.contains(path)?FR_OK:FR_NO_PATH; }
FRESULT f_readdir(DIR* dir,FILINFO* info) {
    *info={};std::vector<std::pair<std::string,bool>> entries;
    auto add=[&](const std::string& path,bool folder){
        if(std::filesystem::path(path).parent_path().generic_string()==dir->path)
            entries.emplace_back(std::filesystem::path(path).filename().string(),folder);
    };
    for(const auto& [path,unused]:disk)add(path,false);
    for(const auto& path:dirs)add(path,true);
    if(dir->offset<entries.size()){
        const auto& [name,folder]=entries[dir->offset++];
        std::snprintf(info->fname,sizeof(info->fname),"%s",name.c_str());
        info->fattrib=folder?AM_DIR:0;
    }
    return FR_OK;
}
FRESULT f_closedir(DIR*) { return fail_directory_close ? FR_DISK_ERR : FR_OK; }
int main(int argc,char** argv) {
    const std::array<std::uint8_t,16> sample_id{0xde,0xad,0xbe,0xef};
    auto filename=[&](std::string_view title,unsigned suffix=0){
        return std::string(calc::store::package_filename(title,sample_id,suffix).data());
    };
    require(filename("D&D Companion")=="D&D Companion.capp","readable app title");
    require(filename("../Tools: One?")=="Tools One.capp","unsafe characters and path traversal");
    require(filename("Nul.txt")=="_Nul.txt.capp" && filename("cOm1")=="_cOm1.capp","Windows device names");
    require(filename("...")=="App.capp" && filename("Demo.PiCoOs-new")=="Demo PiCoOs-new.capp","safe fallback and transaction names");
    require(filename("Demo",4)=="Demo-deadbeef.capp","readable disambiguation");
    const auto hash=calc::capp::sha256(replacement);
    reset(); disk[target]=original;
    calc::app::UsbFileStore store; staged(store);
    mutations=0;
    require(store.commit("/shared/test.bin",static_cast<std::uint32_t>(replacement.size()),hash),"commit succeeds");
    require(disk[target]==replacement && !disk.contains(stage),"published bytes and cleanup");
    require(!store.catalog_refresh_needed(),"shared file publication does not invalidate app catalog");
    const int all_mutations=mutations;
    for(int cutoff=1;cutoff<=all_mutations;++cutoff) {
        reset(); disk[target]=original; calc::app::UsbFileStore attempt; staged(attempt);
        mutations=0; cut_at=cutoff;
        try { static_cast<void>(attempt.commit("/shared/test.bin",static_cast<std::uint32_t>(replacement.size()),hash)); }
        catch(const PowerLoss&) {}
        cut_at=0;
        calc::app::UsbFileStore rebooted;
        require(rebooted.recover(),"recover after every commit mutation");
        require(disk[target]==original || disk[target]==replacement,"interruption keeps complete old or new");
        require(!disk.contains(stage) && !disk.contains("0:/picoos/usb-transfer.txn"),"recovery clears stage/journal");
        require(rebooted.recover(),"recovery idempotent");
    }
    reset(); disk[target]=original; staged(store); corrupt_copy=true;
    require(!store.commit("/shared/test.bin",static_cast<std::uint32_t>(replacement.size()),hash),"readback catches corrupt destination");
    require(disk[target]==original,"corrupt copy never published");
    reset(); disk[target]=original; staged(store); disk[stage][0]^=1;
    require(!store.commit("/shared/test.bin",static_cast<std::uint32_t>(replacement.size()),hash),"readback catches corrupt stage");
    require(disk[target]==original,"bad stage preserves old");
    reset(); disk["0:/apps/test.capp"]=original; staged(store);
    require(!store.commit("/apps/test.capp",static_cast<std::uint32_t>(replacement.size()),hash),"real package validator rejects garbage");
    require(disk["0:/apps/test.capp"]==original,"invalid package preserves old app");
    require(!store.catalog_refresh_needed(),"rejected package does not invalidate unchanged catalog");
    reset(); staged(store); store.abort(); require(!disk.contains(stage),"abort removes stage");
    reset(); disk["0:/picoos/usb-transfer.txn"]={1,2,3}; disk[target]=original;
    require(!store.recover() && disk[target]==original,"corrupt journal fails closed");
    reset(); staged(store); fail_sync=true;
    require(!store.write(static_cast<std::uint32_t>(replacement.size()),std::span(original)),"sync failure propagated");
    reset(); disk[target]=original; staged(store); short_write=true;
    require(!store.commit("/shared/test.bin",static_cast<std::uint32_t>(replacement.size()),hash),"full card short write rejected");
    require(disk[target]==original,"full card preserves original");
    short_write=false;
    require(store.recover(),"full card recovery after space available");
    reset(); disk[target]=original; require(store.begin_upload(),"full card staging begin"); short_write=true;
    require(!store.write(0,std::span(original)),"short staging write rejected");
    store.abort(); require(disk[target]==original && !disk.contains(stage),"short stage cleaned without replacement");
    reset(); disk[target]=Bytes(4096,0x5a);
    opens=seeks=closes=0;
    std::array<std::uint8_t,512> chunk{}; std::size_t count{};
    for(std::uint32_t at=0;at<4096;at+=512)
        require(store.read("/shared/test.bin",at,chunk,count) && count==512,"sequential reads");
    require(opens==1 && seeks==0 && closes==1,"one cursor, no repeated FAT walks, EOF closes");
    require(store.read("/shared/test.bin",512,chunk,count),"nonzero initial offset");
    require(store.read("/shared/test.bin",0,chunk,count),"backward read supported");
    require(seeks==2,"explicit nonsequential offsets seek");
    const auto before_close=closes;
    store.abort(); require(closes>before_close,"abort closes partial download cursor");
    require(store.begin_upload(),"cursor upload begin");
    opens=seeks=0;
    require(store.write(0,chunk) && store.write(512,chunk),"cursor sequential writes");
    require(opens==1 && seeks==0,"upload retains one cursor with per-chunk sync");
    store.abort();
    require(!store.catalog_refresh_needed(),"reads, staging and clean recovery leave catalog unchanged");
    require(store.mkdir("/apps/new-folder") && store.catalog_refresh_needed(),
            "app folder creation requires catalog refresh");
    store.acknowledge_catalog_refresh();
    require(!store.catalog_refresh_needed(),"catalog refresh acknowledges prior changes");
    require(store.mkdir("/shared/new-folder") && !store.catalog_refresh_needed(),
            "shared folder creation does not refresh launcher");
    disk["0:/apps/disposable.capp"] = original;
    require(store.remove_file("/apps/disposable.capp") && store.catalog_refresh_needed(),
            "app removal invalidates catalog");
    store.acknowledge_catalog_refresh();
    // Reconstruct a valid interrupted-upload journal for an app. Recovery can
    // publish files even though the current USB request is read-only.
    const std::string pending_app = "/apps/recovered.capp";
    Bytes journal(calc::usb_transfer::path_capacity + 32U, 0U);
    std::copy(pending_app.begin(), pending_app.end(), journal.begin());
    const auto journal_hash = calc::capp::sha256(std::span(journal).first(calc::usb_transfer::path_capacity));
    std::copy(journal_hash.begin(), journal_hash.end(), journal.begin() + calc::usb_transfer::path_capacity);
    disk["0:/picoos/usb-transfer.txn"] = journal;
    disk["0:/apps/recovered.capp"] = original;
    require(store.recover() && store.catalog_refresh_needed(),
            "app-target recovery conservatively invalidates catalog before cleanup");
    store.acknowledge_catalog_refresh();
    std::string error;
    const auto app = calc::capp::create_resource_fixture(error);
    require(!app.empty() && store.begin_upload(), "valid app upload setup");
    for (std::size_t at=0; at<app.size(); at+=512U)
        require(store.write(static_cast<std::uint32_t>(at),
                    std::span(app).subspan(at,std::min<std::size_t>(512U,app.size()-at))),
                "valid package staged");
    require(store.commit("/apps/new.capp", static_cast<std::uint32_t>(app.size()),
                calc::capp::sha256(app)) && store.catalog_refresh_needed(),
            "validated app publication requests catalog refresh");
    {
        reset(); disk[target]=Bytes(2048,0x3c); calc::app::UsbFileStore failing;
        require(failing.read("/shared/test.bin",0,chunk,count),"open partial download");
        fail_close_path=target;
        require(!failing.abort(),"cursor close failure propagated");
        const auto held=failed_cursor; const auto old_opens=opens; const auto old_mutations=mutations;
        require(!failing.read("/shared/test.bin",512,chunk,count) && !failing.write(0,chunk) &&
            !failing.mkdir("/shared/no") && !failing.begin_upload(),"failed cursor cannot be reused or replaced");
        require(failed_cursor==held && opens==old_opens && mutations==old_mutations,"same FAT owner retained with no new I/O");
        fail_close_path.clear(); require(failing.abort(),"retry closes original retained cursor");
        require(failing.begin_upload(),"successful cleanup permits reuse");
        require(failing.abort(),"fresh stage cleanup");
    }
    {
        reset(); disk[target]=original; calc::app::UsbFileStore failing; staged(failing);
        fail_close_path=std::string(target)+".picoos-new";
        require(!failing.commit("/shared/test.bin",static_cast<std::uint32_t>(replacement.size()),hash),"temporary destination close failure rejected");
        require(disk[target]==original && disk.contains(fail_close_path),"unclosed temporary file not removed or published");
        const auto old_mutations=mutations; fail_close_path.clear();
        require(!failing.abort() && !failing.mkdir("/shared/no") && !failing.begin_upload(),"lost temporary owner requires restart, not false recovery");
        require(mutations==old_mutations,"latched fault performs no filesystem mutations");
    }
    {
        reset(); calc::app::UsbFileStore failing; calc::usb_transfer::Entry entry{}; bool end{};
        fail_directory_close=true;
        require(!failing.list("/shared",0,entry,end),"directory close failure reported");
        fail_directory_close=false;
        require(!failing.abort(),"directory close failure blocks unmount admission until restart");
    }
    {
        reset(); disk[stage]=app; calc::app::PackageFile package;
        require(package.open(stage,CALC_ABI_VERSION).status==calc::app::PackageOpenStatus::ready,"open actual package for checked close");
        fail_close_path=stage;
        require(!package.close() && package.is_open(),"package close retains original FAT owner");
        const auto old_opens=opens;
        require(package.open(target,CALC_ABI_VERSION).status==calc::app::PackageOpenStatus::open_failed && opens==old_opens,
            "failed package close cannot be overwritten by new open");
        fail_close_path.clear(); require(package.close() && !package.is_open(),"package close retry succeeds");
    }
    {
        reset(); disk[stage]=app;
        calc::app::PackageResources resources;
        auto& file = resources.file();
        require(file.open(stage,CALC_ABI_VERSION).status==calc::app::PackageOpenStatus::ready,"resource package setup");
        const auto launch_opens = opens;
        require(resources.begin()==CALC_OK && opens==launch_opens,"bind existing validated file without reopening");
        const auto* api=resources.api(); CalcResourceHandle handle{};
        constexpr char name[]="text/greeting.txt";
        require(api->open(api->context,name,sizeof(name)-1,&handle)==CALC_OK,"resource handle opened");
        fail_close_path=stage;
        require(!resources.end(),"resource FAT close failure reaches shutdown caller");
        std::uint64_t length{};
        require(api->size(api->context,handle,&length)!=CALC_OK,"old app resource handle revoked even when FAT close fails");
        const auto retained=failed_cursor; const auto old_opens=opens;
        require(file.open(stage,CALC_ABI_VERSION).status==calc::app::PackageOpenStatus::open_failed && opens==old_opens && failed_cursor==retained,
            "resource rebind cannot overwrite retained FAT owner");
        fail_close_path.clear(); require(resources.end(),"resource close retry succeeds");
        require(file.open(stage,CALC_ABI_VERSION).status==calc::app::PackageOpenStatus::ready && resources.begin()==CALC_OK,"resource rebind after successful cleanup");
        require(api->size(api->context,handle,&length)!=CALC_OK,"old resource handle stays invalid after rebind");
        require(resources.end(),"resource final cleanup");
    }
    if(argc==3){
        auto read=[](const char* path){std::ifstream f(path,std::ios::binary);return Bytes(std::istreambuf_iterator<char>(f),{});};
        auto old=read(argv[1]), newer=read(argv[2]);
        const auto before=calc::capp::parse_package(old),after=calc::capp::parse_package(newer);
        require(before.valid && after.valid,"input packages");
        reset();const char* source="0:/data/04723d1537514875a1a23a360641b425/store.tmp";
        calc::app::UsbFileStore publisher;
        CalcStoreItem item{};std::copy_n(after.header.application_id,16,item.id);
        auto install=[&](const Bytes& data,const std::string& version){
            disk[source]=data;return calc::app::app_store::install(publisher,item.id,version.c_str(),static_cast<uint32_t>(data.size()),calc::capp::sha256(data).data(),1);
        };
        auto inventory=[&]{require(calc::app::app_store::inventory(&item,1)==CALC_OK,"installed app scan");return std::string(item.installed);};
        require(inventory().empty(),"new listing");
        require(install(old,before.metadata.version)==CALC_OK && inventory()==before.metadata.version,"new diagnostic installation");
        char hex[33]{};calc::usb_transfer::hex(item.id,hex);
        const std::string initial="0:/apps/Diagnostics/"+before.metadata.display_name+".capp";
        dirs.insert("0:/apps/Mine");
        const char* moved="0:/apps/Mine/Changed name.capp";
        require(f_rename(initial.c_str(),moved)==FR_OK,"test relocation");
        auto damaged=newer;damaged.back()^=1;
        require(install(damaged,after.metadata.version)!=CALC_OK && disk[moved]==old,"corrupt package preserves installed app");
        require(install(newer,after.metadata.version)==CALC_OK && disk[moved]==newer && !disk.contains(initial),"update in place");
        require(inventory()==after.metadata.version && install(old,before.metadata.version)==CALC_ERROR_ALREADY_EXISTS,"no downgrade");
        disk[initial]=old;
        require(calc::app::app_store::inventory(&item,1)!=CALC_OK,"duplicate identity refused");
        reset();
        disk[initial]=original;
        auto stem=initial.substr(0,initial.size()-5);
        const auto short_name=stem+"-"+std::string(hex,8)+".capp";
        const auto long_name=stem+"-"+hex+".capp";
        require(install(old,before.metadata.version)==CALC_OK && disk[short_name]==old && disk[initial]==original,
                "occupied title kept and readable suffix used");
        disk[short_name]=original;
        require(install(old,before.metadata.version)==CALC_OK && disk[long_name]==old && disk[short_name]==original,
                "short ID collision preserved");
        disk[long_name]=original;
        require(install(old,before.metadata.version)==CALC_ERROR_ALREADY_EXISTS && disk[long_name]==original,
                "all names occupied without overwrite");
        std::cout<<"Resident install, moved update, integrity, downgrade and duplicate checks passed.\n";
    }
    std::cout<<"USB file store interruption points checked: "<<all_mutations<<'\n';
}
