add_library(picoos_pdf_maker MODULE src/main.cpp)
target_link_libraries(picoos_pdf_maker PRIVATE calc::app_sdk)
calc_set_project_warnings(picoos_pdf_maker)
set_target_properties(picoos_pdf_maker PROPERTIES
    PREFIX ""
    OUTPUT_NAME "picoos-pdf-maker"
)
