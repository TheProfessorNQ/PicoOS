if(NOT WIN32)
    return()
endif()

add_executable(picoos-w5500-listener main.cpp)
target_link_libraries(picoos-w5500-listener PRIVATE ws2_32)
target_compile_definitions(picoos-w5500-listener PRIVATE
    WIN32_LEAN_AND_MEAN
    NOMINMAX
)
if(MSVC)
    set_property(TARGET picoos-w5500-listener PROPERTY
        MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()
calc_set_project_warnings(picoos-w5500-listener)
