#include "manifest_reader.hpp"

#include <calc/api.h>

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
                manifest.stack_size == 16384U && manifest.heap_size == 4096U &&
                manifest.icon_path.filename() == "icon.picon",
            "manifest values decoded");
    require(calc::capp::read_manifest(root / "apps/resource-check/app.toml", manifest, error) &&
                manifest.abi_minimum == CALC_ABI_VERSION && manifest.has_resources &&
                manifest.resource_directory.filename() == "resources",
            "resource manifest section decoded");
    require(!calc::capp::read_manifest(root / "tests/data/bad-app.toml", manifest, error) &&
                error.find("unknown root key") != std::string::npos,
            "unknown manifest key rejected");
    std::cout << "manifest tests passed\n";
    return 0;
}
