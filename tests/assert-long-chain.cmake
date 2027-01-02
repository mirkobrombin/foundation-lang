# Functions that call each other in a long row: the compiler takes them one by one, without a deep stack of its own.
string(REPLACE "," ";" backends "${BACKENDS}")
file(MAKE_DIRECTORY "${WORK}")
set(source "")
foreach(number RANGE 1 1500)
    math(EXPR next "${number} + 1")
    string(APPEND source "fn step${number}(value u64) u64 { step${next}(value + 1) }\n\n")
endforeach()
file(WRITE "${WORK}/chain.fn" "${source}fn step1501(value u64) u64 { value }

fn main() i32 {
    if step1(0) != 1500 return 1
    return 0
}
")
foreach(backend IN LISTS backends)
    execute_process(COMMAND "${COMPILER}" build "${WORK}/chain.fn" --backend ${backend} -o "${WORK}/chain-${backend}"
        RESULT_VARIABLE status ERROR_VARIABLE errors)
    if(NOT status EQUAL 0)
        message(FATAL_ERROR "${backend}: ${status} ${errors}")
    endif()
    execute_process(COMMAND "${WORK}/chain-${backend}" RESULT_VARIABLE status ERROR_VARIABLE errors)
    if(NOT status EQUAL 0)
        message(FATAL_ERROR "${backend}: exit ${status}\n${errors}")
    endif()
endforeach()
