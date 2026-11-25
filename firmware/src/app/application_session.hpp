#ifndef CALC_FIRMWARE_APP_APPLICATION_SESSION_HPP
#define CALC_FIRMWARE_APP_APPLICATION_SESSION_HPP

#include <calc/api.h>

namespace calc::app {

// Shell-owned launch scope. Keep private files alive until document/network
// cleanup finishes, and close package resources before reclaiming app memory.
// Parameterized owners allow the production ordering to be exercised on host.
template <class FileOwner, class ServiceOwner>
class ApplicationSession final {
public:
    ApplicationSession(FileOwner& files, ServiceOwner& services)
        : files_(files), services_(services) {}
    ApplicationSession(const ApplicationSession&) = delete;
    ApplicationSession& operator=(const ApplicationSession&) = delete;
    ~ApplicationSession() { static_cast<void>(restore()); }

    // Must precede Loader::prepare: it may replace app RAM and cached code.
    bool prepare_for_loading() {
        if(active_) return false;
        if(prepared_) return true;
        restored_=services_.restore_after_application() && files_.end()==CALC_OK;
        prepared_=restored_;
        return prepared_;
    }

    template <class Package>
    CalcResult begin(const Package& package) {
        if (active_) return CALC_ERROR_INVALID_STATE;
        // A previous app may have left an exchange close pending. Its file
        // scope must remain alive until dependent services release ownership.
        if (!prepare_for_loading()) return CALC_ERROR_IO;
        prepared_ = false;
        restored_ = true;
        active_ = true; // Also unwind partially initialized owners on failure.
        CalcResult result = files_.begin(package.application_id.data());
        if (result == CALC_OK) result = services_.begin_package_resources(package);
        if (result != CALC_OK) static_cast<void>(restore());
        return result;
    }

    bool restore() {
        if (!active_) return restored_;
        active_ = false;
        const bool restored = services_.restore_after_application();
        const bool files_closed = restored && files_.end() == CALC_OK;
        restored_ = restored && files_closed;
        return restored_;
    }

private:
    FileOwner& files_;
    ServiceOwner& services_;
    bool active_{};
    bool restored_{true};
    bool prepared_{};
};

} // namespace calc::app
#endif
