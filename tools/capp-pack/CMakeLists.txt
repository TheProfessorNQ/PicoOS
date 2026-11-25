add_library(capp_format STATIC
    src/capp_reader.cpp
    src/elf_reader.cpp
    src/fixture_writer.cpp
    src/icon_reader.cpp
    src/manifest_reader.cpp
    src/package_writer.cpp
)
add_library(calc::capp_format ALIAS capp_format)

target_include_directories(capp_format PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/src
)
target_link_libraries(capp_format PUBLIC calc::app_sdk calc::hash)
target_compile_features(capp_format PUBLIC cxx_std_20)
calc_set_project_warnings(capp_format)

add_executable(capp-pack
    src/main.cpp
)
target_link_libraries(capp-pack PRIVATE calc::capp_format)
calc_set_project_warnings(capp-pack)

set_target_properties(capp-pack PROPERTIES
    OUTPUT_NAME "capp-pack"
)
