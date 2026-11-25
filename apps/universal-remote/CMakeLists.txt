add_library(picoos_universal_remote MODULE src/main.cpp)
target_link_libraries(picoos_universal_remote PRIVATE calc::app_sdk)
calc_set_project_warnings(picoos_universal_remote)
set_target_properties(picoos_universal_remote PROPERTIES
    PREFIX ""
    OUTPUT_NAME "picoos-universal-remote"
)
