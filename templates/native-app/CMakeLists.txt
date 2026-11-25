add_library(picoos___TARGET__ MODULE src/main.cpp)
target_link_libraries(picoos___TARGET__ PRIVATE calc::app_sdk)
calc_set_project_warnings(picoos___TARGET__)
set_target_properties(picoos___TARGET__ PROPERTIES
    PREFIX ""
    OUTPUT_NAME "picoos-__SLUG__"
)
