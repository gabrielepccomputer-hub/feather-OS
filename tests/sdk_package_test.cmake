file(REMOVE_RECURSE "${WORK}")
file(MAKE_DIRECTORY "${WORK}/project" "${WORK}/output")
file(WRITE "${WORK}/app.bin" "feather-sdk-test-binary")

execute_process(
    COMMAND "${SDK}" new "${WORK}/project/generated" TestApp
    RESULT_VARIABLE new_result
    OUTPUT_VARIABLE new_output
    ERROR_VARIABLE new_error
)
if(NOT new_result EQUAL 0)
    message(FATAL_ERROR "sdk new failed: ${new_output}${new_error}")
endif()
if(NOT EXISTS "${WORK}/project/generated/src/main.cpp")
    message(FATAL_ERROR "sdk new did not generate the C++ app source")
endif()

execute_process(
    COMMAND "${SDK}" pack "${WORK}/project/generated" "${WORK}/app.bin" "${WORK}/output/test.alcp"
    RESULT_VARIABLE pack_result
    OUTPUT_VARIABLE pack_output
    ERROR_VARIABLE pack_error
)
if(NOT pack_result EQUAL 0)
    message(FATAL_ERROR "sdk pack failed: ${pack_output}${pack_error}")
endif()

execute_process(
    COMMAND "${SDK}" inspect "${WORK}/output/test.alcp"
    RESULT_VARIABLE inspect_result
    OUTPUT_VARIABLE inspect_output
    ERROR_VARIABLE inspect_error
)
if(NOT inspect_result EQUAL 0)
    message(FATAL_ERROR "sdk inspect failed: ${inspect_output}${inspect_error}")
endif()
if(NOT inspect_output MATCHES "manifest.alcp" OR NOT inspect_output MATCHES "app \\(23 byte\\)")
    message(FATAL_ERROR "ALCP package entries were not reported correctly: ${inspect_output}")
endif()
