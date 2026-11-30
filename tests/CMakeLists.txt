add_subdirectory(host)

if(TARGET picoos-sim AND TARGET picoos_buffered_memory)
    add_test(NAME picoos_buffered_memory_availability
        COMMAND "${CMAKE_COMMAND}"
            -DSIMULATOR=$<TARGET_FILE:picoos-sim>
            -DMODULE=$<TARGET_FILE:picoos_buffered_memory>
            -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/buffered-memory
            -P "${CMAKE_CURRENT_SOURCE_DIR}/buffered_memory_simulator.cmake")
endif()

add_custom_target(calc_tests
    DEPENDS calc_dice_roller_tests calc_saved_catalog_tests calc_settings_view_tests calc_format_tests calc_cache_tests calc_package_stream_tests
            calc_bluetooth_hid_tests calc_ble_data_api_tests calc_ble_data_server_tests
            calc_resource_service_tests
            calc_application_memory_tests calc_foreground_exit_tests
            calc_identity_audit_tests calc_power_model_tests
            calc_stm32_controller_tests
            calc_versioned_settings_tests calc_release_info_tests calc_ui_tests
            calc_calculator_tests calc_thermal_adjust_tests calc_grinding_tracker_tests
            calc_gage_worksheet_tests
            calc_tcp_terminal_tests
            calc_host_tcp_stream_tests
            calc_external_memory_tests capp-pack
            calc_accessory_spi_tests
            calc_w5500_tests
            calc_wired_diagnostics_tests
            calc_pdf_tests
            calc_postscript_tests
            calc_pcl5_tests
            calc_plain_text_tests
            calc_printer_tests
            calc_network_discovery_tests
            calc_print_job_tests
            calc_document_service_tests
)

if(TARGET picoos-sim AND TARGET picoos_hello)
    set(PICOOS_HELLO_SCREENSHOT "${CMAKE_CURRENT_BINARY_DIR}/picoos-hello.ppm")
    add_test(
        NAME picoos_sim_hello
        COMMAND picoos-sim
            --headless
            --module $<TARGET_FILE:picoos_hello>
            --data-root "${CMAKE_CURRENT_BINARY_DIR}/sim-data/hello"
            --reset-data
            --screenshot "${PICOOS_HELLO_SCREENSHOT}"
    )
    add_test(
        NAME picoos_sim_launcher
        COMMAND picoos-sim
            --headless
            --apps "${CMAKE_SOURCE_DIR}/sdcard/apps"
            --screenshot "${CMAKE_CURRENT_BINARY_DIR}/picoos-launcher.ppm"
    )
    set(PICOOS_LAUNCHER_TEST_APPS "${CMAKE_CURRENT_BINARY_DIR}/launcher-apps")
    set(PICOOS_LAUNCHER_TEST_PACKAGE "${PICOOS_LAUNCHER_TEST_APPS}/hello.capp")
    file(MAKE_DIRECTORY "${PICOOS_LAUNCHER_TEST_APPS}")
    add_custom_command(
        OUTPUT "${PICOOS_LAUNCHER_TEST_PACKAGE}"
        COMMAND $<TARGET_FILE:capp-pack> fixture "${PICOOS_LAUNCHER_TEST_PACKAGE}"
        DEPENDS capp-pack
        VERBATIM
    )
    add_custom_target(picoos_launcher_test_package
        DEPENDS "${PICOOS_LAUNCHER_TEST_PACKAGE}")
    add_test(
        NAME picoos_sim_launcher_launch
        COMMAND picoos-sim
            --headless
            --apps "${PICOOS_LAUNCHER_TEST_APPS}"
            --modules "${CMAKE_BINARY_DIR}/apps"
            --launch-app hello
            --data-root "${CMAKE_CURRENT_BINARY_DIR}/sim-data/launcher-launch"
            --reset-data
            --screenshot "${CMAKE_CURRENT_BINARY_DIR}/picoos-launcher-launch.ppm"
    )
    add_dependencies(calc_tests picoos-sim picoos_hello picoos_launcher_test_package)
endif()

if(TARGET picoos-sim AND TARGET picoos_lifecycle)
    add_test(
        NAME picoos_sim_lifecycle_repeat
        COMMAND "${CMAKE_COMMAND}"
            -DSIMULATOR=$<TARGET_FILE:picoos-sim>
            -DMODULE=$<TARGET_FILE:picoos_lifecycle>
            -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/picoos-lifecycle-repeat.ppm
            -P "${CMAKE_CURRENT_SOURCE_DIR}/repeat_simulator.cmake"
    )
    # Retained for a future user-authorized resumption of Plus development.
    option(PICOOS_TEST_DEFERRED_PLUS "Run deferred Pico Plus 2 W simulator acceptance" OFF)
    if(PICOOS_TEST_DEFERRED_PLUS)
        add_test(
            NAME picoos_sim_lifecycle_plus
            COMMAND picoos-sim
                --headless
                --board pico-plus2w
                --module $<TARGET_FILE:picoos_lifecycle>
                --screenshot "${CMAKE_CURRENT_BINARY_DIR}/picoos-lifecycle-plus.ppm"
        )
    endif()
endif()

if(TARGET picoos-sim)
    file(GLOB PICOOS_TEST_APP_MANIFESTS CONFIGURE_DEPENDS "${CMAKE_SOURCE_DIR}/apps/*/app.toml")
    list(SORT PICOOS_TEST_APP_MANIFESTS)
    foreach(app_manifest IN LISTS PICOOS_TEST_APP_MANIFESTS)
        get_filename_component(app_directory "${app_manifest}" DIRECTORY)
        get_filename_component(app_slug "${app_directory}" NAME)
        string(REPLACE "-" "_" app_target_key "${app_slug}")
        if(NOT app_slug STREQUAL "hello" AND
           NOT app_slug STREQUAL "resource-check" AND
           # Dedicated availability test covers success and absence; avoid
           # repeating its two real-clock retention waits in this generic loop.
           NOT app_slug STREQUAL "buffered-memory" AND
           TARGET picoos_${app_target_key})
            add_test(
                NAME picoos_sim_${app_target_key}
                COMMAND picoos-sim
                    --headless
                    --module $<TARGET_FILE:picoos_${app_target_key}>
                    --data-root "${CMAKE_CURRENT_BINARY_DIR}/sim-data/${app_slug}"
                    --reset-data
                    --screenshot "${CMAKE_CURRENT_BINARY_DIR}/picoos-${app_slug}.ppm"
            )
            add_dependencies(calc_tests picoos_${app_target_key})
        endif()
    endforeach()
    if(TARGET picoos_resource_check AND TARGET capp-pack)
        set(PICOOS_RESOURCE_TEST_APPS "${CMAKE_CURRENT_BINARY_DIR}/resource-launcher-apps")
        set(PICOOS_RESOURCE_FIXTURE "${PICOOS_RESOURCE_TEST_APPS}/resource-check.capp")
        file(MAKE_DIRECTORY "${PICOOS_RESOURCE_TEST_APPS}")
        add_custom_command(
            OUTPUT "${PICOOS_RESOURCE_FIXTURE}"
            COMMAND $<TARGET_FILE:capp-pack> fixture-resources "${PICOOS_RESOURCE_FIXTURE}"
            DEPENDS capp-pack
            VERBATIM
        )
        add_custom_target(picoos_resource_fixture ALL DEPENDS "${PICOOS_RESOURCE_FIXTURE}")
        add_dependencies(calc_tests picoos_resource_fixture picoos_resource_check)
        add_test(
            NAME picoos_sim_resource_check
            COMMAND picoos-sim
                --headless
                --apps "${PICOOS_RESOURCE_TEST_APPS}"
                --modules "${CMAKE_BINARY_DIR}/apps"
                --launch-app resource-check
                --data-root "${CMAKE_CURRENT_BINARY_DIR}/sim-data/resource-check"
                --reset-data
                --screenshot "${CMAKE_CURRENT_BINARY_DIR}/picoos-resource-check.ppm"
        )
    endif()
    if(TARGET picoos_settings)
        add_test(
            NAME picoos_sim_settings_persistence
            COMMAND "${CMAKE_COMMAND}"
                -DSIMULATOR=$<TARGET_FILE:picoos-sim>
                -DMODULE=$<TARGET_FILE:picoos_settings>
                -DDATA_ROOT=${CMAKE_CURRENT_BINARY_DIR}/sim-data/settings-persistence
                -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/picoos-settings-persistence.ppm
                -P "${CMAKE_CURRENT_SOURCE_DIR}/settings_persistence.cmake"
        )
    endif()
endif()

if(WIN32 AND TARGET picoos_app_store)
    add_executable(picoos_ota_download_check EXCLUDE_FROM_ALL ota/download.cpp
        ../simulator/src/host_tcp_stream.cpp ../simulator/src/host_files.cpp)
    file(READ "${PROJECT_SOURCE_DIR}/dependencies.lock.json" lock)
    string(JSON sdk GET "${lock}" local_dependencies pico_sdk install_directory)
    set(sdk "${PROJECT_SOURCE_DIR}/${sdk}")
    include(../cmake/ResidentUpdateTls.cmake)
    picoos_resident_tls(picoos_ota_download_check "${sdk}")
    target_sources(picoos_ota_download_check PRIVATE "${sdk}/lib/btstack/3rd-party/micro-ecc/uECC.c")
    target_compile_definitions(picoos_ota_download_check PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN ENABLE_MICRO_ECC_ECDSA ENABLE_MICO_ECC_ECDSA)
    target_include_directories(picoos_ota_download_check PRIVATE "${sdk}/lib/btstack/3rd-party/micro-ecc")
    target_link_libraries(picoos_ota_download_check PRIVATE calc::app_sdk calc::capp_format calc::atomic_file calc::scoped_path ws2_32 bcrypt)
endif()
