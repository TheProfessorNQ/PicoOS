add_library(picoos_shared_memory_network MODULE src/main.cpp)
target_link_libraries(picoos_shared_memory_network PRIVATE calc::app_sdk)
calc_set_project_warnings(picoos_shared_memory_network)
set_target_properties(picoos_shared_memory_network PROPERTIES PREFIX "" OUTPUT_NAME "picoos-shared-memory-network")
