#ifndef CALC_FIRMWARE_APP_PRINTER_STORE_HPP
#define CALC_FIRMWARE_APP_PRINTER_STORE_HPP

#include <calc/printer_manager.hpp>

namespace calc::app {

// FAT32-backed, atomic store for the OS-owned printer catalog. The manager
// retains policy and validation; this adapter only supplies durable bytes.
class PrinterStore final {
public:
    [[nodiscard]] print::CatalogStore catalog_store();

private:
    static CalcResult load(void* context, void* destination, std::size_t capacity,
                           std::size_t& bytes_read);
    static CalcResult replace(void* context, const void* data, std::size_t size);
};

}  // namespace calc::app

#endif
