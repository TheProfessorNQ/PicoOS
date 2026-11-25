#pragma once
#include <ff.h>
#include <diskio.h>

namespace calc::hal {
// Private resident operation. owners_drained is a caller assertion: this helper
// cannot discover open files or stop background writers. Call only while the
// global shutdown barrier excludes all volume owners, after checked closes.
inline FRESULT unmount_quiescent_volume(bool owners_drained, bool& mounted, const char*& phase) {
    if(!owners_drained) { phase="shutdown-owners"; return FR_LOCKED; }
    if(!mounted) { phase="unmounted"; return FR_OK; }
    phase="shutdown-sync";
    if(disk_ioctl(0,CTRL_SYNC,nullptr)!=RES_OK) return FR_DISK_ERR;
    phase="shutdown-unmount";
    const auto result=f_mount(nullptr,"0:",0);
    if(result==FR_OK) { mounted=false; phase="unmounted"; }
    return result;
}
}
