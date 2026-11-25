#include "hal/application_flash.hpp"

#include "app/flash_store.hpp"

#include <hardware/flash.h>
#include <hardware/regs/addressmap.h>
#include <pico/error.h>
#include <pico/flash.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <span>

namespace calc::hal {
namespace {

enum class MutationKind {
    erase,
    program,
};

struct Mutation {
    MutationKind kind{};
    std::uint32_t offset{};
    std::uint32_t size{};
    const std::uint8_t* data{};
};

void perform_mutation(void* context) {
    const auto& mutation = *static_cast<const Mutation*>(context);
    if (mutation.kind == MutationKind::erase) {
        flash_range_erase(mutation.offset, mutation.size);
    } else {
        flash_range_program(mutation.offset, mutation.data, mutation.size);
    }
}

bool range_inside_managed_store(const std::uint32_t offset, const std::size_t size) {
    const bool metadata = offset >= app::flash_store_metadata_offset &&
        offset <= app::flash_store_metadata_offset + app::flash_store_metadata_size &&
        size <= app::flash_store_metadata_offset + app::flash_store_metadata_size - offset;
    const bool payload = offset >= app::cache_xip_flash_offset &&
        offset <= PICO_FLASH_SIZE_BYTES && size <= PICO_FLASH_SIZE_BYTES - offset;
    return metadata || payload;
}

}  // namespace

app::CacheStorage ApplicationFlash::storage() {
    return {this, PICO_FLASH_SIZE_BYTES, erase, program, read};
}

bool ApplicationFlash::erase(void*, const std::uint32_t offset, const std::uint32_t size) {
    if (!range_inside_managed_store(offset, size) || offset % FLASH_SECTOR_SIZE != 0U ||
        size == 0U || size % FLASH_SECTOR_SIZE != 0U) {
        return false;
    }
    Mutation mutation{MutationKind::erase, offset, size, nullptr};
    return flash_safe_execute(perform_mutation, &mutation, UINT32_MAX) == PICO_OK;
}

bool ApplicationFlash::program(void*, const std::uint32_t offset,
                               const std::span<const std::uint8_t> bytes) {
    if (!range_inside_managed_store(offset, bytes.size()) || offset % FLASH_PAGE_SIZE != 0U ||
        bytes.empty() || bytes.size() % FLASH_PAGE_SIZE != 0U) {
        return false;
    }
    Mutation mutation{MutationKind::program, offset, static_cast<std::uint32_t>(bytes.size()),
                      bytes.data()};
    return flash_safe_execute(perform_mutation, &mutation, UINT32_MAX) == PICO_OK;
}

bool ApplicationFlash::read(void*, const std::uint32_t offset,
                            const std::span<std::uint8_t> bytes) {
    if (!range_inside_managed_store(offset, bytes.size())) {
        return false;
    }
    const auto* source = reinterpret_cast<const std::uint8_t*>(XIP_BASE + offset);
    std::copy_n(source, bytes.size(), bytes.begin());
    return true;
}

}  // namespace calc::hal
