#include "app/usb_file_store.hpp"
#include "app/package_file.hpp"
#include <calc/api.h>
#include <hardware/watchdog.h>
#include <ff.h>
#include <algorithm>
#include <cstring>

namespace calc::app {
namespace {
constexpr char stage[] = "0:/picoos/usb-stage.bin";
constexpr char journal[] = "0:/picoos/usb-transfer.txn";
bool full_path(std::string_view path, std::span<char> out) {
    if (path.size()+3 > out.size() || path.empty()) return false;
    if (path.starts_with("0:")) {
        std::copy(path.begin(), path.end(), out.begin()); out[path.size()] = '\0';
    } else {
        out[0]='0'; out[1]=':';
        std::copy(path.begin(), path.end(), out.begin()+2); out[path.size()+2]='\0';
    }
    return true;
}
void progress(void*) { watchdog_update(); }
bool remove_if_present(const char* path) {
    const auto result = f_unlink(path);
    return result == FR_OK || result == FR_NO_FILE || result == FR_NO_PATH;
}
}
bool UsbFileStore::close_transfer() {
    if (!transfer_open_) return true;
    if (f_close(&transfer_file_) != FR_OK) {
        transfer_close_pending_=true;
        return false;
    }
    transfer_open_=false;
    transfer_close_pending_=false;
    transfer_path_[0]='\0';
    return true;
}
bool UsbFileStore::open_transfer(const char* path,bool writing) {
    if (close_fault_ || transfer_close_pending_) return false;
    if (transfer_open_ && transfer_writing_ == writing &&
        std::string_view(transfer_path_.data()) == path) return true;
    if (!close_transfer() || std::strlen(path)>=transfer_path_.size()) return false;
    if (f_open(&transfer_file_,path,writing ? FA_WRITE : FA_READ)!=FR_OK) return false;
    std::copy_n(path,std::strlen(path)+1,transfer_path_.begin());
    transfer_open_=true; transfer_writing_=writing;
    return true;
}
bool UsbFileStore::exists(void* context, std::string_view path, bool& found) {
    const auto& self=*static_cast<UsbFileStore*>(context);
    if (self.close_fault_ || self.transfer_close_pending_) return false;
    std::array<char, 340> p{}; FILINFO info{};
    if (!full_path(path,p)) return false;
    const auto result = f_stat(p.data(), &info);
    found = result == FR_OK;
    return result == FR_OK || result == FR_NO_FILE || result == FR_NO_PATH;
}
bool UsbFileStore::remove(void* context, std::string_view path) {
    const auto& self=*static_cast<UsbFileStore*>(context);
    if (self.close_fault_ || self.transfer_close_pending_) return false;
    std::array<char, 340> p{};
    return full_path(path,p) && remove_if_present(p.data());
}
bool UsbFileStore::rename(void* context, std::string_view from, std::string_view to) {
    const auto& self=*static_cast<UsbFileStore*>(context);
    if (self.close_fault_ || self.transfer_close_pending_) return false;
    std::array<char, 340> a{},b{};
    return full_path(from,a) && full_path(to,b) && f_rename(a.data(),b.data()) == FR_OK;
}
files::AtomicFileBackend UsbFileStore::atomic_backend(bool copy_stage) {
    copy_stage_ = copy_stage;
    return {this, exists, remove, rename, write_synced};
}
bool UsbFileStore::write_synced(void* context, std::string_view path, const void* data, std::size_t size) {
    auto& self = *static_cast<UsbFileStore*>(context);
    if (self.close_fault_) return false;
    std::array<char, 340> p{};
    if (!full_path(path,p)) return false;
    FIL destination{};
    if (f_open(&destination,p.data(),FA_WRITE|FA_CREATE_ALWAYS) != FR_OK) return false;
    bool ok = true;
    if (self.copy_stage_) {
        FIL source{};
        ok = f_open(&source, stage, FA_READ) == FR_OK;
        if (ok) {
            for (;;) {
                UINT count{}, written{};
                if (f_read(&source,self.buffer_.data(),static_cast<UINT>(self.buffer_.size()),&count) != FR_OK) { ok=false; break; }
                if (!count) break;
                if (f_write(&destination,self.buffer_.data(),count,&written) != FR_OK || written != count) { ok=false; break; }
                watchdog_update(); // Completed bounded read/write, never a detached keepalive.
            }
            if (f_close(&source) != FR_OK) { ok=false; self.close_fault_=true; }
        }
    } else {
        UINT written{};
        ok = size <= usb_transfer::maximum_file_size &&
             f_write(&destination,data,static_cast<UINT>(size),&written) == FR_OK && written == size;
    }
    if (ok && f_sync(&destination) != FR_OK) ok=false;
    if (f_close(&destination) != FR_OK) { ok=false; self.close_fault_=true; }
    if (ok && self.copy_stage_) {
        std::uint32_t copied_size{};
        ok = self.stat(p.data(),copied_size);
        capp::Sha256 hash;
        for (std::uint32_t at=0; ok && at<copied_size;) {
            std::size_t count{};
            ok=self.read(p.data(),at,self.buffer_,count) && count!=0;
            if(ok) { hash.update(std::span(self.buffer_).first(count)); at+=static_cast<std::uint32_t>(count); }
        }
        ok=ok && hash.finish()==self.expected_copy_;
    }
    return ok;
}
void UsbFileStore::note_catalog_change(std::string_view path) {
    if (path.starts_with("0:")) path.remove_prefix(2);
    if (path == "/apps" || path.starts_with("/apps/")) catalog_dirty_ = true;
}
bool UsbFileStore::recover() {
    if (close_fault_) return false;
    if (!close_transfer()) return false;
    const auto dir = f_mkdir("0:/picoos");
    if (dir != FR_OK && dir != FR_EXIST) return false;
    auto backend = atomic_backend();
    if (files::recover_atomic_replace(backend,journal) != files::AtomicFileError::none) return false;
    FIL file{};
    const auto opened = f_open(&file,journal,FA_READ);
    if (opened == FR_NO_FILE) return remove_if_present(stage);
    if (opened != FR_OK) return false;
    UINT count{};
    bool ok = f_size(&file) == journal_.size() &&
        f_read(&file,journal_.data(),static_cast<UINT>(journal_.size()),&count) == FR_OK && count == journal_.size();
    if (f_close(&file) != FR_OK) { ok=false; close_fault_=true; }
    if (!ok) return false;
    const auto digest = capp::sha256(std::span(journal_).first(usb_transfer::path_capacity));
    if (!std::equal(digest.begin(),digest.end(),journal_.begin()+usb_transfer::path_capacity)) return false;
    const char* target = reinterpret_cast<const char*>(journal_.data());
    const auto zero = std::find(journal_.begin(),journal_.begin()+usb_transfer::path_capacity,0);
    if (zero == journal_.begin()+usb_transfer::path_capacity ||
        !usb_transfer::allowed_path({target,static_cast<std::size_t>(zero-journal_.begin())},true)) return false;
    note_catalog_change(target); // Recovery can publish even if later cleanup fails.
    if (files::recover_atomic_replace(backend,target) != files::AtomicFileError::none) return false;
    return remove_if_present(stage) && remove_if_present(journal);
}
bool UsbFileStore::abort() { return recover(); }
bool UsbFileStore::stat(const char* path, std::uint32_t& size) {
    if (close_fault_ || transfer_close_pending_) return false;
    std::array<char, 340> p{}; FILINFO info{};
    if (!full_path(path,p) || f_stat(p.data(),&info) != FR_OK || (info.fattrib & AM_DIR) ||
        info.fsize > usb_transfer::maximum_file_size) return false;
    size = static_cast<std::uint32_t>(info.fsize); return true;
}
bool UsbFileStore::read(const char* path, std::uint32_t offset, std::span<std::uint8_t> data, std::size_t& count) {
    count=0; std::array<char, 340> p{};
    if (!full_path(path,p) || !open_transfer(p.data(),false)) return false;
    UINT n{};
    bool ok = offset <= f_size(&transfer_file_) &&
        (f_tell(&transfer_file_) == offset || f_lseek(&transfer_file_,offset) == FR_OK) &&
        f_read(&transfer_file_,data.data(),static_cast<UINT>(data.size()),&n) == FR_OK;
    if ((!ok || f_tell(&transfer_file_) == f_size(&transfer_file_)) && !close_transfer()) ok=false;
    if (ok) { count=n; if(n) watchdog_update(); }
    return ok;
}
bool UsbFileStore::list(const char* path,std::uint32_t index,usb_transfer::Entry& entry,bool& end) {
    if (close_fault_ || transfer_close_pending_) return false;
    std::array<char, 340> p{}; DIR dir{}; FILINFO info{};
    if (!full_path(path,p) || f_opendir(&dir,p.data()) != FR_OK) return false;
    bool ok=true; end=false;
    for (std::uint32_t i=0; i<=index; ++i) {
        if (f_readdir(&dir,&info) != FR_OK) { ok=false; break; }
        watchdog_update();
        if (!info.fname[0]) { end=true; break; }
    }
    if (f_closedir(&dir) != FR_OK) { ok=false; close_fault_=true; }
    if (ok && !end) {
        entry={};
        const auto length=std::min<std::size_t>(std::strlen(info.fname),entry.name.size()-1);
        std::copy_n(info.fname,length,entry.name.begin());
        entry.size=static_cast<std::uint32_t>(info.fsize); entry.directory=(info.fattrib & AM_DIR)!=0;
    }
    return ok;
}
bool UsbFileStore::mkdir(const char* path) {
    if (close_fault_ || transfer_close_pending_) return false;
    std::array<char, 340> p{};
    if (!full_path(path,p)) return false;
    note_catalog_change(path);
    const auto result=f_mkdir(p.data());
    if (result==FR_OK) return true;
    FILINFO info{};
    return result==FR_EXIST && f_stat(p.data(),&info)==FR_OK && (info.fattrib & AM_DIR);
}
bool UsbFileStore::begin_upload() {
    if (!recover()) return false;
    FIL file{};
    if(f_open(&file,stage,FA_WRITE|FA_CREATE_NEW)!=FR_OK) return false;
    if(f_close(&file)!=FR_OK) { close_fault_=true; return false; }
    return true;
}
bool UsbFileStore::remove_file(const char* path) {
    if (close_fault_) return false;
    std::array<char,340> full{};
    std::uint32_t size{};
    note_catalog_change(path);
    return close_transfer() && usb_transfer::allowed_path(path,true) && full_path(path,full) &&
        stat(path,size) && f_unlink(full.data()) == FR_OK;
}
bool UsbFileStore::write(std::uint32_t offset,std::span<const std::uint8_t> data) {
    UINT written{};
    if(!open_transfer(stage,true)) return false;
    bool ok=f_size(&transfer_file_)==offset &&
        (f_tell(&transfer_file_)==offset || f_lseek(&transfer_file_,offset)==FR_OK) &&
        f_write(&transfer_file_,data.data(),static_cast<UINT>(data.size()),&written)==FR_OK && written==data.size();
    if(ok && f_sync(&transfer_file_)!=FR_OK) ok=false;
    if(!ok) static_cast<void>(close_transfer());
    return ok;
}
bool UsbFileStore::install_download(const char* source,const char* target,uint32_t size,const capp::Sha256Digest& digest){
    if(!usb_transfer::allowed_path(target,true) || !recover() || f_rename(source,stage)!=FR_OK)return false;
    if(commit(target,size,digest))return true;
    static_cast<void>(recover());
    return false;
}
bool UsbFileStore::commit(const char* target,std::uint32_t size,const capp::Sha256Digest& expected) {
    if (close_fault_) return false;
    if (!close_transfer() || !usb_transfer::allowed_path(target,true)) return false;
    std::array<char,340> destination{}; FILINFO info{};
    if (!full_path(target,destination)) return false;
    const auto existing=f_stat(destination.data(),&info);
    if (existing!=FR_OK && existing!=FR_NO_FILE) return false;
    if (existing==FR_OK && (info.fattrib & AM_DIR)) return false;
    // Read back the complete staged file before touching a committed target.
    std::uint32_t actual{};
    if (!stat(stage,actual) || actual!=size) return false;
    capp::Sha256 hash;
    for(std::uint32_t at=0; at<size;) {
        std::size_t count{};
        if(!read(stage,at,buffer_,count) || !count) return false;
        hash.update(std::span(buffer_).first(count)); at+=static_cast<std::uint32_t>(count);
    }
    if(hash.finish()!=expected) return false;
    if(std::string_view(target).starts_with("/apps/")) {
        PackageFile package;
        const bool valid=package.open(stage,CALC_ABI_VERSION,{nullptr,progress},capp::ValidationScope::entire_file).status==PackageOpenStatus::ready;
        if(!package.close()) { close_fault_=true; return false; }
        if(!valid) return false;
    }
    // A small durable journal identifies the only target requiring recovery
    // after reset. Existing atomic replacement handles the rename commit point.
    journal_.fill(0);
    std::memcpy(journal_.data(),target,std::strlen(target));
    const auto digest=capp::sha256(std::span(journal_).first(usb_transfer::path_capacity));
    std::copy(digest.begin(),digest.end(),journal_.begin()+usb_transfer::path_capacity);
    if(files::atomic_replace(atomic_backend(),journal,journal_.data(),journal_.size())!=files::AtomicFileError::none)
        return false;
    expected_copy_=expected;
    note_catalog_change(target);
    const bool ok=files::atomic_replace(atomic_backend(true),target,nullptr,0)==files::AtomicFileError::none;
    const bool recovered=recover();
    return ok && recovered;
}
}
