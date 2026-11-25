add_library(picoos_network_export MODULE src/main.cpp)
target_link_libraries(picoos_network_export PRIVATE calc::app_sdk)
calc_set_project_warnings(picoos_network_export)
set_target_properties(picoos_network_export PROPERTIES
    PREFIX ""
    OUTPUT_NAME "picoos-network-export"
)
