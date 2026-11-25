add_library(picoos_gage_worksheet MODULE src/main.cpp)
target_link_libraries(picoos_gage_worksheet PRIVATE calc::app_sdk)
calc_set_project_warnings(picoos_gage_worksheet)
set_target_properties(picoos_gage_worksheet PROPERTIES
    PREFIX ""
    OUTPUT_NAME "picoos-gage-worksheet"
)
