if(NOT DEFINED SIMULATOR OR NOT DEFINED MODULE OR NOT DEFINED OUTPUT)
    message(FATAL_ERROR "SIMULATOR, MODULE, and OUTPUT are required")
endif()
foreach(iteration RANGE 1 40)
    execute_process(
        COMMAND "${SIMULATOR}" --headless --module "${MODULE}" --screenshot "${OUTPUT}"
        RESULT_VARIABLE result
        OUTPUT_QUIET
        ERROR_VARIABLE error
    )
    if(NOT result EQUAL 0)
        message(FATAL_ERROR "Simulator lifecycle iteration ${iteration} failed: ${error}")
    endif()
endforeach()
