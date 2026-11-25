add_library(picoos_thermal_adjust MODULE src/main.cpp)
target_link_libraries(picoos_thermal_adjust PRIVATE calc::app_sdk)
calc_set_project_warnings(picoos_thermal_adjust)
set_target_properties(picoos_thermal_adjust PROPERTIES
    PREFIX ""
    OUTPUT_NAME "picoos-thermal-adjust"
)
