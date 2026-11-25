add_library(picoos_lifecycle MODULE src/main.cpp)
target_link_libraries(picoos_lifecycle PRIVATE calc::app_sdk)
calc_set_project_warnings(picoos_lifecycle)
set_target_properties(picoos_lifecycle PROPERTIES PREFIX "" OUTPUT_NAME "picoos-lifecycle")
