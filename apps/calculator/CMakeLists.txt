add_library(picoos_calculator MODULE src/main.cpp)
target_link_libraries(picoos_calculator PRIVATE calc::app_sdk)
calc_set_project_warnings(picoos_calculator)
set_target_properties(picoos_calculator PROPERTIES
    PREFIX ""
    OUTPUT_NAME "picoos-calculator"
)
