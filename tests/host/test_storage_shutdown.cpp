#include "hal/storage_shutdown.hpp"
#include <cstdlib>
#include <iostream>
#include <string>
namespace {
std::string calls;
DRESULT sync_result=RES_OK;
FRESULT unmount_result=FR_OK;
void require(bool value,const char* why) {if(!value){std::cerr<<why<<'\n';std::exit(1);}}
}
DRESULT disk_ioctl(BYTE drive,BYTE command,void* buffer) {
    require(drive==0 && command==CTRL_SYNC && buffer==nullptr,"sync uses only volume zero");
    calls+='s'; return sync_result;
}
FRESULT f_mount(FATFS* fs,const char* path,unsigned immediate) {
    require(fs==nullptr && std::string(path)=="0:" && immediate==0,"unregister only, never format or remount");
    calls+='u';return unmount_result;
}
int main() {
    bool mounted=true; const char* phase="";
    using calc::hal::unmount_quiescent_volume;
    require(unmount_quiescent_volume(false,mounted,phase)==FR_LOCKED && mounted && calls.empty(),
        "no storage operation without caller drain assertion");
    sync_result=RES_ERROR;
    require(unmount_quiescent_volume(true,mounted,phase)==FR_DISK_ERR && mounted && calls=="s" &&
        std::string(phase)=="shutdown-sync","failed sync preserves mounted state and does not unregister");
    calls.clear();sync_result=RES_NOTRDY;
    require(unmount_quiescent_volume(true,mounted,phase)==FR_DISK_ERR && mounted && calls=="s",
        "lost card cannot be reported as safely unmounted");
    calls.clear();sync_result=RES_OK;unmount_result=FR_LOCKED;
    require(unmount_quiescent_volume(true,mounted,phase)==FR_LOCKED && mounted && calls=="su" &&
        std::string(phase)=="shutdown-unmount","unmount failure preserves ownership and exact phase");
    calls.clear();unmount_result=FR_OK;
    require(unmount_quiescent_volume(true,mounted,phase)==FR_OK && !mounted && calls=="su" &&
        std::string(phase)=="unmounted","successful retry syncs before unregistering");
    calls.clear();
    require(unmount_quiescent_volume(true,mounted,phase)==FR_OK && calls.empty(),"completed unmount is idempotent");
    std::cout<<"Actual storage shutdown helper ordering and failure retention passed (host only)\n";
}
