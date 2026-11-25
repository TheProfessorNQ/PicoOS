#include <calc/launch_state.hpp>

#include <cstdlib>
#include <iostream>

namespace {

void require(const bool condition, const char* message) {
    if (!condition) {
        std::cerr << "FAIL: " << message << '\n';
        std::exit(1);
    }
}

void normal_install_path() {
    calc::lifecycle::LaunchState state;
    require(state.phase() == calc::lifecycle::Phase::idle, "new launch is idle");
    require(state.begin(), "begin validation");
    require(state.validated(false), "validated package needs install");
    require(state.phase() == calc::lifecycle::Phase::installing, "install phase");
    require(state.installed(), "install completes");
    require(state.initialized(), "memory initializes");
    require(state.started(), "application starts");
    require(state.returned(CALC_ERROR_IO), "application returns");
    require(state.phase() == calc::lifecycle::Phase::restoring, "restoration phase");
    require(state.application_result() == CALC_ERROR_IO, "app result retained");
    require(state.restored(), "shell restores");
    require(state.phase() == calc::lifecycle::Phase::finished, "launch finishes");
    require(state.reset(), "finished state resets");
}

void cache_reuse_path() {
    calc::lifecycle::LaunchState state;
    require(state.begin(), "begin reuse path");
    require(state.validated(true), "validated cache reuse");
    require(state.phase() == calc::lifecycle::Phase::initializing, "reuse skips install");
    require(state.initialized() && state.started(), "reuse reaches running");
    require(state.returned(CALC_OK) && state.restored(), "reuse returns cleanly");
}

void failure_and_illegal_transitions() {
    calc::lifecycle::LaunchState state;
    require(!state.started(), "cannot start from idle");
    require(!state.fail(calc::lifecycle::Failure::validation), "idle cannot fail");
    require(state.begin(), "begin failure path");
    require(!state.installed(), "cannot install before validation");
    require(state.fail(calc::lifecycle::Failure::validation), "record validation failure");
    require(state.phase() == calc::lifecycle::Phase::failed, "failed phase");
    require(state.failure() == calc::lifecycle::Failure::validation, "failure retained");
    require(!state.begin(), "failed state cannot restart without reset");
    require(state.reset(), "failed state resets");
    require(state.failure() == calc::lifecycle::Failure::none, "reset clears failure");
    require(!state.reset(), "idle reset rejected");
}

}  // namespace

int main() {
    normal_install_path();
    cache_reuse_path();
    failure_and_illegal_transitions();
    std::cout << "launch state tests passed\n";
    return 0;
}
