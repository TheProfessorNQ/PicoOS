#include "hal/libc_memory.hpp"
#include <pico/mutex.h>
#include <malloc.h>
#include <cstdint>
#include <limits>

namespace {
// The SDK serializes its malloc wrappers, but newlib's default internal lock
// hooks are no-ops. mallinfo must share a lock with the allocator on both cores.
// Keep the SDK outer mutex intact. Never allocate or print while holding this
// inner recursive lock; mallinfo itself re-enters it.
auto_init_recursive_mutex(libc_metadata_mutex);
std::size_t observed_min=std::numeric_limits<std::size_t>::max();
}
extern "C" {
extern char __StackLimit;
void* _sbrk(int);
void __malloc_lock(struct _reent*) {recursive_mutex_enter_blocking(&libc_metadata_mutex);}
void __malloc_unlock(struct _reent*) {recursive_mutex_exit(&libc_metadata_mutex);}
}

namespace calc::hal::libc_memory {
Snapshot snapshot() {
    __malloc_lock(nullptr);
    const auto info=mallinfo();
    const auto end=reinterpret_cast<std::uintptr_t>(_sbrk(0));
    const auto limit=reinterpret_cast<std::uintptr_t>(&__StackLimit);
    const auto unclaimed=end<=limit?limit-end:0;
    const auto available=info.fordblks+unclaimed;
    if(available<observed_min)observed_min=available;
    const Snapshot result{info.arena,info.uordblks,info.fordblks,unclaimed,observed_min};
    __malloc_unlock(nullptr);
    return result;
}
}
