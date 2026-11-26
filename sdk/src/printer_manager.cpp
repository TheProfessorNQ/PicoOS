#include <calc/printer_manager.hpp>

#include <algorithm>

namespace calc::print {
namespace {

template <std::size_t Size>
bool assign_text(std::array<char, Size>& destination, const std::string_view value) {
    if (value.empty() || value.size() >= Size) return false;
    destination.fill('\0');
    std::copy(value.begin(), value.end(), destination.begin());
    return true;
}

bool single_known_paper(const std::uint32_t paper) {
    constexpr std::uint32_t known = paper_letter | paper_legal | paper_a4;
    return paper != paper_none && (paper & (paper - 1U)) == 0U &&
           (paper & ~known) == 0U;
}

bool known_language(const Language language) {
    return language == Language::automatic || language == Language::pdf ||
           language == Language::postscript || language == Language::pcl5e ||
           language == Language::plain_text || language == Language::pwg_raster;
}

}  // namespace

bool Manager::ready() const {
    return state_ == ManagerState::empty || state_ == ManagerState::loaded;
}

CalcResult Manager::begin(const CatalogStore& store) {
    store_ = store;
    catalog_ = {};
    candidate_ = {};
    encoded_.fill(0U);
    catalog_error_ = CatalogError::none;
    state_ = ManagerState::uninitialized;
    if (store_.load == nullptr || store_.replace == nullptr)
        return CALC_ERROR_INVALID_ARGUMENT;

    std::size_t bytes_read{};
    const CalcResult load_result =
        store_.load(store_.context, encoded_.data(), encoded_.size(), bytes_read);
    if (load_result == CALC_ERROR_NOT_FOUND) {
        state_ = ManagerState::empty;
        return CALC_OK;
    }
    if (load_result != CALC_OK) {
        state_ = ManagerState::io_error;
        return load_result;
    }
    if (bytes_read != encoded_.size()) {
        catalog_error_ = CatalogError::size;
        state_ = ManagerState::corrupt;
        return CALC_ERROR_IO;
    }

    catalog_error_ = decode(encoded_, catalog_);
    if (catalog_error_ != CatalogError::none) {
        catalog_ = {};
        state_ = ManagerState::corrupt;
        return CALC_ERROR_IO;
    }
    state_ = catalog_.count == 0U ? ManagerState::empty : ManagerState::loaded;
    return CALC_OK;
}

CalcResult Manager::commit() {
    if (!encode_into(candidate_, encoded_)) return CALC_ERROR_INVALID_ARGUMENT;
    const CalcResult result =
        store_.replace(store_.context, encoded_.data(), encoded_.size());
    if (result != CALC_OK) return result;
    catalog_ = candidate_;
    catalog_error_ = CatalogError::none;
    state_ = catalog_.count == 0U ? ManagerState::empty : ManagerState::loaded;
    return CALC_OK;
}

CalcResult Manager::merge(const Profile& observation, std::size_t& index) {
    if (!ready()) return CALC_ERROR_INVALID_STATE;
    candidate_ = catalog_;
    const CalcResult result = merge_discovery(candidate_, observation, index);
    return result == CALC_OK ? commit() : result;
}

CalcResult Manager::make_default(const std::size_t index) {
    if (!ready()) return CALC_ERROR_INVALID_STATE;
    candidate_ = catalog_;
    const CalcResult result = set_default(candidate_, index);
    return result == CALC_OK ? commit() : result;
}

CalcResult Manager::clear_default() {
    if (!ready()) return CALC_ERROR_INVALID_STATE;
    candidate_ = catalog_;
    if (!candidate_.has_default) return CALC_OK;
    candidate_.has_default = false;
    candidate_.default_index = 0U;
    ++candidate_.sequence;
    return commit();
}

CalcResult Manager::set_display_name(const std::size_t index,
                                     const std::string_view name) {
    if (!ready()) return CALC_ERROR_INVALID_STATE;
    if (index >= catalog_.count) return CALC_ERROR_INVALID_ARGUMENT;
    candidate_ = catalog_;
    Profile& profile = candidate_.profiles[index];
    if (!assign_text(profile.display_name, name)) return CALC_ERROR_INVALID_ARGUMENT;
    profile.flags |= profile_user_name;
    if (!valid(profile)) return CALC_ERROR_INVALID_ARGUMENT;
    ++candidate_.sequence;
    return commit();
}

CalcResult Manager::set_preferred_language(const std::size_t index,
                                           const Language language) {
    if (!ready()) return CALC_ERROR_INVALID_STATE;
    if (index >= catalog_.count) return CALC_ERROR_INVALID_ARGUMENT;
    if (!known_language(language)) return CALC_ERROR_INVALID_ARGUMENT;
    candidate_ = catalog_;
    Profile& profile = candidate_.profiles[index];
    if (language == Language::automatic) {
        profile.preferred_language = Language::automatic;
        profile.flags &= ~profile_user_language;
    } else {
        if ((profile.languages & language_bit(language)) == 0U)
            return CALC_ERROR_UNSUPPORTED;
        profile.preferred_language = language;
        profile.flags |= profile_user_language;
    }
    if (!valid(profile)) return CALC_ERROR_INVALID_ARGUMENT;
    ++candidate_.sequence;
    return commit();
}

CalcResult Manager::set_default_paper(const std::size_t index,
                                      const std::uint32_t paper) {
    if (!ready()) return CALC_ERROR_INVALID_STATE;
    if (index >= catalog_.count) return CALC_ERROR_INVALID_ARGUMENT;
    candidate_ = catalog_;
    Profile& profile = candidate_.profiles[index];
    if (paper == paper_none) {
        profile.default_paper = paper_none;
        profile.flags &= ~profile_user_paper;
    } else {
        if (!single_known_paper(paper)) return CALC_ERROR_INVALID_ARGUMENT;
        if ((profile.paper_sizes & paper) == 0U) return CALC_ERROR_UNSUPPORTED;
        profile.default_paper = paper;
        profile.flags |= profile_user_paper;
    }
    if (!valid(profile)) return CALC_ERROR_INVALID_ARGUMENT;
    ++candidate_.sequence;
    return commit();
}

CalcResult Manager::remove(const std::size_t index) {
    if (!ready()) return CALC_ERROR_INVALID_STATE;
    if (index >= catalog_.count) return CALC_ERROR_INVALID_ARGUMENT;
    candidate_ = catalog_;
    for (std::size_t position = index + 1U; position < candidate_.count; ++position)
        candidate_.profiles[position - 1U] = candidate_.profiles[position];
    candidate_.profiles[candidate_.count - 1U] = {};
    --candidate_.count;
    if (candidate_.has_default) {
        if (candidate_.default_index == index) {
            candidate_.has_default = false;
            candidate_.default_index = 0U;
        } else if (candidate_.default_index > index) {
            --candidate_.default_index;
        }
    }
    ++candidate_.sequence;
    return commit();
}

CalcResult Manager::reset() {
    if (store_.load == nullptr || store_.replace == nullptr)
        return CALC_ERROR_INVALID_STATE;
    candidate_ = {};
    candidate_.sequence = catalog_.sequence + 1U;
    return commit();
}

}  // namespace calc::print
