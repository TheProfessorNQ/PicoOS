add_library(picoos_accessory_conformance MODULE src/main.cpp)
target_link_libraries(picoos_accessory_conformance PRIVATE calc::app_sdk)
calc_set_project_warnings(picoos_accessory_conformance)
set_target_properties(picoos_accessory_conformance PROPERTIES
    PREFIX ""
    OUTPUT_NAME "picoos-accessory-conformance"
)
