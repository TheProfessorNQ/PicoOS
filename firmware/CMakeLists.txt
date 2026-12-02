cmake_minimum_required(VERSION 3.24)

if(NOT DEFINED PICO_SDK_PATH AND DEFINED ENV{PICO_SDK_PATH})
    set(PICO_SDK_PATH "$ENV{PICO_SDK_PATH}")
endif()

if(NOT PICO_SDK_PATH)
    message(FATAL_ERROR "PICO_SDK_PATH is required. Run scripts/bootstrap.ps1 first.")
endif()

include("${PICO_SDK_PATH}/external/pico_sdk_import.cmake")

option(PICOOS_BARE_PICO_RUNTIME_LAB
    "Run only the recoverable USB/FreeRTOS resource lab on a bare Pico 2 W" OFF)
option(PICOOS_LAB_FIRMWARE
    "Build the bare Pico 2 W USB/Wi-Fi hardware laboratory image" OFF)
option(PICOOS_LAB_SSH
    "Add the pinned libssh2 authenticated-session proof to the lab image" OFF)
option(PICOOS_W5500_LAB_FIRMWARE
    "Build the classic RP2040 Pico W5500 hardware laboratory image" OFF)
option(PICOOS_BLUETOOTH_LAB_FIRMWARE
    "Build the isolated Pico 2 W dual-mode Bluetooth radio laboratory image" OFF)
option(PICOOS_LCD_LAB_FIRMWARE
    "Build the isolated PicoCalc LCD diagnostic on standard Pico 2 W" OFF)
set(PICOOS_STAGE2_FIXTURE_HEADER "" CACHE FILEPATH
    "Header containing the exact validation packages authorized in a Stage 2 test image")
set(PICOOS_VALIDATION_FEATURES "none" CACHE STRING
    "Restricted PicoCalc feature validation: none, storage, printing, file-exchange, combined, psram, shared-psram, wired")
set(PICOOS_KEYBOARD_PROBE_FAILURES "0" CACHE STRING "Restricted startup-retry proof: initial rejected probes (0..5)")
set(PICOOS_STORAGE_PROBE_FAILURES "0" CACHE STRING "Restricted SD startup/recovery rejected probes (0..9)")
if(NOT PICOOS_STORAGE_PROBE_FAILURES MATCHES "^[0-9]$")
    message(FATAL_ERROR "SD probe failure count must be 0..9")
endif()
if(NOT PICOOS_STORAGE_PROBE_FAILURES STREQUAL "0" AND NOT PICOOS_VALIDATION_FEATURES STREQUAL "storage")
    message(FATAL_ERROR "SD probe injection is restricted to storage validation")
endif()
if(NOT PICOOS_KEYBOARD_PROBE_FAILURES MATCHES "^[0-5]$")
    message(FATAL_ERROR "Keyboard probe failure count must be 0..5")
endif()
if(NOT PICOOS_KEYBOARD_PROBE_FAILURES STREQUAL "0" AND NOT PICOOS_VALIDATION_FEATURES STREQUAL "storage")
    message(FATAL_ERROR "Keyboard probe injection is restricted to storage validation")
endif()
if(NOT PICOOS_VALIDATION_FEATURES MATCHES "^(none|storage|printing|file-exchange|combined|psram|shared-psram|wired)$")
    message(FATAL_ERROR "Unknown PICOOS_VALIDATION_FEATURES mode")
endif()
if(NOT PICOOS_VALIDATION_FEATURES STREQUAL "none")
    if(NOT PICOOS_STAGE2_FIXTURE_HEADER OR PICOOS_BARE_PICO_RUNTIME_LAB OR
       PICOOS_LAB_FIRMWARE OR PICOOS_W5500_LAB_FIRMWARE OR PICOOS_BLUETOOTH_LAB_FIRMWARE OR PICOOS_LCD_LAB_FIRMWARE OR
       NOT PICO_BOARD STREQUAL "pico2_w")
        message(FATAL_ERROR "Feature validation requires a fixture allowlist and the standard PicoCalc shell")
    endif()
endif()

set(PICOOS_PRODUCTION_FIRMWARE ON)
option(PICOOS_REMOTE_UI_TEST "Test-only USB LCD readback and bounded key taps" OFF)
option(PICOOS_SCREEN_CAPTURE "USB LCD capture without remote keystrokes" OFF)
option(PICOOS_CONTROLLER_UPDATE "Boot-only controller maintenance candidate; physical admission required" OFF)
option(PICOOS_BLUETOOTH_DATA_VALIDATION "BLE application service candidate; physical acceptance pending" OFF)
if(PICOOS_BLUETOOTH_DATA_VALIDATION AND (NOT PICO_BOARD STREQUAL "pico2_w" OR
   NOT PICOOS_VALIDATION_FEATURES STREQUAL "storage" OR NOT PICOOS_STAGE2_FIXTURE_HEADER))
    message(FATAL_ERROR "BLE data candidate requires standard-board storage profile")
endif()
if(PICOOS_CONTROLLER_UPDATE AND (PICOOS_BARE_PICO_RUNTIME_LAB OR NOT PICO_BOARD STREQUAL "pico2_w"))
    message(FATAL_ERROR "Controller maintenance requires the standard PicoCalc Pico 2 W shell")
endif()
if(PICOOS_SCREEN_CAPTURE AND (PICOOS_BARE_PICO_RUNTIME_LAB OR
   PICOOS_LAB_FIRMWARE OR PICOOS_W5500_LAB_FIRMWARE OR PICOOS_BLUETOOTH_LAB_FIRMWARE OR PICOOS_LCD_LAB_FIRMWARE OR
   NOT PICO_BOARD STREQUAL "pico2_w"))
    message(FATAL_ERROR "Screen capture requires the standard PicoCalc shell")
endif()
if(PICOOS_REMOTE_UI_TEST AND (NOT PICOOS_STAGE2_FIXTURE_HEADER OR NOT PICOOS_VALIDATION_FEATURES MATCHES "^(storage|file-exchange|wired)$"))
    message(FATAL_ERROR "Remote UI requires restricted storage, file-exchange or wired validation")
endif()
if(PICOOS_LAB_FIRMWARE OR PICOOS_W5500_LAB_FIRMWARE OR
   PICOOS_BLUETOOTH_LAB_FIRMWARE OR PICOOS_LCD_LAB_FIRMWARE)
    set(PICOOS_PRODUCTION_FIRMWARE OFF)
endif()

if(PICOOS_PRODUCTION_FIRMWARE)
    if(NOT FREERTOS_KERNEL_PATH OR NOT LIBSMB2_PATH)
        message(FATAL_ERROR
            "PicoOS firmware requires FREERTOS_KERNEL_PATH and LIBSMB2_PATH. Run scripts/bootstrap.ps1 first.")
    endif()
    include("${FREERTOS_KERNEL_PATH}/portable/ThirdParty/GCC/RP2040/FreeRTOS_Kernel_import.cmake")
endif()

project(picoos_firmware
    VERSION 0.1.0
    LANGUAGES C CXX ASM
)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

pico_sdk_init()

# Keep HCI and the core pools statically accounted; only optional profile pools
# use BTstack's allocator. The pinned headers have no HAVE_MALLOC-dependent ABI.
set_property(SOURCE "${PICO_SDK_PATH}/lib/btstack/src/btstack_memory.c"
    APPEND PROPERTY COMPILE_DEFINITIONS PICOOS_BTSTACK_PROFILE_ALLOCATOR=1)

if(PICOOS_LCD_LAB_FIRMWARE)
    if(NOT PICO_BOARD STREQUAL "pico2_w" OR PICOOS_LAB_FIRMWARE OR
       PICOOS_BLUETOOTH_LAB_FIRMWARE OR PICOOS_W5500_LAB_FIRMWARE OR
       PICOOS_BARE_PICO_RUNTIME_LAB OR PICOOS_LAB_SSH OR PICOOS_STAGE2_FIXTURE_HEADER)
        message(FATAL_ERROR "LCD diagnostic requires an isolated standard Pico 2 W build")
    endif()
    add_executable(picoos-lcd-lab src/lcd_lab/main.cpp src/hal/display.cpp)
    target_include_directories(picoos-lcd-lab PRIVATE src "${CMAKE_CURRENT_LIST_DIR}/../sdk/include")
    target_compile_definitions(picoos-lcd-lab PRIVATE PICOOS_LCD_LAB_FIRMWARE=1)
    set_source_files_properties(src/lcd_lab/main.cpp src/hal/display.cpp PROPERTIES
        COMPILE_OPTIONS "-Wall;-Wextra;-Wpedantic;-Werror")
    target_link_libraries(picoos-lcd-lab PRIVATE pico_stdlib pico_bootrom hardware_spi hardware_dma)
    pico_enable_stdio_usb(picoos-lcd-lab 1)
    pico_enable_stdio_uart(picoos-lcd-lab 0)
    pico_set_program_name(picoos-lcd-lab "PicoOS LCD Diagnostic")
    pico_set_program_version(picoos-lcd-lab "${PROJECT_VERSION}")
    pico_add_extra_outputs(picoos-lcd-lab)
    return()
endif()

if(PICOOS_LAB_SSH AND NOT PICOOS_LAB_FIRMWARE)
    message(FATAL_ERROR "PICOOS_LAB_SSH requires PICOOS_LAB_FIRMWARE")
endif()
if(PICOOS_LAB_FIRMWARE)
    set(PICOOS_LAB_SOURCES
        src/lab/main.cpp
        src/hal/secure_random.cpp
        src/app/wifi_tcp_stream.cpp
        src/app/wifi_dns.cpp
        ../sdk/src/dns.cpp
        ../sdk/src/dns_client.cpp
        ../sdk/src/lab_test_protocol.cpp
        ../sdk/src/printer.cpp
        ../sdk/src/print_renderer.cpp
    ../sdk/src/pwg_raster.cpp
    ../sdk/src/ipp_job.cpp
        ../sdk/src/pdf.cpp
        ../sdk/src/postscript.cpp
        ../sdk/src/pcl5.cpp
        ../sdk/src/plain_text.cpp
        ../controller/src/protocol.c
        ../controller/src/client.cpp
        ../controller/src/diagnostic.cpp
        ../controller/src/hardware.cpp
        ../controller/src/model.cpp
        ../controller/src/self_test.cpp
        ../controller/src/server.cpp
        ../controller/src/transport.cpp
    )
    add_executable(picoos-lab ${PICOOS_LAB_SOURCES})
    if(PICOOS_LAB_SSH)
        include(cmake/libssh2-pico.cmake)
        target_sources(picoos-lab PRIVATE
            src/lab/mbedtls_entropy_bridge.cpp
            src/lab/ssh_probe.cpp
            src/lab/ssh_socket_stubs.c
        )
        target_compile_definitions(picoos-lab PRIVATE PICOOS_LAB_SSH=1)
        target_include_directories(picoos-lab PRIVATE
            src/third_party/libssh2
        )
        target_link_libraries(picoos-lab PRIVATE
            picoos_libssh2
            pico_mbedtls_crypto
            pico_mbedtls_headers
        )
    endif()
    target_include_directories(picoos-lab PRIVATE
        src
        "${CMAKE_CURRENT_LIST_DIR}/../sdk/include"
        "${CMAKE_CURRENT_LIST_DIR}/../controller/include"
    )
    set_source_files_properties(${PICOOS_LAB_SOURCES} PROPERTIES
        COMPILE_OPTIONS "-Wall;-Wextra;-Wpedantic;-Werror"
    )
    target_compile_definitions(picoos-lab PRIVATE
        PICOOS_LAB_FIRMWARE=1
        PICO_RAND_ENTROPY_SRC_TRNG=0
        PICO_RAND_SEED_ENTROPY_SRC_TRNG=0
    )
    target_link_libraries(picoos-lab PRIVATE
        pico_stdlib
        pico_cyw43_arch_lwip_threadsafe_background
        hardware_resets
    )
    pico_enable_stdio_usb(picoos-lab 1)
    pico_enable_stdio_uart(picoos-lab 0)
    pico_set_program_name(picoos-lab "PicoOS Lab")
    pico_set_program_version(picoos-lab "${PROJECT_VERSION}")
    pico_set_program_description(picoos-lab
        "Bare Pico 2 W USB and Wi-Fi printing laboratory")
    pico_add_extra_outputs(picoos-lab)
    return()
endif()

if(PICOOS_W5500_LAB_FIRMWARE)
    set(PICOOS_W5500_LAB_SOURCES
        src/w5500_lab/main.cpp
        ../sdk/src/w5500.cpp
    )
    add_executable(picoos-w5500-lab ${PICOOS_W5500_LAB_SOURCES})
    target_include_directories(picoos-w5500-lab PRIVATE
        "${CMAKE_CURRENT_LIST_DIR}/../sdk/include"
    )
    set_source_files_properties(${PICOOS_W5500_LAB_SOURCES} PROPERTIES
        COMPILE_OPTIONS "-Wall;-Wextra;-Wpedantic;-Werror"
    )
    target_compile_definitions(picoos-w5500-lab PRIVATE
        PICOOS_W5500_LAB_FIRMWARE=1)
    target_link_libraries(picoos-w5500-lab PRIVATE
        pico_stdlib
        pico_bootrom
        hardware_spi
    )
    pico_enable_stdio_usb(picoos-w5500-lab 1)
    pico_enable_stdio_uart(picoos-w5500-lab 0)
    pico_set_program_name(picoos-w5500-lab "PicoOS W5500 Lab")
    pico_set_program_version(picoos-w5500-lab "${PROJECT_VERSION}")
    pico_set_program_description(picoos-w5500-lab
        "Classic RP2040 Pico and W5500 physical laboratory")
    pico_add_extra_outputs(picoos-w5500-lab)
    return()
endif()

if(PICOOS_BLUETOOTH_LAB_FIRMWARE)
    add_executable(picoos-bluetooth-lab
        src/bluetooth_lab/main.cpp
        src/bluetooth_lab/hid_lab.cpp
        src/app/bluetooth.cpp
        src/app/bluetooth_hid_transport.cpp
        src/app/bluetooth_classic_hid.cpp
        src/app/bluetooth_data_transport.cpp
        src/app/bluetooth_attributes.cpp
        ../sdk/src/ble_data_server.cpp
        ../sdk/src/bluetooth_model.cpp
        ../sdk/src/bluetooth_hid.cpp
        ../sdk/src/bluetooth_hid_owner.cpp
    )
    target_include_directories(picoos-bluetooth-lab PRIVATE
        src
        src/bluetooth_lab
        "${CMAKE_CURRENT_LIST_DIR}/../sdk/include"
    )
    set_source_files_properties(src/bluetooth_lab/main.cpp src/bluetooth_lab/hid_lab.cpp
        src/app/bluetooth_hid_transport.cpp src/app/bluetooth_classic_hid.cpp src/app/bluetooth_data_transport.cpp src/app/bluetooth_attributes.cpp
        ../sdk/src/ble_data_server.cpp ../sdk/src/bluetooth_hid.cpp
        ../sdk/src/bluetooth_hid_owner.cpp PROPERTIES
        COMPILE_OPTIONS "-Wall;-Wextra;-Wpedantic;-Werror;-fstack-usage;-Wstack-usage=4096"
    )
    target_compile_definitions(picoos-bluetooth-lab PRIVATE
        # Keep BTstack's two 4 KiB TLV banks inside PicoOS's explicitly
        # reserved Bluetooth region on every compute-module target.  The SDK
        # default uses sectors near the physical end of flash, which belongs
        # to the managed application store on PicoOS.
        PICO_FLASH_BANK_STORAGE_OFFSET=0x00170000
        PICO_FLASH_BANK_TOTAL_SIZE=0x00002000
    )
    target_link_libraries(picoos-bluetooth-lab PRIVATE
        pico_stdlib
        pico_cyw43_arch_lwip_threadsafe_background
        pico_btstack_ble
        pico_btstack_classic
        pico_btstack_cyw43
    )
    pico_btstack_make_gatt_header(picoos-bluetooth-lab PRIVATE
        "${CMAKE_CURRENT_LIST_DIR}/src/bluetooth_lab/lab_keyboard.gatt")
    pico_btstack_make_gatt_header(picoos-bluetooth-lab PRIVATE
        "${CMAKE_CURRENT_LIST_DIR}/src/bluetooth/picoos_profiles.gatt")
    pico_enable_stdio_usb(picoos-bluetooth-lab 1)
    pico_enable_stdio_uart(picoos-bluetooth-lab 0)
    pico_set_program_name(picoos-bluetooth-lab "PicoOS Bluetooth Lab")
    pico_set_program_version(picoos-bluetooth-lab "${PROJECT_VERSION}")
    pico_set_program_description(picoos-bluetooth-lab
        "Recoverable dual-mode Bluetooth architecture and footprint laboratory")
    pico_add_extra_outputs(picoos-bluetooth-lab)
    return()
endif()

set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
set(ENABLE_EXAMPLES OFF CACHE BOOL "" FORCE)
set(ENABLE_LIBKRB5 OFF CACHE BOOL "" FORCE)
set(ENABLE_GSSAPI OFF CACHE BOOL "" FORCE)
# libsmb2 6.3's Pico branch creates `libsmb2`, while its packaging stanza
# still names hosted target `smb2`. This unused target lets the unmodified,
# pinned release configure for the resident firmware.
add_library(smb2 INTERFACE)
add_subdirectory("${LIBSMB2_PATH}" libsmb2)
target_include_directories(libsmb2 BEFORE PRIVATE
    "${CMAKE_CURRENT_LIST_DIR}/src"
    "${FREERTOS_KERNEL_PATH}/include"
    "${FREERTOS_KERNEL_PATH}/portable/ThirdParty/Community-Supported-Ports/GCC/RP2350_ARM_NTZ/non_secure"
)
target_link_libraries(libsmb2 PUBLIC pico_base_headers pico_rand_headers)
target_compile_definitions(libsmb2 PRIVATE
    PICO_PLATFORM=${PICO_PLATFORM}
    PICOOS_FREERTOS_RUNTIME=1
    HAVE_CONFIG_H
    HAVE_LINGER=1
    HAVE_STRING_H=1
)
target_compile_options(libsmb2 PRIVATE -UNEED_POLL)

set(CALC_FATFS_DIR "${PICO_SDK_PATH}/lib/tinyusb/lib/fatfs/source")
set(CALC_FATFS_BUILD_DIR "${CMAKE_CURRENT_BINARY_DIR}/fatfs")
# FatFs uses quote includes, so compile and include the copies alongside the
# project configuration. Keep the checked-out Pico SDK pristine.
foreach(file ff.c ffunicode.c ff.h diskio.h)
    configure_file("${CALC_FATFS_DIR}/${file}" "${CALC_FATFS_BUILD_DIR}/${file}" COPYONLY)
endforeach()
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${CALC_FATFS_DIR}/ffconf.h")
file(READ "${CALC_FATFS_DIR}/ffconf.h" CALC_FATFS_CONFIG)
if(NOT CALC_FATFS_CONFIG MATCHES "#define FF_FS_REENTRANT[ \t]+0")
    message(FATAL_ERROR "Review the pinned FatFs configuration before enabling volume locking")
endif()
string(REGEX REPLACE "#define FF_FS_REENTRANT[ \t]+0" "#define FF_FS_REENTRANT 1"
       CALC_FATFS_CONFIG "${CALC_FATFS_CONFIG}")
string(REGEX REPLACE "#define FF_USE_LFN[ \t]+1" "#define FF_USE_LFN 2"
       CALC_FATFS_CONFIG "${CALC_FATFS_CONFIG}")
if(NOT CALC_FATFS_CONFIG MATCHES "#define FF_LFN_UNICODE[ \t]+0")
    message(FATAL_ERROR "Review the pinned FatFs filename encoding before enabling UTF-8")
endif()
# PicoOS paths are UTF-8 throughout the ABI, SD providers and SMB boundary.
# Mode 2 keeps char-based TCHAR while decoding/encoding long names as UTF-8.
string(REGEX REPLACE "#define FF_LFN_UNICODE[ \t]+0" "#define FF_LFN_UNICODE 2"
       CALC_FATFS_CONFIG "${CALC_FATFS_CONFIG}")
string(REGEX REPLACE "#define FF_FS_LOCK[ \t]+0" "#define FF_FS_LOCK 32"
       CALC_FATFS_CONFIG "${CALC_FATFS_CONFIG}")
file(CONFIGURE OUTPUT "${CALC_FATFS_BUILD_DIR}/ffconf.h" CONTENT "${CALC_FATFS_CONFIG}" @ONLY)
add_library(calc_fatfs STATIC
    "${CALC_FATFS_BUILD_DIR}/ff.c"
    "${CALC_FATFS_BUILD_DIR}/ffunicode.c"
)
target_include_directories(calc_fatfs PUBLIC "${CALC_FATFS_BUILD_DIR}")

set(PICOOS_FIRMWARE_SOURCES
    src/main.cpp
    src/app/cache.cpp
    src/app/audio.cpp
    src/app/bluetooth.cpp
    src/app/catalog.cpp
    src/app/device_exchange.cpp
    src/app/device_print.cpp
    src/app/files.cpp
    src/app/store_files.cpp
    src/app/store_install.cpp
    src/app/flash_store.cpp
    src/app/faults.cpp
    src/app/fault_trampoline.S
    src/app/loader.cpp
    src/app/network_time.cpp
    src/app/network_validation.cpp
    src/app/transport_validation.cpp
    src/app/shared_validation.cpp
    src/app/smb_validation.cpp
    src/app/network_worker.cpp
    src/app/launcher.cpp
    src/app/package_file.cpp
    src/app/package_resources.cpp
    src/app/pinned_store.cpp
    src/app/printer_store.cpp
    src/app/printing_validation.cpp
    src/app/clock_validation.cpp
    src/app/share_store.cpp
    src/app/sd_exchange_provider.cpp
    src/app/smb_client.cpp
    src/app/runner.cpp
    src/app/services.cpp
    src/app/local_datagrams.cpp
    src/app/settings_store.cpp
    src/app/trampoline.cpp
    src/app/update_status.cpp
    src/app/usb_transfer.cpp
    src/app/usb_keyboard.cpp
    src/app/usb_descriptors.c
    src/app/usb_file_store.cpp
    src/app/wall_clock.cpp
    src/app/wired_diagnostics.cpp
    src/app/wired_settings.cpp
    src/app/w5500_backend.cpp
    src/app/wifi_print_backend.cpp
    src/app/wifi_printer_discovery.cpp
    src/app/wifi_tcp_stream.cpp
    src/app/wifi_dns.cpp
    src/app/tcp_router.cpp
    ../sdk/src/dns.cpp
    ../sdk/src/dns_client.cpp
    ../sdk/src/application_memory.cpp
    ../sdk/src/capp_discovery.cpp
    ../sdk/src/audio_model.cpp
    ../sdk/src/bluetooth_model.cpp
    ../sdk/src/bluetooth_ui.cpp
    ../sdk/src/external_memory.cpp
    ../sdk/src/expansion_bus.cpp
    ../sdk/src/buffered_memory.cpp
    ../sdk/src/buffered_memory_service.cpp
    ../sdk/src/serial_psram.cpp
    ../sdk/src/foreground_exit.cpp
    ../sdk/src/input_policy.cpp
    ../sdk/src/atomic_file.cpp
    ../sdk/src/identity_audit.cpp
    ../sdk/src/launch_state.cpp
    ../sdk/src/launcher_model.cpp
    ../sdk/src/network_config.cpp
    ../sdk/src/wifi_profiles.cpp
    ../sdk/src/wifi_ui.cpp
    ../sdk/src/ip_settings.cpp
    ../sdk/src/ip_settings_ui.cpp
    ../sdk/src/dhcp_client.cpp
    src/app/wifi_store.cpp
    ../sdk/src/network_export.cpp
    ../sdk/src/network_import.cpp
    ../sdk/src/network_transfer.cpp
    ../sdk/src/share_catalog.cpp
    ../sdk/src/share_ui.cpp
    ../sdk/src/pdf.cpp
    ../sdk/src/postscript.cpp
    ../sdk/src/pcl5.cpp
    ../sdk/src/plain_text.cpp
    ../sdk/src/printer.cpp
    ../sdk/src/printer_manager.cpp
    ../sdk/src/printer_ui.cpp
    ../sdk/src/mdns.cpp
    ../sdk/src/printer_mdns.cpp
    ../sdk/src/printer_snmp.cpp
    ../sdk/src/ipp.cpp
    ../sdk/src/print_job.cpp
    ../sdk/src/print_renderer.cpp
    ../sdk/src/pwg_raster.cpp
    ../sdk/src/ipp_job.cpp
    ../sdk/src/print_service.cpp
    ../sdk/src/document_service.cpp
    ../sdk/src/accessory_spi.cpp
    ../sdk/src/w5500.cpp
    ../sdk/src/accessory_io.cpp
    ../sdk/src/infrared_model.cpp
    ../sdk/src/scoped_path.cpp
    ../sdk/src/settings.cpp
    ../sdk/src/wall_clock.cpp
    ../sdk/src/package_validator.cpp
    ../sdk/src/resource_service.cpp
    ../sdk/src/power_model.cpp
    ../sdk/src/release_info.cpp
    ../sdk/src/sha256.cpp
    ../controller/src/protocol.c
    ../controller/src/client.cpp
    src/hal/application_flash.cpp
    src/hal/flash_safety.cpp
    src/hal/standby.cpp
    src/hal/dormant.cpp
    src/hal/application_ram.cpp
    src/hal/libc_memory.cpp
    src/hal/accessory_spi.cpp
    src/hal/expansion_bus.cpp
    src/hal/accessory_gpio.cpp
    src/hal/aligned_w5500_spi.cpp
    src/hal/serial_psram.cpp
    src/app/mainboard_memory.cpp
    src/hal/accessory_i2c.cpp
    src/hal/w5500_transport.cpp
    src/hal/display.cpp
    src/hal/keyboard.cpp
    src/hal/controller_keys.cpp
    src/hal/secure_random.cpp
    src/hal/stm32_transport.cpp
    src/hal/sd_disk.cpp
    src/hal/storage.cpp
)
list(APPEND PICOOS_FIRMWARE_SOURCES src/app/smb_transport_probe.cpp)
list(APPEND PICOOS_FIRMWARE_SOURCES src/app/startup_logo.cpp)

add_executable(picoos ${PICOOS_FIRMWARE_SOURCES})
set(startup_logo "${CMAKE_CURRENT_SOURCE_DIR}/../assets/branding/picos-startup.pal8")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${startup_logo}")
file(READ "${startup_logo}" logo_hex HEX)
string(REGEX REPLACE "(..)" "0x\\1," logo_bytes "${logo_hex}")
file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/branding/startup_pixels.inc" CONTENT "@logo_bytes@\n" @ONLY)
set_property(SOURCE src/app/startup_logo.cpp APPEND PROPERTY INCLUDE_DIRECTORIES "${CMAKE_CURRENT_BINARY_DIR}/branding")
if(PICOOS_BLUETOOTH_DATA_VALIDATION)
    target_sources(picoos PRIVATE src/app/bluetooth_data_transport.cpp
        src/app/bluetooth_attributes.cpp ../sdk/src/ble_data_server.cpp ../sdk/src/bluetooth_hid.cpp
        src/app/bluetooth_hid_transport.cpp src/app/bluetooth_classic_hid.cpp src/app/bluetooth_client.cpp src/app/bluetooth_serial.cpp src/app/bluetooth_input.cpp ../sdk/src/bluetooth_hid_owner.cpp)
    list(APPEND PICOOS_FIRMWARE_SOURCES src/app/bluetooth_data_transport.cpp
        src/app/bluetooth_attributes.cpp ../sdk/src/ble_data_server.cpp ../sdk/src/bluetooth_hid.cpp
        src/app/bluetooth_hid_transport.cpp src/app/bluetooth_classic_hid.cpp src/app/bluetooth_client.cpp src/app/bluetooth_serial.cpp src/app/bluetooth_input.cpp ../sdk/src/bluetooth_hid_owner.cpp)
    target_compile_definitions(picoos PRIVATE PICOOS_BLUETOOTH_DATA_VALIDATION=1)
    pico_btstack_make_gatt_header(picoos PRIVATE
        "${CMAKE_CURRENT_LIST_DIR}/src/bluetooth/picoos_profiles.gatt")
endif()

pico_generate_pio_header(picoos
    ${CMAKE_CURRENT_LIST_DIR}/src/hal/accessory_spi.pio
)
pico_generate_pio_header(picoos ${CMAKE_CURRENT_LIST_DIR}/src/hal/serial_psram.pio)

target_compile_definitions(picoos PRIVATE
    PICOOS_VERSION="${PROJECT_VERSION}"
    PICOOS_FREERTOS_RUNTIME=1
    PICO_RAND_ENTROPY_SRC_TRNG=0
    PICO_RAND_SEED_ENTROPY_SRC_TRNG=0
    PICO_FLASH_BANK_STORAGE_OFFSET=0x00170000
    PICO_FLASH_BANK_TOTAL_SIZE=0x00002000
)
if(PICOOS_BARE_PICO_RUNTIME_LAB)
    target_compile_definitions(picoos PRIVATE PICOOS_BARE_PICO_RUNTIME_LAB=1)
endif()
if(PICOOS_SCREEN_CAPTURE OR PICOOS_REMOTE_UI_TEST)
    target_sources(picoos PRIVATE src/app/remote_ui.cpp)
    list(APPEND PICOOS_FIRMWARE_SOURCES src/app/remote_ui.cpp)
    target_compile_definitions(picoos PRIVATE PICOOS_SCREEN_CAPTURE=1)
    if(PICOOS_REMOTE_UI_TEST)
        target_compile_definitions(picoos PRIVATE PICOOS_REMOTE_UI_TEST=1)
    endif()
endif()
if(PICOOS_CONTROLLER_UPDATE)
    target_compile_definitions(picoos PRIVATE PICOOS_CONTROLLER_UPDATE=1)
    target_sources(picoos PRIVATE src/app/controller_update.cpp ../controller/src/updater.cpp ../controller/src/update_sender.cpp)
    list(APPEND PICOOS_FIRMWARE_SOURCES src/app/controller_update.cpp ../controller/src/updater.cpp ../controller/src/update_sender.cpp)
endif()
if(PICOOS_STAGE2_FIXTURE_HEADER)
    if(PICOOS_BARE_PICO_RUNTIME_LAB OR NOT EXISTS "${PICOOS_STAGE2_FIXTURE_HEADER}")
        message(FATAL_ERROR "Stage 2 requires an existing fixture header and the PicoCalc shell")
    endif()
    configure_file("${PICOOS_STAGE2_FIXTURE_HEADER}"
        "${CMAKE_CURRENT_BINARY_DIR}/stage2_fixtures.hpp" COPYONLY)
    target_include_directories(picoos PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")
    target_compile_definitions(picoos PRIVATE PICOOS_STAGE2_VALIDATION=1)
endif()
if(PICOOS_VALIDATION_FEATURES STREQUAL "storage")
    target_compile_definitions(picoos PRIVATE PICOOS_VALIDATE_STORAGE=1)
    if(NOT PICOOS_STORAGE_PROBE_FAILURES STREQUAL "0")
        target_compile_definitions(picoos PRIVATE PICOOS_STORAGE_PROBE_FAILURES=${PICOOS_STORAGE_PROBE_FAILURES})
    endif()
    if(NOT PICOOS_KEYBOARD_PROBE_FAILURES STREQUAL "0")
        target_compile_definitions(picoos PRIVATE PICOOS_KEYBOARD_PROBE_FAILURES=${PICOOS_KEYBOARD_PROBE_FAILURES})
    endif()
elseif(PICOOS_VALIDATION_FEATURES STREQUAL "printing")
    target_compile_definitions(picoos PRIVATE PICOOS_VALIDATE_PRINTING=1)
elseif(PICOOS_VALIDATION_FEATURES STREQUAL "file-exchange")
    target_compile_definitions(picoos PRIVATE PICOOS_VALIDATE_FILE_EXCHANGE=1)
elseif(PICOOS_VALIDATION_FEATURES STREQUAL "psram")
    target_compile_definitions(picoos PRIVATE PICOOS_VALIDATE_PSRAM=1)
elseif(PICOOS_VALIDATION_FEATURES STREQUAL "shared-psram")
    target_compile_definitions(picoos PRIVATE PICOOS_VALIDATE_PSRAM=1 PICOOS_VALIDATE_SHARED_PSRAM=1 PICOOS_VALIDATE_WIRED=1)
elseif(PICOOS_VALIDATION_FEATURES STREQUAL "wired")
    target_compile_definitions(picoos PRIVATE PICOOS_VALIDATE_WIRED=1)
elseif(PICOOS_VALIDATION_FEATURES STREQUAL "combined")
    target_compile_definitions(picoos PRIVATE
        PICOOS_VALIDATE_PRINTING=1 PICOOS_VALIDATE_FILE_EXCHANGE=1)
endif()

# Keep the upper 192 KiB of main SRAM available for the foreground application.
# The scratch banks remain available to the SDK for core stacks.
target_link_options(picoos PRIVATE
    "LINKER:--defsym=RAM_LENGTH=327680"
    "LINKER:--defsym=HEAP_LIMIT=0x20050000"
)

set_source_files_properties(${PICOOS_FIRMWARE_SOURCES} PROPERTIES
    COMPILE_OPTIONS "-Wall;-Wextra;-Wpedantic;-Werror;-fstack-usage;-Wstack-usage=8192"
)
# The SRAM lockout interval depends on inlined atomic operations, including in
# Debug builds. The firmware script also checks the final linked instructions.
set_property(SOURCE src/hal/flash_safety.cpp APPEND PROPERTY COMPILE_OPTIONS -O3)
# Settings is human-paced; size optimization avoids duplicating aggressively
# inlined editor/Form code while preserving the display and radio fast paths.
set_property(SOURCE ../sdk/src/wifi_ui.cpp APPEND PROPERTY COMPILE_OPTIONS -Os)
set_property(SOURCE ../sdk/src/wifi_profiles.cpp APPEND PROPERTY COMPILE_OPTIONS -Os)
# The address/lease forms are human-paced too; avoid duplicating speed-expanded
# Form code for the new read-only status page. Protocol/SPI timing is unchanged.
set_property(SOURCE ../sdk/src/ip_settings_ui.cpp APPEND PROPERTY COMPILE_OPTIONS -Os)
# SMB directory selection is bounded and network-paced; avoid speed-oriented
# template expansion consuming the resident flash reserve.
set_property(SOURCE src/app/smb_client.cpp APPEND PROPERTY COMPILE_OPTIONS -Os)
# TCP routing is bounded connection bookkeeping, not a throughput loop.
set_property(SOURCE src/app/tcp_router.cpp APPEND PROPERTY COMPILE_OPTIONS -Os)
set_property(SOURCE src/hal/keyboard.cpp src/hal/controller_keys.cpp ../controller/src/client.cpp
    ../controller/src/protocol.c APPEND PROPERTY COMPILE_OPTIONS -Os)
set_property(SOURCE src/app/wall_clock.cpp APPEND PROPERTY COMPILE_OPTIONS -Os)
set_property(SOURCE src/app/controller_update.cpp ../controller/src/updater.cpp ../controller/src/update_sender.cpp APPEND PROPERTY COMPILE_OPTIONS -Os)
# Human-paced profile policy and bounded packet queues benefit from compact code;
# the radio stack and display hot paths retain their normal optimization level.
set_property(SOURCE src/app/bluetooth.cpp src/app/bluetooth_attributes.cpp
    src/app/bluetooth_data_transport.cpp ../sdk/src/ble_data_server.cpp
    ../sdk/src/bluetooth_model.cpp APPEND PROPERTY COMPILE_OPTIONS -Os)
# The pinned community RP2350 port still uses volatile ++/-- in an inline C++
# header. Keep PicoOS warnings strict without promoting that upstream warning
# to an error in project sources that include the port.
target_compile_options(picoos PRIVATE
    $<$<COMPILE_LANGUAGE:CXX>:-Wno-error=volatile>
)

target_include_directories(picoos PRIVATE
    src
    src/bluetooth
    "${CMAKE_CURRENT_LIST_DIR}/../sdk/include"
    "${CMAKE_CURRENT_LIST_DIR}/../controller/include"
)
target_include_directories(picoos SYSTEM PRIVATE
    "${LIBSMB2_PATH}/include"
    "${LIBSMB2_PATH}/include/smb2"
)

target_link_libraries(picoos PRIVATE
    pico_stdlib
    pico_lwip_sntp
    hardware_i2c
    hardware_adc
    hardware_clocks
    hardware_dma
    hardware_flash
    hardware_pwm
    hardware_pio
    hardware_psram
    hardware_resets
    hardware_spi
    hardware_watchdog
    pico_flash
    pico_aon_timer
    # Also installs the pinned SDK's RP2350 post-ROM-reboot sleep workaround.
    pico_low_power
    pico_btstack_ble
    pico_btstack_classic
    pico_btstack_cyw43
    calc_fatfs
    pico_cyw43_arch_lwip_sys_freertos
    libsmb2
    FreeRTOS-Kernel
    FreeRTOS-Kernel-Heap4
)

pico_enable_stdio_usb(picoos 1)
target_compile_definitions(picoos PRIVATE CFG_TUD_HID=2 CFG_TUD_HID_EP_BUFSIZE=8 PICO_STDIO_USB_USE_DEFAULT_DESCRIPTORS=0)
pico_enable_stdio_uart(picoos 0)
pico_set_program_name(picoos "PicoOS")
pico_set_program_version(picoos "${PROJECT_VERSION}")
pico_set_program_description(picoos "PicoOS native application shell hardware bring-up")
pico_add_extra_outputs(picoos)

option(PICOOS_OTA "Build USB bootstrap and relocated, signed-update capable shell" OFF)
if(PICOOS_OTA)
    if(NOT PICO_BOARD STREQUAL "pico2_w")
        message(FATAL_ERROR "The OTA layout targets Pico 2 W only")
    endif()
    set(ota_dir "${CMAKE_CURRENT_SOURCE_DIR}/src/ota")
    set(ecc_dir "${PICO_SDK_PATH}/lib/btstack/3rd-party/micro-ecc")
    pico_add_linker_script_override_path(picoos "${ota_dir}/application" GLOB_FILES)
    target_compile_definitions(picoos PRIVATE PICOOS_OTA=1 ENABLE_MICRO_ECC_ECDSA ENABLE_MICO_ECC_ECDSA)
    target_sources(picoos PRIVATE "${ecc_dir}/uECC.c" src/ota/staged.cpp src/ota/controller_staged.cpp)
    target_include_directories(picoos PRIVATE "${ecc_dir}")
    include(../cmake/ResidentUpdateTls.cmake)
    picoos_resident_tls(picoos "${PICO_SDK_PATH}")
    target_sources(picoos PRIVATE src/ota/settings_download.cpp src/ota/resident_download.cpp)
    # Keep time-critical HAL, flash and radio implementations at their usual
    # optimization level. Compact the foreground UI and model code for OTA.
    set(settings_sources ${PICOOS_FIRMWARE_SOURCES})
    list(FILTER settings_sources INCLUDE REGEX "^(src/app/|[.][.]/sdk/src/).*\\.cpp$")
    list(FILTER settings_sources EXCLUDE REGEX "/(flash_store|w5500_backend|wifi_tcp_stream|usb_file_store|accessory_spi|serial_psram)\\.cpp$")
    set_property(SOURCE ${settings_sources} src/ota/settings_download.cpp src/ota/resident_download.cpp APPEND PROPERTY COMPILE_OPTIONS -Os)
    # Recovery uses the same UTF-8 app names as the resident launcher.
    set(recovery_fs "${CMAKE_CURRENT_BINARY_DIR}/recovery-fat")
    foreach(file ff.c ff.h ffunicode.c diskio.h)
        configure_file("${CALC_FATFS_DIR}/${file}" "${recovery_fs}/${file}" COPYONLY)
    endforeach()
    file(READ "${CALC_FATFS_DIR}/ffconf.h" recovery_config)
    foreach(option FF_FS_EXFAT FF_FS_LOCK FF_FS_REENTRANT FF_USE_MKFS FF_USE_FASTSEEK FF_USE_EXPAND FF_USE_CHMOD FF_USE_LABEL FF_USE_FORWARD)
        string(REGEX REPLACE "#define ${option}[ \t]+[0-9]+" "#define ${option} 0" recovery_config "${recovery_config}")
    endforeach()
    string(REGEX REPLACE "#define FF_LFN_UNICODE[ \t]+0" "#define FF_LFN_UNICODE 2" recovery_config "${recovery_config}")
    file(CONFIGURE OUTPUT "${recovery_fs}/ffconf.h" CONTENT "${recovery_config}" @ONLY)
    add_executable(picoos-recovery src/ota/recovery.cpp src/hal/sd_disk.cpp
        ../sdk/src/sha256.cpp "${ecc_dir}/uECC.c" "${recovery_fs}/ff.c" "${recovery_fs}/ffunicode.c")
    target_include_directories(picoos-recovery PRIVATE src ../sdk/include "${ecc_dir}" "${recovery_fs}")
    target_compile_definitions(picoos-recovery PRIVATE ENABLE_MICRO_ECC_ECDSA ENABLE_MICO_ECC_ECDSA)
    target_compile_options(picoos-recovery PRIVATE -Os)
    target_link_libraries(picoos-recovery PRIVATE pico_stdlib hardware_flash hardware_spi pico_bootrom)
    pico_add_linker_script_override_path(picoos-recovery "${ota_dir}/recovery" GLOB_FILES)
    pico_enable_stdio_usb(picoos-recovery 0)
    pico_enable_stdio_uart(picoos-recovery 0)
    pico_add_extra_outputs(picoos-recovery)
endif()
