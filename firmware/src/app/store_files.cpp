#include "app/files.hpp"
#include "app/store_install.hpp"
namespace calc::app {
void Files::set_store_backend(UsbFileStore &backend) {
    store_backend_ = &backend;
    api_.inventory = store_inventory;
    api_.install = store_install;
}
CalcResult Files::store_inventory(void *ctx, CalcStoreItem *items, std::size_t count) {
    auto &owner = self(ctx);
    if (!owner.active_ || owner.api_.files.struct_size != sizeof(CalcStoreFiles))
        return CALC_ERROR_PERMISSION_DENIED;
    return app_store::inventory(items, count);
}
CalcResult Files::store_install(void *ctx, const uint8_t *id, const char *version, uint32_t size,
                                const uint8_t *sha, uint32_t diagnostic) {
    auto &owner = self(ctx);
    if (!owner.active_ || owner.api_.files.struct_size != sizeof(CalcStoreFiles))
        return CALC_ERROR_PERMISSION_DENIED;
    return app_store::install(*owner.store_backend_, id, version, size, sha, diagnostic);
}
} // namespace calc::app
