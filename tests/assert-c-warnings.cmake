if(NOT DEFINED COMPILER OR NOT DEFINED C_COMPILER OR NOT DEFINED SOURCE OR
   NOT DEFINED GENERATED OR NOT DEFINED RUNTIME_INCLUDE)
    message(FATAL_ERROR "C warning test requires COMPILER, C_COMPILER, SOURCE, GENERATED, and RUNTIME_INCLUDE")
endif()

execute_process(
    COMMAND "${COMPILER}" emit-c "${SOURCE}" -o "${GENERATED}"
    RESULT_VARIABLE emit_result
    OUTPUT_VARIABLE emit_output
    ERROR_VARIABLE emit_error
)
if(NOT emit_result EQUAL 0)
    message(FATAL_ERROR "C emission failed:\n${emit_output}${emit_error}")
endif()

execute_process(
    COMMAND "${C_COMPILER}" -std=c11 -Wall -Wextra -Wpedantic -Werror -c "${GENERATED}"
            -I "${RUNTIME_INCLUDE}" -o "${GENERATED}.o"
    RESULT_VARIABLE build_result
    OUTPUT_VARIABLE build_output
    ERROR_VARIABLE build_error
)
if(NOT build_result EQUAL 0)
    message(FATAL_ERROR "generated C is not warning-free:\n${build_output}${build_error}")
endif()
