# A program that is started by its name alone comes from the directories of PATH, on every system.
if(NOT DEFINED COMPILER OR NOT DEFINED SOURCE OR NOT DEFINED BACKEND OR NOT DEFINED WORK)
    message(FATAL_ERROR "starting by name requires COMPILER, SOURCE, BACKEND, and WORK")
endif()

set(suffix "")
set(separator ":")
if(CMAKE_HOST_WIN32)
    set(suffix ".exe")
    set(separator ";")
endif()
file(REMOVE_RECURSE "${WORK}")
file(MAKE_DIRECTORY "${WORK}/programs" "${WORK}/empty")
set(program "${WORK}/programs/fdn-named-program${suffix}")
execute_process(
    COMMAND "${COMPILER}" build "${SOURCE}" --backend "${BACKEND}" -o "${program}"
    RESULT_VARIABLE result
    OUTPUT_VARIABLE output
    ERROR_VARIABLE error
)
if(NOT result EQUAL 0)
    message(FATAL_ERROR "program build failed: ${result}\n${output}${error}")
endif()

set(directories "$ENV{PATH}")
function(check_names expected path)
    set(ENV{PATH} "${path}")
    foreach(name IN LISTS ARGN)
        execute_process(
            COMMAND "${program}" "${name}"
            WORKING_DIRECTORY "${WORK}/empty"
            RESULT_VARIABLE result
            OUTPUT_VARIABLE output
            ERROR_VARIABLE error
            TIMEOUT 20
        )
        string(REPLACE "\r\n" "\n" output "${output}")
        if(NOT "${result}" STREQUAL "0" OR NOT output STREQUAL expected)
            message(FATAL_ERROR
                "${name}: expected\n${expected}exit ${result}, got\n${output}${error}")
        endif()
    endforeach()
endfunction()

file(TO_NATIVE_PATH "${WORK}/empty" empty)
file(TO_NATIVE_PATH "${WORK}/programs" programs)
set(names fdn-named-program)
if(CMAKE_HOST_WIN32)
    list(APPEND names fdn-named-program.exe)
endif()
set(with_program "${empty}${separator}${programs}${separator}${directories}")
check_names("run\nstream\n" "${with_program}" ${names})
check_names("not found\nnot found\n" "${empty}${separator}${directories}" ${names})
check_names("not found\nnot found\n" "${with_program}" fdn-program-that-is-nowhere)
message(STATUS "a program is found by its name")
