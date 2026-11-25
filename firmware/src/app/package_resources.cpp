#include "app/package_resources.hpp"

namespace calc::app {

CalcResult PackageResources::begin() {
    if (!file_.is_open()) return CALC_ERROR_INVALID_STATE;
    file_.finish_loading();
    return service_.begin(file_.package_source(), file_.package());
}

bool PackageResources::end() {
    service_.reset();
    return file_.close();
}

}  // namespace calc::app
