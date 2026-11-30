// Exercise the resident TLS client and update parser with the simulator's
// sockets and Windows entropy. This opt-in check contacts the public channel.
#include "../../firmware/src/ota/settings_download.cpp"
#include "network_fixture.hpp"
#include <mbedtls/memory_buffer_alloc.h>

// Only press Enter in response to the download offer. After verification the
// download must return to Settings without an Escape or a second check.
static bool run_settings_download(ReleaseNetwork& network, bool controller_target, uint32_t installed = 0) {
    struct State {
        bool offer{}, verified{}, sent{}, error{};
        std::chrono::steady_clock::time_point deadline{std::chrono::steady_clock::now()+std::chrono::minutes(3)};
    } state;
    CalcDisplayApi display{};
    display.struct_size=sizeof(display);
    display.context=&state;
    display.clear=[](void*,CalcColor)->CalcResult{return CALC_OK;};
    display.fill_rectangle=[](void*,int32_t,int32_t,uint32_t,uint32_t,CalcColor)->CalcResult{return CALC_OK;};
    display.present=[](void*)->CalcResult{return CALC_OK;};
    display.draw_text=[](void* p,int32_t,int32_t y,const char* text,size_t length,CalcColor,uint32_t)->CalcResult{
        auto& s=*static_cast<State*>(p);
        const std::string_view line(text,length);
        if(y==70){
            printf("%.*s\n",static_cast<int>(length),text);
            if(line.ends_with("Enter to download.")) s.offer=true;
            else if(line!="Checking GitHub..." && line!="Downloading and verifying...") s.error=true;
        }
        if(line=="Verifying download...") s.verified=true;
        return CALC_OK;
    };
    network.input.context=&state;
    network.input.poll_event=[](void* p,CalcInputEvent* event)->CalcResult{
        auto& s=*static_cast<State*>(p);
        if(s.error || std::chrono::steady_clock::now()>=s.deadline)return CALC_ERROR_EXIT_REQUESTED;
        if(!s.offer || s.sent)return CALC_ERROR_WOULD_BLOCK;
        s.sent=true; event->type=CALC_INPUT_EVENT_KEY_DOWN; event->key=CALC_KEY_CONFIRM;
        return CALC_OK;
    };
    auto& api=network.api;
    api.struct_size=sizeof(api);api.abi_version=CALC_ABI_VERSION;api.display=&display;
    api.capabilities=CALC_CAPABILITY_CORE|CALC_CAPABILITY_DISPLAY|CALC_CAPABILITY_INPUT|
        CALC_CAPABILITY_TCP_STREAM|CALC_CAPABILITY_FILES|CALC_CAPABILITY_SECURE_RANDOM;
    static std::array<unsigned char,160*1024> heap{};
    mbedtls_memory_buffer_alloc_init(heap.data(), heap.size());
    const auto result = picoos::ota::download_from_settings(api, controller_target, true, installed);
    mbedtls_memory_buffer_alloc_free();
    if (installed) return result == CALC_ERROR_ALREADY_EXISTS && !state.offer && !state.error;
    return result==CALC_OK && state.sent && state.verified && !state.error;
}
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
        if(expected.size() < 12 || !run_settings_download(network,true) ||
           !run_settings_download(network,true,le32(expected.data()+8)))return 1;
        files.end();
        expected.insert(expected.end(),raw.begin(),raw.end());
        if(read(app/"ready.ctl")!=expected || std::filesystem::exists(app/"controller.tmp"))return 1;
        puts("Controller preview downloaded with the resident TLS client and matched both local artifacts.");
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
    picoos::sim::HostFiles storage;
    const auto directory=std::filesystem::path(argv[1]).parent_path()/"download-check"/"app";
    if(storage.begin(directory)!=CALC_OK)return 1;
    api.files=storage.api();
    if(!run_settings_download(connection,false) ||
       !run_settings_download(connection,false,le32(expected.data()+8)))return 1;
    storage.end();
    std::ifstream staged(directory/ready,std::ios::binary);
    std::vector<uint8_t> actual((std::istreambuf_iterator<char>(staged)),{});
    if(actual!=expected || std::filesystem::exists(directory/part)){puts("Staging mismatch");return 1;}
    printf("GitHub TLS and signed preview %lu staged and read back byte-for-byte (%zu bytes).\n",
           (unsigned long)le32(expected.data()+8),actual.size());
    return 0;
}
