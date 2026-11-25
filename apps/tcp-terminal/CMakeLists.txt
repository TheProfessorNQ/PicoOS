add_library(picoos_tcp_terminal MODULE src/main.cpp)
target_link_libraries(picoos_tcp_terminal PRIVATE calc::app_sdk)
calc_set_project_warnings(picoos_tcp_terminal)
set_target_properties(picoos_tcp_terminal PROPERTIES
    PREFIX ""
    OUTPUT_NAME "picoos-tcp-terminal"
)
