#ifndef CALC_IDENTITY_AUDIT_HPP
#define CALC_IDENTITY_AUDIT_HPP

#include <array>
#include <cstddef>
#include <cstdint>

namespace calc::identity {

constexpr std::size_t application_id_size = 16U;
constexpr std::size_t maximum_packages = 128U;
constexpr std::size_t maximum_duplicate_ids = 32U;

using ApplicationId = std::array<std::uint8_t, application_id_size>;

class Audit final {
public:
    void reset();
    [[nodiscard]] bool observe(const ApplicationId& id);
    void mark_incomplete();

    [[nodiscard]] bool complete() const { return complete_; }
    [[nodiscard]] bool duplicate(const ApplicationId& id) const;
    [[nodiscard]] std::size_t package_count() const { return package_count_; }
    [[nodiscard]] std::size_t duplicate_count() const { return duplicate_count_; }

private:
    std::array<ApplicationId, maximum_packages> seen_{};
    std::array<ApplicationId, maximum_duplicate_ids> duplicates_{};
    std::size_t package_count_{};
    std::size_t duplicate_count_{};
    bool complete_{true};
};

}  // namespace calc::identity

#endif
