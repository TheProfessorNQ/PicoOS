cmake_minimum_required(VERSION 3.24)

project(picoos
    VERSION 0.1.0
    DESCRIPTION "Native application shell and SDK for the ClockworkPi PicoCalc"
    LANGUAGES C CXX
)

option(CALC_BUILD_HOST_TOOLS "Build host-side package tools" ON)
option(CALC_BUILD_TESTS "Build host-side tests" ON)
option(CALC_BUILD_REFERENCE_APPS "Build reference applications for the host simulator" ON)
option(CALC_BUILD_SIMULATOR "Build the dependency-free Windows simulator" ON)
option(CALC_ENABLE_STRICT_WARNINGS "Treat project warnings as errors" ON)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake")
include(CalcWarnings)

add_subdirectory(sdk)
add_subdirectory(controller)

if(CALC_BUILD_HOST_TOOLS)
    add_subdirectory(tools/capp-pack)
    add_subdirectory(tools/font-sheet)
    add_subdirectory(tools/lab-tester)
    add_subdirectory(tools/w5500-lab-listener)
endif()

if(CALC_BUILD_REFERENCE_APPS)
    file(GLOB PICOOS_HOST_APP_CMAKES CONFIGURE_DEPENDS
        RELATIVE "${CMAKE_CURRENT_SOURCE_DIR}" "apps/*/CMakeLists.txt")
    list(SORT PICOOS_HOST_APP_CMAKES)
    set(PICOOS_HOST_MODULE_REGISTRY "")
    foreach(app_cmake IN LISTS PICOOS_HOST_APP_CMAKES)
        get_filename_component(app_directory "${app_cmake}" DIRECTORY)
        if(NOT app_directory STREQUAL "apps/device")
            add_subdirectory("${app_directory}")
            get_filename_component(app_slug "${app_directory}" NAME)
            string(REPLACE "-" "_" app_target_key "${app_slug}")
            set(app_target "picoos_${app_target_key}")
            file(READ "${CMAKE_CURRENT_SOURCE_DIR}/${app_directory}/app.toml" app_manifest)
            string(REGEX MATCH
                "id[ \t]*=[ \t]*\"([0-9A-Fa-f-]+)\""
                app_id_match "${app_manifest}")
            if(NOT app_id_match OR NOT TARGET ${app_target})
                message(FATAL_ERROR "Could not register host module for ${app_slug}")
            endif()
            string(APPEND PICOOS_HOST_MODULE_REGISTRY
                "${CMAKE_MATCH_1}\t${app_slug}/$<TARGET_FILE_NAME:${app_target}>\n")
        endif()
    endforeach()
    file(GENERATE
        OUTPUT "${CMAKE_BINARY_DIR}/apps/picoos-modules.tsv"
        CONTENT "${PICOOS_HOST_MODULE_REGISTRY}"
    )
endif()

if(CALC_BUILD_SIMULATOR)
    add_subdirectory(simulator)
endif()

if(CALC_BUILD_TESTS)
    include(CTest)
    enable_testing()
    add_subdirectory(tests)
endif()
