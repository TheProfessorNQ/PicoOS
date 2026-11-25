add_library(picoos_display_input MODULE src/main.cpp)
target_link_libraries(picoos_display_input PRIVATE calc::app_sdk)
calc_set_project_warnings(picoos_display_input)
set_target_properties(picoos_display_input PROPERTIES PREFIX "" OUTPUT_NAME "picoos-display-input")
