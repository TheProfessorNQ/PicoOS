add_library(picoos_resource_check MODULE src/main.cpp)
target_link_libraries(picoos_resource_check PRIVATE calc::app_sdk)
calc_set_project_warnings(picoos_resource_check)
set_target_properties(picoos_resource_check PROPERTIES
    PREFIX ""
    OUTPUT_NAME "picoos-resource-check"
)
