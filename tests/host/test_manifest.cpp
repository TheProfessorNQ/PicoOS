#include "manifest_reader.hpp"

#include <calc/api.h>
#include <calc/capp_format.h>

#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <string>

namespace {
void require(bool condition, const char* message) {
    if (!condition) {
        std::cerr << "FAIL: " << message << '\n';
        std::exit(1);
    }
}
}

int main() {
    const std::filesystem::path root = PICOOS_SOURCE_DIR;
    calc::capp::AppManifest manifest;
    std::string error;
    require(calc::capp::read_manifest(root / "apps/hello/app.toml", manifest, error),
            "reference manifest parses");
    require(manifest.display_name == "Hello" && manifest.abi_minimum == CALC_ABI_VERSION &&
                manifest.startup_flags == 0 &&
                manifest.stack_size == 16384U && manifest.heap_size == 4096U &&
                manifest.icon_path.filename() == "icon.picon",
            "manifest values decoded");
    require(calc::capp::read_manifest(root / "apps/resource-check/app.toml", manifest, error) &&
                manifest.abi_minimum == CALC_ABI_VERSION && manifest.has_resources &&
                manifest.resource_directory.filename() == "resources",
            "resource manifest section decoded");
    for (const auto& [slug,flags] : std::initializer_list<std::pair<const char*,unsigned>>{
        {"tcp-terminal",CALC_CAPP_STARTUP_ROUTED},{"ssh-terminal",CALC_CAPP_STARTUP_ROUTED},
        {"bootp-assign",CALC_CAPP_STARTUP_ETHERNET},{"shared-memory-network",CALC_CAPP_STARTUP_ETHERNET},
        {"ble-data-check",CALC_CAPP_STARTUP_BLUETOOTH},{"usb-keyboard",0},{"feature-fit",0},
        {"gage-worksheet",0},{"network-export",0}}) {
        require(calc::capp::read_manifest(root/"apps"/slug/"app.toml",manifest,error) &&
            manifest.startup_flags==flags,slug);
    }
    require(!calc::capp::read_manifest(root / "tests/data/bad-app.toml", manifest, error) &&
                error.find("unknown root key") != std::string::npos,
            "unknown manifest key rejected");
    std::cout << "manifest tests passed\n";
    return 0;
}
