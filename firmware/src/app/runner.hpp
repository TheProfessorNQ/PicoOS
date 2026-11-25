#ifndef CALC_FIRMWARE_APP_RUNNER_HPP
#define CALC_FIRMWARE_APP_RUNNER_HPP

#include "app/loader.hpp"

#include <calc/api.h>
#include <calc/application_memory.hpp>

namespace calc::app {

enum class RunStatus {
    returned,
    invalid_preparation,
    invalid_api,
    cleanup_failed,
};

struct RunResult {
    RunStatus status{RunStatus::invalid_preparation};
    CalcResult application_result{CALC_ERROR_INVALID_ARGUMENT};
};

struct ShellRestoration {
    void* context{};
    bool (*restore)(void* context){};
};

class Runner final {
public:
    [[nodiscard]] RunResult run(const PrepareResult& prepared, const CalcApi* api,
                                capp::ApplicationMemory memory,
                                std::uint32_t launch_flags = CALC_LAUNCH_FLAG_NONE,
                                ShellRestoration restoration = {});
};

}  // namespace calc::app

#endif
