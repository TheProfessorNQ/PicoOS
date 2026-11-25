if(NOT DEFINED SIMULATOR OR NOT DEFINED MODULE OR NOT DEFINED DATA_ROOT OR NOT DEFINED OUTPUT)
    message(FATAL_ERROR "SIMULATOR, MODULE, DATA_ROOT, and OUTPUT are required")
endif()
execute_process(
    COMMAND "${SIMULATOR}" --headless --module "${MODULE}"
            --data-root "${DATA_ROOT}" --reset-data --screenshot "${OUTPUT}"
    RESULT_VARIABLE first_result
    ERROR_VARIABLE first_error
)
if(NOT first_result EQUAL 0)
    message(FATAL_ERROR "Fresh settings migration failed: ${first_error}")
endif()
execute_process(
    COMMAND "${SIMULATOR}" --headless --module "${MODULE}"
            --data-root "${DATA_ROOT}" --screenshot "${OUTPUT}"
    RESULT_VARIABLE second_result
    ERROR_VARIABLE second_error
)
if(NOT second_result EQUAL 0)
    message(FATAL_ERROR "Persistent settings reload failed: ${second_error}")
endif()
