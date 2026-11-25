cmake_minimum_required(VERSION 3.24)

if(NOT PICO_SDK_PATH)
    message(FATAL_ERROR "PICO_SDK_PATH is required")
endif()
if(NOT FREERTOS_KERNEL_PATH)
    message(FATAL_ERROR "FREERTOS_KERNEL_PATH is required")
endif()
if(NOT LIBSMB2_PATH)
    message(FATAL_ERROR "LIBSMB2_PATH is required")
endif()

include("${PICO_SDK_PATH}/external/pico_sdk_import.cmake")
include("${FREERTOS_KERNEL_PATH}/portable/ThirdParty/GCC/RP2040/FreeRTOS_Kernel_import.cmake")

project(picoos_smb_transport_proof LANGUAGES C CXX ASM)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

pico_sdk_init()

set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
set(ENABLE_EXAMPLES OFF CACHE BOOL "" FORCE)
set(ENABLE_LIBKRB5 OFF CACHE BOOL "" FORCE)
set(ENABLE_GSSAPI OFF CACHE BOOL "" FORCE)

add_compile_definitions(PICO_PLATFORM=${PICO_PLATFORM} HAVE_CONFIG_H)
# libsmb2 6.3's Pico branch creates `libsmb2` but its unconditional install
# stanza still names the hosted `smb2` target. A harmless interface target lets
# the unmodified security-release source configure for this build-only proof.
add_library(smb2 INTERFACE)
add_subdirectory("${LIBSMB2_PATH}" libsmb2)
target_include_directories(libsmb2 BEFORE PRIVATE
    "${CMAKE_CURRENT_LIST_DIR}"
    "${FREERTOS_KERNEL_PATH}/include"
    "${FREERTOS_KERNEL_PATH}/portable/ThirdParty/Community-Supported-Ports/GCC/RP2350_ARM_NTZ/non_secure"
)
# libsmb2 only needs the Pico platform headers while it is compiled. Linking
# pico_stdlib or the CYW43 architecture target here would also attach their
# INTERFACE sources to the static library, compiling duplicate SDK sources with
# libsmb2's stale example FreeRTOSConfig.h. The executable below owns those
# runtime libraries and supplies their symbols at final link time.
target_link_libraries(libsmb2 PUBLIC pico_base_headers pico_rand_headers)
target_compile_definitions(libsmb2 PRIVATE HAVE_LINGER=1 HAVE_STRING_H=1)
target_compile_options(libsmb2 PRIVATE -UNEED_POLL)

add_executable(picoos-smb-proof main.cpp)
target_include_directories(picoos-smb-proof PRIVATE
    "${CMAKE_CURRENT_LIST_DIR}"
    "${LIBSMB2_PATH}/include"
    "${LIBSMB2_PATH}/include/smb2"
    "${LIBSMB2_PATH}/include/picow"
    "${FREERTOS_KERNEL_PATH}/include"
)
target_compile_definitions(picoos-smb-proof PRIVATE NO_SYS=0)
target_link_libraries(picoos-smb-proof PRIVATE
    pico_cyw43_arch_lwip_sys_freertos
    pico_stdlib
    libsmb2
    FreeRTOS-Kernel
    FreeRTOS-Kernel-Heap4
)

# Match the resident PicoOS SRAM boundary so this experiment cannot hide its
# static/heap cost in the foreground application's reserved 192 KiB arena.
target_link_options(picoos-smb-proof PRIVATE
    "LINKER:--defsym=RAM_LENGTH=327680"
    "LINKER:--defsym=HEAP_LIMIT=0x20050000"
    "LINKER:-Map=${CMAKE_CURRENT_BINARY_DIR}/picoos-smb-proof.map"
)

pico_enable_stdio_usb(picoos-smb-proof 1)
pico_enable_stdio_uart(picoos-smb-proof 0)
pico_add_extra_outputs(picoos-smb-proof)
