if(NOT DEFINED COMPILER OR NOT DEFINED SOURCE OR NOT DEFINED EXPECTED)
    message(FATAL_ERROR "run assertion requires COMPILER, SOURCE, and EXPECTED")
endif()

if(DEFINED EXECUTION_TIMEOUT)
    if(NOT DEFINED EXECUTABLE)
        message(FATAL_ERROR "a separate execution timeout requires EXECUTABLE")
    endif()
    set(command "${COMPILER}" build "${SOURCE}" -o "${EXECUTABLE}")
else()
    set(command "${COMPILER}" run "${SOURCE}")
endif()
if(DEFINED BACKEND)
    list(APPEND command --backend "${BACKEND}")
endif()
if(DEFINED NATIVE_INPUTS)
    foreach(native_input IN LISTS NATIVE_INPUTS)
        list(APPEND command --native "${native_input}")
    endforeach()
endif()
if(DEFINED NATIVE_LINKS)
    foreach(native_link IN LISTS NATIVE_LINKS)
        list(APPEND command --native-link "${native_link}")
    endforeach()
endif()
set(timeout_args)
if(DEFINED EXECUTION_TIMEOUT)
    execute_process(
        COMMAND ${command}
        RESULT_VARIABLE build_result
        OUTPUT_VARIABLE build_output
        ERROR_VARIABLE build_error
    )
    if(NOT build_result EQUAL 0)
        message(FATAL_ERROR "program build failed: ${build_result}\n${build_output}${build_error}")
    endif()
    set(command "${EXECUTABLE}")
    set(timeout_args TIMEOUT "${EXECUTION_TIMEOUT}")
endif()

if(DEFINED PROGRAM_ARGS)
    if(NOT DEFINED EXECUTION_TIMEOUT)
        list(APPEND command --)
    endif()
    list(APPEND command ${PROGRAM_ARGS})
endif()

execute_process(
    COMMAND ${command}
    RESULT_VARIABLE result
    OUTPUT_VARIABLE output
    ERROR_VARIABLE error
    ${timeout_args}
)

set(expected_exit 0)
if(DEFINED EXPECTED_EXIT)
    set(expected_exit "${EXPECTED_EXIT}")
endif()
if(NOT result EQUAL expected_exit)
    message(FATAL_ERROR
        "program exited with ${result}, expected ${expected_exit}:\n"
        "stdout:\n${output}"
        "stderr:\n${error}"
    )
endif()

file(READ "${EXPECTED}" expected)
if(NOT output STREQUAL expected)
    message(FATAL_ERROR "program output mismatch:\nexpected:\n${expected}actual:\n${output}")
endif()

if(DEFINED EXPECTED_ERROR)
    file(READ "${EXPECTED_ERROR}" expected_error)
    if(NOT error STREQUAL expected_error)
        message(FATAL_ERROR
            "program error output mismatch:\nexpected:\n${expected_error}actual:\n${error}"
        )
    endif()
endif()

message(STATUS "program output matches ${EXPECTED}")
