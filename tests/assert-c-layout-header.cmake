if(NOT DEFINED COMPILER OR NOT DEFINED C_COMPILER OR NOT DEFINED SOURCE OR
   NOT DEFINED CHECK OR NOT DEFINED WORK OR NOT DEFINED RUNTIME_INCLUDE)
    message(FATAL_ERROR "C layout header test requires COMPILER, C_COMPILER, SOURCE, CHECK, WORK, and RUNTIME_INCLUDE")
endif()

file(REMOVE_RECURSE "${WORK}")
file(MAKE_DIRECTORY "${WORK}")
execute_process(
    COMMAND "${COMPILER}" emit-c-header "${SOURCE}" -o "${WORK}/c-layout-header.h"
    RESULT_VARIABLE emit_result
    OUTPUT_VARIABLE emit_output
    ERROR_VARIABLE emit_error
)
if(NOT emit_result EQUAL 0)
    message(FATAL_ERROR "C header emission failed:\n${emit_output}${emit_error}")
endif()

execute_process(
    COMMAND "${C_COMPILER}" -std=c11 -Wall -Wextra -Wpedantic -Werror -c "${CHECK}"
            -I "${WORK}" -I "${RUNTIME_INCLUDE}" -o "${WORK}/check.o"
    RESULT_VARIABLE build_result
    OUTPUT_VARIABLE build_output
    ERROR_VARIABLE build_error
)
if(NOT build_result EQUAL 0)
    message(FATAL_ERROR "C layout header does not match C:\n${build_output}${build_error}")
endif()
