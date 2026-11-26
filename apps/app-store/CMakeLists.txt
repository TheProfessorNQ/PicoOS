include(../../cmake/UpdaterTls.cmake)
add_library(picoos_app_store MODULE src/main.cpp)
target_link_libraries(picoos_app_store PRIVATE calc::app_sdk)
picoos_link_updater(picoos_app_store)
set_target_properties(picoos_app_store PROPERTIES PREFIX "" OUTPUT_NAME "picoos-app-store")

if(WIN32)
    add_executable(picoos_store_check EXCLUDE_FROM_ALL ../../tests/ota/store.cpp
        ../../simulator/src/host_tcp_stream.cpp ../../simulator/src/host_files.cpp ../../simulator/src/host_app_store.cpp)
    target_link_libraries(picoos_store_check PRIVATE calc::app_sdk calc::capp_format calc::capp_discovery
        calc::atomic_file calc::scoped_path update_tls ws2_32 bcrypt)
    target_compile_definitions(picoos_store_check PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
endif()
