#include "hal/storage_startup.hpp"
#include "hal/storage_mount.hpp"
#include <cstdlib>
#include <iostream>
#include <string>

namespace {
FRESULT mount_result{}, root_open{}, apps_open{}, read_result{}, close_result{};
unsigned mounts{}, unmounts{}, opens{}, reads{}, closes{};
void require(bool yes, const char* why) { if (!yes) { std::cerr << why << '\n'; std::exit(1); } }
void reset() { mount_result=root_open=apps_open=read_result=close_result=FR_OK; mounts=unmounts=opens=reads=closes=0; }
}
FRESULT f_mount(FATFS* fs, const char*, unsigned) {
    if (!fs) { ++unmounts; return FR_OK; }
    ++mounts; return mount_result;
}
FRESULT f_opendir(DIR*, const char* path) { ++opens; return std::string(path)=="0:/" ? root_open : apps_open; }
FRESULT f_readdir(DIR*, FILINFO* info) { ++reads; *info={}; return read_result; }
FRESULT f_closedir(DIR*) { ++closes; return close_result; }

int main() {
    using calc::hal::StorageStartup;
    StorageStartup startup(false,100);
    require(!startup.due(5099,true) && startup.due(5100,true),"bounded retry interval");
    require(!startup.due(9000,false),"busy app/settings/worker/USB must defer mount");
    startup.attempted(false,9000);
    require(!startup.due(13999,true) && startup.due(14000,true),"schedule from completed attempt, no retry burst");
    startup.attempted(true,14000);
    require(!startup.due(1000000,true),"never remount an admitted volume under later open handles");
    StorageStartup ready(true,0);
    require(!ready.due(1000000,true),"healthy boot performs no recovery probes");
    FATFS fs{}; const char* phase{};
    reset(); mount_result=FR_NOT_READY;
    require(calc::hal::mount_startup_volume(fs,phase)==FR_NOT_READY && opens==0 && unmounts==1,
            "failed mount unregisters volume and does not attempt directory I/O");
    reset(); mount_result=FR_NO_FILESYSTEM;
    require(calc::hal::mount_startup_volume(fs,phase)==FR_NO_FILESYSTEM && std::string(phase)=="mount",
            "unsupported/corrupt filesystem remains an explicit error, never formatted");
    reset(); root_open=FR_DISK_ERR;
    require(calc::hal::mount_startup_volume(fs,phase)==FR_DISK_ERR && unmounts==1 && closes==0,
            "boot-sector success alone does not publish storage");
    reset(); read_result=FR_DISK_ERR;
    require(calc::hal::mount_startup_volume(fs,phase)==FR_DISK_ERR && closes==1 && unmounts==1,
            "directory read failure closes handle and unregisters failed volume");
    reset(); close_result=FR_DISK_ERR;
    require(calc::hal::mount_startup_volume(fs,phase)==FR_DISK_ERR && closes==1 && unmounts==1,
            "close errors are not hidden");
    reset(); apps_open=FR_NOT_READY;
    require(calc::hal::mount_startup_volume(fs,phase)==FR_NOT_READY && std::string(phase)=="0:/apps" && unmounts==1,
            "app directory readiness failure triggers recovery before service binding");
    reset(); apps_open=FR_NO_PATH;
    require(calc::hal::mount_startup_volume(fs,phase)==FR_OK && reads==1 && unmounts==0,
            "valid empty SD without apps is allowed");
    reset();
    require(calc::hal::mount_startup_volume(fs,phase)==FR_OK && reads==2 && closes==2 && unmounts==0 && std::string(phase)=="ready",
            "subsequent healthy mount validates both directories and retains volume");
    std::cout << "SD startup/recovery policy and real mount helper passed\n";
}
