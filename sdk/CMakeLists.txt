add_library(calc_app_sdk INTERFACE)
add_library(calc::app_sdk ALIAS calc_app_sdk)

add_library(calc_dns STATIC src/dns.cpp src/dns_client.cpp)
add_library(calc::dns ALIAS calc_dns)
target_link_libraries(calc_dns PUBLIC calc::app_sdk)
calc_set_project_warnings(calc_dns)

target_include_directories(calc_app_sdk INTERFACE
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
)

target_compile_features(calc_app_sdk INTERFACE c_std_11 cxx_std_20)

add_library(calc_hash STATIC
    src/sha256.cpp
)
add_library(calc::hash ALIAS calc_hash)
target_link_libraries(calc_hash PUBLIC calc::app_sdk)
target_compile_features(calc_hash PUBLIC cxx_std_20)
calc_set_project_warnings(calc_hash)

add_library(calc_package_validator STATIC
    src/package_validator.cpp
)
add_library(calc::package_validator ALIAS calc_package_validator)
target_link_libraries(calc_package_validator PUBLIC calc::app_sdk calc::hash)
target_compile_features(calc_package_validator PUBLIC cxx_std_20)
calc_set_project_warnings(calc_package_validator)

add_library(calc_resource_service STATIC src/resource_service.cpp)
add_library(calc::resource_service ALIAS calc_resource_service)
target_link_libraries(calc_resource_service PUBLIC calc::package_validator)
target_compile_features(calc_resource_service PUBLIC cxx_std_20)
calc_set_project_warnings(calc_resource_service)

add_library(calc_capp_discovery STATIC
    src/capp_discovery.cpp
)
add_library(calc::capp_discovery ALIAS calc_capp_discovery)
target_link_libraries(calc_capp_discovery PUBLIC calc::app_sdk)
target_compile_features(calc_capp_discovery PUBLIC cxx_std_20)
calc_set_project_warnings(calc_capp_discovery)

add_library(calc_application_memory STATIC
    src/application_memory.cpp
)
add_library(calc::application_memory ALIAS calc_application_memory)
target_link_libraries(calc_application_memory PUBLIC calc::package_validator)
target_compile_features(calc_application_memory PUBLIC cxx_std_20)
calc_set_project_warnings(calc_application_memory)

add_library(calc_launch_state STATIC
    src/launch_state.cpp
)
add_library(calc::launch_state ALIAS calc_launch_state)
target_link_libraries(calc_launch_state PUBLIC calc::app_sdk)
target_compile_features(calc_launch_state PUBLIC cxx_std_20)
calc_set_project_warnings(calc_launch_state)

add_library(calc_foreground_exit STATIC
    src/foreground_exit.cpp
)
add_library(calc::foreground_exit ALIAS calc_foreground_exit)
target_link_libraries(calc_foreground_exit PUBLIC calc::app_sdk)
target_compile_features(calc_foreground_exit PUBLIC cxx_std_20)
calc_set_project_warnings(calc_foreground_exit)

add_library(calc_input_policy STATIC
    src/input_policy.cpp
)
add_library(calc::input_policy ALIAS calc_input_policy)
target_link_libraries(calc_input_policy PUBLIC calc::app_sdk)
target_compile_features(calc_input_policy PUBLIC cxx_std_20)
calc_set_project_warnings(calc_input_policy)

add_library(calc_scoped_path STATIC
    src/scoped_path.cpp
)
add_library(calc::scoped_path ALIAS calc_scoped_path)
target_link_libraries(calc_scoped_path PUBLIC calc::app_sdk)
target_compile_features(calc_scoped_path PUBLIC cxx_std_20)
calc_set_project_warnings(calc_scoped_path)

add_library(calc_atomic_file STATIC
    src/atomic_file.cpp
)
add_library(calc::atomic_file ALIAS calc_atomic_file)
target_link_libraries(calc_atomic_file PUBLIC calc::app_sdk)
target_compile_features(calc_atomic_file PUBLIC cxx_std_20)
calc_set_project_warnings(calc_atomic_file)

add_library(calc_wall_clock STATIC
    src/wall_clock.cpp
)
add_library(calc::wall_clock ALIAS calc_wall_clock)
target_link_libraries(calc_wall_clock PUBLIC calc::app_sdk)
target_compile_features(calc_wall_clock PUBLIC cxx_std_20)
calc_set_project_warnings(calc_wall_clock)

add_library(calc_launcher_model STATIC src/launcher_model.cpp)
add_library(calc::launcher_model ALIAS calc_launcher_model)
target_link_libraries(calc_launcher_model PUBLIC calc::app_sdk)
target_compile_features(calc_launcher_model PUBLIC cxx_std_20)
calc_set_project_warnings(calc_launcher_model)

add_library(calc_settings STATIC src/settings.cpp)
add_library(calc::settings ALIAS calc_settings)
target_link_libraries(calc_settings PUBLIC calc::app_sdk calc::wall_clock)
target_compile_features(calc_settings PUBLIC cxx_std_20)
calc_set_project_warnings(calc_settings)

add_library(calc_audio_model STATIC src/audio_model.cpp)
add_library(calc::audio_model ALIAS calc_audio_model)
target_link_libraries(calc_audio_model PUBLIC calc::app_sdk)
target_compile_features(calc_audio_model PUBLIC cxx_std_20)
calc_set_project_warnings(calc_audio_model)

add_library(calc_bluetooth_model STATIC
    src/ble_data_server.cpp
    src/bluetooth_model.cpp
    src/bluetooth_ui.cpp
    src/bluetooth_hid.cpp
    src/bluetooth_hid_owner.cpp
)
add_library(calc::bluetooth_model ALIAS calc_bluetooth_model)
target_link_libraries(calc_bluetooth_model PUBLIC calc::app_sdk)
target_compile_features(calc_bluetooth_model PUBLIC cxx_std_20)
calc_set_project_warnings(calc_bluetooth_model)

add_library(calc_external_memory STATIC src/external_memory.cpp)
add_library(calc_expansion_bus STATIC src/expansion_bus.cpp src/buffered_memory.cpp src/buffered_memory_service.cpp src/serial_psram.cpp)
add_library(calc::expansion_bus ALIAS calc_expansion_bus)
target_link_libraries(calc_expansion_bus PUBLIC calc::app_sdk)
target_compile_features(calc_expansion_bus PUBLIC cxx_std_20)
calc_set_project_warnings(calc_expansion_bus)
add_library(calc::external_memory ALIAS calc_external_memory)
target_link_libraries(calc_external_memory PUBLIC calc::app_sdk)
target_compile_features(calc_external_memory PUBLIC cxx_std_20)
calc_set_project_warnings(calc_external_memory)

add_library(calc_network_config STATIC src/network_config.cpp src/wifi_profiles.cpp src/wifi_ui.cpp src/ip_settings.cpp src/ip_settings_ui.cpp)
add_library(calc::network_config ALIAS calc_network_config)
target_link_libraries(calc_network_config PUBLIC calc::app_sdk calc::hash)
target_compile_features(calc_network_config PUBLIC cxx_std_20)
calc_set_project_warnings(calc_network_config)

add_library(calc_share_catalog STATIC
    src/share_catalog.cpp
    src/share_ui.cpp
)
add_library(calc::share_catalog ALIAS calc_share_catalog)
target_link_libraries(calc_share_catalog PUBLIC calc::app_sdk)
target_compile_features(calc_share_catalog PUBLIC cxx_std_20)
calc_set_project_warnings(calc_share_catalog)

add_library(calc_network_export STATIC src/network_export.cpp)
add_library(calc::network_export ALIAS calc_network_export)
target_link_libraries(calc_network_export PUBLIC calc::app_sdk calc::scoped_path)
target_compile_features(calc_network_export PUBLIC cxx_std_20)
calc_set_project_warnings(calc_network_export)

add_library(calc_network_import STATIC src/network_import.cpp)
add_library(calc::network_import ALIAS calc_network_import)
target_link_libraries(calc_network_import PUBLIC calc::network_export calc::scoped_path)
target_compile_features(calc_network_import PUBLIC cxx_std_20)
calc_set_project_warnings(calc_network_import)

add_library(calc_network_transfer STATIC src/network_transfer.cpp)
add_library(calc::network_transfer ALIAS calc_network_transfer)
target_link_libraries(calc_network_transfer PUBLIC calc::network_export)
target_compile_features(calc_network_transfer PUBLIC cxx_std_20)
calc_set_project_warnings(calc_network_transfer)

add_library(calc_pdf STATIC src/pdf.cpp)
add_library(calc::pdf ALIAS calc_pdf)
target_link_libraries(calc_pdf PUBLIC calc::app_sdk)
target_compile_features(calc_pdf PUBLIC cxx_std_20)
calc_set_project_warnings(calc_pdf)

add_library(calc_printer STATIC src/printer.cpp)
add_library(calc::printer ALIAS calc_printer)
target_link_libraries(calc_printer PUBLIC calc::app_sdk)
target_compile_features(calc_printer PUBLIC cxx_std_20)
calc_set_project_warnings(calc_printer)

add_library(calc_printer_manager STATIC src/printer_manager.cpp)
add_library(calc::printer_manager ALIAS calc_printer_manager)
target_link_libraries(calc_printer_manager PUBLIC calc::printer)
target_compile_features(calc_printer_manager PUBLIC cxx_std_20)
calc_set_project_warnings(calc_printer_manager)

add_library(calc_printer_ui STATIC src/printer_ui.cpp)
add_library(calc::printer_ui ALIAS calc_printer_ui)
target_link_libraries(calc_printer_ui PUBLIC calc::printer_manager)
target_compile_features(calc_printer_ui PUBLIC cxx_std_20)
calc_set_project_warnings(calc_printer_ui)

add_library(calc_lab_test_protocol STATIC src/lab_test_protocol.cpp)
add_library(calc::lab_test_protocol ALIAS calc_lab_test_protocol)
target_link_libraries(calc_lab_test_protocol PUBLIC calc::app_sdk)
target_compile_features(calc_lab_test_protocol PUBLIC cxx_std_20)
if(MSVC)
    set_property(TARGET calc_lab_test_protocol PROPERTY
        MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()
calc_set_project_warnings(calc_lab_test_protocol)

add_library(calc_network_discovery STATIC src/network_discovery.cpp)
add_library(calc::network_discovery ALIAS calc_network_discovery)
target_link_libraries(calc_network_discovery PUBLIC calc::app_sdk)
target_compile_features(calc_network_discovery PUBLIC cxx_std_20)
calc_set_project_warnings(calc_network_discovery)

add_library(calc_mdns STATIC src/mdns.cpp)
add_library(calc::mdns ALIAS calc_mdns)
target_link_libraries(calc_mdns PUBLIC calc::app_sdk)
target_compile_features(calc_mdns PUBLIC cxx_std_20)
calc_set_project_warnings(calc_mdns)

add_library(calc_printer_mdns STATIC src/printer_mdns.cpp)
add_library(calc::printer_mdns ALIAS calc_printer_mdns)
target_link_libraries(calc_printer_mdns PUBLIC
    calc::mdns calc::network_discovery calc::printer)
target_compile_features(calc_printer_mdns PUBLIC cxx_std_20)
calc_set_project_warnings(calc_printer_mdns)

add_library(calc_ipp STATIC src/ipp.cpp)
add_library(calc::ipp ALIAS calc_ipp)
target_link_libraries(calc_ipp PUBLIC calc::printer)
target_compile_features(calc_ipp PUBLIC cxx_std_20)
calc_set_project_warnings(calc_ipp)

add_library(calc_printer_snmp STATIC src/printer_snmp.cpp)
add_library(calc::printer_snmp ALIAS calc_printer_snmp)
target_link_libraries(calc_printer_snmp PUBLIC calc::printer)
target_compile_features(calc_printer_snmp PUBLIC cxx_std_20)
calc_set_project_warnings(calc_printer_snmp)

add_library(calc_document_service STATIC src/document_service.cpp)
add_library(calc::document_service ALIAS calc_document_service)
target_link_libraries(calc_document_service PUBLIC calc::pdf calc::scoped_path)
target_compile_features(calc_document_service PUBLIC cxx_std_20)
calc_set_project_warnings(calc_document_service)

add_library(calc_print_job STATIC src/print_job.cpp)
add_library(calc::print_job ALIAS calc_print_job)
target_link_libraries(calc_print_job PUBLIC calc::app_sdk)
target_compile_features(calc_print_job PUBLIC cxx_std_20)
calc_set_project_warnings(calc_print_job)

add_library(calc_postscript STATIC src/postscript.cpp)
add_library(calc::postscript ALIAS calc_postscript)
target_link_libraries(calc_postscript PUBLIC calc::pdf)
target_compile_features(calc_postscript PUBLIC cxx_std_20)
calc_set_project_warnings(calc_postscript)

add_library(calc_pcl5 STATIC src/pcl5.cpp)
add_library(calc::pcl5 ALIAS calc_pcl5)
target_link_libraries(calc_pcl5 PUBLIC calc::pdf)
target_compile_features(calc_pcl5 PUBLIC cxx_std_20)
calc_set_project_warnings(calc_pcl5)

add_library(calc_plain_text STATIC src/plain_text.cpp)
add_library(calc::plain_text ALIAS calc_plain_text)
target_link_libraries(calc_plain_text PUBLIC calc::pdf)
target_compile_features(calc_plain_text PUBLIC cxx_std_20)
calc_set_project_warnings(calc_plain_text)

add_library(calc_print_renderer STATIC src/print_renderer.cpp src/pwg_raster.cpp src/ipp_job.cpp)
add_library(calc::print_renderer ALIAS calc_print_renderer)
target_link_libraries(calc_print_renderer PUBLIC
    calc::printer calc::pdf calc::postscript calc::pcl5 calc::plain_text)
target_compile_features(calc_print_renderer PUBLIC cxx_std_20)
calc_set_project_warnings(calc_print_renderer)

add_library(calc_print_service STATIC src/print_service.cpp)
add_library(calc::print_service ALIAS calc_print_service)
target_link_libraries(calc_print_service PUBLIC
    calc::print_job calc::print_renderer calc::printer_manager)
target_compile_features(calc_print_service PUBLIC cxx_std_20)
calc_set_project_warnings(calc_print_service)

add_library(calc_accessory_spi STATIC src/accessory_spi.cpp)
add_library(calc::accessory_spi ALIAS calc_accessory_spi)
target_link_libraries(calc_accessory_spi PUBLIC calc::app_sdk)
target_compile_features(calc_accessory_spi PUBLIC cxx_std_20)
calc_set_project_warnings(calc_accessory_spi)

add_library(calc_w5500 STATIC src/w5500.cpp src/dhcp_client.cpp)
add_library(calc::w5500 ALIAS calc_w5500)
target_link_libraries(calc_w5500 PUBLIC calc::app_sdk calc::network_config)
target_compile_features(calc_w5500 PUBLIC cxx_std_20)
calc_set_project_warnings(calc_w5500)

add_library(calc_accessory_io STATIC src/accessory_io.cpp)
add_library(calc::accessory_io ALIAS calc_accessory_io)
target_link_libraries(calc_accessory_io PUBLIC calc::app_sdk)
target_compile_features(calc_accessory_io PUBLIC cxx_std_20)
calc_set_project_warnings(calc_accessory_io)

add_library(calc_infrared_model STATIC src/infrared_model.cpp)
add_library(calc::infrared_model ALIAS calc_infrared_model)
target_link_libraries(calc_infrared_model PUBLIC calc::accessory_io)
target_compile_features(calc_infrared_model PUBLIC cxx_std_20)
calc_set_project_warnings(calc_infrared_model)

add_library(calc_identity_audit STATIC src/identity_audit.cpp)
add_library(calc::identity_audit ALIAS calc_identity_audit)
target_link_libraries(calc_identity_audit PUBLIC calc::app_sdk)
target_compile_features(calc_identity_audit PUBLIC cxx_std_20)
calc_set_project_warnings(calc_identity_audit)

add_library(calc_power_model STATIC src/power_model.cpp)
add_library(calc::power_model ALIAS calc_power_model)
target_link_libraries(calc_power_model PUBLIC calc::app_sdk)
target_compile_features(calc_power_model PUBLIC cxx_std_20)
calc_set_project_warnings(calc_power_model)

add_library(calc_release_info STATIC src/release_info.cpp)
add_library(calc::release_info ALIAS calc_release_info)
target_link_libraries(calc_release_info PUBLIC calc::app_sdk)
target_compile_features(calc_release_info PUBLIC cxx_std_20)
calc_set_project_warnings(calc_release_info)
