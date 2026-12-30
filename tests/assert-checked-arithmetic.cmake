if(NOT DEFINED COMPILER OR NOT DEFINED ACCEPT OR NOT DEFINED EXPECTED OR NOT DEFINED PANIC OR
   NOT DEFINED WORK)
    message(FATAL_ERROR
        "checked arithmetic assertion requires COMPILER, ACCEPT, EXPECTED, PANIC, and WORK")
endif()
if(NOT DEFINED EXECUTABLE_SUFFIX)
    set(EXECUTABLE_SUFFIX "")
endif()

file(REMOVE_RECURSE "${WORK}")
file(MAKE_DIRECTORY "${WORK}")

function(run_checked label)
    execute_process(
        COMMAND ${ARGN}
        RESULT_VARIABLE status
        OUTPUT_VARIABLE output
        ERROR_VARIABLE error
    )
    if(NOT status EQUAL 0)
        message(FATAL_ERROR "${label} exited with ${status}:\nstdout:\n${output}stderr:\n${error}")
    endif()
    set(command_output "${output}" PARENT_SCOPE)
endfunction()

file(READ "${EXPECTED}" expected_output)
foreach(backend IN ITEMS llvm c)
    set(accept_binary "${WORK}/accept-${backend}${EXECUTABLE_SUFFIX}")
    run_checked("${backend} build" "${COMPILER}" build "${ACCEPT}" -o "${accept_binary}"
        --backend ${backend})
    run_checked("${backend} run" "${accept_binary}")
    if(NOT command_output STREQUAL expected_output)
        message(FATAL_ERROR "${backend} output mismatch:\n${command_output}")
    endif()
    run_checked("${backend} panic build" "${COMPILER}" build "${PANIC}"
        -o "${WORK}/panic-${backend}${EXECUTABLE_SUFFIX}" --backend ${backend})
endforeach()

set(cases
    "add|arithmetic error: i32 overflow"
    "subtract|arithmetic error: u8 overflow"
    "multiply|arithmetic error: i64 overflow"
    "divide-zero|arithmetic error: division by zero"
    "divide-overflow|arithmetic error: i16 overflow"
    "remainder-zero|arithmetic error: remainder by zero"
    "shift-range|arithmetic error: shift count out of range"
    "shift-negative|arithmetic error: shift count out of range"
    "shift-overflow|arithmetic error: u8 overflow"
    "shift-right-range|arithmetic error: shift count out of range"
    "negate|arithmetic error: i8 overflow"
    "index|index out of bounds"
    "element-add|arithmetic error: i32 overflow"
    "element-subtract|arithmetic error: u8 overflow"
    "element-multiply|arithmetic error: i64 overflow"
)
foreach(case IN LISTS cases)
    string(REPLACE "|" ";" fields "${case}")
    list(GET fields 0 name)
    list(GET fields 1 message)
    foreach(backend IN ITEMS llvm c)
        execute_process(
            COMMAND "${WORK}/panic-${backend}${EXECUTABLE_SUFFIX}" "${name}"
            RESULT_VARIABLE status
            OUTPUT_VARIABLE output
            ERROR_VARIABLE error
        )
        if(status EQUAL 0)
            message(FATAL_ERROR "${backend} ${name} did not panic:\n${output}")
        endif()
        string(FIND "${error}" "foundation panic: ${message}\n" found)
        if(NOT found EQUAL 0)
            message(FATAL_ERROR "${backend} ${name} panic message mismatch:\n${error}")
        endif()
        set(error_${backend} "${error}")
    endforeach()
    if(FULL_TRACE AND NOT error_llvm STREQUAL error_c)
        message(FATAL_ERROR
            "${name} panic traces differ:\nllvm:\n${error_llvm}c:\n${error_c}")
    endif()
endforeach()

foreach(source IN ITEMS "${ACCEPT}" "${PANIC}")
    get_filename_component(name "${source}" NAME_WE)
    set(ir "${WORK}/${name}.ll")
    run_checked("emit-llvm ${name}" "${COMPILER}" emit-llvm "${source}" -o "${ir}")
    file(READ "${ir}" contents)
    if(contents MATCHES
       "call [^\n]*@fdn_(i8|i16|i32|i64|isize|u8|u16|u32|u64|usize)_(add|subtract|multiply|divide|remainder|shift_left|shift_right|negate)\\("
       OR contents MATCHES "@fdn_bounds_check\\(")
        message(FATAL_ERROR "${name} still calls runtime arithmetic:\n${CMAKE_MATCH_0}")
    endif()
    if(NOT contents MATCHES "@llvm\\.[su](add|sub|mul)\\.with\\.overflow\\.i")
        message(FATAL_ERROR "${name} has no overflow intrinsic")
    endif()
    if(NOT contents MATCHES "declare void @fdn_panic_cstr\\(ptr\\)( cold noreturn nounwind|( local_unnamed_addr)? #([0-9]+))")
        message(FATAL_ERROR "${name} does not declare the panic path")
    endif()
    if(CMAKE_MATCH_3)
        if(NOT contents MATCHES "attributes #${CMAKE_MATCH_3} = { cold noreturn nounwind }")
            message(FATAL_ERROR "${name} panic path is not cold and noreturn")
        endif()
    endif()
endforeach()

message(STATUS "checked arithmetic is inline, cold on failure, and matches the C backend")
