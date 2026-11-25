#include <calc/identity_audit.hpp>

#include <cstdlib>
#include <iostream>

namespace {
void require(const bool condition, const char* message) {
    if (!condition) {
        std::cerr << "FAIL: " << message << '\n';
        std::exit(1);
    }
}

calc::identity::ApplicationId id(const std::uint16_t value) {
    calc::identity::ApplicationId result{};
    result[0] = static_cast<std::uint8_t>(value & 0xffU);
    result[1] = static_cast<std::uint8_t>(value >> 8U);
    return result;
}
}

int main() {
    calc::identity::Audit audit;
    require(audit.complete() && audit.package_count() == 0U, "empty audit is complete");
    require(audit.observe(id(1U)) && audit.observe(id(2U)), "unique IDs accepted");
    require(!audit.duplicate(id(1U)), "unique ID is not duplicate");
    require(audit.observe(id(1U)) && audit.duplicate(id(1U)), "duplicate is recorded");
    require(audit.package_count() == 2U && audit.duplicate_count() == 1U,
            "counts represent unique and duplicate IDs");
    require(audit.observe(id(1U)) && audit.duplicate_count() == 1U,
            "third copy does not duplicate duplicate record");

    audit.reset();
    for (std::size_t index = 0U; index < calc::identity::maximum_packages; ++index)
        require(audit.observe(id(static_cast<std::uint16_t>(index + 1U))),
                "bounded registry accepts documented maximum");
    require(!audit.observe(id(500U)) && !audit.complete(), "registry overflow fails closed");

    audit.reset();
    require(!audit.observe({}) && !audit.complete(), "zero identity fails closed");
    audit.reset();
    audit.mark_incomplete();
    require(!audit.complete(), "filesystem traversal can mark incomplete");
    std::cout << "identity audit tests passed\n";
    return 0;
}
