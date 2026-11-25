#ifndef CALC_FIRMWARE_APP_SHARE_STORE_HPP
#define CALC_FIRMWARE_APP_SHARE_STORE_HPP

#include <calc/share_catalog.hpp>

namespace calc::app {

class ShareStore final {
public:
    [[nodiscard]] shares::CatalogStore catalog_store();

private:
    static CalcResult load(void* context, void* destination, std::size_t capacity,
                           std::size_t& bytes_read);
    static CalcResult replace(void* context, const void* data, std::size_t size);
};

}  // namespace calc::app

#endif
