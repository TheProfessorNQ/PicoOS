add_library(picoos_feature_fit MODULE src/main.cpp)
target_link_libraries(picoos_feature_fit PRIVATE calc::app_sdk)
calc_set_project_warnings(picoos_feature_fit)
set_target_properties(picoos_feature_fit PROPERTIES PREFIX "" OUTPUT_NAME "picoos-feature-fit")
