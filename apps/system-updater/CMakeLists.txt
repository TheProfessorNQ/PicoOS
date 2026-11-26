add_library(picoos_system_updater MODULE src/main.cpp)
target_link_libraries(picoos_system_updater PRIVATE calc::app_sdk)
include(../../cmake/UpdaterTls.cmake)
picoos_link_updater(picoos_system_updater)
set_target_properties(picoos_system_updater PROPERTIES PREFIX "" OUTPUT_NAME "picoos-system-updater")

add_executable(picoos_ota_download_check EXCLUDE_FROM_ALL ../../tests/ota/download.cpp ../../simulator/src/host_tcp_stream.cpp ../../simulator/src/host_files.cpp)
target_link_libraries(picoos_ota_download_check PRIVATE calc::app_sdk calc::atomic_file calc::scoped_path update_tls ws2_32 bcrypt)
target_compile_definitions(picoos_ota_download_check PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
