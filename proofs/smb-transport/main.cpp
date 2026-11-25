#include <pico/cyw43_arch.h>
#include <pico/stdlib.h>

#include <FreeRTOS.h>
#include <task.h>

#include <fcntl.h>
#include <smb2.h>
#include <libsmb2.h>

#include <array>
#include <cstddef>
#include <cstdint>

// newlib does not provide gethostname. libsmb2 uses it only when exercising
// its server/listener path, which PicoOS does not expose, but the symbol lives
// in the same translation unit as client code and must still resolve.
extern "C" int gethostname(char* name, std::size_t length) {
    constexpr char kName[] = "picoos";
    if (name == nullptr || length == 0U) return -1;
    std::size_t i = 0U;
    while (i + 1U < length && kName[i] != '\0') {
        name[i] = kName[i];
        ++i;
    }
    name[i] = '\0';
    return 0;
}

namespace {

void exercise_network_file_shape() {
    smb2_context* context = smb2_init_context();
    if (context == nullptr) return;
    smb2_set_security_mode(context, SMB2_NEGOTIATE_SIGNING_ENABLED);
    smb2_set_user(context, "picoos-proof");
    smb2_set_password(context, "not-a-real-password");

    if (smb2_connect_share(context, "192.0.2.1", "proof", "picoos-proof") == 0) {
        smb2dir* directory = smb2_opendir(context, "");
        if (directory != nullptr) {
            while (smb2_readdir(context, directory) != nullptr) {}
            smb2_closedir(context, directory);
        }

        smb2fh* file = smb2_open(context, ".picoos-proof.part", O_WRONLY | O_CREAT);
        if (file != nullptr) {
            std::array<std::uint8_t, 4096U> buffer{};
            static_cast<void>(smb2_write(context, file, buffer.data(), buffer.size()));
            static_cast<void>(smb2_fsync(context, file));
            static_cast<void>(smb2_close(context, file));
            static_cast<void>(smb2_rename(context, ".picoos-proof.part", "picoos-proof.bin"));
            file = smb2_open(context, "picoos-proof.bin", O_RDONLY);
            if (file != nullptr) {
                static_cast<void>(smb2_read(context, file, buffer.data(), buffer.size()));
                static_cast<void>(smb2_close(context, file));
            }
            static_cast<void>(smb2_unlink(context, "picoos-proof.bin"));
        }
        static_cast<void>(smb2_disconnect_share(context));
    }
    smb2_destroy_context(context);
}

void proof_task(void*) {
    if (cyw43_arch_init() == 0) {
        exercise_network_file_shape();
        cyw43_arch_deinit();
    }
    vTaskDelete(nullptr);
}

}  // namespace

int main() {
    stdio_init_all();
    TaskHandle_t task{};
    static_cast<void>(xTaskCreate(proof_task, "smb-proof", 2'048U, nullptr, 1U, &task));
    vTaskStartScheduler();
    return 0;
}
