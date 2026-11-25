#include "app/sd_exchange_provider.hpp"
#include <calc/network_export.hpp>
#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <string>

namespace {
unsigned mutations{}, opened{}, closed{};
bool allow_files{};
FIL* failed_close{};
unsigned file_closes{};
void require(bool ok, const char* message) {
    if (!ok) { std::cerr << message << '\n'; std::exit(1); }
}
}
FRESULT f_opendir(DIR* d, const char* path) {
    ++opened; d->path=path; d->offset=0;
    return d->path=="0:/shared" || d->path=="0:/shared/usb-transfer-test" ||
           d->path=="0:/shared/paged" ? FR_OK : FR_NO_PATH;
}
FRESULT f_readdir(DIR* d, FILINFO* info) {
    if (info == nullptr) { d->offset=0; return FR_OK; }
    *info={};
    if (d->path=="0:/shared/paged") {
        if (d->offset < 18) {
            const auto name = "Folder" + std::to_string(118 - d->offset++).substr(1);
            std::copy(name.begin(), name.end(), info->fname);
            info->fattrib = AM_DIR;
        }
        return FR_OK;
    }
    if (d->offset++==0) {
        const bool root=d->path=="0:/shared";
        const std::string_view name=root ? "usb-transfer-test" : "roundtrip.bin";
        std::copy(name.begin(),name.end(),info->fname);
        info->fattrib=root ? AM_DIR : 0;
        info->fsize=root ? 0 : 65537;
    }
    return FR_OK;
}
FRESULT f_closedir(DIR*) { ++closed; return FR_OK; }
FRESULT f_stat(const char* path, FILINFO* info) {
    *info={};
    if (std::string(path)=="0:/shared") { info->fattrib=AM_DIR; return FR_OK; }
    return FR_NO_FILE;
}
FRESULT f_open(FIL*,const char*,unsigned) { ++mutations; return allow_files ? FR_OK : FR_DISK_ERR; }
FRESULT f_close(FIL* file) { ++file_closes; return file == failed_close ? FR_DISK_ERR : FR_OK; }
FRESULT f_read(FIL*,void*,UINT,UINT*) { return FR_DISK_ERR; }
FRESULT f_write(FIL*,const void*,UINT,UINT*) { ++mutations; return FR_DISK_ERR; }
FRESULT f_sync(FIL*) { return FR_OK; }
FRESULT f_rename(const char*,const char*) { ++mutations; return FR_DISK_ERR; }
FRESULT f_unlink(const char*) { ++mutations; return FR_DISK_ERR; }

int main() {
    calc::app::SdExchangeProvider provider;
    std::array<calc::network_import::Entry,8> entries{};
    std::size_t count{}; bool more{};
    // Exercise the exact picker entry point omitted by the former subfolder test.
    require(provider.list("",0,entries,count,more,true)==CALC_OK && count==1 && !more,
            "Shared root must enumerate for the export picker");
    require(std::string_view(entries[0].name.data(),entries[0].length)=="usb-transfer-test",
            "root returns the real child name");
    calc::network_export::DirectoryEntry child{};
    child.length=entries[0].length;
    std::copy_n(entries[0].name.data(),child.length,child.name.data());
    calc::network_export::FolderPicker picker; picker.begin();
    require(picker.set_page(0,std::span(&child,1),false)==CALC_OK && picker.row_count()==2,
            "provider root page is accepted by actual folder picker");
    picker.move_next();
    require(picker.activate().action==calc::network_export::PickerAction::reload &&
            picker.path().value()=="usb-transfer-test", "folder selection descends");
    require(provider.list(picker.path().value(),0,entries,count,more,false)==CALC_OK && count==1 &&
            entries[0].kind==calc::network_import::EntryKind::file && entries[0].size==65537,
            "child file enumeration remains valid");
    require(provider.list("",1,entries,count,more,false)==CALC_OK && count==0 && !more,
            "root pagination preserves offset");
    for (const std::size_t offset : {0U, 8U, 16U, 8U, 0U}) {
        require(provider.list("paged",offset,entries,count,more,true)==CALC_OK &&
                count==std::min<std::size_t>(8U,18U-offset) && more==(offset<16U),
                "actual SD provider must page a reversed listing in sorted order");
        for (std::size_t i=0; i<count; ++i) {
            const auto expected="Folder"+std::to_string(101U+offset+i).substr(1);
            require(entries[i].view()==expected, "SD page must not skip or repeat directory names");
        }
    }
    const auto endpoint=provider.endpoint();
    calc::network_transfer::FileInfo info{};
    require(endpoint.stat(endpoint.context,"",info)==CALC_OK && info.exists && info.directory,
            "root metadata is readable");
    const auto calls=opened;
    for (const auto path : {"..","../picoos","/shared","usb-transfer-test/..","0:/picoos"}) {
        require(provider.list(path,0,entries,count,more,false)==CALC_ERROR_INVALID_ARGUMENT,
                "root support must not allow traversal or absolute paths");
    }
    require(opened==calls && opened==closed,"invalid paths never reach FAT and directories close");
    calc::network_transfer::FileHandle handle{};
    require(endpoint.open_read(endpoint.context,"",handle)==CALC_ERROR_INVALID_ARGUMENT &&
            endpoint.open_write_new(endpoint.context,"",handle)==CALC_ERROR_INVALID_ARGUMENT &&
            endpoint.remove(endpoint.context,"")==CALC_ERROR_INVALID_ARGUMENT &&
            endpoint.rename(endpoint.context,"","x")==CALC_ERROR_INVALID_ARGUMENT &&
            endpoint.rename(endpoint.context,"x","")==CALC_ERROR_INVALID_ARGUMENT && mutations==0,
            "root cannot be opened as a file, removed or renamed");
    allow_files = true;
    calc::network_transfer::FileHandle a{}, b{}, c{};
    require(endpoint.open_write_new(endpoint.context,"a",a)==CALC_OK &&
            endpoint.open_write_new(endpoint.context,"b",b)==CALC_OK,"two live shared files");
    // FIL is the first member of the provider slot; the fake close records its address.
    failed_close=static_cast<FIL*>(a);
    require(endpoint.close(endpoint.context,a)==CALC_ERROR_IO && a!=nullptr,
            "failed FatFs close preserves the endpoint handle");
    require(endpoint.open_write_new(endpoint.context,"c",c)==CALC_ERROR_RESOURCE_BUSY,
            "failed close cannot reuse a live slot");
    const auto before=file_closes;
    require(provider.reset()==CALC_ERROR_IO && file_closes==before+2,
            "reset attempts every close and reports failure");
    const auto after=file_closes;
    failed_close=nullptr;
    require(provider.reset()==CALC_OK && file_closes==after+1,
            "retry closes only the retained file");
    require(endpoint.open_write_new(endpoint.context,"c",c)==CALC_OK &&
            endpoint.close(endpoint.context,c)==CALC_OK && c==nullptr,"successful close releases slot");
    std::cout << "SD exchange provider root and cleanup tests passed\n";
}
