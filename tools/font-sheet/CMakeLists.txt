add_executable(picoos-font-sheet src/main.cpp)
target_link_libraries(picoos-font-sheet PRIVATE calc::app_sdk)
calc_set_project_warnings(picoos-font-sheet)
