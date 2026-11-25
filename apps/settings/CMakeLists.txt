add_library(picoos_settings MODULE src/main.cpp)
target_link_libraries(picoos_settings PRIVATE calc::app_sdk)
calc_set_project_warnings(picoos_settings)
set_target_properties(picoos_settings PROPERTIES PREFIX "" OUTPUT_NAME "picoos-settings")
