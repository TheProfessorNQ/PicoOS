#include "app/smb_transport_probe.hpp"

#include <fcntl.h>
#include <smb2.h>
#include <libsmb2.h>

#include <array>
#include <cstddef>
#include <cstdint>

// newlib does not provide gethostname. libsmb2's server/listener path refers to
// it from the same object as client code, even though PicoOS never hosts SMB.
extern "C" int gethostname(char* name, std::size_t length) {
    constexpr char hostname[] = "picoos";
    if (name == nullptr || length == 0U) return -1;
    std::size_t index = 0U;
    while (index + 1U < length && hostname[index] != '\0') {
        name[index] = hostname[index];
        ++index;
    }
    name[index] = '\0';
    return 0;
}

namespace calc::app {

bool smb_transport_link_probe(bool execute) {
    if (!execute) return false;

    smb2_context* context = smb2_init_context();
    if (context == nullptr) return false;
    smb2_set_security_mode(context, SMB2_NEGOTIATE_SIGNING_ENABLED);
    smb2_set_user(context, "picoos-proof");
    smb2_set_password(context, "not-a-real-password");

    bool success = false;
    if (smb2_connect_share(context, "192.0.2.1", "proof", "picoos-proof") == 0) {
        smb2dir* directory = smb2_opendir(context, "");
        if (directory != nullptr) {
            while (smb2_readdir(context, directory) != nullptr) {}
            smb2_closedir(context, directory);
        }

        smb2fh* file = smb2_open(context, ".picoos-proof.part", O_WRONLY | O_CREAT);
        if (file != nullptr) {
            std::array<std::uint8_t, 4'096U> buffer{};
            const int written = smb2_write(context, file, buffer.data(), buffer.size());
            const int flushed = smb2_fsync(context, file);
            const int closed = smb2_close(context, file);
            success = written == static_cast<int>(buffer.size()) && flushed == 0 &&
                      closed == 0 &&
                      smb2_rename(context, ".picoos-proof.part", "picoos-proof.bin") == 0;
            file = success ? smb2_open(context, "picoos-proof.bin", O_RDONLY) : nullptr;
            if (file != nullptr) {
                const int read = smb2_read(context, file, buffer.data(), buffer.size());
                const int read_closed = smb2_close(context, file);
                success = read == static_cast<int>(buffer.size()) && read_closed == 0;
            } else {
                success = false;
            }
            if (success) static_cast<void>(smb2_unlink(context, "picoos-proof.bin"));
        }
        static_cast<void>(smb2_disconnect_share(context));
    }
    smb2_destroy_context(context);
    return success;
}

}  // namespace calc::app
