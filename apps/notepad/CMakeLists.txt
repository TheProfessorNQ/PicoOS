add_library(picoos_notepad MODULE src/main.cpp)
target_link_libraries(picoos_notepad PRIVATE calc::app_sdk)
calc_set_project_warnings(picoos_notepad)
set_target_properties(picoos_notepad PROPERTIES
    PREFIX ""
    OUTPUT_NAME "picoos-notepad"
)
