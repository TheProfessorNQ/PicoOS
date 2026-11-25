add_library(picoos_usb_keyboard MODULE src/main.cpp)
target_link_libraries(picoos_usb_keyboard PRIVATE calc::app_sdk)
calc_set_project_warnings(picoos_usb_keyboard)
set_target_properties(picoos_usb_keyboard PROPERTIES
    PREFIX ""
    OUTPUT_NAME "picoos-usb-keyboard"
)
