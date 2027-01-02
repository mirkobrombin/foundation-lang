if(NOT DEFINED COMPILER OR NOT DEFINED WORK)
    message(FATAL_ERROR "chain build assertion requires COMPILER and WORK")
endif()
if(NOT DEFINED BACKEND)
    set(BACKEND llvm)
endif()
if(NOT DEFINED TIMEOUT)
    set(TIMEOUT 10)
endif()
file(REMOVE_RECURSE "${WORK}")
file(MAKE_DIRECTORY "${WORK}")
set(source "")
foreach(number RANGE 1 600)
    math(EXPR next "${number} + 1")
    string(APPEND source "fn step${number}(value u64) u64 { step${next}(value + 1) }\n\n")
endforeach()
file(WRITE "${WORK}/chain600.fn" "${source}fn step601(value u64) u64 { value }

fn main() i32 {
    if step1(0) != 600 return 1
    return 0
}
")
set(executable "${WORK}/chain600")
execute_process(
    COMMAND "${COMPILER}" build "${WORK}/chain600.fn" --backend "${BACKEND}" -o "${executable}"
    RESULT_VARIABLE build_result
    OUTPUT_VARIABLE build_output
    ERROR_VARIABLE build_error
    TIMEOUT ${TIMEOUT}
)
if(NOT build_result EQUAL 0)
    message(FATAL_ERROR "cannot build the 600-forwarder chain within ${TIMEOUT}s:\n${build_output}${build_error}")
endif()
execute_process(COMMAND "${executable}" RESULT_VARIABLE run_result ERROR_VARIABLE run_error)
if(NOT run_result EQUAL 0)
    message(FATAL_ERROR "the 600-forwarder chain exits ${run_result}:\n${run_error}")
endif()
