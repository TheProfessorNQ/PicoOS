add_library(picoos_time MODULE src/main.cpp)
target_link_libraries(picoos_time PRIVATE calc::app_sdk)
calc_set_project_warnings(picoos_time)
set_target_properties(picoos_time PROPERTIES PREFIX "" OUTPUT_NAME "picoos-time")
