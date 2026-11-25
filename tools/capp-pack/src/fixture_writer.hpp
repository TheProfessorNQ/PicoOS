#pragma once

#include <cstdint>
#include <span>
#include <string>
#include <vector>

namespace calc::capp {

enum class LoaderFixture { normal, update, fault, watchdog };
[[nodiscard]] std::vector<std::uint8_t> create_loader_fixture(LoaderFixture variant = LoaderFixture::normal);
[[nodiscard]] std::vector<std::uint8_t> create_resource_fixture(std::string& error);
[[nodiscard]] std::vector<std::uint8_t> create_pin_refresh_fixture(bool updated, std::string& error);
[[nodiscard]] std::vector<std::uint8_t> create_flash_edge_fixture(bool filler, std::string& error);
[[nodiscard]] bool write_file(const std::string& path, std::span<const std::uint8_t> bytes,
                              std::string& error);

}  // namespace calc::capp
