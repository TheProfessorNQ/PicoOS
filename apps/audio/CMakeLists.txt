add_library(picoos_audio MODULE src/main.cpp)
target_link_libraries(picoos_audio PRIVATE calc::app_sdk)
calc_set_project_warnings(picoos_audio)
set_target_properties(picoos_audio PROPERTIES PREFIX "" OUTPUT_NAME "picoos-audio")
