#include <calc/buffered_memory.hpp>
#include <algorithm>

namespace calc::memory {
CalcResult BufferedBank::query(CalcBufferedMemoryInfo& info) {
    std::uint32_t state = CALC_BUFFERED_MEMORY_UNAVAILABLE;
    if (backend_.capacity != 0U) {
        if (closing_) state = CALC_BUFFERED_MEMORY_CLEANUP_PENDING;
        else if (!healthy_) state = CALC_BUFFERED_MEMORY_UNHEALTHY;
        else if (lease_ != 0U) state = CALC_BUFFERED_MEMORY_IN_USE;
        else {
            const auto admitted = bus_.can_acquire(expansion::Client::memory);
            state = admitted == CALC_OK ? CALC_BUFFERED_MEMORY_AVAILABLE :
                admitted == CALC_ERROR_PROFILE_RESTRICTION ? CALC_BUFFERED_MEMORY_PROFILE_REQUIRED :
                CALC_BUFFERED_MEMORY_RESOURCE_BUSY;
        }
    }
    info = {sizeof(CalcBufferedMemoryInfo), state, backend_.capacity,
            state == CALC_BUFFERED_MEMORY_AVAILABLE ? backend_.capacity : 0U,
            static_cast<std::uint32_t>(buffered_call_limit), 0U};
    return CALC_OK;
}
CalcResult BufferedBank::set_backend(const BufferedBackend& backend) {
    if (lease_ != 0U || transferring_) return CALC_ERROR_RESOURCE_BUSY;
    if (backend.capacity == 0U && backend.read == nullptr && backend.write == nullptr &&
        backend.open == nullptr && backend.close == nullptr) {
        backend_ = {}; healthy_ = true; return CALC_OK;
    }
    if (backend.capacity == 0U || backend.capacity > serial_bank_capacity ||
        backend.read == nullptr || backend.write == nullptr ||
        ((backend.open == nullptr) != (backend.close == nullptr)))
        return CALC_ERROR_INVALID_ARGUMENT;
    backend_ = backend;
    healthy_ = true;
    return CALC_OK;
}

CalcResult BufferedBank::acquire(const std::uint32_t minimum_bytes,
                                const std::uint32_t preferred_bytes,
                                expansion::Lease& handle,
                                std::uint32_t& granted_bytes) {
    handle = 0U;
    granted_bytes = 0U;
    if (lease_ != 0U) return CALC_ERROR_RESOURCE_BUSY;
    if (backend_.capacity == 0U) return CALC_ERROR_UNSUPPORTED;
    if (!healthy_) return CALC_ERROR_IO;
    if (minimum_bytes == 0U || (preferred_bytes != 0U && preferred_bytes < minimum_bytes))
        return CALC_ERROR_INVALID_ARGUMENT;
    if (minimum_bytes > backend_.capacity) return CALC_ERROR_NO_SPACE;
    const CalcResult result = bus_.acquire(expansion::Client::memory, lease_);
    if (result != CALC_OK) return result;
    granted_ = preferred_bytes == 0U ? backend_.capacity :
               std::min(preferred_bytes, backend_.capacity);
    if (backend_.open != nullptr) {
        const CalcResult selected = bus_.begin(lease_, ticket_);
        if (selected != CALC_OK) {
            static_cast<void>(release(lease_));
            return selected;
        }
        opened_ = true; // close also unwinds a partially initialized provider
        transferring_ = true;
        const CalcResult opened = backend_.open(backend_.context);
        transferring_ = false;
        if (opened != CALC_OK) {
            healthy_ = false;
            static_cast<void>(release(lease_));
            return opened; // no public handle, even if cleanup needs retry
        }
        const CalcResult ended = finish(CALC_OK);
        if (ended != CALC_OK) {
            static_cast<void>(release(lease_));
            return ended;
        }
    }
    handle = lease_;
    granted_bytes = granted_;
    return CALC_OK;
}

CalcResult BufferedBank::validate(const expansion::Lease handle,
                                 const std::uint32_t offset, const void* data,
                                 const std::size_t size) const {
    if (handle == 0U || handle != lease_) return CALC_ERROR_NOT_FOUND;
    if (transferring_) return CALC_ERROR_RESOURCE_BUSY;
    if (closing_) return CALC_ERROR_INVALID_STATE;
    if (!healthy_) return CALC_ERROR_IO;
    if (data == nullptr || size == 0U || size > buffered_call_limit ||
        offset >= granted_ || size > granted_ - offset)
        return CALC_ERROR_INVALID_ARGUMENT;
    return CALC_OK;
}

CalcResult BufferedBank::finish(const CalcResult result) {
    const CalcResult ended = bus_.end(ticket_);
    if (ended == CALC_OK) ticket_ = 0U;
    transferring_ = false;
    // A failed transfer can have written a prefix or exposed stale data. Keep
    // the allocation reserved but unusable until release and backend recovery.
    if (result != CALC_OK || ended != CALC_OK) healthy_ = false;
    return result != CALC_OK ? result : ended;
}

CalcResult BufferedBank::read(const expansion::Lease handle, const std::uint32_t offset,
                             void* destination, const std::size_t size) {
    CalcResult result = validate(handle, offset, destination, size);
    if (result != CALC_OK) return result;
    result = bus_.begin(lease_, ticket_);
    if (result != CALC_OK) return result;
    transferring_ = true;
    return finish(backend_.read(backend_.context, offset, destination, size));
}

CalcResult BufferedBank::write(const expansion::Lease handle, const std::uint32_t offset,
                              const void* source, const std::size_t size) {
    CalcResult result = validate(handle, offset, source, size);
    if (result != CALC_OK) return result;
    result = bus_.begin(lease_, ticket_);
    if (result != CALC_OK) return result;
    transferring_ = true;
    return finish(backend_.write(backend_.context, offset, source, size));
}

CalcResult BufferedBank::release(const expansion::Lease handle) {
    if (handle == 0U || handle != lease_) return CALC_ERROR_NOT_FOUND;
    if (transferring_) return CALC_ERROR_RESOURCE_BUSY;
    if (opened_) {
        if (ticket_ == 0U) {
            const CalcResult selected = bus_.begin(lease_, ticket_);
            if (selected != CALC_OK) return selected;
        }
        closing_ = true;
        transferring_ = true;
        const CalcResult closed = backend_.close(backend_.context);
        transferring_ = false;
        if (closed != CALC_OK) { healthy_ = false; return closed; }
        opened_ = false;
    }
    if (ticket_ != 0U) {
        const CalcResult ended = bus_.end(ticket_);
        if (ended != CALC_OK) { healthy_ = false; return ended; }
        ticket_ = 0U;
    }
    const CalcResult result = bus_.release(lease_);
    if (result == CALC_OK) { lease_ = 0U; granted_ = 0U; closing_ = false; }
    return result;
}

CalcResult BufferedBank::reset() {
    if (lease_ != 0U) return release(lease_);
    return CALC_OK;
}
} // namespace calc::memory
