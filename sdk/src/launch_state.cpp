#include <calc/launch_state.hpp>

namespace calc::lifecycle {

bool LaunchState::begin() {
    if (phase_ != Phase::idle) {
        return false;
    }
    phase_ = Phase::validating;
    return true;
}

bool LaunchState::validated(const bool reusable_cache) {
    if (phase_ != Phase::validating) {
        return false;
    }
    phase_ = reusable_cache ? Phase::initializing : Phase::installing;
    return true;
}

bool LaunchState::installed() {
    if (phase_ != Phase::installing) {
        return false;
    }
    phase_ = Phase::initializing;
    return true;
}

bool LaunchState::initialized() {
    if (phase_ != Phase::initializing) {
        return false;
    }
    phase_ = Phase::ready;
    return true;
}

bool LaunchState::started() {
    if (phase_ != Phase::ready) {
        return false;
    }
    phase_ = Phase::running;
    return true;
}

bool LaunchState::returned(const CalcResult result) {
    if (phase_ != Phase::running) {
        return false;
    }
    application_result_ = result;
    phase_ = Phase::restoring;
    return true;
}

bool LaunchState::restored() {
    if (phase_ != Phase::restoring) {
        return false;
    }
    phase_ = Phase::finished;
    return true;
}

bool LaunchState::fail(const Failure failure) {
    if (failure == Failure::none || phase_ == Phase::idle || phase_ == Phase::finished ||
        phase_ == Phase::failed) {
        return false;
    }
    failure_ = failure;
    phase_ = Phase::failed;
    return true;
}

bool LaunchState::reset() {
    if (phase_ != Phase::finished && phase_ != Phase::failed) {
        return false;
    }
    phase_ = Phase::idle;
    failure_ = Failure::none;
    application_result_ = CALC_OK;
    return true;
}

}  // namespace calc::lifecycle
