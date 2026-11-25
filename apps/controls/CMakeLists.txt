add_library(picoos_controls MODULE src/main.cpp)
target_link_libraries(picoos_controls PRIVATE calc::app_sdk)
calc_set_project_warnings(picoos_controls)
set_target_properties(picoos_controls PROPERTIES
    PREFIX ""
    OUTPUT_NAME "picoos-controls"
)
