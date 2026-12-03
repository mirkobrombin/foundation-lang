if(NOT DEFINED COMPILER OR NOT DEFINED COMMAND_NAME OR NOT DEFINED SOURCE OR
   NOT DEFINED GENERATED OR NOT DEFINED PATTERNS)
    message(FATAL_ERROR
        "emit assertion requires COMPILER, COMMAND_NAME, SOURCE, GENERATED, and PATTERNS")
endif()

execute_process(
    COMMAND "${COMPILER}" "${COMMAND_NAME}" "${SOURCE}" -o "${GENERATED}" ${ARGUMENTS}
    RESULT_VARIABLE emit_result
    OUTPUT_VARIABLE emit_output
    ERROR_VARIABLE emit_error
)
if(NOT emit_result EQUAL 0)
    message(FATAL_ERROR "${COMMAND_NAME} failed:\n${emit_output}${emit_error}")
endif()

file(READ "${GENERATED}" generated)
foreach(pattern IN LISTS PATTERNS)
    if(NOT generated MATCHES "${pattern}")
        message(FATAL_ERROR "${GENERATED} does not match ${pattern}")
    endif()
endforeach()
