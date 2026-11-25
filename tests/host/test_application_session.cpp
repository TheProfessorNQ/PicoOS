#include "app/application_session.hpp"

#include <array>
#include <cstdlib>
#include <iostream>
#include <string>

namespace {
void require(bool value, const char* message) {
    if (!value) { std::cerr << "FAIL: " << message << '\n'; std::exit(1); }
}
struct Package { std::array<std::uint8_t, 16U> application_id{}; };
struct Files {
    std::string& order;
    bool active{};
    CalcResult result{CALC_OK};
    CalcResult close_result{CALC_OK};
    std::uint8_t owner{};
    CalcResult begin(const std::uint8_t* id) {
        order += 'F'; owner = id[0]; active = true; return result;
    }
    CalcResult end() { order += 'E'; active = false; owner = 0U; return close_result; }
};
struct Services {
    Files& files;
    bool resource_active{};
    CalcResult result{CALC_OK};
    bool restore_result{true};
    CalcResult begin_package_resources(const Package& package) {
        require(files.active && files.owner == package.application_id[0],
                "files scoped to validated identity before resource bind");
        files.order += 'R'; resource_active = true; return result;
    }
    bool restore_after_application() {
        require(!resource_active || files.active, "service cleanup runs before private files close");
        files.order += 'S'; resource_active = false; return restore_result;
    }
};
}

int main() {
    std::string order;
    Files files{order};
    Services services{files};
    Package package; package.application_id[0] = 42U;
    {
        calc::app::ApplicationSession session(files, services);
        require(session.prepare_for_loading() && session.prepare_for_loading() && order=="SE",
                "loader preflight closes prior services/files exactly once before memory replacement");
        require(session.begin(package) == CALC_OK, "bind before entry");
        require(files.active && services.resource_active, "app sees both active services");
        require(session.begin(package) == CALC_ERROR_INVALID_STATE,
                "do not rebind active session");
        require(session.restore(), "runner restoration succeeds");
        require(!files.active && !services.resource_active, "no service remains after return");
        require(session.restore(), "repeated restoration is harmless");
    }
    require(order == "SEFRSE", "preflight then runner callback and destructor clean exactly once");
    order.clear();
    { // Runner pre-entry rejection / any ordinary early return.
        calc::app::ApplicationSession session(files, services);
        package.application_id[0] = 7U;
        require(session.begin(package) == CALC_OK, "second app binds its own identity");
    }
    require(order == "SEFRSE" && !files.active, "early return closes both owners");
    order.clear(); files.result = CALC_ERROR_IO;
    {
        calc::app::ApplicationSession session(files, services);
        require(session.begin(package) == CALC_ERROR_IO, "file error propagated");
    }
    require(order == "SEFSE", "file setup failure skips resources and unwinds partial state");
    order.clear(); files.result = CALC_OK; services.result = CALC_ERROR_INVALID_STATE;
    {
        calc::app::ApplicationSession session(files, services);
        require(session.begin(package) == CALC_ERROR_INVALID_STATE,
                "resource seal/binding failure blocks launch");
    }
    require(order == "SEFRSE" && !services.resource_active, "resource failure cleans partial binding");
    order.clear(); services.result = CALC_OK;
    {
        calc::app::ApplicationSession session(files, services);
        require(session.begin(package) == CALC_OK, "cleanup failure setup");
        services.restore_result = false;
        require(!session.restore(), "runner can report cleanup failure");
        require(!session.restore(), "repeated restore cannot hide earlier failure");
    }
    require(order == "SEFRS" && files.active, "dependent service retains private files on cleanup failure");
    order.clear();
    {
        calc::app::ApplicationSession session(files, services);
        require(session.begin(package) == CALC_ERROR_IO,
                "unresolved cleanup refuses another app before changing its file scope");
    }
    require(order == "S" && files.active, "failed preflight does not discard previous owner");
    order.clear(); services.restore_result = true; files.close_result = CALC_ERROR_IO;
    {
        calc::app::ApplicationSession session(files, services);
        require(!session.prepare_for_loading(),"failed prior file close blocks loader before overwriting RAM");
    }
    require(order=="SE","failed preflight does not bind new resources");
    order.clear();files.close_result=CALC_OK;
    {
        calc::app::ApplicationSession session(files, services);
        require(session.begin(package) == CALC_OK, "file close failure setup");
        files.close_result=CALC_ERROR_IO;
        require(!session.restore() && !session.restore(), "file flush/close failure blocks successful cleanup");
    }
    require(order == "SEFRSE", "failed cleanup remains bounded and is not silently retried by destructor");
    std::cout << "application service session tests passed\n";
}
