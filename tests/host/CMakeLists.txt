add_executable(calc_feature_fit_tests test_feature_fit.cpp)
target_link_libraries(calc_feature_fit_tests PRIVATE calc::app_sdk)
calc_set_project_warnings(calc_feature_fit_tests)
add_test(NAME calc_feature_fit_tests COMMAND calc_feature_fit_tests)
add_executable(calc_feature_fit_ui_tests test_feature_fit_ui.cpp ../../apps/feature-fit/src/main.cpp)
target_link_libraries(calc_feature_fit_ui_tests PRIVATE calc::app_sdk)
target_compile_definitions(calc_feature_fit_ui_tests PRIVATE FIT_SCREEN_DIR="${CMAKE_BINARY_DIR}/feature-fit-screens")
calc_set_project_warnings(calc_feature_fit_ui_tests)
add_test(NAME calc_feature_fit_ui_tests COMMAND calc_feature_fit_ui_tests)
add_executable(calc_keyboard_startup_tests test_keyboard_startup.cpp)
add_executable(calc_sleep_indicator_tests test_sleep_indicators.cpp)
target_include_directories(calc_sleep_indicator_tests PRIVATE status_led_stubs ../../firmware/src)
calc_set_project_warnings(calc_sleep_indicator_tests)
add_test(NAME calc_sleep_indicator_tests COMMAND calc_sleep_indicator_tests)
add_executable(calc_standby_hal_tests test_standby_hal.cpp ../../firmware/src/hal/standby.cpp)
target_include_directories(calc_standby_hal_tests PRIVATE standby_stubs ../../firmware/src)
calc_set_project_warnings(calc_standby_hal_tests)
add_test(NAME calc_standby_hal_tests COMMAND calc_standby_hal_tests)
add_executable(calc_dns_tests test_dns.cpp)
target_link_libraries(calc_dns_tests PRIVATE calc::dns)
calc_set_project_warnings(calc_dns_tests)
add_test(NAME calc_dns_tests COMMAND calc_dns_tests)
add_executable(calc_dns_client_tests test_dns_client.cpp)
target_link_libraries(calc_dns_client_tests PRIVATE calc::dns)
calc_set_project_warnings(calc_dns_client_tests)
add_test(NAME calc_dns_client_tests COMMAND calc_dns_client_tests)
add_executable(calc_storage_startup_tests test_storage_startup.cpp)
target_include_directories(calc_storage_startup_tests PRIVATE catalog_stubs ../../firmware/src)
calc_set_project_warnings(calc_storage_startup_tests)
add_test(NAME calc_storage_startup_tests COMMAND calc_storage_startup_tests)
add_executable(calc_storage_shutdown_tests test_storage_shutdown.cpp)
target_include_directories(calc_storage_shutdown_tests PRIVATE catalog_stubs ../../firmware/src)
calc_set_project_warnings(calc_storage_shutdown_tests)
add_test(NAME calc_storage_shutdown_tests COMMAND calc_storage_shutdown_tests)
add_executable(calc_runner_cleanup_tests test_runner_cleanup.cpp ../../firmware/src/app/runner.cpp)
target_include_directories(calc_runner_cleanup_tests PRIVATE catalog_stubs ../../firmware/src)
target_link_libraries(calc_runner_cleanup_tests PRIVATE calc::app_sdk)
calc_set_project_warnings(calc_runner_cleanup_tests)
add_test(NAME calc_runner_cleanup_tests COMMAND calc_runner_cleanup_tests)
add_executable(calc_shared_memory_network_tests test_shared_memory_network.cpp)
target_include_directories(calc_shared_memory_network_tests PRIVATE ../../apps/shared-memory-network/src)
target_link_libraries(calc_shared_memory_network_tests PRIVATE calc::app_sdk)
calc_set_project_warnings(calc_shared_memory_network_tests)
add_test(NAME calc_shared_memory_network_tests COMMAND calc_shared_memory_network_tests)
add_executable(calc_slider_tests test_slider.cpp)
target_link_libraries(calc_slider_tests PRIVATE calc::app_sdk)
calc_set_project_warnings(calc_slider_tests)
add_test(NAME calc_slider_tests COMMAND calc_slider_tests)
target_include_directories(calc_keyboard_startup_tests PRIVATE ../../firmware/src)
calc_set_project_warnings(calc_keyboard_startup_tests)
add_test(NAME calc_keyboard_startup_tests COMMAND calc_keyboard_startup_tests)

add_executable(calc_saved_catalog_tests test_saved_catalog.cpp ../../firmware/src/app/catalog.cpp)
target_include_directories(calc_saved_catalog_tests PRIVATE catalog_stubs ../../firmware/src)
target_link_libraries(calc_saved_catalog_tests PRIVATE calc::capp_discovery calc::identity_audit calc::settings)
calc_set_project_warnings(calc_saved_catalog_tests)
set(CALC_SAVED_CATALOG_FIXTURE "${CMAKE_CURRENT_BINARY_DIR}/saved-catalog.capp")
add_custom_command(OUTPUT "${CALC_SAVED_CATALOG_FIXTURE}"
    COMMAND $<TARGET_FILE:capp-pack> fixture "${CALC_SAVED_CATALOG_FIXTURE}"
    DEPENDS capp-pack VERBATIM)
add_custom_target(calc_saved_catalog_fixture DEPENDS "${CALC_SAVED_CATALOG_FIXTURE}")
add_dependencies(calc_saved_catalog_tests calc_saved_catalog_fixture)
add_test(NAME calc_saved_catalog_tests COMMAND calc_saved_catalog_tests "${CALC_SAVED_CATALOG_FIXTURE}")

add_executable(calc_settings_view_tests test_settings_view_state.cpp)
target_include_directories(calc_settings_view_tests PRIVATE ../../firmware/src)
target_link_libraries(calc_settings_view_tests PRIVATE calc::app_sdk)
calc_set_project_warnings(calc_settings_view_tests)
add_test(NAME calc_settings_view_tests COMMAND calc_settings_view_tests)

add_executable(calc_printer_view_tests test_printer_view_state.cpp)
target_include_directories(calc_printer_view_tests PRIVATE ../../firmware/src)
target_link_libraries(calc_printer_view_tests PRIVATE calc::printer_ui)
calc_set_project_warnings(calc_printer_view_tests)
add_test(NAME calc_printer_view_tests COMMAND calc_printer_view_tests)

add_executable(calc_share_view_tests test_share_view_state.cpp)
target_include_directories(calc_share_view_tests PRIVATE ../../firmware/src)
target_link_libraries(calc_share_view_tests PRIVATE calc::share_catalog)
calc_set_project_warnings(calc_share_view_tests)
add_test(NAME calc_share_view_tests COMMAND calc_share_view_tests)

add_executable(calc_directory_page_tests test_directory_page.cpp)
target_link_libraries(calc_directory_page_tests PRIVATE calc::network_import)
calc_set_project_warnings(calc_directory_page_tests)
add_test(NAME calc_directory_page_tests COMMAND calc_directory_page_tests)

add_executable(calc_printer_snmp_tests test_printer_snmp.cpp)
target_link_libraries(calc_printer_snmp_tests PRIVATE calc::printer_snmp)
calc_set_project_warnings(calc_printer_snmp_tests)
add_test(NAME calc_printer_snmp_tests COMMAND calc_printer_snmp_tests)

add_executable(calc_format_tests
    test_capp_format.cpp
)
target_link_libraries(calc_format_tests PRIVATE calc::capp_format)
calc_set_project_warnings(calc_format_tests)

add_test(NAME calc_format_tests COMMAND calc_format_tests)

add_executable(calc_capp_discovery_tests
    test_capp_discovery.cpp
)
target_link_libraries(calc_capp_discovery_tests PRIVATE calc::capp_discovery)
calc_set_project_warnings(calc_capp_discovery_tests)

add_test(NAME calc_capp_discovery_tests COMMAND calc_capp_discovery_tests)

add_executable(calc_cache_tests
    test_cache_install.cpp
    ../../firmware/src/app/cache.cpp
    ../../firmware/src/app/flash_store.cpp
)
target_include_directories(calc_cache_tests PRIVATE ../../firmware/src)
target_link_libraries(calc_cache_tests PRIVATE calc::app_sdk calc::hash)
calc_set_project_warnings(calc_cache_tests)

add_test(NAME calc_cache_tests COMMAND calc_cache_tests)

add_executable(calc_pinned_store_tests
    test_pinned_store.cpp
    ../../firmware/src/app/cache.cpp
    ../../firmware/src/app/pinned_store.cpp
    ../../firmware/src/app/flash_store.cpp
)
target_include_directories(calc_pinned_store_tests PRIVATE ../../firmware/src)
target_link_libraries(calc_pinned_store_tests PRIVATE calc::app_sdk calc::hash calc::package_validator)
calc_set_project_warnings(calc_pinned_store_tests)

add_test(NAME calc_pinned_store_tests COMMAND calc_pinned_store_tests)

add_executable(calc_compaction_progress_tests test_compaction_progress.cpp
    ../../firmware/src/app/loader.cpp ../../firmware/src/app/package_file.cpp
    ../../firmware/src/app/cache.cpp ../../firmware/src/app/pinned_store.cpp
    ../../firmware/src/app/flash_store.cpp)
target_include_directories(calc_compaction_progress_tests PRIVATE catalog_stubs ../../firmware/src)
target_link_libraries(calc_compaction_progress_tests PRIVATE calc::capp_format calc::application_memory)
calc_set_project_warnings(calc_compaction_progress_tests)
add_test(NAME calc_compaction_progress_tests COMMAND calc_compaction_progress_tests)

add_executable(calc_package_stream_tests
    test_package_stream.cpp
    ../../firmware/src/app/cache.cpp
    ../../firmware/src/app/flash_store.cpp
)
target_include_directories(calc_package_stream_tests PRIVATE ../../firmware/src)
target_link_libraries(calc_package_stream_tests PRIVATE
    calc::app_sdk
    calc::application_memory
    calc::capp_format
    calc::package_validator
)
calc_set_project_warnings(calc_package_stream_tests)

add_test(NAME calc_package_stream_tests COMMAND calc_package_stream_tests)

add_executable(calc_resource_service_tests test_resource_service.cpp)
target_link_libraries(calc_resource_service_tests PRIVATE
    calc::capp_format
    calc::resource_service
)
calc_set_project_warnings(calc_resource_service_tests)
add_test(NAME calc_resource_service_tests COMMAND calc_resource_service_tests)

add_executable(calc_application_memory_tests
    test_application_memory.cpp
)
target_link_libraries(calc_application_memory_tests PRIVATE
    calc::application_memory
    calc::capp_format
)
calc_set_project_warnings(calc_application_memory_tests)

add_test(NAME calc_application_memory_tests COMMAND calc_application_memory_tests)

add_executable(calc_launch_state_tests
    test_launch_state.cpp
)
target_link_libraries(calc_launch_state_tests PRIVATE calc::launch_state)
calc_set_project_warnings(calc_launch_state_tests)

add_test(NAME calc_launch_state_tests COMMAND calc_launch_state_tests)

add_executable(calc_application_session_tests test_application_session.cpp)
target_include_directories(calc_application_session_tests PRIVATE ../../firmware/src)
target_link_libraries(calc_application_session_tests PRIVATE calc::app_sdk)
calc_set_project_warnings(calc_application_session_tests)
add_test(NAME calc_application_session_tests COMMAND calc_application_session_tests)

add_executable(calc_fault_record_tests test_fault_record.cpp)
target_include_directories(calc_fault_record_tests PRIVATE ../../firmware/src)
target_link_libraries(calc_fault_record_tests PRIVATE calc::app_sdk)
calc_set_project_warnings(calc_fault_record_tests)
add_test(NAME calc_fault_record_tests COMMAND calc_fault_record_tests)

add_executable(calc_bluetooth_hid_owner_tests test_bluetooth_hid_owner.cpp)
add_executable(calc_bluetooth_hid_events_tests test_bluetooth_hid_events.cpp)
target_include_directories(calc_bluetooth_hid_events_tests PRIVATE ../../firmware/src)
calc_set_project_warnings(calc_bluetooth_hid_events_tests)
add_test(NAME calc_bluetooth_hid_events_tests COMMAND calc_bluetooth_hid_events_tests)
target_link_libraries(calc_bluetooth_hid_owner_tests PRIVATE calc::bluetooth_model)
calc_set_project_warnings(calc_bluetooth_hid_owner_tests)
add_test(NAME calc_bluetooth_hid_owner_tests COMMAND calc_bluetooth_hid_owner_tests)

add_executable(calc_device_files_tests test_device_files.cpp ../../firmware/src/app/files.cpp)
target_include_directories(calc_device_files_tests PRIVATE usb_file_stubs clock_stubs ../../firmware/src)
target_link_libraries(calc_device_files_tests PRIVATE calc::app_sdk calc::atomic_file calc::scoped_path)
calc_set_project_warnings(calc_device_files_tests)
add_test(NAME calc_device_files_tests COMMAND calc_device_files_tests)

add_executable(calc_foreground_exit_tests
    test_foreground_exit.cpp
)
target_link_libraries(calc_foreground_exit_tests PRIVATE calc::foreground_exit)
calc_set_project_warnings(calc_foreground_exit_tests)

add_test(NAME calc_foreground_exit_tests COMMAND calc_foreground_exit_tests)

add_executable(calc_input_policy_tests
    test_input_policy.cpp
)
target_link_libraries(calc_input_policy_tests PRIVATE calc::input_policy)
calc_set_project_warnings(calc_input_policy_tests)
add_test(NAME calc_input_policy_tests COMMAND calc_input_policy_tests)

add_executable(calc_scoped_path_tests
    test_scoped_path.cpp
)
target_link_libraries(calc_scoped_path_tests PRIVATE calc::scoped_path)
calc_set_project_warnings(calc_scoped_path_tests)

add_test(NAME calc_scoped_path_tests COMMAND calc_scoped_path_tests)

add_executable(calc_atomic_file_tests
    test_atomic_file.cpp
)
target_link_libraries(calc_atomic_file_tests PRIVATE calc::atomic_file)
calc_set_project_warnings(calc_atomic_file_tests)

add_test(NAME calc_atomic_file_tests COMMAND calc_atomic_file_tests)

if(WIN32)
    add_executable(calc_host_files_tests
        test_host_files.cpp
        ../../simulator/src/host_files.cpp
    )
    target_include_directories(calc_host_files_tests PRIVATE ../../simulator/src)
    target_link_libraries(calc_host_files_tests PRIVATE
        calc::app_sdk
        calc::atomic_file
        calc::scoped_path
    )
    calc_set_project_warnings(calc_host_files_tests)

    add_test(NAME calc_host_files_tests COMMAND calc_host_files_tests)

    add_executable(calc_document_service_tests
        test_document_service.cpp
        ../../simulator/src/host_files.cpp
    )
    target_include_directories(calc_document_service_tests PRIVATE ../../simulator/src)
    target_link_libraries(calc_document_service_tests PRIVATE
        calc::document_service
        calc::atomic_file
        calc::scoped_path
    )
    calc_set_project_warnings(calc_document_service_tests)
    add_test(NAME calc_document_service_tests COMMAND calc_document_service_tests)

    add_executable(calc_host_printer_store_tests
        test_host_printer_store.cpp
        ../../simulator/src/host_printer_store.cpp
    )
    target_include_directories(calc_host_printer_store_tests PRIVATE ../../simulator/src)
    target_link_libraries(calc_host_printer_store_tests PRIVATE
        calc::printer_manager
        calc::atomic_file
    )
    calc_set_project_warnings(calc_host_printer_store_tests)
    add_test(NAME calc_host_printer_store_tests COMMAND calc_host_printer_store_tests)

    add_executable(calc_share_catalog_tests
        test_share_catalog.cpp
        ../../simulator/src/host_share_store.cpp
    )
    target_include_directories(calc_share_catalog_tests PRIVATE ../../simulator/src)
    target_link_libraries(calc_share_catalog_tests PRIVATE
        calc::share_catalog
        calc::atomic_file
    )
    calc_set_project_warnings(calc_share_catalog_tests)
    add_test(NAME calc_share_catalog_tests COMMAND calc_share_catalog_tests)

    add_executable(calc_share_ui_tests test_share_ui.cpp)
    target_link_libraries(calc_share_ui_tests PRIVATE calc::share_catalog)
    calc_set_project_warnings(calc_share_ui_tests)
    add_test(NAME calc_share_ui_tests COMMAND calc_share_ui_tests)

    add_executable(calc_print_pipeline_tests
        test_print_pipeline.cpp
        ../../simulator/src/host_tcp_stream.cpp
    )
    target_include_directories(calc_print_pipeline_tests PRIVATE ../../simulator/src)
    target_link_libraries(calc_print_pipeline_tests PRIVATE
        calc::print_job
        calc::print_renderer
        ws2_32
    )
    target_compile_definitions(calc_print_pipeline_tests PRIVATE
        WIN32_LEAN_AND_MEAN NOMINMAX)
    calc_set_project_warnings(calc_print_pipeline_tests)
    add_test(NAME calc_print_pipeline_tests COMMAND calc_print_pipeline_tests)

    add_executable(calc_host_print_service_tests
        test_host_print_service.cpp
        ../../simulator/src/host_print_backend.cpp
        ../../simulator/src/host_printer_store.cpp
        ../../simulator/src/host_tcp_stream.cpp
    )
    target_include_directories(calc_host_print_service_tests PRIVATE ../../simulator/src)
    target_link_libraries(calc_host_print_service_tests PRIVATE
        calc::print_service calc::atomic_file ws2_32)
    target_compile_definitions(calc_host_print_service_tests PRIVATE
        WIN32_LEAN_AND_MEAN NOMINMAX)
    calc_set_project_warnings(calc_host_print_service_tests)
    add_test(NAME calc_host_print_service_tests COMMAND calc_host_print_service_tests)
endif()

add_executable(calc_wall_clock_tests
    test_wall_clock.cpp
)
target_link_libraries(calc_wall_clock_tests PRIVATE calc::wall_clock)
calc_set_project_warnings(calc_wall_clock_tests)

add_test(NAME calc_wall_clock_tests COMMAND calc_wall_clock_tests)

add_executable(calc_device_clock_tests test_device_clock.cpp
    ../../firmware/src/app/wall_clock.cpp ../../firmware/src/app/network_time.cpp
    ../../firmware/src/app/clock_validation.cpp)
target_include_directories(calc_device_clock_tests PRIVATE clock_stubs ../../firmware/src)
target_link_libraries(calc_device_clock_tests PRIVATE calc::wall_clock calc::network_config calc::stm32_protocol)
calc_set_project_warnings(calc_device_clock_tests)
add_test(NAME calc_device_clock_tests COMMAND calc_device_clock_tests)

add_executable(calc_wifi_transport_tests test_wifi_transports.cpp
    ../../firmware/src/app/wifi_print_backend.cpp ../../firmware/src/app/wifi_tcp_stream.cpp
    ../../firmware/src/app/wifi_dns.cpp)
target_include_directories(calc_wifi_transport_tests PRIVATE transport_stubs clock_stubs ../../firmware/src)
target_link_libraries(calc_wifi_transport_tests PRIVATE calc::print_service calc::dns)
calc_set_project_warnings(calc_wifi_transport_tests)
add_test(NAME calc_wifi_transport_tests COMMAND calc_wifi_transport_tests)

add_executable(calc_sd_exchange_provider_tests test_sd_exchange_provider.cpp
    ../../firmware/src/app/sd_exchange_provider.cpp)
target_include_directories(calc_sd_exchange_provider_tests PRIVATE usb_file_stubs ../../firmware/src)
target_link_libraries(calc_sd_exchange_provider_tests PRIVATE calc::network_import calc::network_transfer)
calc_set_project_warnings(calc_sd_exchange_provider_tests)
add_test(NAME calc_sd_exchange_provider_tests COMMAND calc_sd_exchange_provider_tests)

if(WIN32)
    add_executable(calc_host_wall_clock_tests test_host_wall_clock.cpp
        ../../simulator/src/host_wall_clock.cpp)
    target_include_directories(calc_host_wall_clock_tests PRIVATE ../../simulator/src)
    target_link_libraries(calc_host_wall_clock_tests PRIVATE calc::wall_clock)
    target_compile_definitions(calc_host_wall_clock_tests PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX)
    calc_set_project_warnings(calc_host_wall_clock_tests)
    add_test(NAME calc_host_wall_clock_tests COMMAND calc_host_wall_clock_tests)
endif()

add_executable(calc_abi_tests test_abi.cpp)
if(EXISTS "${PROJECT_SOURCE_DIR}/.deps/libsmb2-6.3/include/smb2/libsmb2-raw.h")
    add_executable(calc_smb_directory_tests test_smb_directory.cpp)
    target_include_directories(calc_smb_directory_tests PRIVATE ../../firmware/src)
    target_include_directories(calc_smb_directory_tests SYSTEM PRIVATE
        "${PROJECT_SOURCE_DIR}/.deps/libsmb2-6.3/include"
        "${PROJECT_SOURCE_DIR}/.deps/libsmb2-6.3/include/smb2")
    target_compile_definitions(calc_smb_directory_tests PRIVATE HAVE_TIME_H=1 HAVE_STDINT_H=1 NOMINMAX WIN32_LEAN_AND_MEAN)
    target_link_libraries(calc_smb_directory_tests PRIVATE calc::app_sdk)
    calc_set_project_warnings(calc_smb_directory_tests)
    add_test(NAME calc_smb_directory_tests COMMAND calc_smb_directory_tests)
endif()
add_executable(calc_usb_keyboard_adapter_tests test_usb_keyboard_adapter.cpp
    ../../firmware/src/app/usb_keyboard.cpp)
target_include_directories(calc_usb_keyboard_adapter_tests PRIVATE
    usb_keyboard_stubs expansion_stubs ../../firmware/src)
target_link_libraries(calc_usb_keyboard_adapter_tests PRIVATE calc::app_sdk)
calc_set_project_warnings(calc_usb_keyboard_adapter_tests)
# Resident source has GCC diagnostic pragmas around the upstream TinyUSB header.
target_compile_options(calc_usb_keyboard_adapter_tests PRIVATE $<$<CXX_COMPILER_ID:MSVC>:/wd4068>)
add_test(NAME calc_usb_keyboard_adapter_tests COMMAND calc_usb_keyboard_adapter_tests)
foreach(service IN ITEMS keyboard_output bootp_assign)
    add_executable(calc_${service}_tests test_${service}.cpp)
    target_link_libraries(calc_${service}_tests PRIVATE calc::app_sdk)
    calc_set_project_warnings(calc_${service}_tests)
    add_test(NAME calc_${service}_tests COMMAND calc_${service}_tests)
endforeach()
foreach(app IN ITEMS bootp_assign usb_keyboard)
    string(REPLACE "_" "-" dir ${app})
    add_executable(calc_${app}_ui_tests test_${app}_ui.cpp ../../apps/${dir}/src/main.cpp)
    target_link_libraries(calc_${app}_ui_tests PRIVATE calc::app_sdk)
    calc_set_project_warnings(calc_${app}_ui_tests)
    add_test(NAME calc_${app}_ui_tests COMMAND calc_${app}_ui_tests)
endforeach()
target_link_libraries(calc_abi_tests PRIVATE calc::app_sdk)
calc_set_project_warnings(calc_abi_tests)
add_test(NAME calc_abi_tests COMMAND calc_abi_tests)

add_executable(calc_cpp_sdk_tests test_cpp_sdk.cpp)
target_link_libraries(calc_cpp_sdk_tests PRIVATE calc::app_sdk)
calc_set_project_warnings(calc_cpp_sdk_tests)
add_test(NAME calc_cpp_sdk_tests COMMAND calc_cpp_sdk_tests)

add_executable(calc_ui_tests test_ui.cpp)
target_link_libraries(calc_ui_tests PRIVATE calc::app_sdk)
calc_set_project_warnings(calc_ui_tests)
add_test(NAME calc_ui_tests COMMAND calc_ui_tests)

add_executable(calc_controls_render_tests test_controls_render.cpp ../../apps/controls/src/main.cpp)
target_link_libraries(calc_controls_render_tests PRIVATE calc::app_sdk)
calc_set_project_warnings(calc_controls_render_tests)
add_test(NAME calc_controls_render_tests COMMAND calc_controls_render_tests)
add_executable(calc_character_map_render_tests test_character_map_render.cpp ../../apps/character-map/src/main.cpp)
target_link_libraries(calc_character_map_render_tests PRIVATE calc::app_sdk)
calc_set_project_warnings(calc_character_map_render_tests)
add_test(NAME calc_character_map_render_tests COMMAND calc_character_map_render_tests)

add_executable(calc_notepad_ui_tests test_notepad_ui.cpp ../../apps/notepad/src/main.cpp)
target_link_libraries(calc_notepad_ui_tests PRIVATE calc::app_sdk)
calc_set_project_warnings(calc_notepad_ui_tests)
add_test(NAME calc_notepad_ui_tests COMMAND calc_notepad_ui_tests)

add_executable(calc_grid_render_tests test_grid_render.cpp)
target_link_libraries(calc_grid_render_tests PRIVATE calc::app_sdk)
calc_set_project_warnings(calc_grid_render_tests)
add_test(NAME calc_grid_render_tests COMMAND calc_grid_render_tests)

add_executable(calc_font_tests test_font.cpp)
target_link_libraries(calc_font_tests PRIVATE calc::app_sdk)
calc_set_project_warnings(calc_font_tests)
add_test(NAME calc_font_tests COMMAND calc_font_tests)

add_executable(calc_audio_model_tests test_audio_model.cpp)
target_link_libraries(calc_audio_model_tests PRIVATE calc::audio_model)
calc_set_project_warnings(calc_audio_model_tests)
add_test(NAME calc_audio_model_tests COMMAND calc_audio_model_tests)

add_executable(calc_bluetooth_model_tests test_bluetooth_model.cpp)
add_executable(calc_ble_data_server_tests test_ble_data_server.cpp)
target_link_libraries(calc_ble_data_server_tests PRIVATE calc::bluetooth_model)
calc_set_project_warnings(calc_ble_data_server_tests)
add_test(NAME calc_ble_data_server_tests COMMAND calc_ble_data_server_tests)
add_executable(calc_ble_data_api_tests test_ble_data_api.cpp)
target_link_libraries(calc_ble_data_api_tests PRIVATE calc::bluetooth_model)
calc_set_project_warnings(calc_ble_data_api_tests)
add_test(NAME calc_ble_data_api_tests COMMAND calc_ble_data_api_tests)
if(WIN32 AND TARGET picoos_ble_data_check)
    add_test(NAME calc_ble_simulator_tests COMMAND ${CMAKE_COMMAND}
        "-DSIM=$<TARGET_FILE:picoos-sim>" "-DMODULE=$<TARGET_FILE:picoos_ble_data_check>"
        "-DFIXTURE=${CMAKE_CURRENT_SOURCE_DIR}/ble_peer.fixture"
        "-DTRACE=${CMAKE_CURRENT_BINARY_DIR}/ble-peer.trace"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/ble_fixture_test.cmake")
endif()
target_link_libraries(calc_bluetooth_model_tests PRIVATE calc::bluetooth_model)
calc_set_project_warnings(calc_bluetooth_model_tests)
add_test(NAME calc_bluetooth_model_tests COMMAND calc_bluetooth_model_tests)

add_executable(calc_bluetooth_ui_tests test_bluetooth_ui.cpp)
target_link_libraries(calc_bluetooth_ui_tests PRIVATE calc::bluetooth_model)
calc_set_project_warnings(calc_bluetooth_ui_tests)
add_test(NAME calc_bluetooth_ui_tests COMMAND calc_bluetooth_ui_tests)

add_executable(calc_bluetooth_hid_tests test_bluetooth_hid.cpp)
target_link_libraries(calc_bluetooth_hid_tests PRIVATE calc::bluetooth_model)
calc_set_project_warnings(calc_bluetooth_hid_tests)
add_test(NAME calc_bluetooth_hid_tests COMMAND calc_bluetooth_hid_tests)

add_executable(calc_external_memory_tests test_external_memory.cpp)
target_link_libraries(calc_external_memory_tests PRIVATE calc::external_memory)
calc_set_project_warnings(calc_external_memory_tests)
add_test(NAME calc_external_memory_tests COMMAND calc_external_memory_tests)

add_executable(calc_expansion_bus_tests test_expansion_bus.cpp)
target_link_libraries(calc_expansion_bus_tests PRIVATE calc::expansion_bus)
calc_set_project_warnings(calc_expansion_bus_tests)
add_test(NAME calc_expansion_bus_tests COMMAND calc_expansion_bus_tests)
set_tests_properties(calc_expansion_bus_tests PROPERTIES TIMEOUT 30)

add_executable(calc_buffered_memory_tests test_buffered_memory.cpp)
add_executable(calc_buffered_memory_service_tests test_buffered_memory_service.cpp
    ../../simulator/src/host_buffered_memory.cpp ../../apps/buffered-memory/src/main.cpp)
target_include_directories(calc_buffered_memory_service_tests PRIVATE ../../simulator/src)
target_link_libraries(calc_buffered_memory_service_tests PRIVATE calc::expansion_bus)
calc_set_project_warnings(calc_buffered_memory_service_tests)
add_test(NAME calc_buffered_memory_service_tests COMMAND calc_buffered_memory_service_tests)
target_link_libraries(calc_buffered_memory_tests PRIVATE calc::expansion_bus)
calc_set_project_warnings(calc_buffered_memory_tests)
add_test(NAME calc_buffered_memory_tests COMMAND calc_buffered_memory_tests)

add_executable(calc_buffered_memory_lifecycle_tests test_buffered_memory_lifecycle.cpp)
target_link_libraries(calc_buffered_memory_lifecycle_tests PRIVATE calc::expansion_bus)
calc_set_project_warnings(calc_buffered_memory_lifecycle_tests)
add_test(NAME calc_buffered_memory_lifecycle_tests COMMAND calc_buffered_memory_lifecycle_tests)

add_executable(calc_mainboard_memory_tests test_mainboard_memory.cpp
    ../../firmware/src/app/mainboard_memory.cpp ../../firmware/src/hal/serial_psram.cpp
    ../../firmware/src/hal/expansion_bus.cpp)
target_include_directories(calc_mainboard_memory_tests PRIVATE expansion_stubs ../../firmware/src)
target_link_libraries(calc_mainboard_memory_tests PRIVATE calc::expansion_bus calc::foreground_exit)
calc_set_project_warnings(calc_mainboard_memory_tests)
add_test(NAME calc_mainboard_memory_tests COMMAND calc_mainboard_memory_tests)

add_executable(calc_shared_memory_owner_tests test_shared_memory_owner.cpp
    ../../firmware/src/app/mainboard_memory.cpp ../../firmware/src/hal/serial_psram.cpp
    ../../firmware/src/hal/aligned_w5500_spi.cpp ../../firmware/src/hal/expansion_bus.cpp)
target_include_directories(calc_shared_memory_owner_tests PRIVATE expansion_stubs ../../firmware/src)
target_link_libraries(calc_shared_memory_owner_tests PRIVATE calc::expansion_bus calc::accessory_spi)
calc_set_project_warnings(calc_shared_memory_owner_tests)
add_test(NAME calc_shared_memory_owner_tests COMMAND calc_shared_memory_owner_tests)

add_executable(calc_serial_psram_tests test_serial_psram.cpp)
target_link_libraries(calc_serial_psram_tests PRIVATE calc::expansion_bus)
target_compile_definitions(calc_serial_psram_tests PRIVATE
    PSRAM_PIO_SOURCE="${CMAKE_SOURCE_DIR}/firmware/src/hal/serial_psram.pio")
calc_set_project_warnings(calc_serial_psram_tests)
add_test(NAME calc_serial_psram_tests COMMAND calc_serial_psram_tests)

add_executable(calc_serial_psram_hal_tests test_serial_psram_hal.cpp
    ../../firmware/src/hal/serial_psram.cpp ../../firmware/src/hal/expansion_bus.cpp)
target_include_directories(calc_serial_psram_hal_tests PRIVATE expansion_stubs ../../firmware/src)
target_link_libraries(calc_serial_psram_hal_tests PRIVATE calc::expansion_bus)
calc_set_project_warnings(calc_serial_psram_hal_tests)
add_test(NAME calc_serial_psram_hal_tests COMMAND calc_serial_psram_hal_tests)

add_executable(calc_aligned_w5500_spi_tests test_aligned_w5500_spi.cpp
    ../../firmware/src/hal/aligned_w5500_spi.cpp ../../firmware/src/hal/expansion_bus.cpp)
target_include_directories(calc_aligned_w5500_spi_tests PRIVATE expansion_stubs ../../firmware/src)
target_link_libraries(calc_aligned_w5500_spi_tests PRIVATE calc::expansion_bus calc::accessory_spi)
calc_set_project_warnings(calc_aligned_w5500_spi_tests)
add_test(NAME calc_aligned_w5500_spi_tests COMMAND calc_aligned_w5500_spi_tests)

add_executable(calc_aligned_spi_handoff_tests test_aligned_spi_handoff.cpp
    ../../firmware/src/hal/aligned_w5500_spi.cpp ../../firmware/src/hal/serial_psram.cpp
    ../../firmware/src/hal/expansion_bus.cpp)
target_include_directories(calc_aligned_spi_handoff_tests PRIVATE expansion_stubs ../../firmware/src)
target_link_libraries(calc_aligned_spi_handoff_tests PRIVATE calc::expansion_bus calc::accessory_spi)
calc_set_project_warnings(calc_aligned_spi_handoff_tests)
add_test(NAME calc_aligned_spi_handoff_tests COMMAND calc_aligned_spi_handoff_tests)

add_executable(calc_aligned_spi_pio_tests test_aligned_spi_pio.cpp)
target_compile_definitions(calc_aligned_spi_pio_tests PRIVATE
    SPI_PIO_SOURCE="${CMAKE_SOURCE_DIR}/firmware/src/hal/accessory_spi.pio")
calc_set_project_warnings(calc_aligned_spi_pio_tests)
add_test(NAME calc_aligned_spi_pio_tests COMMAND calc_aligned_spi_pio_tests)

add_executable(calc_aligned_w5500_device_tests test_aligned_w5500_device.cpp
    ../../firmware/src/hal/aligned_w5500_spi.cpp ../../firmware/src/hal/serial_psram.cpp
    ../../firmware/src/hal/expansion_bus.cpp)
target_include_directories(calc_aligned_w5500_device_tests PRIVATE expansion_stubs ../../firmware/src)
target_link_libraries(calc_aligned_w5500_device_tests PRIVATE calc::expansion_bus calc::accessory_spi calc::w5500)
calc_set_project_warnings(calc_aligned_w5500_device_tests)
add_test(NAME calc_aligned_w5500_device_tests COMMAND calc_aligned_w5500_device_tests)

add_executable(calc_tcp_provider_cleanup_tests test_tcp_provider_cleanup.cpp)
add_executable(calc_dhcp_tests test_dhcp_client.cpp)
target_link_libraries(calc_dhcp_tests PRIVATE calc::w5500)
calc_set_project_warnings(calc_dhcp_tests)
add_test(NAME calc_dhcp_tests COMMAND calc_dhcp_tests)
target_include_directories(calc_tcp_provider_cleanup_tests PRIVATE ../../firmware/src)
target_link_libraries(calc_tcp_provider_cleanup_tests PRIVATE calc::app_sdk)
calc_set_project_warnings(calc_tcp_provider_cleanup_tests)
add_test(NAME calc_tcp_provider_cleanup_tests COMMAND calc_tcp_provider_cleanup_tests)

add_executable(calc_tcp_router_tests test_tcp_router.cpp ../../firmware/src/app/tcp_router.cpp)
target_include_directories(calc_tcp_router_tests PRIVATE ../../firmware/src)
target_link_libraries(calc_tcp_router_tests PRIVATE calc::app_sdk calc::dns)
calc_set_project_warnings(calc_tcp_router_tests)
add_test(NAME calc_tcp_router_tests COMMAND calc_tcp_router_tests)

add_executable(calc_aligned_w5500_backend_tests test_aligned_w5500_backend.cpp
    ../../firmware/src/app/w5500_backend.cpp ../../firmware/src/hal/aligned_w5500_spi.cpp
    ../../firmware/src/hal/expansion_bus.cpp)
target_include_directories(calc_aligned_w5500_backend_tests PRIVATE expansion_stubs ../../firmware/src)
target_link_libraries(calc_aligned_w5500_backend_tests PRIVATE calc::expansion_bus calc::accessory_spi calc::w5500 calc::dns)
calc_set_project_warnings(calc_aligned_w5500_backend_tests)
add_test(NAME calc_aligned_w5500_backend_tests COMMAND calc_aligned_w5500_backend_tests)

add_executable(calc_w5500_dhcp_backend_tests test_w5500_dhcp_backend.cpp
    ../../firmware/src/app/w5500_backend.cpp ../../firmware/src/hal/aligned_w5500_spi.cpp
    ../../firmware/src/hal/expansion_bus.cpp)
target_include_directories(calc_w5500_dhcp_backend_tests PRIVATE expansion_stubs ../../firmware/src)
target_link_libraries(calc_w5500_dhcp_backend_tests PRIVATE calc::expansion_bus calc::accessory_spi calc::w5500 calc::dns)
calc_set_project_warnings(calc_w5500_dhcp_backend_tests)
add_test(NAME calc_w5500_dhcp_backend_tests COMMAND calc_w5500_dhcp_backend_tests)

add_executable(calc_expansion_safety_tests test_expansion_safety.cpp ../../firmware/src/hal/expansion_bus.cpp)
add_executable(calc_accessory_gpio_tests test_accessory_gpio.cpp
    ../../firmware/src/hal/accessory_gpio.cpp ../../firmware/src/hal/expansion_bus.cpp)
target_include_directories(calc_accessory_gpio_tests PRIVATE expansion_stubs ../../firmware/src)
target_link_libraries(calc_accessory_gpio_tests PRIVATE calc::accessory_io calc::expansion_bus)
calc_set_project_warnings(calc_accessory_gpio_tests)
add_test(NAME calc_accessory_gpio_tests COMMAND calc_accessory_gpio_tests)
target_include_directories(calc_expansion_safety_tests PRIVATE expansion_stubs ../../firmware/src)
target_link_libraries(calc_expansion_safety_tests PRIVATE calc::expansion_bus)
calc_set_project_warnings(calc_expansion_safety_tests)
add_test(NAME calc_expansion_safety_tests COMMAND calc_expansion_safety_tests)

add_executable(calc_expansion_hal_tests test_expansion_hal.cpp
    ../../firmware/src/hal/expansion_bus.cpp
    ../../firmware/src/hal/accessory_spi.cpp ../../firmware/src/hal/accessory_i2c.cpp)
target_include_directories(calc_expansion_hal_tests PRIVATE expansion_stubs ../../firmware/src)
target_link_libraries(calc_expansion_hal_tests PRIVATE calc::expansion_bus calc::accessory_spi)
calc_set_project_warnings(calc_expansion_hal_tests)
add_test(NAME calc_expansion_hal_tests COMMAND calc_expansion_hal_tests)

add_executable(calc_network_config_tests test_network_config.cpp)
target_link_libraries(calc_network_config_tests PRIVATE calc::network_config)
calc_set_project_warnings(calc_network_config_tests)
add_test(NAME calc_network_config_tests COMMAND calc_network_config_tests)
add_executable(calc_wifi_profile_tests test_wifi_profiles.cpp)
target_link_libraries(calc_wifi_profile_tests PRIVATE calc::network_config)
calc_set_project_warnings(calc_wifi_profile_tests)
add_test(NAME calc_wifi_profile_tests COMMAND calc_wifi_profile_tests)

add_executable(calc_pdf_tests test_pdf.cpp)
target_link_libraries(calc_pdf_tests PRIVATE calc::pdf)
calc_set_project_warnings(calc_pdf_tests)
add_test(NAME calc_pdf_tests COMMAND calc_pdf_tests)

add_executable(calc_printer_tests test_printer.cpp)
target_link_libraries(calc_printer_tests PRIVATE calc::printer)
calc_set_project_warnings(calc_printer_tests)
add_test(NAME calc_printer_tests COMMAND calc_printer_tests)

add_executable(calc_usb_transfer_tests test_usb_transfer.cpp ../../firmware/src/app/usb_transfer.cpp)
target_include_directories(calc_usb_transfer_tests PRIVATE ../../firmware/src)
target_compile_definitions(calc_usb_transfer_tests PRIVATE PICOOS_CONTROLLER_UPDATE=1)
target_link_libraries(calc_usb_transfer_tests PRIVATE calc::capp_format)
calc_set_project_warnings(calc_usb_transfer_tests)
add_test(NAME calc_usb_transfer_tests COMMAND calc_usb_transfer_tests)
add_executable(calc_remote_ui_tests test_remote_ui.cpp)
target_include_directories(calc_remote_ui_tests PRIVATE ../../firmware/src)
target_link_libraries(calc_remote_ui_tests PRIVATE calc_input_policy)
calc_set_project_warnings(calc_remote_ui_tests)
add_test(NAME calc_remote_ui_tests COMMAND calc_remote_ui_tests)

add_executable(calc_usb_file_store_tests test_usb_file_store.cpp ../../firmware/src/app/store_install.cpp ../../firmware/src/app/catalog.cpp
    ../../firmware/src/app/usb_file_store.cpp ../../firmware/src/app/usb_transfer.cpp
    ../../firmware/src/app/package_file.cpp ../../firmware/src/app/package_resources.cpp)
target_include_directories(calc_usb_file_store_tests PRIVATE usb_file_stubs ../../firmware/src)
target_link_libraries(calc_usb_file_store_tests PRIVATE calc::identity_audit calc::capp_discovery calc::settings calc::capp_format calc::application_memory calc::atomic_file calc::resource_service)
calc_set_project_warnings(calc_usb_file_store_tests)
add_test(NAME calc_usb_file_store_tests COMMAND calc_usb_file_store_tests)

add_executable(calc_printer_manager_tests test_printer_manager.cpp)
target_link_libraries(calc_printer_manager_tests PRIVATE calc::printer_manager)
calc_set_project_warnings(calc_printer_manager_tests)
add_test(NAME calc_printer_manager_tests COMMAND calc_printer_manager_tests)

add_executable(calc_printer_ui_tests test_printer_ui.cpp)
target_link_libraries(calc_printer_ui_tests PRIVATE calc::printer_ui)
calc_set_project_warnings(calc_printer_ui_tests)
add_test(NAME calc_printer_ui_tests COMMAND calc_printer_ui_tests)

add_executable(calc_lab_test_protocol_tests test_lab_test_protocol.cpp)
target_link_libraries(calc_lab_test_protocol_tests PRIVATE calc::lab_test_protocol)
if(MSVC)
    set_property(TARGET calc_lab_test_protocol_tests PROPERTY
        MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()
calc_set_project_warnings(calc_lab_test_protocol_tests)
add_test(NAME calc_lab_test_protocol_tests COMMAND calc_lab_test_protocol_tests)

add_executable(calc_network_discovery_tests test_network_discovery.cpp)
target_link_libraries(calc_network_discovery_tests PRIVATE calc::network_discovery)
calc_set_project_warnings(calc_network_discovery_tests)
add_test(NAME calc_network_discovery_tests COMMAND calc_network_discovery_tests)
add_executable(calc_network_scanner_ui_tests test_network_scanner_ui.cpp ../../apps/network-scanner/src/main.cpp)
target_link_libraries(calc_network_scanner_ui_tests PRIVATE calc::network_discovery calc::mdns)
calc_set_project_warnings(calc_network_scanner_ui_tests)
add_test(NAME calc_network_scanner_ui_tests COMMAND calc_network_scanner_ui_tests)

add_executable(calc_mdns_tests test_mdns.cpp)
target_link_libraries(calc_mdns_tests PRIVATE calc::printer_mdns)
calc_set_project_warnings(calc_mdns_tests)
add_test(NAME calc_mdns_tests COMMAND calc_mdns_tests)

add_executable(calc_ipp_tests test_ipp.cpp)
target_link_libraries(calc_ipp_tests PRIVATE calc::ipp)
calc_set_project_warnings(calc_ipp_tests)
add_test(NAME calc_ipp_tests COMMAND calc_ipp_tests)

add_executable(calc_print_job_tests test_print_job.cpp)
target_link_libraries(calc_print_job_tests PRIVATE calc::print_job)
calc_set_project_warnings(calc_print_job_tests)
add_test(NAME calc_print_job_tests COMMAND calc_print_job_tests)

add_executable(calc_postscript_tests test_postscript.cpp)
target_link_libraries(calc_postscript_tests PRIVATE calc::postscript)
calc_set_project_warnings(calc_postscript_tests)
add_test(NAME calc_postscript_tests COMMAND calc_postscript_tests)

add_executable(calc_pcl5_tests test_pcl5.cpp)
target_link_libraries(calc_pcl5_tests PRIVATE calc::pcl5)
calc_set_project_warnings(calc_pcl5_tests)
add_test(NAME calc_pcl5_tests COMMAND calc_pcl5_tests)

add_executable(calc_plain_text_tests test_plain_text.cpp)
target_link_libraries(calc_plain_text_tests PRIVATE calc::plain_text)
calc_set_project_warnings(calc_plain_text_tests)
add_test(NAME calc_plain_text_tests COMMAND calc_plain_text_tests)

add_executable(calc_print_renderer_tests test_print_renderer.cpp)
target_link_libraries(calc_print_renderer_tests PRIVATE calc::print_renderer)
calc_set_project_warnings(calc_print_renderer_tests)
add_test(NAME calc_print_renderer_tests COMMAND calc_print_renderer_tests)

add_executable(calc_print_service_tests test_print_service.cpp ../../firmware/src/app/printing_validation.cpp)
target_include_directories(calc_print_service_tests PRIVATE diagnostic_stubs ../../firmware/src)
target_link_libraries(calc_print_service_tests PRIVATE calc::print_service)
calc_set_project_warnings(calc_print_service_tests)
add_test(NAME calc_print_service_tests COMMAND calc_print_service_tests)

add_executable(calc_accessory_spi_tests test_accessory_spi.cpp)
target_link_libraries(calc_accessory_spi_tests PRIVATE calc::accessory_spi)
calc_set_project_warnings(calc_accessory_spi_tests)
add_test(NAME calc_accessory_spi_tests COMMAND calc_accessory_spi_tests)

add_executable(calc_w5500_tests test_w5500.cpp)
target_link_libraries(calc_w5500_tests PRIVATE calc::w5500)
calc_set_project_warnings(calc_w5500_tests)
add_test(NAME calc_w5500_tests COMMAND calc_w5500_tests)

add_executable(calc_wired_diagnostics_tests
    test_wired_diagnostics.cpp
    ../../firmware/src/app/wired_diagnostics.cpp
)
target_include_directories(calc_wired_diagnostics_tests PRIVATE ../../firmware/src)
target_link_libraries(calc_wired_diagnostics_tests PRIVATE calc::app_sdk)
calc_set_project_warnings(calc_wired_diagnostics_tests)
add_test(NAME calc_wired_diagnostics_tests COMMAND calc_wired_diagnostics_tests)

add_executable(calc_accessory_io_tests test_accessory_io.cpp)
target_link_libraries(calc_accessory_io_tests PRIVATE calc::accessory_io)
calc_set_project_warnings(calc_accessory_io_tests)
add_test(NAME calc_accessory_io_tests COMMAND calc_accessory_io_tests)

add_executable(calc_infrared_model_tests test_infrared_model.cpp)
target_link_libraries(calc_infrared_model_tests PRIVATE calc::infrared_model)
calc_set_project_warnings(calc_infrared_model_tests)
add_test(NAME calc_infrared_model_tests COMMAND calc_infrared_model_tests)

if(WIN32)
    add_executable(calc_network_export_tests
        test_network_export.cpp
        ../../simulator/src/host_export.cpp
    )
    target_include_directories(calc_network_export_tests PRIVATE ../../simulator/src)
    target_link_libraries(calc_network_export_tests PRIVATE
        calc::network_export
        calc::scoped_path
    )
    calc_set_project_warnings(calc_network_export_tests)
    add_test(NAME calc_network_export_tests COMMAND calc_network_export_tests)

    add_executable(calc_network_import_tests
        test_network_import.cpp
        ../../simulator/src/host_import.cpp
    )
    target_include_directories(calc_network_import_tests PRIVATE ../../simulator/src)
    target_link_libraries(calc_network_import_tests PRIVATE
        calc::network_import
        calc::network_export
        calc::scoped_path
    )
    calc_set_project_warnings(calc_network_import_tests)
    add_test(NAME calc_network_import_tests COMMAND calc_network_import_tests)

    add_executable(calc_network_transfer_tests test_network_transfer.cpp)
    target_link_libraries(calc_network_transfer_tests PRIVATE calc::network_transfer)
    calc_set_project_warnings(calc_network_transfer_tests)
    add_test(NAME calc_network_transfer_tests COMMAND calc_network_transfer_tests)

    add_executable(calc_host_tcp_stream_tests
        test_host_tcp_stream.cpp
        ../../simulator/src/host_tcp_stream.cpp
    )
    target_include_directories(calc_host_tcp_stream_tests PRIVATE ../../simulator/src)
    target_link_libraries(calc_host_tcp_stream_tests PRIVATE calc::app_sdk ws2_32)
    target_compile_definitions(calc_host_tcp_stream_tests PRIVATE
        WIN32_LEAN_AND_MEAN NOMINMAX)
    calc_set_project_warnings(calc_host_tcp_stream_tests)
    add_test(NAME calc_host_tcp_stream_tests COMMAND calc_host_tcp_stream_tests)
endif()

add_executable(calc_launcher_model_tests test_launcher_model.cpp)
target_link_libraries(calc_launcher_model_tests PRIVATE calc::launcher_model)
calc_set_project_warnings(calc_launcher_model_tests)
add_test(NAME calc_launcher_model_tests COMMAND calc_launcher_model_tests)

add_executable(calc_identity_audit_tests test_identity_audit.cpp)
target_link_libraries(calc_identity_audit_tests PRIVATE calc::identity_audit)
calc_set_project_warnings(calc_identity_audit_tests)
add_test(NAME calc_identity_audit_tests COMMAND calc_identity_audit_tests)

add_executable(calc_power_model_tests test_power_model.cpp)
target_link_libraries(calc_power_model_tests PRIVATE calc::power_model)
calc_set_project_warnings(calc_power_model_tests)
add_test(NAME calc_power_model_tests COMMAND calc_power_model_tests)

add_executable(calc_stm32_controller_tests
    test_stm32_controller.cpp
)
target_link_libraries(calc_stm32_controller_tests PRIVATE
    calc::stm32_protocol
    calc::stm32_model
)
calc_set_project_warnings(calc_stm32_controller_tests)
add_test(NAME calc_stm32_controller_tests COMMAND calc_stm32_controller_tests)

add_executable(calc_stm32_updater_tests test_stm32_updater.cpp)
target_link_libraries(calc_stm32_updater_tests PRIVATE calc_stm32_updater)
calc_set_project_warnings(calc_stm32_updater_tests)
add_test(NAME calc_stm32_updater_tests COMMAND calc_stm32_updater_tests)

add_executable(calc_stm32_stock_tests test_stm32_stock.cpp
    ../../controller/stock/picocalc_keyboard/picoos_extension.cpp
    ../../controller/stock/picocalc_keyboard/picoos_rtc.cpp)
target_include_directories(calc_stm32_stock_tests PRIVATE
    stm32_stock_stubs ../../controller/stock/picocalc_keyboard)
target_link_libraries(calc_stm32_stock_tests PRIVATE calc::stm32_model)
calc_set_project_warnings(calc_stm32_stock_tests)
add_test(NAME calc_stm32_stock_tests COMMAND calc_stm32_stock_tests)

add_executable(calc_stm32_rtc_tests test_stm32_rtc.cpp
    ../../controller/stock/picocalc_keyboard/picoos_rtc.cpp)
target_include_directories(calc_stm32_rtc_tests PRIVATE
    stm32_stock_stubs ../../controller/stock/picocalc_keyboard)
target_link_libraries(calc_stm32_rtc_tests PRIVATE calc::stm32_model)
calc_set_project_warnings(calc_stm32_rtc_tests)
add_test(NAME calc_stm32_rtc_tests COMMAND calc_stm32_rtc_tests)

add_executable(calc_controller_keys_tests test_controller_keys.cpp
    ../../firmware/src/hal/controller_keys.cpp)
target_include_directories(calc_controller_keys_tests PRIVATE ../../firmware/src)
target_link_libraries(calc_controller_keys_tests PRIVATE calc::stm32_model calc::input_policy)
calc_set_project_warnings(calc_controller_keys_tests)
add_test(NAME calc_controller_keys_tests COMMAND calc_controller_keys_tests)

add_executable(calc_shutdown_transaction_tests test_shutdown_transaction.cpp
    ../../firmware/src/hal/controller_keys.cpp)
target_include_directories(calc_shutdown_transaction_tests PRIVATE ../../firmware/src)
target_link_libraries(calc_shutdown_transaction_tests PRIVATE calc::stm32_model calc::input_policy)
calc_set_project_warnings(calc_shutdown_transaction_tests)
add_test(NAME calc_shutdown_transaction_tests COMMAND calc_shutdown_transaction_tests)
add_executable(calc_controller_power_sequence_tests test_controller_power_sequence.cpp)
target_link_libraries(calc_controller_power_sequence_tests PRIVATE calc::stm32_model)
calc_set_project_warnings(calc_controller_power_sequence_tests)
add_test(NAME calc_controller_power_sequence_tests COMMAND calc_controller_power_sequence_tests)
if(EXISTS "${PROJECT_SOURCE_DIR}/.deps/XPowersLib-stm32f103r8t6/src/XPowersLib.h")
    foreach(mode IN ITEMS fixed reproduce)
        set(pmu_target calc_controller_pmu_${mode}_tests)
        add_executable(${pmu_target} test_controller_pmu_logging.cpp
            ../../.deps/XPowersLib-stm32f103r8t6/src/XPowersLibInterface.cpp)
        target_compile_definitions(${pmu_target} PRIVATE ARDUINO=100 ARDUINO_ARCH_STM32=1)
        if(mode STREQUAL "reproduce")
            target_compile_definitions(${pmu_target} PRIVATE PICOOS_REPRODUCE_PMU_LOGGING=1)
        endif()
        target_include_directories(${pmu_target} PRIVATE pmu_stubs ../../controller/stock/picocalc_keyboard)
        target_include_directories(${pmu_target} SYSTEM PRIVATE ../../.deps/XPowersLib-stm32f103r8t6/src)
        add_test(NAME ${pmu_target} COMMAND ${pmu_target})
        set_tests_properties(${pmu_target} PROPERTIES TIMEOUT 10)
    endforeach()
endif()
if(EXISTS "${PROJECT_SOURCE_DIR}/.deps/pico-sdk/lib/btstack/src/btstack.h")
    add_library(calc_test_btstack_util STATIC ../../.deps/pico-sdk/lib/btstack/src/btstack_util.c)
    target_include_directories(calc_test_btstack_util PRIVATE bluetooth_stubs ../../.deps/pico-sdk/lib/btstack/src)
    add_executable(calc_bluetooth_manager_tests test_bluetooth_manager.cpp
        ../../firmware/src/app/bluetooth.cpp)
    target_include_directories(calc_bluetooth_manager_tests PRIVATE bluetooth_stubs clock_stubs ../../firmware/src)
    target_include_directories(calc_bluetooth_manager_tests SYSTEM PRIVATE ../../.deps/pico-sdk/lib/btstack/src)
    target_link_libraries(calc_bluetooth_manager_tests PRIVATE calc::bluetooth_model calc_test_btstack_util)
    calc_set_project_warnings(calc_bluetooth_manager_tests)
    add_test(NAME calc_bluetooth_manager_tests COMMAND calc_bluetooth_manager_tests)
    # Exercise the real generated database and pinned ATT parser, replacing only
    # the radio/ATT transport. No Windows pairing or real Bluetooth traffic.
    set(data_gatt "${CMAKE_CURRENT_BINARY_DIR}/data-gatt/picoos_profiles.h")
    add_custom_command(OUTPUT "${data_gatt}"
        COMMAND ${CMAKE_COMMAND} -E make_directory "${CMAKE_CURRENT_BINARY_DIR}/data-gatt"
        COMMAND "${PROJECT_SOURCE_DIR}/.deps/python-build/python.exe"
            "${PROJECT_SOURCE_DIR}/.deps/pico-sdk/lib/btstack/tool/compile_gatt.py"
            "${PROJECT_SOURCE_DIR}/firmware/src/bluetooth/picoos_profiles.gatt" "${data_gatt}"
        DEPENDS ../../firmware/src/bluetooth/picoos_profiles.gatt
            ../../.deps/pico-sdk/lib/btstack/tool/compile_gatt.py VERBATIM)
    add_library(calc_test_att_db STATIC ../../.deps/pico-sdk/lib/btstack/src/ble/att_db.c
        ../../.deps/pico-sdk/lib/btstack/src/ble/gatt-service/hids_device.c
        ../../.deps/pico-sdk/lib/btstack/src/btstack_hid_parser.c)
    target_include_directories(calc_test_att_db PRIVATE bluetooth_stubs ../../.deps/pico-sdk/lib/btstack/src)
    add_executable(calc_bluetooth_data_transport_tests test_bluetooth_data_transport.cpp
        ../../firmware/src/app/bluetooth.cpp ../../firmware/src/app/bluetooth_data_transport.cpp
        ../../firmware/src/app/bluetooth_hid_transport.cpp ../../firmware/src/app/bluetooth_classic_hid.cpp ../../firmware/src/app/bluetooth_attributes.cpp "${data_gatt}")
    target_include_directories(calc_bluetooth_data_transport_tests PRIVATE bluetooth_stubs clock_stubs
        ../../firmware/src "${CMAKE_CURRENT_BINARY_DIR}/data-gatt")
    target_include_directories(calc_bluetooth_data_transport_tests SYSTEM PRIVATE ../../.deps/pico-sdk/lib/btstack/src)
    target_link_libraries(calc_bluetooth_data_transport_tests PRIVATE calc::bluetooth_model calc_test_att_db calc_test_btstack_util)
    calc_set_project_warnings(calc_bluetooth_data_transport_tests)
    add_test(NAME calc_bluetooth_data_transport_tests COMMAND calc_bluetooth_data_transport_tests)
    add_executable(calc_bluetooth_client_tests test_bluetooth_client.cpp
        ../../firmware/src/app/bluetooth.cpp ../../firmware/src/app/bluetooth_client.cpp)
    target_include_directories(calc_bluetooth_client_tests PRIVATE bluetooth_stubs clock_stubs ../../firmware/src)
    target_include_directories(calc_bluetooth_client_tests SYSTEM PRIVATE ../../.deps/pico-sdk/lib/btstack/src)
    target_link_libraries(calc_bluetooth_client_tests PRIVATE calc::bluetooth_model calc_test_btstack_util)
    calc_set_project_warnings(calc_bluetooth_client_tests)
    add_test(NAME calc_bluetooth_client_tests COMMAND calc_bluetooth_client_tests)
    add_executable(calc_bluetooth_serial_tests test_bluetooth_serial.cpp
        ../../firmware/src/app/bluetooth.cpp ../../firmware/src/app/bluetooth_serial.cpp)
    target_include_directories(calc_bluetooth_serial_tests PRIVATE bluetooth_stubs clock_stubs ../../firmware/src)
    target_include_directories(calc_bluetooth_serial_tests SYSTEM PRIVATE ../../.deps/pico-sdk/lib/btstack/src)
    target_link_libraries(calc_bluetooth_serial_tests PRIVATE calc::bluetooth_model calc_test_btstack_util)
    calc_set_project_warnings(calc_bluetooth_serial_tests)
    add_test(NAME calc_bluetooth_serial_tests COMMAND calc_bluetooth_serial_tests)
    add_executable(calc_bluetooth_input_tests test_bluetooth_input.cpp
        ../../firmware/src/app/bluetooth.cpp ../../firmware/src/app/bluetooth_input.cpp)
    target_include_directories(calc_bluetooth_input_tests PRIVATE bluetooth_stubs clock_stubs ../../firmware/src)
    target_include_directories(calc_bluetooth_input_tests SYSTEM PRIVATE ../../.deps/pico-sdk/lib/btstack/src)
    target_link_libraries(calc_bluetooth_input_tests PRIVATE calc::bluetooth_model calc_test_btstack_util)
    calc_set_project_warnings(calc_bluetooth_input_tests)
    add_test(NAME calc_bluetooth_input_tests COMMAND calc_bluetooth_input_tests)
    add_executable(calc_bluetooth_classic_hid_tests test_bluetooth_classic_hid.cpp
        ../../firmware/src/app/bluetooth.cpp ../../firmware/src/app/bluetooth_classic_hid.cpp)
    target_include_directories(calc_bluetooth_classic_hid_tests PRIVATE bluetooth_stubs clock_stubs ../../firmware/src)
    target_include_directories(calc_bluetooth_classic_hid_tests SYSTEM PRIVATE ../../.deps/pico-sdk/lib/btstack/src)
    target_link_libraries(calc_bluetooth_classic_hid_tests PRIVATE calc::bluetooth_model calc_test_btstack_util)
    calc_set_project_warnings(calc_bluetooth_classic_hid_tests)
    add_test(NAME calc_bluetooth_classic_hid_tests COMMAND calc_bluetooth_classic_hid_tests)
endif()

add_executable(calc_i2c_read_completion_tests test_i2c_read_completion.cpp)
target_include_directories(calc_i2c_read_completion_tests PRIVATE ../../firmware/src)
calc_set_project_warnings(calc_i2c_read_completion_tests)
add_test(NAME calc_i2c_read_completion_tests COMMAND calc_i2c_read_completion_tests)

add_executable(calc_keyboard_controller_hal_tests test_keyboard_controller_hal.cpp
    ../../firmware/src/hal/keyboard.cpp ../../firmware/src/hal/controller_keys.cpp
    ../../firmware/src/hal/stm32_transport.cpp)
target_include_directories(calc_keyboard_controller_hal_tests PRIVATE keyboard_stubs ../../firmware/src)
target_link_libraries(calc_keyboard_controller_hal_tests PRIVATE calc::stm32_model calc::input_policy)
calc_set_project_warnings(calc_keyboard_controller_hal_tests)
add_test(NAME calc_keyboard_controller_hal_tests COMMAND calc_keyboard_controller_hal_tests)
add_executable(calc_controller_rtc_admission_tests test_keyboard_controller_hal.cpp
    ../../firmware/src/hal/keyboard.cpp ../../firmware/src/hal/controller_keys.cpp
    ../../firmware/src/hal/stm32_transport.cpp)
target_include_directories(calc_controller_rtc_admission_tests PRIVATE keyboard_stubs ../../firmware/src)
target_compile_definitions(calc_controller_rtc_admission_tests PRIVATE PICOOS_CONTROLLER_UPDATE=1)
target_link_libraries(calc_controller_rtc_admission_tests PRIVATE calc::stm32_model calc::input_policy calc_stm32_updater)
calc_set_project_warnings(calc_controller_rtc_admission_tests)
add_test(NAME calc_controller_rtc_admission_tests COMMAND calc_controller_rtc_admission_tests)
add_executable(calc_controller_update_boot_tests test_controller_update_boot.cpp ../../firmware/src/app/controller_update.cpp)
target_include_directories(calc_controller_update_boot_tests PRIVATE controller_update_stubs keyboard_stubs ../../firmware/src)
target_link_libraries(calc_controller_update_boot_tests PRIVATE calc_stm32_updater)
calc_set_project_warnings(calc_controller_update_boot_tests)
foreach(case factory normal update resume current slow-crc bad source close sync archive lost-entry lost-boot lost-boot-identity lost-boot-missing identity late-app absent)
    add_test(NAME calc_controller_update_boot_${case} COMMAND calc_controller_update_boot_tests ${case})
endforeach()

add_executable(calc_stm32_backlight_tests
    test_stm32_backlights.cpp
    ../../controller/boards/picocalc/backlights.cpp
)
target_include_directories(calc_stm32_backlight_tests PRIVATE
    stm32_backlight_stubs ../../controller/boards/picocalc)
target_compile_definitions(calc_stm32_backlight_tests PRIVATE STM32F103xB)
target_link_libraries(calc_stm32_backlight_tests PRIVATE calc::stm32_model)
calc_set_project_warnings(calc_stm32_backlight_tests)
add_test(NAME calc_stm32_backlight_tests COMMAND calc_stm32_backlight_tests)

add_executable(calc_versioned_settings_tests test_versioned_settings.cpp)
target_link_libraries(calc_versioned_settings_tests PRIVATE calc::app_sdk)
calc_set_project_warnings(calc_versioned_settings_tests)
add_test(NAME calc_versioned_settings_tests COMMAND calc_versioned_settings_tests)

add_executable(calc_release_info_tests test_release_info.cpp)
target_link_libraries(calc_release_info_tests PRIVATE calc::release_info)
calc_set_project_warnings(calc_release_info_tests)
add_test(NAME calc_release_info_tests COMMAND calc_release_info_tests)

add_executable(calc_settings_tests test_settings.cpp)
target_link_libraries(calc_settings_tests PRIVATE calc::settings)
calc_set_project_warnings(calc_settings_tests)
add_test(NAME calc_settings_tests COMMAND calc_settings_tests)

add_executable(calc_calculator_tests test_calculator.cpp)
target_include_directories(calc_calculator_tests PRIVATE ../../apps/calculator/src)
target_link_libraries(calc_calculator_tests PRIVATE calc::app_sdk)
calc_set_project_warnings(calc_calculator_tests)
add_test(NAME calc_calculator_tests COMMAND calc_calculator_tests)

add_executable(calc_calculator_ui_tests test_calculator_ui.cpp)
target_link_libraries(calc_calculator_ui_tests PRIVATE calc::app_sdk)
calc_set_project_warnings(calc_calculator_ui_tests)
add_test(NAME calc_calculator_ui_tests COMMAND calc_calculator_ui_tests)

add_executable(calc_thermal_adjust_tests test_thermal_adjust.cpp)
target_include_directories(calc_thermal_adjust_tests PRIVATE ../../apps/thermal-adjust/src)
target_link_libraries(calc_thermal_adjust_tests PRIVATE calc::app_sdk)
calc_set_project_warnings(calc_thermal_adjust_tests)
add_test(NAME calc_thermal_adjust_tests COMMAND calc_thermal_adjust_tests)

add_executable(calc_thermal_adjust_ui_tests test_thermal_adjust_ui.cpp ../../apps/thermal-adjust/src/main.cpp)
target_link_libraries(calc_thermal_adjust_ui_tests PRIVATE calc::app_sdk)
calc_set_project_warnings(calc_thermal_adjust_ui_tests)
add_test(NAME calc_thermal_adjust_ui_tests COMMAND calc_thermal_adjust_ui_tests)

add_executable(calc_grinding_tracker_tests
    test_grinding_tracker.cpp
    ../../apps/grinding-tracker/src/main.cpp
)
target_include_directories(calc_grinding_tracker_tests PRIVATE ../../apps/grinding-tracker/src)
target_link_libraries(calc_grinding_tracker_tests PRIVATE calc::app_sdk)
calc_set_project_warnings(calc_grinding_tracker_tests)
add_test(NAME calc_grinding_tracker_tests COMMAND calc_grinding_tracker_tests)

add_executable(calc_gage_worksheet_tests test_gage_worksheet.cpp)
target_include_directories(calc_gage_worksheet_tests PRIVATE ../../apps/gage-worksheet/src)
target_link_libraries(calc_gage_worksheet_tests PRIVATE calc::app_sdk)
calc_set_project_warnings(calc_gage_worksheet_tests)
add_test(NAME calc_gage_worksheet_tests COMMAND calc_gage_worksheet_tests)

foreach(app IN ITEMS gage_worksheet grinding_tracker)
    string(REPLACE "_" "-" app_dir ${app})
    add_executable(calc_${app}_ui_tests test_${app}_ui.cpp ../../apps/${app_dir}/src/main.cpp)
    target_include_directories(calc_${app}_ui_tests PRIVATE ../../apps/${app_dir}/src)
    target_link_libraries(calc_${app}_ui_tests PRIVATE calc::app_sdk)
    calc_set_project_warnings(calc_${app}_ui_tests)
    add_test(NAME calc_${app}_ui_tests COMMAND calc_${app}_ui_tests)
endforeach()

add_executable(calc_universal_remote_tests test_universal_remote.cpp)
target_include_directories(calc_universal_remote_tests PRIVATE
    ../../apps/universal-remote/src)
target_link_libraries(calc_universal_remote_tests PRIVATE calc::app_sdk)
calc_set_project_warnings(calc_universal_remote_tests)
add_test(NAME calc_universal_remote_tests COMMAND calc_universal_remote_tests)

add_executable(calc_tcp_terminal_tests
    test_tcp_terminal.cpp
    ../../apps/tcp-terminal/src/main.cpp
)
target_include_directories(calc_tcp_terminal_tests PRIVATE
    ../../apps/tcp-terminal/src)
target_link_libraries(calc_tcp_terminal_tests PRIVATE calc::app_sdk)
calc_set_project_warnings(calc_tcp_terminal_tests)
add_test(NAME calc_tcp_terminal_tests COMMAND calc_tcp_terminal_tests)

add_executable(calc_ssh_terminal_tests test_ssh_terminal.cpp)
target_include_directories(calc_ssh_terminal_tests PRIVATE ../../apps/ssh-terminal/src)
target_link_libraries(calc_ssh_terminal_tests PRIVATE calc::app_sdk)
calc_set_project_warnings(calc_ssh_terminal_tests)
add_test(NAME calc_ssh_terminal_tests COMMAND calc_ssh_terminal_tests)
if(WIN32 AND TARGET picoos_ssh_libraries)
    option(PICOOS_SSH_FIXTURE_TRACE "Trace disposable local SSH fixture (never real credentials)" OFF)
    # Optional live interop fixture, driven by a local SSH server.
    add_executable(calc_ssh_terminal_loopback
        ssh_terminal_loopback.cpp ../../apps/ssh-terminal/src/main.cpp
        ../../simulator/src/host_tcp_stream.cpp)
    target_include_directories(calc_ssh_terminal_loopback PRIVATE ../../simulator/src)
    target_link_libraries(calc_ssh_terminal_loopback PRIVATE calc::app_sdk picoos_ssh_libraries bcrypt)
    calc_set_project_warnings(calc_ssh_terminal_loopback)
    target_compile_definitions(calc_ssh_terminal_loopback PRIVATE PICOOS_SSH_FIXTURE)
    add_test(NAME calc_ssh_storage_recovery_tests COMMAND calc_ssh_terminal_loopback --storage-check)
    if(PICOOS_SSH_FIXTURE_TRACE)
        target_compile_definitions(picoos_ssh_libraries PRIVATE LIBSSH2DEBUG)
        target_compile_definitions(calc_ssh_terminal_loopback PRIVATE PICOOS_SSH_TEST_TRACE)
    endif()
    # Manual equipment check only: never register a command-sending CTest.
    add_executable(calc_tcp_terminal_live tcp_terminal_live.cpp
        ../../apps/tcp-terminal/src/main.cpp ../../simulator/src/host_tcp_stream.cpp)
    target_include_directories(calc_tcp_terminal_live PRIVATE
        ../../apps/tcp-terminal/src ../../simulator/src)
    target_link_libraries(calc_tcp_terminal_live PRIVATE calc::app_sdk ws2_32)
    target_compile_definitions(calc_tcp_terminal_live PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
    calc_set_project_warnings(calc_tcp_terminal_live)
endif()

add_executable(calc_flash_lockout_tests test_flash_lockout.cpp)
add_executable(calc_dice_roller_tests test_dice_roller.cpp)
target_link_libraries(calc_dice_roller_tests PRIVATE calc::app_sdk)
calc_set_project_warnings(calc_dice_roller_tests)
add_test(NAME calc_dice_roller_tests COMMAND calc_dice_roller_tests)
if(EXISTS "${CMAKE_SOURCE_DIR}/.deps/python-build/python.exe")
    add_test(NAME calc_dice_geometry_tests
        COMMAND "${CMAKE_SOURCE_DIR}/.deps/python-build/python.exe"
            "${CMAKE_SOURCE_DIR}/apps/dice-roller/tools/generate_geometry.py" --check)
endif()
target_include_directories(calc_flash_lockout_tests PRIVATE ../../firmware/src)
find_package(Threads REQUIRED)
target_link_libraries(calc_flash_lockout_tests PRIVATE Threads::Threads)
calc_set_project_warnings(calc_flash_lockout_tests)
add_test(NAME calc_flash_lockout_tests COMMAND calc_flash_lockout_tests)
set_tests_properties(calc_flash_lockout_tests PROPERTIES TIMEOUT 15)

add_executable(calc_manifest_tests test_manifest.cpp)
target_link_libraries(calc_manifest_tests PRIVATE calc::capp_format)
target_compile_definitions(calc_manifest_tests PRIVATE PICOOS_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
calc_set_project_warnings(calc_manifest_tests)
add_test(NAME calc_manifest_tests COMMAND calc_manifest_tests)

add_executable(calc_package_fuzz_tests test_package_fuzz.cpp)
target_link_libraries(calc_package_fuzz_tests PRIVATE
    calc::capp_format
    calc::package_validator
)
calc_set_project_warnings(calc_package_fuzz_tests)
add_test(NAME calc_package_fuzz_tests COMMAND calc_package_fuzz_tests)
