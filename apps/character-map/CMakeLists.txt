add_library(picoos_character_map MODULE src/main.cpp)
target_link_libraries(picoos_character_map PRIVATE calc::app_sdk)
calc_set_project_warnings(picoos_character_map)
set_target_properties(picoos_character_map PROPERTIES PREFIX "" OUTPUT_NAME "picoos-character-map")
