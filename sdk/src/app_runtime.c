#include <calc/api.h>

#include <stddef.h>

typedef void (*CalcInitializer)(void);

extern CalcInitializer __preinit_array_start[];
extern CalcInitializer __preinit_array_end[];
extern CalcInitializer __init_array_start[];
extern CalcInitializer __init_array_end[];
extern CalcInitializer __fini_array_start[];
extern CalcInitializer __fini_array_end[];

/* Arm GNU libstdc++ enables bounds assertions in its freestanding headers.
 * Route a failed assertion into the application's normal fault-recovery path
 * instead of pulling the hosted C++ runtime into every package. */
__attribute__((noreturn)) void picoos_glibcxx_assert_fail(
    const char* file, int line, const char* function, const char* condition)
    __asm__("_ZSt21__glibcxx_assert_failPKciS0_S0_");

__attribute__((noreturn)) void picoos_glibcxx_assert_fail(
    const char* file, int line, const char* function, const char* condition) {
    (void)file;
    (void)line;
    (void)function;
    (void)condition;
    __builtin_trap();
    for (;;) {}
}

/* The freestanding C++ library may call terminate from a noexcept operation.
 * Use the same recoverable application fault as the bounds assertion above. */
__attribute__((noreturn)) void picoos_terminate(void) __asm__("_ZSt9terminatev");
__attribute__((noreturn)) void picoos_terminate(void) {
    __builtin_trap();
    for (;;) {}
}

static void run_forward(CalcInitializer* begin, CalcInitializer* end) {
    while (begin != end) {
        (*begin)();
        ++begin;
    }
}

static void run_reverse(CalcInitializer* begin, CalcInitializer* end) {
    while (end != begin) {
        --end;
        (*end)();
    }
}

CalcResult picoos_app_entry(const CalcApi* api, const CalcLaunchInfo* launch_info) {
    run_forward(__preinit_array_start, __preinit_array_end);
    run_forward(__init_array_start, __init_array_end);
    const CalcResult result = calc_main(api, launch_info);
    run_reverse(__fini_array_start, __fini_array_end);
    return result;
}

void* memcpy(void* destination, const void* source, size_t count) {
    unsigned char* output = (unsigned char*)destination;
    const unsigned char* input = (const unsigned char*)source;
    for (size_t index = 0; index < count; ++index) output[index] = input[index];
    return destination;
}

void* memmove(void* destination, const void* source, size_t count) {
    unsigned char* output = (unsigned char*)destination;
    const unsigned char* input = (const unsigned char*)source;
    if (output < input) {
        for (size_t index = 0; index < count; ++index) output[index] = input[index];
    } else if (output > input) {
        for (size_t index = count; index != 0; --index) output[index - 1] = input[index - 1];
    }
    return destination;
}

void* memset(void* destination, int value, size_t count) {
    unsigned char* output = (unsigned char*)destination;
    for (size_t index = 0; index < count; ++index) output[index] = (unsigned char)value;
    return destination;
}

int memcmp(const void* left, const void* right, size_t count) {
    const unsigned char* first = (const unsigned char*)left;
    const unsigned char* second = (const unsigned char*)right;
    for (size_t index = 0; index < count; ++index) {
        if (first[index] != second[index]) return first[index] < second[index] ? -1 : 1;
    }
    return 0;
}

/* Size-optimized libstdc++ string_view::find may call this instead of inlining
 * its byte search. Keep the freestanding runtime independent of hosted libc. */
void* memchr(const void* source, int value, size_t count) {
    const unsigned char* input = (const unsigned char*)source;
    for (size_t index = 0; index < count; ++index) {
        if (input[index] == (unsigned char)value) return (void*)(input + index);
    }
    return NULL;
}

size_t strlen(const char* text) {
    size_t length = 0;
    while (text[length] != '\0') ++length;
    return length;
}
