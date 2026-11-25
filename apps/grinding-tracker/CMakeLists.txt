add_library(picoos_grinding_tracker MODULE src/main.cpp)
target_link_libraries(picoos_grinding_tracker PRIVATE calc::app_sdk)
calc_set_project_warnings(picoos_grinding_tracker)
set_target_properties(picoos_grinding_tracker PROPERTIES
    PREFIX ""
    OUTPUT_NAME "picoos-grinding-tracker"
)
