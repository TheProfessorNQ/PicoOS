/* Bounded app-local allocation for libssh2 and Mbed TLS. No resident heap. */
#include <errno.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <time.h>

typedef union Block Block;
union Block {
    max_align_t alignment;
    struct {
        size_t bytes;
        Block* next;
        int used;
    } value;
};

enum { arena_size = 120u * 1024u };
_Static_assert(arena_size % sizeof(Block) == 0u, "allocator block alignment");
static union {
    max_align_t alignment;
    unsigned char bytes[arena_size];
} arena;
static Block* head;
static uint64_t (*clock_now)(void*);
static void* clock_context;
static int exhausted;

void ssh_device_clock(uint64_t (*now)(void*), void* context) {
    clock_now = now;
    clock_context = context;
    exhausted = 0;
}

int ssh_device_out_of_memory(void) { return exhausted; }

void* malloc(size_t bytes) {
    const size_t align = sizeof(Block);
    if (bytes == 0) bytes = 1;
    if (bytes > sizeof(arena.bytes) - sizeof(Block)) {
        exhausted = 1;
        return NULL;
    }
    bytes = ((bytes + align - 1u) / align) * align;
    if (head == NULL) {
        head = (Block*)arena.bytes;
        head->value.bytes = sizeof(arena.bytes) - sizeof(Block);
    }
    for (Block* b = head; b != NULL; b = b->value.next) {
        if (b->value.used || b->value.bytes < bytes) continue;
        if (b->value.bytes - bytes > sizeof(Block)) {
            Block* n = (Block*)((unsigned char*)(b + 1) + bytes);
            n->value.bytes = b->value.bytes - bytes - sizeof(Block);
            n->value.used = 0;
            n->value.next = b->value.next;
            b->value.next = n;
            b->value.bytes = bytes;
        }
        b->value.used = 1;
        return b + 1;
    }
    exhausted = 1;
    return NULL;
}

void free(void* ptr) {
    if (ptr == NULL) return;
    Block* b = (Block*)ptr - 1;
    volatile unsigned char* data = ptr;
    for (size_t i = 0; i < b->value.bytes; ++i) data[i] = 0;
    b->value.used = 0;
    for (Block* p = head; p != NULL;) {
        if (!p->value.used && p->value.next != NULL && !p->value.next->value.used) {
            p->value.bytes += sizeof(Block) + p->value.next->value.bytes;
            p->value.next = p->value.next->value.next;
        } else {
            p = p->value.next;
        }
    }
}

void* calloc(size_t count, size_t bytes) {
    if (count != 0 && bytes > SIZE_MAX / count) {
        exhausted = 1;
        return NULL;
    }
    void* ptr = malloc(count * bytes);
    return ptr == NULL ? NULL : memset(ptr, 0, count * bytes);
}

void* realloc(void* ptr, size_t bytes) {
    if (ptr == NULL) return malloc(bytes);
    if (bytes == 0) {
        free(ptr);
        return NULL;
    }
    const size_t previous = ((Block*)ptr - 1)->value.bytes;
    if (bytes <= previous) return ptr;
    void* next = malloc(bytes);
    if (next == NULL) return NULL;
    memcpy(next, ptr, previous);
    free(ptr);
    return next;
}

int gettimeofday(struct timeval* value, void* zone) {
    (void)zone;
    const uint64_t us = clock_now == NULL ? 0 : clock_now(clock_context);
    value->tv_sec = (time_t)(us / 1000000u);
    value->tv_usec = (long)(us % 1000000u);
    return 0;
}

time_t time(time_t* out) {
    struct timeval value;
    gettimeofday(&value, NULL);
    if (out != NULL) *out = value.tv_sec;
    return value.tv_sec;
}

/* Newlib's formatted helpers retain these syscall references. The package
 * has no hosted descriptors or sbrk heap. */
int _close(int fd) { (void)fd; errno = EBADF; return -1; }
int _open(const char* path, int flags, ...) { (void)path; (void)flags; errno = ENOSYS; return -1; }
int _read(int fd, void* buffer, size_t size) { (void)fd; (void)buffer; (void)size; errno = EBADF; return -1; }
int _write(int fd, const void* buffer, size_t size) { (void)fd; (void)buffer; (void)size; errno = EBADF; return -1; }
off_t _lseek(int fd, off_t offset, int whence) { (void)fd; (void)offset; (void)whence; errno = EBADF; return -1; }
int _fstat(int fd, struct stat* value) { (void)fd; (void)value; errno = EBADF; return -1; }
int _isatty(int fd) { (void)fd; errno = EBADF; return 0; }
void* _sbrk(ptrdiff_t change) { (void)change; exhausted = 1; errno = ENOMEM; return (void*)-1; }
