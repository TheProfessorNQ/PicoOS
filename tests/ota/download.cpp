// Exercise the app's actual TLS client and update parser with the simulator's
// sockets and Windows entropy. This opt-in check contacts the public channel.
#include "../../apps/system-updater/src/main.cpp"
#include "network_fixture.hpp"
int main(int argc, char **argv) {
    if(argc==3 && std::string_view(argv[1])=="--controller"){
        const auto dir=std::filesystem::path(argv[2]);
        auto read=[](const auto& path){
            std::ifstream f(path,std::ios::binary);
            return std::vector<uint8_t>(std::istreambuf_iterator<char>(f),{});
        };
        auto expected=read(dir/"release.info");
        auto raw=read(dir/"controller-update.pcu");
        ReleaseNetwork network;
        picoos::sim::HostFiles files;
        auto app=dir/"download-check"/"app";
        if(files.begin(app)!=CALC_OK)return 1;
        network.api.files=files.api();
        controller::Descriptor d{};
        bool quit=false;
        for(bool download : {false,true}){
            if(const char* error=fetch_controller(network.api,d,download,true,quit)){puts(error);return 1;}
            if(!std::equal(expected.begin(),expected.end(),d.begin(),d.end()))return 1;
        }
        files.end();
        expected.insert(expected.end(),raw.begin(),raw.end());
        if(read(app/"ready.ctl")!=expected || std::filesystem::exists(app/"controller.tmp"))return 1;
        puts("Controller preview downloaded with the application TLS client and matched both local artifacts.");
        return 0;
    }
    if (argc != 2) {
        fprintf(stderr, "Specify the expected, locally signed .pup file.\n");
        return 1;
    }
    std::ifstream in(argv[1], std::ios::binary);
    std::vector<uint8_t> expected((std::istreambuf_iterator<char>(in)), {});
    if (expected.size() < header_bytes)
        return 1;
    ReleaseNetwork connection;
    auto& api=connection.api;
    Header header{};
    Image image{};
    bool quit = false;
    if (const char *error = fetch(api, header, image, false, true, quit)) {
        puts(error);
        return 1;
    }
    if (memcmp(header.data(), expected.data(), header.size())) {
        puts("Wrong signed preview");
        return 1;
    }
    picoos::sim::HostFiles storage;
    const auto directory=std::filesystem::path(argv[1]).parent_path()/"download-check"/"app";
    if(storage.begin(directory)!=CALC_OK)return 1;
    api.files=storage.api();
    if(const auto error=fetch(api,header,image,true,true,quit)){puts(error);return 1;}
    storage.end();
    std::ifstream staged(directory/ready,std::ios::binary);
    std::vector<uint8_t> actual((std::istreambuf_iterator<char>(staged)),{});
    if(actual!=expected || std::filesystem::exists(directory/part)){puts("Staging mismatch");return 1;}
    printf("GitHub TLS and signed preview %lu staged and read back byte-for-byte (%zu bytes).\n",
           (unsigned long)image.sequence,actual.size());
    return 0;
}
