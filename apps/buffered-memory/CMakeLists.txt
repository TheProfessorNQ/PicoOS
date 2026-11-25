add_library(picoos_buffered_memory MODULE src/main.cpp)
target_link_libraries(picoos_buffered_memory PRIVATE calc::app_sdk)
calc_set_project_warnings(picoos_buffered_memory)
set_target_properties(picoos_buffered_memory PROPERTIES PREFIX "" OUTPUT_NAME "picoos-buffered-memory")
