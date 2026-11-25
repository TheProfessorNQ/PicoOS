#ifndef CALC_FIRMWARE_APP_PACKAGE_RESOURCES_HPP
#define CALC_FIRMWARE_APP_PACKAGE_RESOURCES_HPP

#include "app/package_file.hpp"

#include <calc/resource_service.hpp>

namespace calc::app {

class PackageResources final {
public:
    PackageFile& file() { return file_; }
    [[nodiscard]] CalcResult begin();
    bool end();
    [[nodiscard]] const CalcResourcesApi* api() const { return service_.api(); }

private:
    PackageFile file_{};
    resources::Service service_{};
};

}  // namespace calc::app

#endif
