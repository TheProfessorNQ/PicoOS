add_library(picoos_bootp_assign MODULE src/main.cpp)
target_link_libraries(picoos_bootp_assign PRIVATE calc::app_sdk)
calc_set_project_warnings(picoos_bootp_assign)
set_target_properties(picoos_bootp_assign PROPERTIES
    PREFIX ""
    OUTPUT_NAME "picoos-bootp-assign"
)
