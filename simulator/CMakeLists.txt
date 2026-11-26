if(NOT WIN32)
    message(STATUS "picoos-sim is currently available only on Windows")
    return()
endif()

add_executable(picoos-sim
    src/main.cpp
    src/host_buffered_memory.cpp
    src/host_export.cpp
    src/host_import.cpp
    src/host_files.cpp
    src/host_app_store.cpp
    src/host_print_backend.cpp
    src/host_printer_discovery.cpp
    src/host_printer_store.cpp
    src/host_share_store.cpp
    src/host_wifi_store.cpp
    src/host_tcp_stream.cpp
    src/host_wall_clock.cpp
)

target_link_libraries(picoos-sim PRIVATE
    calc::app_sdk
    calc::bluetooth_model
    calc::expansion_bus
    calc::audio_model
    calc::external_memory
    calc::document_service
    calc::foreground_exit
    calc::input_policy
    calc::settings
    calc::wall_clock
    calc::accessory_io
    calc::infrared_model
    calc::ipp
    calc::printer_snmp
    calc::network_export
    calc::network_import
    calc::network_config
    calc::share_catalog
    calc::printer_manager
    calc::printer_mdns
    calc::printer_ui
    calc::print_service
    calc::resource_service
    calc::atomic_file
    calc::capp_discovery
    calc::capp_format
    calc::scoped_path
    user32
    gdi32
    iphlpapi
    ws2_32
    bcrypt
)

target_compile_definitions(picoos-sim PRIVATE
    WIN32_LEAN_AND_MEAN
    NOMINMAX
    UNICODE
    _UNICODE
)

calc_set_project_warnings(picoos-sim)
