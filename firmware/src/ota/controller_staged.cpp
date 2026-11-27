#include "ota/controller_release.hpp"
#include "ota/staged.hpp"
#include <ff.h>
#include <hardware/watchdog.h>
#include <cstdio>

namespace picoos::ota {
namespace {
constexpr char staged_controller[]="0:/data/f341a4518fc84176ae0af883f170cc1a/ready.ctl";
constexpr char temporary[]="0:/data/f341a4518fc84176ae0af883f170cc1a/arm.tmp";
constexpr char queued[]="0:/shared/controller-update.pcu";
bool read_exact(FIL& f,void* dst,UINT size){UINT n{};return f_read(&f,dst,size,&n)==FR_OK && n==size;}
Stage check_controller(FIL& file,controller::Descriptor& desc,uint32_t installed){
    uint8_t p[40]{};
    if(!read_exact(file,desc.data(),desc.size()) || !read_exact(file,p,sizeof(p)))return Stage::invalid;
    if(!controller::valid(desc) || !controller::matches_package(desc,p) ||
        f_size(&file)!=desc.size()+le32(desc.data()+12))return Stage::invalid;
    if(!installed || (installed>>8)!=0x535401)return Stage::unsupported;
    return installed<le32(desc.data()+8)?Stage::ready:Stage::current;
}
}
Stage inspect_controller(uint32_t installed,uint32_t& build){
    FIL f{};
    auto rc=f_open(&f,staged_controller,FA_READ);
    if(rc==FR_NO_FILE || rc==FR_NO_PATH)return Stage::missing;
    if(rc!=FR_OK)return Stage::io;
    controller::Descriptor d{};
    const auto state=check_controller(f,d,installed);
    build=le32(d.data()+8);
    return f_close(&f)==FR_OK?state:Stage::io;
}
bool arm_controller(uint32_t installed,uint32_t expected){
    FIL src{},dst{};FILINFO info{};
    const auto shared=f_mkdir("0:/shared");
    if(shared!=FR_OK && shared!=FR_EXIST)return false;
    if(f_stat(queued,&info)!=FR_NO_FILE || f_open(&src,staged_controller,FA_READ)!=FR_OK)return false;
    controller::Descriptor d{};
    bool ok=check_controller(src,d,installed)==Stage::ready && le32(d.data()+8)==expected &&
            f_lseek(&src,d.size())==FR_OK;
    uint8_t header[40]{};
    char archive[80]{};
    if(ok){
        ok=read_exact(src,header,sizeof(header)) && f_lseek(&src,d.size())==FR_OK;
        std::snprintf(archive,sizeof(archive),"0:/shared/controller-applied-%08lX-%08lX.pcu",
                      static_cast<unsigned long>(expected),static_cast<unsigned long>(le32(header+28)));
        ok=ok && f_stat(archive,&info)==FR_NO_FILE;
    }
    bool opened=ok && f_open(&dst,temporary,FA_CREATE_ALWAYS|FA_WRITE)==FR_OK;
    ok=opened;
    std::array<uint8_t,512> bytes{};
    calc::capp::Sha256 hash;
    for(uint32_t left=le32(d.data()+12);ok && left;){
        const UINT count=std::min<uint32_t>(left,bytes.size());
        UINT written{};
        ok=read_exact(src,bytes.data(),count) && f_write(&dst,bytes.data(),count,&written)==FR_OK && written==count;
        hash.update(std::span(bytes).first(count));
        left-=count;watchdog_update();
    }
    ok=ok && std::memcmp(hash.finish().data(),d.data()+16,32)==0 && f_sync(&dst)==FR_OK;
    if(opened && f_close(&dst)!=FR_OK)ok=false;
    if(f_close(&src)!=FR_OK)ok=false;
    // FatFs rename refuses an existing target. Only a complete PCU can become boot intent.
    if(ok && f_rename(temporary,queued)==FR_OK)return true;
    if(opened)f_unlink(temporary);
    return false;
}
}
