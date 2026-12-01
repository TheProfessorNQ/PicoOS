add_library(picoos_network_scanner MODULE src/main.cpp)
target_link_libraries(picoos_network_scanner PRIVATE calc::network_discovery calc::mdns)
calc_set_project_warnings(picoos_network_scanner)
set_target_properties(picoos_network_scanner PROPERTIES PREFIX "" OUTPUT_NAME "picoos-network-scanner")
