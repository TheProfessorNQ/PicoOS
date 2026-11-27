#include <calc/resource_service.hpp>
#include <calc/resource_layout.hpp>

#include <algorithm>
#include <array>
#include <cstring>
#include <limits>
#include <new>

namespace calc::resources {
namespace {

std::uint16_t read_u16(const std::span<const std::uint8_t> bytes,
                       const std::size_t offset) {
    return static_cast<std::uint16_t>(bytes[offset]) |
           static_cast<std::uint16_t>(static_cast<std::uint16_t>(bytes[offset + 1U]) << 8U);
}

std::uint32_t read_u32(const std::span<const std::uint8_t> bytes,
                       const std::size_t offset) {
    return static_cast<std::uint32_t>(bytes[offset]) |
           (static_cast<std::uint32_t>(bytes[offset + 1U]) << 8U) |
           (static_cast<std::uint32_t>(bytes[offset + 2U]) << 16U) |
           (static_cast<std::uint32_t>(bytes[offset + 3U]) << 24U);
}

CalcResourceHandle make_handle(const std::size_t index, const std::uint16_t generation) {
    return (static_cast<std::uint32_t>(generation) << 8U) |
           static_cast<std::uint32_t>(index + 1U);
}

}  // namespace

Service::Service() {
    api_ = {static_cast<std::uint32_t>(sizeof(CalcResourcesApi)), this,
            open, size, read_at, close};
}

CalcResult Service::begin(const capp::PackageSource source,
                          const capp::ValidatedPackage& package) {
    reset();
    if (source.read == nullptr || source.size != package.file_size ||
        package.format_minor != CALC_CAPP_RESOURCE_FORMAT || package.resource_count == 0U ||
        package.resource_count > CALC_CAPP_MAX_RESOURCES_V0 ||
        package.resource_entry_size != CALC_CAPP_RESOURCE_ENTRY_SIZE_V0 ||
        !capp::valid_resource_layout(package.resource_payload_offset, package.hash_offset))
        return CALC_ERROR_INVALID_ARGUMENT;
    cached_bytes_.reset(new (std::nothrow) Chunk);
    source_ = source;
    package_ = package;
    active_ = true;
    return CALC_OK;
}

void Service::reset() {
    cached_bytes_.reset();
    cached_chunk_ = no_chunk;
    source_ = {};
    package_ = {};
    slots_ = {};
    active_ = false;
    ++next_generation_;
    if (next_generation_ == 0U) next_generation_ = 1U;
}

Service& Service::self(void* context) { return *static_cast<Service*>(context); }

CalcResult Service::open(void* context, const char* name, const std::size_t name_length,
                         CalcResourceHandle* handle) {
    if (context == nullptr || handle == nullptr || name == nullptr || name_length == 0U ||
        name_length > CALC_CAPP_RESOURCE_NAME_BYTES_V0)
        return CALC_ERROR_INVALID_ARGUMENT;
    *handle = CALC_INVALID_RESOURCE_HANDLE;
    auto& service = self(context);
    if (!service.active_) return CALC_ERROR_INVALID_STATE;
    const auto free_slot = std::find_if(service.slots_.begin(), service.slots_.end(),
                                        [](const Slot& slot) { return !slot.open; });
    if (free_slot == service.slots_.end()) return CALC_ERROR_OUT_OF_MEMORY;

    std::array<std::uint8_t, CALC_CAPP_RESOURCE_ENTRY_SIZE_V0> entry{};
    for (std::uint32_t index = 0U; index < service.package_.resource_count; ++index) {
        if (!service.read(service.package_.resource_table_offset +
                              index * CALC_CAPP_RESOURCE_ENTRY_SIZE_V0, entry))
            return CALC_ERROR_IO;
        const std::uint16_t stored_length = read_u16(entry, 0U);
        if (stored_length != name_length ||
            std::memcmp(entry.data() + 16U, name, name_length) != 0) continue;
        free_slot->file_offset = read_u32(entry, 4U);
        free_slot->file_size = read_u32(entry, 8U);
        if (free_slot->file_offset < service.package_.resource_payload_offset ||
            free_slot->file_offset > service.package_.hash_offset ||
            free_slot->file_size > service.package_.hash_offset - free_slot->file_offset)
            return CALC_ERROR_IO;
        free_slot->generation = service.next_generation_++;
        if (service.next_generation_ == 0U) service.next_generation_ = 1U;
        free_slot->open = true;
        const std::size_t slot_index = static_cast<std::size_t>(free_slot - service.slots_.begin());
        *handle = make_handle(slot_index, free_slot->generation);
        return CALC_OK;
    }
    return CALC_ERROR_NOT_FOUND;
}

CalcResult Service::size(void* context, const CalcResourceHandle handle,
                         std::uint64_t* size) {
    if (context == nullptr || size == nullptr) return CALC_ERROR_INVALID_ARGUMENT;
    *size = 0U;
    Slot* slot = self(context).find(handle);
    if (slot == nullptr) return CALC_ERROR_INVALID_ARGUMENT;
    *size = slot->file_size;
    return CALC_OK;
}

CalcResult Service::read_at(void* context, const CalcResourceHandle handle,
                            const std::uint64_t offset, void* destination,
                            const std::size_t capacity, std::size_t* bytes_read) {
    if (context == nullptr || bytes_read == nullptr ||
        (destination == nullptr && capacity != 0U) ||
        capacity > CALC_RESOURCE_MAX_READ_BYTES)
        return CALC_ERROR_INVALID_ARGUMENT;
    *bytes_read = 0U;
    auto& service = self(context);
    Slot* slot = service.find(handle);
    if (slot == nullptr || offset > slot->file_size) return CALC_ERROR_INVALID_ARGUMENT;
    const std::size_t count = std::min<std::size_t>(
        capacity, static_cast<std::size_t>(slot->file_size - offset));
    if (count == 0U) return CALC_OK;
    const auto payload = service.package_.resource_payload_offset;
    const auto end = service.package_.hash_offset;
    auto position = slot->file_offset + static_cast<std::uint32_t>(offset);
    auto output = std::span(static_cast<std::uint8_t*>(destination), count);
    // Resource reads still work with the original stack scratch if the heap is full.
    Chunk scratch;
    auto &buffer = service.cached_bytes_ ? *service.cached_bytes_ : scratch;
    std::size_t copied = 0;
    while (copied < count) {
        const auto number = (position - payload) / CALC_CAPP_RESOURCE_CHUNK_BYTES;
        const auto start = payload + number * CALC_CAPP_RESOURCE_CHUNK_BYTES;
        const auto chunk = std::span(buffer).first(std::min<std::uint32_t>(CALC_CAPP_RESOURCE_CHUNK_BYTES, end - start));
        if (service.cached_chunk_ != number) {
            // A failed read can partially overwrite the previous block.
            service.cached_chunk_ = no_chunk;
            if (!capp::read_resource_chunk(service.source_, service.package_, number, chunk)) {
                std::fill_n(output.begin(), copied, std::uint8_t{});
                return CALC_ERROR_IO;
            }
            if (service.cached_bytes_) service.cached_chunk_ = number;
        }
        const auto part = chunk.subspan(position - start);
        const auto take = std::min(part.size(), count - copied);
        std::copy_n(part.begin(), take, output.begin() + copied);
        copied += take;
        position += static_cast<std::uint32_t>(take);
    }
    *bytes_read = count;
    return CALC_OK;
}

CalcResult Service::close(void* context, const CalcResourceHandle handle) {
    if (context == nullptr) return CALC_ERROR_INVALID_ARGUMENT;
    Slot* slot = self(context).find(handle);
    if (slot == nullptr) return CALC_ERROR_INVALID_ARGUMENT;
    *slot = {};
    return CALC_OK;
}

Service::Slot* Service::find(const CalcResourceHandle handle) {
    if (!active_ || handle == CALC_INVALID_RESOURCE_HANDLE) return nullptr;
    const std::uint32_t encoded_index = handle & 0xffU;
    if (encoded_index == 0U || encoded_index > slots_.size()) return nullptr;
    Slot& slot = slots_[encoded_index - 1U];
    const std::uint16_t generation = static_cast<std::uint16_t>(handle >> 8U);
    return slot.open && slot.generation == generation ? &slot : nullptr;
}

bool Service::read(const std::uint32_t offset,
                   const std::span<std::uint8_t> destination) const {
    return active_ && source_.read != nullptr && offset <= source_.size &&
           destination.size() <= source_.size - offset &&
           source_.read(source_.context, offset, destination);
}

}  // namespace calc::resources
