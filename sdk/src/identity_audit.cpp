#include <calc/identity_audit.hpp>

#include <algorithm>

namespace calc::identity {

void Audit::reset() {
    seen_ = {};
    duplicates_ = {};
    package_count_ = 0U;
    duplicate_count_ = 0U;
    complete_ = true;
}

bool Audit::observe(const ApplicationId& id) {
    if (std::all_of(id.begin(), id.end(), [](const std::uint8_t value) { return value == 0U; })) {
        complete_ = false;
        return false;
    }
    const auto seen_end = seen_.begin() + static_cast<std::ptrdiff_t>(package_count_);
    if (std::find(seen_.begin(), seen_end, id) == seen_end) {
        if (package_count_ >= seen_.size()) {
            complete_ = false;
            return false;
        }
        seen_[package_count_++] = id;
        return true;
    }
    const auto duplicate_end = duplicates_.begin() + static_cast<std::ptrdiff_t>(duplicate_count_);
    if (std::find(duplicates_.begin(), duplicate_end, id) != duplicate_end) return true;
    if (duplicate_count_ >= duplicates_.size()) {
        complete_ = false;
        return false;
    }
    duplicates_[duplicate_count_++] = id;
    return true;
}

void Audit::mark_incomplete() {
    complete_ = false;
}

bool Audit::duplicate(const ApplicationId& id) const {
    const auto end = duplicates_.begin() + static_cast<std::ptrdiff_t>(duplicate_count_);
    return std::find(duplicates_.begin(), end, id) != end;
}

}  // namespace calc::identity
