#ifndef CALC_PRINTER_MANAGER_HPP
#define CALC_PRINTER_MANAGER_HPP

#include <calc/printer.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>

namespace calc::print {

struct CatalogStore {
    void* context{};
    CalcResult (*load)(void* context, void* destination, std::size_t capacity,
                       std::size_t& bytes_read){};
    CalcResult (*replace)(void* context, const void* data, std::size_t size){};
};

enum class ManagerState {
    uninitialized,
    empty,
    loaded,
    corrupt,
    io_error,
};

// Owns the durable printer catalog. Every mutation is encoded and atomically
// replaced before it becomes visible through catalog(), so a failed write never
// leaves the running system ahead of what will be restored after a reboot.
class Manager final {
public:
    CalcResult begin(const CatalogStore& store);

    [[nodiscard]] ManagerState state() const { return state_; }
    [[nodiscard]] CatalogError catalog_error() const { return catalog_error_; }
    [[nodiscard]] const Catalog& catalog() const { return catalog_; }

    CalcResult merge(const Profile& observation, std::size_t& index);
    CalcResult make_default(std::size_t index);
    CalcResult clear_default();
    CalcResult set_display_name(std::size_t index, std::string_view name);
    CalcResult set_preferred_language(std::size_t index, Language language);
    CalcResult set_default_paper(std::size_t index, std::uint32_t paper);
    CalcResult remove(std::size_t index);

    // Explicit recovery operation. Corrupt data is never overwritten merely by
    // loading it; a caller must deliberately reset the catalog.
    CalcResult reset();

private:
    [[nodiscard]] bool ready() const;
    CalcResult commit();

    CatalogStore store_{};
    Catalog catalog_{};
    Catalog candidate_{};
    std::array<std::uint8_t, encoded_catalog_size> encoded_{};
    ManagerState state_{ManagerState::uninitialized};
    CatalogError catalog_error_{CatalogError::none};
};

}  // namespace calc::print

#endif
