if(NOT WIN32)
    return()
endif()

add_executable(picoos-lab-tester WIN32 src/main.cpp)
target_link_libraries(picoos-lab-tester PRIVATE
    calc::lab_test_protocol
    user32
    gdi32
    advapi32
    shell32
    iphlpapi
    ws2_32
)
target_compile_definitions(picoos-lab-tester PRIVATE
    WIN32_LEAN_AND_MEAN
    NOMINMAX
    UNICODE
    _UNICODE
)
if(MSVC)
    set_property(TARGET picoos-lab-tester PROPERTY
        MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()
calc_set_project_warnings(picoos-lab-tester)
