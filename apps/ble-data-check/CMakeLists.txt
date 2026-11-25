add_library(picoos_ble_data_check MODULE src/main.cpp)
target_link_libraries(picoos_ble_data_check PRIVATE calc::app_sdk)
calc_set_project_warnings(picoos_ble_data_check)
set_target_properties(picoos_ble_data_check PROPERTIES PREFIX "" OUTPUT_NAME "picoos-ble-data-check")
