#include "app/catalog.hpp"
#include <calc/settings.hpp>
#include <ff.h>
#include <algorithm>
#include <array>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iostream>
#include <iterator>
#include <map>
#include <string>
#include <vector>

namespace {
using Bytes = std::vector<std::uint8_t>;
struct Entry { std::string name; bool directory; };
std::map<std::string, Bytes> files;
std::map<std::string, std::vector<Entry>> directories;
std::size_t read_failure=static_cast<std::size_t>(-1);
unsigned progress_calls{};
unsigned open_calls{};
void progress() { ++progress_calls; }
void require(bool ok, const char* message) {
    if (!ok) { std::cerr << message << '\n'; std::exit(1); }
}
}
FRESULT f_open(FIL* file, const char* path, unsigned) {
    const auto found = files.find(path);
    if (found == files.end()) return FR_NO_FILE;
    *file = {&found->second, 0}; return FR_OK;
}
FRESULT f_close(FIL*) { return FR_OK; }
FSIZE_t f_size(FIL* file) { return static_cast<FSIZE_t>(static_cast<const Bytes*>(file->bytes)->size()); }
FRESULT f_lseek(FIL* file, FSIZE_t offset) { file->offset = offset; return FR_OK; }
FRESULT f_read(FIL* file, void* output, UINT count, UINT* read) {
    const auto& bytes = *static_cast<const Bytes*>(file->bytes);
    if (file->offset > bytes.size()) return FR_DISK_ERR;
    *read = static_cast<UINT>(std::min<std::size_t>(count, bytes.size() - file->offset));
    std::memcpy(output, bytes.data() + file->offset, *read);
    file->offset += *read; return FR_OK;
}
FRESULT f_opendir(DIR* directory, const char* path) {
    ++open_calls;
    const auto found = directories.find(path);
    if (found == directories.end()) return FR_NO_FILE;
    *directory = {&found->second, 0}; return FR_OK;
}
FRESULT f_closedir(DIR*) { return FR_OK; }
FRESULT f_readdir(DIR* directory, FILINFO* info) {
    *info = {};
    const auto& entries = *static_cast<const std::vector<Entry>*>(directory->entries);
    if (directory->offset==read_failure) return FR_DISK_ERR;
    if (directory->offset == entries.size()) return FR_OK;
    const auto& entry = entries[directory->offset++];
    std::copy(entry.name.begin(), entry.name.end(), info->fname);
    info->fattrib = entry.directory ? AM_DIR : 0; return FR_OK;
}

int main(int argc, char** argv) {
    require(argc == 2, "fixture path required");
    std::ifstream input(argv[1], std::ios::binary);
    Bytes package((std::istreambuf_iterator<char>(input)), std::istreambuf_iterator<char>());
    require(package.size() >= 128, "fixture missing");
    calc::settings::ApplicationId id{};
    std::copy_n(package.begin() + 28, id.size(), id.begin());
    directories["0:/apps"] = {{"PicoOS", true}, {"Other", true}};
    directories["0:/apps/PicoOS"] = {{"test.capp", false}};
    directories["0:/apps/Other"] = {};
    files["0:/apps/PicoOS/test.capp"] = package;
    calc::app::Catalog catalog;
    std::array<calc::app::AppSummary, 4> apps{};
    std::array<calc::app::FolderSummary, 4> folders{};
    calc::identity::Audit audit;
    catalog.set_available(false);
    const auto before_opens = open_calls;
    require(catalog.scan_directory("0:/apps",apps,folders).app_count==0,"unavailable volume has no apps");
    catalog.audit_identities("0:/apps",audit);
    std::array<calc::app::CatalogKey,4> offline_keys{};
    std::array<calc::launcher::Selection,4> offline_entries{};
    const auto offline = catalog.scan_page("0:/apps","",nullptr,false,offline_keys,apps,folders,offline_entries);
    require(offline.count==1 && offline_entries[0].kind==calc::launcher::EntryKind::settings &&
                open_calls==before_opens,"unavailable catalog shows Settings without FatFs auto-mount");
    catalog.set_available(true);
    calc::settings::Values settings;
    require(calc::settings::set_favorite(settings, id, true), "add favorite");
    const auto encoded = calc::settings::encode(settings);
    settings = {};
    require(calc::settings::decode(encoded, settings) == calc::settings::DecodeError::none,
            "reload saved favorites after restart");
    const auto ids = std::span<const calc::identity::ApplicationId>(settings.favorites).first(settings.favorite_count);
    require(catalog.scan_directory("0:/apps", apps, folders).app_count == 0,
            "reproduce root listing with apps in subfolders");
    auto result = catalog.scan_saved("0:/apps", ids, apps, audit);
    require(result.app_count == 1 && result.folder_count == 0 && audit.complete() &&
            std::string(apps[0].path.data()) == "0:/apps/PicoOS/test.capp",
            "saved favorite resolved globally after restart");
    static_cast<void>(catalog.scan_directory("0:/apps/Other", apps, folders));
    result = catalog.scan_saved("0:/apps", ids, apps, audit);
    require(result.app_count == 1, "unrelated current folder must not hide favorite");
    std::array<calc::app::SavedAppName, 29> names{};
    names[28].application_id = id;
    const auto retained_path = apps[0].path;
    catalog.resolve_names("0:/apps", names, audit);
    require(audit.complete() && names[28].status == calc::app::PackageSummaryStatus::launchable &&
            names[28].display_name == apps[0].display_name && apps[0].path == retained_path,
            "last logical pin name resolves across folders without replacing current page");
    require(names[0].display_name[0] == '\0' && names[0].status == calc::app::PackageSummaryStatus::invalid,
            "missing pin identity remains explicitly unresolved");
    require(catalog.scan_saved("0:/apps", {}, apps, audit).app_count == 0 && audit.complete(),
            "empty saved IDs produce empty collection");
    static_cast<void>(catalog.scan_saved("0:/apps", ids, {}, audit));
    require(!audit.complete(), "output exhaustion fails closed");
    directories["0:/apps/Other"] = {{"copy.capp", false}};
    files["0:/apps/Other/copy.capp"] = package;
    result = catalog.scan_saved("0:/apps", ids, apps, audit);
    require(result.app_count == 2 && audit.duplicate(id), "cross-folder duplicates stay audited");
    catalog.resolve_names("0:/apps", names, audit);
    require(names[28].status == calc::app::PackageSummaryStatus::identity_conflict &&
            names[28].display_name[0] == '\0', "ambiguous pin identity cannot show an arbitrary name");
    directories.erase("0:/apps/Other");
    static_cast<void>(catalog.scan_saved("0:/apps", ids, apps, audit));
    require(!audit.complete(), "unreadable subtree fails closed");
    catalog.resolve_names("0:/apps", names, audit);
    require(names[28].status == calc::app::PackageSummaryStatus::identity_audit_incomplete &&
            names[28].display_name[0] == '\0', "incomplete name scan clears old label");
    directories.clear(); files.clear();
    directories["0:/apps"] = {{"nested", true}};
    for (std::size_t i = 0; i < names.size(); ++i) {
        auto copy = package;
        copy[28] = static_cast<std::uint8_t>(i + 10U);
        std::copy_n(copy.begin() + 28, id.size(), names[i].application_id.begin());
        const auto filename = "pin" + std::to_string(i) + ".capp";
        directories["0:/apps/nested"].push_back({filename, false});
        files["0:/apps/nested/" + filename] = std::move(copy);
    }
    catalog.resolve_names("0:/apps", names, audit);
    require(audit.complete() && audit.package_count() == 29U &&
            std::all_of(names.begin(), names.end(), [](const auto& name) {
                return name.status == calc::app::PackageSummaryStatus::launchable && name.display_name[0] != '\0';
            }), "all29 names resolve independently of eight-item visual page capacity");
    files.erase("0:/apps/nested/pin28.capp");
    catalog.resolve_names("0:/apps", names, audit);
    require(names[28].status == calc::app::PackageSummaryStatus::invalid && names[28].display_name[0] == '\0' &&
            names[27].status == calc::app::PackageSummaryStatus::launchable,
            "removed SD package clears cached name without disturbing another pin");
    // More than twelve apps AND folders, reversed FAT order, duplicate display
    // names and corrupt packages must all remain reachable through small pages.
    directories.clear(); files.clear();
    auto& many=directories["0:/apps"];
    std::vector<std::string> expected;
    expected.push_back("0:Settings:");
    for (int i=21;i>=0;--i) {
        const std::string name="Folder"+(i<10 ? std::string("0") : std::string())+std::to_string(i);
        many.push_back({name,true});
        expected.push_back("1:"+name+":0:/apps/"+name);
    }
    for (int i=28;i>=0;--i) {
        const std::string name="Test"+(i<10 ? std::string("0") : std::string())+std::to_string(i);
        many.push_back({name+".capp",false});
        files["0:/apps/"+name+".capp"]={};
        expected.push_back("2:"+name+":0:/apps/"+name+".capp");
    }
    for (const auto* name : {"valid-z.capp","valid-a.capp"}) {
        many.push_back({name,false}); files[std::string("0:/apps/")+name]=package;
        calc::app::AppSummary inspected{};
        require(catalog.inspect((std::string("0:/apps/")+name).c_str(),inspected),"direct fixture inspection bypasses catalog capacity");
        expected.push_back(std::string("2:")+inspected.display_name.data()+":0:/apps/"+name);
    }
    const auto lower=[](std::string value) {
        for (auto& c:value) if(c>='A' && c<='Z') c=static_cast<char>(c+('a'-'A'));
        return value;
    };
    std::sort(expected.begin(),expected.end(),[&](const auto& a,const auto& b){return lower(a)<lower(b);});
    calc::app::Catalog paged(progress);
    std::array<calc::app::CatalogKey,8> keys{};
    std::array<calc::app::AppSummary,8> page_apps{};
    std::array<calc::app::FolderSummary,8> page_folders{};
    std::array<calc::launcher::Selection,8> selections{};
    for (const std::size_t size : {6U,8U}) {
        auto page=paged.scan_page("0:/apps","",nullptr,false,std::span(keys).first(size),page_apps,page_folders,selections);
        std::vector<std::string> actual;
        for (;;) {
            require(page.complete && page.total==expected.size() && page.first==actual.size() && page.count<=size,
                "whole-directory count and contiguous bounded page");
            for(std::size_t i=0;i<page.count;++i) {
                actual.push_back(std::to_string(static_cast<unsigned>(keys[i].kind))+":"+keys[i].name.data()+":"+keys[i].path.data());
                const auto row=selections[i];
                if(row.kind==calc::launcher::EntryKind::application)
                    require(row.source_index<page.listing.app_count && std::string(page_apps[row.source_index].path.data())==keys[i].path.data(),"app rows map to their loaded summaries");
                if(row.kind==calc::launcher::EntryKind::folder)
                    require(row.source_index<page.listing.folder_count && page_folders[row.source_index].path==keys[i].path,"folder rows map to their loaded summaries");
            }
            if(page.first+page.count==page.total) break;
            page=paged.scan_page("0:/apps","",&keys[page.count-1U],false,std::span(keys).first(size),page_apps,page_folders,selections);
        }
        require(actual==expected,"forward pagination includes every mixed entry exactly once in stable order");
        while(page.first!=0U) {
            page=paged.scan_page("0:/apps","",&keys[0],true,std::span(keys).first(size),page_apps,page_folders,selections);
            require(page.complete && page.count==size,"previous page is complete even after a short final page");
            for(std::size_t i=0;i<page.count;++i)
                require(std::to_string(static_cast<unsigned>(keys[i].kind))+":"+keys[i].name.data()+":"+keys[i].path.data()==expected[page.first+i],"reverse pagination restores the exact preceding page");
        }
    }
    auto page=paged.scan_page("0:/apps","tEsT28",nullptr,false,keys,page_apps,page_folders,selections);
    require(page.complete && page.total==1U && page.count==1U && std::string(keys[0].name.data())=="Test28",
        "case-insensitive search finds apps beyond the old catalog limit");
    page=paged.scan_page("0:/apps","Folder21",nullptr,false,keys,page_apps,page_folders,selections);
    require(page.total==1U && page.listing.folder_count==1U,"search covers off-page folders");
    page=paged.scan_page("0:/apps","no-match",nullptr,false,keys,page_apps,page_folders,selections);
    require(page.complete && page.total==0U && page.count==0U,"empty search results are successful, not a scan error");
    page=paged.scan_page("0:/missing","",nullptr,false,keys,page_apps,page_folders,selections);
    require(!page.complete && page.count==0U,"unreadable directory is explicit");
    read_failure=3U;
    page=paged.scan_page("0:/apps","",nullptr,false,keys,page_apps,page_folders,selections);
    require(!page.complete,"mid-directory read failure cannot masquerade as complete listing");
    read_failure=static_cast<std::size_t>(-1);
    many.clear();
    for(unsigned i=0;i<513U;++i) many.push_back({"Folder"+std::to_string(i),true});
    page=paged.scan_page("0:/apps","",nullptr,false,keys,page_apps,page_folders,selections);
    require(!page.complete && page.total==513U && progress_calls>513U,
        "bounded scan overflow is explicit and invokes progress while scanning");
    directories.erase("0:/apps");
    page=paged.scan_page("0:/apps","",nullptr,false,keys,page_apps,page_folders,selections);
    require(!page.complete && page.total==1U && page.count==1U &&
        selections[0].kind==calc::launcher::EntryKind::settings,
        "resident Settings stays reachable when SD root is unavailable");
    std::cout << "Saved catalog tests passed\n";
}
