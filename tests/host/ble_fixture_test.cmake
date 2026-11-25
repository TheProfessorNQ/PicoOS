execute_process(COMMAND "${SIM}" --headless --module "${MODULE}"
    --ble-fixture "${FIXTURE}" --ble-trace "${TRACE}" --screenshot "${TRACE}.ppm"
    RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE error TIMEOUT 15)
if(NOT result EQUAL 0)
    message(FATAL_ERROR "BLE simulator app failed: ${result} ${output} ${error}")
endif()
file(READ "${TRACE}" trace)
set(expected "0 CONNECT OK\n10 SUBSCRIBE 0\n20 WRITE 0\n200 DRAIN 2:0102\n210 READ 2:0102\n220 DISCONNECT OK\n")
if(NOT trace STREQUAL expected)
    message(FATAL_ERROR "Unexpected peer trace: ${trace}")
endif()
