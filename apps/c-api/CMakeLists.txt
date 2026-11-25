add_library(picoos_c_api MODULE src/main.c)
target_link_libraries(picoos_c_api PRIVATE calc::app_sdk)
calc_set_project_warnings(picoos_c_api)
set_target_properties(picoos_c_api PROPERTIES PREFIX "" OUTPUT_NAME "picoos-c-api")
