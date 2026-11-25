add_library(picoos_hello MODULE
    src/main.cpp
)

target_link_libraries(picoos_hello PRIVATE calc::app_sdk)
calc_set_project_warnings(picoos_hello)

set_target_properties(picoos_hello PROPERTIES
    PREFIX ""
    OUTPUT_NAME "picoos-hello"
)
