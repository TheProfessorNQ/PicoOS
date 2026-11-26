cmake_minimum_required(VERSION 3.24)

project(picoos_device_apps LANGUAGES C CXX)

if(NOT CAPP_PACK)
    message(FATAL_ERROR "CAPP_PACK must name the host capp-pack executable")
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

set(PICOOS_APP_ARCH_FLAGS
    -mcpu=cortex-m33
    -mthumb
    -march=armv8-m.main+fp+dsp
    -mcmse
    -mfloat-abi=softfp
)

add_executable(picoos_hello_device
    ../hello/src/main.cpp
    ../../sdk/src/app_runtime.c
)

target_include_directories(picoos_hello_device PRIVATE
    ../../sdk/include
)

target_compile_options(picoos_hello_device PRIVATE
    ${PICOOS_APP_ARCH_FLAGS}
    -fstack-usage -ffreestanding
    -ffunction-sections
    -fdata-sections
    $<$<COMPILE_LANGUAGE:CXX>:-fno-exceptions>
    $<$<COMPILE_LANGUAGE:CXX>:-fno-rtti>
    $<$<COMPILE_LANGUAGE:CXX>:-fno-threadsafe-statics>
    $<$<COMPILE_LANGUAGE:CXX>:-fno-use-cxa-atexit>
    $<$<COMPILE_LANGUAGE:CXX>:-fno-unwind-tables>
    $<$<COMPILE_LANGUAGE:CXX>:-fno-asynchronous-unwind-tables>
    -Wall
    -Wextra
    -Wpedantic
    -Werror
)

set_source_files_properties(../../sdk/src/app_runtime.c PROPERTIES
    COMPILE_OPTIONS "-fno-builtin"
)

target_link_options(picoos_hello_device PRIVATE
    ${PICOOS_APP_ARCH_FLAGS}
    -nostdlib
    "LINKER:--gc-sections"
    "LINKER:--emit-relocs"
    "LINKER:--build-id=none"
    "LINKER:-Map=${CMAKE_CURRENT_BINARY_DIR}/picoos-hello.map"
    "LINKER:-T${CMAKE_CURRENT_LIST_DIR}/picoos-app-v0.ld"
)

target_link_libraries(picoos_hello_device PRIVATE gcc)
set_target_properties(picoos_hello_device PROPERTIES
    OUTPUT_NAME "picoos-hello-device"
    SUFFIX ".elf"
    LINK_DEPENDS "${CMAKE_CURRENT_LIST_DIR}/picoos-app-v0.ld"
)

add_executable(picoos_hello_sram_device
    ../hello/src/main.cpp
    ../../sdk/src/app_runtime.c
)
target_include_directories(picoos_hello_sram_device PRIVATE ../../sdk/include)
target_compile_options(picoos_hello_sram_device PRIVATE
    ${PICOOS_APP_ARCH_FLAGS}
    -fstack-usage -ffreestanding -ffunction-sections -fdata-sections
    $<$<COMPILE_LANGUAGE:CXX>:-fno-exceptions>
    $<$<COMPILE_LANGUAGE:CXX>:-fno-rtti>
    $<$<COMPILE_LANGUAGE:CXX>:-fno-threadsafe-statics>
    $<$<COMPILE_LANGUAGE:CXX>:-fno-use-cxa-atexit>
    $<$<COMPILE_LANGUAGE:CXX>:-fno-unwind-tables>
    $<$<COMPILE_LANGUAGE:CXX>:-fno-asynchronous-unwind-tables>
    -Wall -Wextra -Wpedantic -Werror
)
target_link_options(picoos_hello_sram_device PRIVATE
    ${PICOOS_APP_ARCH_FLAGS} -nostdlib "LINKER:--gc-sections" "LINKER:--build-id=none"
    "LINKER:-Map=${CMAKE_CURRENT_BINARY_DIR}/picoos-hello-sram.map"
    "LINKER:-T${CMAKE_CURRENT_LIST_DIR}/picoos-app-sram-v0.ld"
)
target_link_libraries(picoos_hello_sram_device PRIVATE gcc)
set_target_properties(picoos_hello_sram_device PROPERTIES
    OUTPUT_NAME "picoos-hello-sram-device" SUFFIX ".elf"
    LINK_DEPENDS "${CMAKE_CURRENT_LIST_DIR}/picoos-app-sram-v0.ld"
)

set(PICOOS_PACKAGE_DIR "${CMAKE_CURRENT_BINARY_DIR}/packages")
set(PICOOS_HELLO_PACKAGE "${PICOOS_PACKAGE_DIR}/hello.capp")
add_custom_command(
    OUTPUT "${PICOOS_HELLO_PACKAGE}"
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${PICOOS_PACKAGE_DIR}"
    COMMAND "${CAPP_PACK}" pack-manifest
        "$<TARGET_FILE:picoos_hello_device>"
        "$<TARGET_FILE:picoos_hello_sram_device>"
        "${CMAKE_CURRENT_LIST_DIR}/../hello/app.toml"
        "${PICOOS_HELLO_PACKAGE}"
    DEPENDS
        picoos_hello_device
        picoos_hello_sram_device
        "${CMAKE_CURRENT_LIST_DIR}/../hello/app.toml"
        "${CMAKE_CURRENT_LIST_DIR}/../hello/assets/icon.picon"
        "${CAPP_PACK}"
    VERBATIM
)

add_custom_target(picoos_app_packages ALL)
add_custom_target(picoos_package_hello DEPENDS "${PICOOS_HELLO_PACKAGE}")
add_dependencies(picoos_app_packages picoos_package_hello)

function(picoos_add_conformance_app key source icon)
    set(target "picoos_${key}_device")
    set(sram_target "picoos_${key}_sram_device")
    add_executable(${target} "${source}" ../../sdk/src/app_runtime.c)
    target_include_directories(${target} PRIVATE ../../sdk/include)
    target_compile_options(${target} PRIVATE
        ${PICOOS_APP_ARCH_FLAGS}
        -fstack-usage -ffreestanding -ffunction-sections -fdata-sections
        $<$<COMPILE_LANGUAGE:CXX>:-fno-exceptions>
        $<$<COMPILE_LANGUAGE:CXX>:-fno-rtti>
        $<$<COMPILE_LANGUAGE:CXX>:-fno-threadsafe-statics>
        $<$<COMPILE_LANGUAGE:CXX>:-fno-use-cxa-atexit>
        $<$<COMPILE_LANGUAGE:CXX>:-fno-unwind-tables>
        $<$<COMPILE_LANGUAGE:CXX>:-fno-asynchronous-unwind-tables>
        -Wall -Wextra -Wpedantic -Werror
    )
    target_link_options(${target} PRIVATE
        ${PICOOS_APP_ARCH_FLAGS}
        -nostdlib
        "LINKER:--gc-sections"
        "LINKER:--emit-relocs"
        "LINKER:--build-id=none"
        "LINKER:-Map=${CMAKE_CURRENT_BINARY_DIR}/picoos-${key}.map"
        "LINKER:-T${CMAKE_CURRENT_LIST_DIR}/picoos-app-v0.ld"
    )
    target_link_libraries(${target} PRIVATE gcc)
    set_target_properties(${target} PROPERTIES
        OUTPUT_NAME "picoos-${key}-device"
        SUFFIX ".elf"
        LINK_DEPENDS "${CMAKE_CURRENT_LIST_DIR}/picoos-app-v0.ld"
    )
    if(key STREQUAL "system-updater" OR key STREQUAL "app-store")
        include(../../cmake/UpdaterTls.cmake)
        picoos_link_updater(${target})
        target_sources(${target} PRIVATE ../ssh-terminal/src/device_runtime.c)
        target_link_libraries(${target} PRIVATE c_nano gcc)
        set(sram_arg "-")
        set(sram_dependency "")
    elseif(key STREQUAL "ssh-terminal")
        target_sources(${target} PRIVATE ../ssh-terminal/src/device_runtime.c
            ../../firmware/src/lab/ssh_socket_stubs.c)
        target_include_directories(${target} PRIVATE ../../firmware/src/third_party/libssh2)
        target_link_libraries(${target} PRIVATE picoos_ssh_libraries c_nano gcc)
        set(sram_arg "-")
        set(sram_dependency "")
    elseif(key STREQUAL "calculator" OR key STREQUAL "feature-fit")
        # The scientific calculator uses the pinned toolchain's newlib libm.
        # Its full UI/math suite uses the portable relocatable XIP profile.
        target_link_libraries(${target} PRIVATE m c_nano gcc)
        set(sram_arg "-")
        set(sram_dependency "")
    else()
        add_executable(${sram_target} "${source}" ../../sdk/src/app_runtime.c)
        target_include_directories(${sram_target} PRIVATE ../../sdk/include)
        target_compile_options(${sram_target} PRIVATE
            ${PICOOS_APP_ARCH_FLAGS}
            -fstack-usage -ffreestanding -ffunction-sections -fdata-sections
            $<$<COMPILE_LANGUAGE:CXX>:-fno-exceptions>
            $<$<COMPILE_LANGUAGE:CXX>:-fno-rtti>
            $<$<COMPILE_LANGUAGE:CXX>:-fno-threadsafe-statics>
            $<$<COMPILE_LANGUAGE:CXX>:-fno-use-cxa-atexit>
            $<$<COMPILE_LANGUAGE:CXX>:-fno-unwind-tables>
            $<$<COMPILE_LANGUAGE:CXX>:-fno-asynchronous-unwind-tables>
            -Wall -Wextra -Wpedantic -Werror
        )
        target_link_options(${sram_target} PRIVATE
            ${PICOOS_APP_ARCH_FLAGS} -nostdlib
            "LINKER:--gc-sections" "LINKER:--build-id=none"
            "LINKER:-Map=${CMAKE_CURRENT_BINARY_DIR}/picoos-${key}-sram.map"
            "LINKER:-T${CMAKE_CURRENT_LIST_DIR}/picoos-app-sram-v0.ld"
        )
        target_link_libraries(${sram_target} PRIVATE gcc)
        set_target_properties(${sram_target} PROPERTIES
            OUTPUT_NAME "picoos-${key}-sram-device" SUFFIX ".elf"
            LINK_DEPENDS "${CMAKE_CURRENT_LIST_DIR}/picoos-app-sram-v0.ld"
        )
        set(sram_arg "$<TARGET_FILE:${sram_target}>")
        set(sram_dependency "${sram_target}")
    endif()
    if(key STREQUAL "grinding-tracker" OR key STREQUAL "dice-roller")
        # The larger multi-page applications exceed the 96 KiB code
        # half at -O3. Size optimization avoids aggressive inlining and keeps
        # both SRAM and relocatable XIP alternatives within the existing ABI.
        target_compile_options(${target} PRIVATE $<$<CONFIG:Release>:-Os>)
        target_compile_options(${sram_target} PRIVATE $<$<CONFIG:Release>:-Os>)
    endif()
    if(key STREQUAL "network-scanner")
        foreach(scanner_target IN ITEMS ${target} ${sram_target})
            target_sources(${scanner_target} PRIVATE ../../sdk/src/network_discovery.cpp)
        endforeach()
    endif()
    set(package "${PICOOS_PACKAGE_DIR}/${key}.capp")
    file(GLOB_RECURSE app_resources CONFIGURE_DEPENDS
        "${CMAKE_CURRENT_LIST_DIR}/../${key}/resources/*")
    add_custom_command(
        OUTPUT "${package}"
        COMMAND "${CMAKE_COMMAND}" -E make_directory "${PICOOS_PACKAGE_DIR}"
        COMMAND "${CAPP_PACK}" pack-manifest
            "$<TARGET_FILE:${target}>"
            "${sram_arg}"
            "${CMAKE_CURRENT_LIST_DIR}/../${key}/app.toml" "${package}"
        DEPENDS ${target} ${sram_dependency} "${icon}" ${app_resources}
            "${CMAKE_CURRENT_LIST_DIR}/../${key}/app.toml" "${CAPP_PACK}"
        VERBATIM
    )
    add_custom_target(picoos_package_${key} DEPENDS "${package}")
    add_dependencies(picoos_app_packages picoos_package_${key})
endfunction()

include(../../cmake/SshLibraries.cmake)
file(GLOB PICOOS_APP_MANIFESTS CONFIGURE_DEPENDS "${CMAKE_CURRENT_LIST_DIR}/../*/app.toml")
list(SORT PICOOS_APP_MANIFESTS)
foreach(manifest IN LISTS PICOOS_APP_MANIFESTS)
    get_filename_component(app_directory "${manifest}" DIRECTORY)
    get_filename_component(key "${app_directory}" NAME)
    if(NOT key STREQUAL "hello")
        set(app_source "${app_directory}/src/main.cpp")
        if(EXISTS "${app_directory}/src/main.c")
            set(app_source "${app_directory}/src/main.c")
        endif()
        picoos_add_conformance_app(
            "${key}" "${app_source}" "${app_directory}/assets/icon.picon")
    endif()
endforeach()

