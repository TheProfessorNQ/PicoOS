#include <calc/buffered_memory_service.hpp>
namespace calc::memory {
BufferedService::BufferedService(expansion::Coordinator& bus) : bank_(bus) {
    api_ = {sizeof(CalcBufferedMemoryApi), this, query, acquire, read, write, release};
}
CalcResult BufferedService::begin(const BufferedBackend& backend) {
    if (active_) return CALC_ERROR_INVALID_STATE;
    const auto restored = end();
    if (restored != CALC_OK) return restored;
    const auto configured = bank_.set_backend(backend);
    if (configured != CALC_OK) return configured;
    backend_ = backend;
    active_ = true;
    return CALC_OK;
}
CalcResult BufferedService::end() { active_ = false; return bank_.reset(); }
CalcResult BufferedService::query(void* p, CalcBufferedMemoryInfo* info) {
    if (p == nullptr || info == nullptr || info->struct_size < sizeof(*info)) return CALC_ERROR_INVALID_ARGUMENT;
    auto& s = *static_cast<BufferedService*>(p);
    *info = {sizeof(*info), CALC_BUFFERED_MEMORY_UNAVAILABLE, 0, 0, CALC_BUFFERED_MEMORY_MAXIMUM_TRANSFER, 0};
    if (!s.active_) return CALC_ERROR_INVALID_STATE;
    return s.bank_.query(*info);
}
CalcResult BufferedService::acquire(void* p, std::uint32_t minimum, std::uint32_t preferred,
                                     CalcBufferedMemoryAllocation* allocation) {
    if (p == nullptr || allocation == nullptr || allocation->struct_size < sizeof(*allocation)) return CALC_ERROR_INVALID_ARGUMENT;
    *allocation = {sizeof(*allocation), 0, 0, 0, 0};
    if (minimum == 0U || (preferred != 0U && preferred < minimum)) return CALC_ERROR_INVALID_ARGUMENT;
    auto& s = *static_cast<BufferedService*>(p);
    if (!s.active_) return CALC_ERROR_INVALID_STATE;
    // A new allocation request explicitly retries a previously closed failed
    // provider. Rebinding refuses a live or cleanup-pending lease.
    const auto configured = s.bank_.set_backend(s.backend_);
    if (configured != CALC_OK) return configured;
    return s.bank_.acquire(minimum, preferred, allocation->handle, allocation->capacity_bytes);
}
CalcResult BufferedService::read(void* p, CalcBufferedMemoryHandle h, std::uint32_t offset, void* data, std::uint32_t size) {
    if (p == nullptr) return CALC_ERROR_INVALID_ARGUMENT;
    auto& s = *static_cast<BufferedService*>(p);
    if (!s.active_) return CALC_ERROR_INVALID_STATE;
    return s.bank_.read(h, offset, data, size);
}
CalcResult BufferedService::write(void* p, CalcBufferedMemoryHandle h, std::uint32_t offset, const void* data, std::uint32_t size) {
    if (p == nullptr) return CALC_ERROR_INVALID_ARGUMENT;
    auto& s = *static_cast<BufferedService*>(p);
    if (!s.active_) return CALC_ERROR_INVALID_STATE;
    return s.bank_.write(h, offset, data, size);
}
CalcResult BufferedService::release(void* p, CalcBufferedMemoryHandle h) {
    if (p == nullptr) return CALC_ERROR_INVALID_ARGUMENT;
    auto& s = *static_cast<BufferedService*>(p);
    if (!s.active_) return CALC_ERROR_INVALID_STATE;
    return s.bank_.release(h);
}
}
