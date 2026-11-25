cmake_minimum_required(VERSION 3.24)
include("${PICO_SDK_PATH}/external/pico_sdk_import.cmake")
project(picoos_w5500_picocalc_probe LANGUAGES C CXX ASM)
set(CMAKE_C_STANDARD 11)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
pico_sdk_init()
if(NOT PICO_BOARD STREQUAL "pico2_w")
    message(FATAL_ERROR "This probe is only for the standard Pico 2 W in PicoCalc")
endif()
set(ROOT "${CMAKE_CURRENT_LIST_DIR}/../..")
add_executable(picoos-w5500-picocalc
    main.cpp
    ${ROOT}/firmware/src/hal/aligned_w5500_spi.cpp
    ${ROOT}/firmware/src/hal/expansion_bus.cpp
    ${ROOT}/sdk/src/accessory_spi.cpp
    ${ROOT}/sdk/src/w5500.cpp
    ${ROOT}/sdk/src/expansion_bus.cpp)
target_include_directories(picoos-w5500-picocalc PRIVATE
    ${ROOT}/firmware/src ${ROOT}/sdk/include)
pico_generate_pio_header(picoos-w5500-picocalc
    ${ROOT}/firmware/src/hal/accessory_spi.pio)
target_link_libraries(picoos-w5500-picocalc PRIVATE
    pico_stdlib hardware_pio hardware_clocks hardware_watchdog)
target_compile_options(picoos-w5500-picocalc PRIVATE -Wall -Wextra -Werror -fstack-usage)
pico_enable_stdio_usb(picoos-w5500-picocalc 1)
pico_enable_stdio_uart(picoos-w5500-picocalc 0)
pico_add_extra_outputs(picoos-w5500-picocalc)
