#include <calc/network_config.hpp>

#include <cstdlib>
#include <iostream>
#include <span>
#include <string_view>

namespace {
void require(const bool condition, const char* message) {
    if (!condition) {
        std::cerr << "FAIL: " << message << '\n';
        std::exit(1);
    }
}

calc::network::ConfigError parse(const std::string_view text, calc::network::Config& config) {
    return calc::network::parse_config(std::span<const char>(text.data(), text.size()), config);
}
}

int main() {
    calc::network::Config config;
    require(parse("# PicoOS Wi-Fi\r\nssid=My Network\r\npassword=secret\r\n", config) ==
                calc::network::ConfigError::none &&
                std::string_view(config.ssid.data()) == "My Network" &&
                std::string_view(config.password.data()) == "secret" &&
                std::string_view(config.ntp_server.data()) == "pool.ntp.org",
            "valid config and default NTP server");
    require(parse("ssid=open\npassword=\nntp_server=time.example.net\n", config) ==
                calc::network::ConfigError::none && config.password[0] == '\0',
            "open network and custom server");
    require(parse("ssid=wifi\npassword=wifi-pass\n"
                  "smb_server=nas.example.net\n"
                  "smb_share=Exports\n"
                  "smb_user=picoos\n"
                  "smb_password=share-pass\n"
                  "smb_domain=WORKGROUP\n"
                  "smb_root=Reports/Shop A\n",
                  config) == calc::network::ConfigError::none && config.smb_enabled() &&
                std::string_view(config.smb_server.data()) == "nas.example.net" &&
                std::string_view(config.smb_share.data()) == "Exports" &&
                std::string_view(config.smb_user.data()) == "picoos" &&
                std::string_view(config.smb_root.data()) == "Reports/Shop A",
            "complete optional SMB destination accepted");
    require(parse("ssid=wifi\nsmb_server=nas\nsmb_share=Exports\n", config) ==
                calc::network::ConfigError::incomplete_smb,
            "partial SMB destination rejected");
    require(parse("ssid=wifi\nsmb_server=nas\nsmb_share=Exports\nsmb_user=picoos\n"
                  "smb_root=../private\n",
                  config) == calc::network::ConfigError::invalid_value,
            "SMB root traversal rejected");
    require(parse("ssid=wifi\nsmb_server=nas\nsmb_share=bad/share\nsmb_user=picoos\n",
                  config) == calc::network::ConfigError::invalid_value,
            "SMB share is a name rather than a path");
    require(parse("password=x\n", config) == calc::network::ConfigError::missing_ssid,
            "SSID required");
    require(parse("ssid=a\nssid=b\n", config) == calc::network::ConfigError::duplicate_key,
            "duplicate rejected");
    require(parse("ssid=a\nwat=b\n", config) == calc::network::ConfigError::unknown_key,
            "unknown key rejected");
    require(parse("ssid=bad\tname\n", config) == calc::network::ConfigError::invalid_value,
            "control character rejected");
    std::cout << "network configuration tests passed\n";
    return 0;
}
