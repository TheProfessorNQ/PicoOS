file(MAKE_DIRECTORY "${OUTPUT}")
execute_process(COMMAND "${SIMULATOR}" --headless --module "${MODULE}"
    --data-root "${OUTPUT}/data" --screenshot "${OUTPUT}/pass.ppm"
    RESULT_VARIABLE result OUTPUT_VARIABLE out ERROR_VARIABLE err TIMEOUT 180)
if(NOT result EQUAL 0 OR NOT err MATCHES "buffered_memory result=0 bytes=8388608")
    message(FATAL_ERROR "Full-bank simulator failed: ${result}\n${out}\n${err}")
endif()
execute_process(COMMAND "${SIMULATOR}" --headless --module "${MODULE}"
    --no-buffered-memory --data-root "${OUTPUT}/absent-data" --screenshot "${OUTPUT}/absent.ppm"
    RESULT_VARIABLE result OUTPUT_VARIABLE out ERROR_VARIABLE err TIMEOUT 30)
if(NOT result EQUAL 6 OR NOT err MATCHES "App returned error -2[.]")
    message(FATAL_ERROR "Unavailable simulator must return unsupported: ${result}\n${out}\n${err}")
endif()
