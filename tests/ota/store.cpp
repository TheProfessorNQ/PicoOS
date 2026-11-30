#include "../../apps/app-store/src/main.cpp"
#include "network_fixture.hpp"
#include <stdexcept>
using namespace std::filesystem;
using BytesVector = std::vector<uint8_t>;
BytesVector read_bytes(const path &p) {
    std::ifstream f(p, std::ios::binary);
    return {std::istreambuf_iterator<char>(f), {}};
}
void require(bool value, const char *message) {
    if (!value)
        throw std::runtime_error(message);
}
int main(int argc, char **argv) try {
    if (argc == 3 && std::string_view(argv[1]) == "catalog") {
        auto file = read_bytes(argv[2]);
        require(file.size() <= catalog.bytes.size(), "catalog size");
        std::copy(file.begin(), file.end(), catalog.bytes.begin());
        require(catalog.decode(file.size()), "publisher certificate");
        for (unsigned i = 0; i < catalog.count; ++i)
            require(catalog.authentic(i), "all app signatures");
        auto first = catalog.get(0);
        auto at = first.data - catalog.bytes.data();
        catalog.bytes[at + 16] ^= 1;
        require(!catalog.authentic(0), "altered descriptor");
        catalog.bytes[12] ^= 1;
        require(!catalog.decode(file.size()), "altered publisher key");
        puts("All publisher and app signatures verified; corrupt signatures rejected.");
        return 0;
    }
    require(argc == 3, "usage: store-check <fresh test dir> <older app package>");
    path test = argv[1];
    require(create_directory(test), "use a new test directory");
    auto packages = test / "apps";
    create_directory(packages);
    picoos::sim::HostFiles files;
    require(files.begin(test / "private") == CALC_OK, "create private storage");
    ReleaseNetwork network;
    network.api.files = files.store_api(packages);
    Store store{network.api, *reinterpret_cast<const CalcStoreFiles *>(network.api.files),
                calc::sdk::Canvas(nullptr)};
    auto refresh = [&] {
        if (auto error = store.refresh())
            throw std::runtime_error(error);
        store.select_filter();
    };
    refresh();
    const auto older = read_bytes(argv[2]);
    require(older.size() >= 44 && !memcmp(older.data(), "CAPP", 4), "older .capp required");
    unsigned i = 0;
    while (i < catalog.count && memcmp(catalog.get(i).data, older.data()+28, 16))
        ++i;
    require(i < catalog.count && catalog.state(i) == State::available, "new listing");
    store.focus = i;
    auto download = [&] {
        const auto *result = store.install(i);
        require(!strcmp(result, "Installed"), result);
    };
    download();
    refresh();
    require(catalog.state(i) == State::current, "new package installed");
    const auto fresh = packages / (std::string(catalog.get(i).name()) + ".capp");
    require(is_regular_file(fresh), "display name used on disk");
    auto data = read_bytes(fresh);
    require(data.size() == catalog.get(i).size(), "download size");
    auto moved = packages / "Mine" / "Personal app.capp";
    create_directory(moved.parent_path());
    rename(fresh, moved);
    copy_file(argv[2], moved, copy_options::overwrite_existing);
    refresh();
    require(catalog.state(i) == State::update, "update listing for moved older app");
    download();
    refresh();
    require(catalog.state(i) == State::current && data == read_bytes(moved) && !exists(fresh),
            "in-place upgrade");
    printf("Public catalog: %u apps. New installation and renamed-package upgrade verified.\n",
           catalog.count);
    return 0;
} catch (const std::exception &e) {
    fprintf(stderr, "%s\n", e.what());
    return 1;
}
