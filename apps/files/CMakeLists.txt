add_library(picoos_files MODULE src/main.cpp)
target_link_libraries(picoos_files PRIVATE calc::app_sdk)
calc_set_project_warnings(picoos_files)
set_target_properties(picoos_files PROPERTIES PREFIX "" OUTPUT_NAME "picoos-files")
