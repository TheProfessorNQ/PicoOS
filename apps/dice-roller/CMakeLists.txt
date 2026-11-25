add_library(picoos_dice_roller MODULE src/main.cpp)
target_link_libraries(picoos_dice_roller PRIVATE calc::app_sdk)
calc_set_project_warnings(picoos_dice_roller)
set_target_properties(picoos_dice_roller PROPERTIES PREFIX "" OUTPUT_NAME "picoos-dice-roller")
