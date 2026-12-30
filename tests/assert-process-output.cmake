# The lines of a program stand in front of those of another one that writes to the same output,
# each of them once, in a file as in a pipe.
if(NOT DEFINED COMPILER OR NOT DEFINED SOURCE OR NOT DEFINED BACKEND OR NOT DEFINED WORK)
    message(FATAL_ERROR "the order of outputs requires COMPILER, SOURCE, BACKEND, and WORK")
endif()

file(MAKE_DIRECTORY "${WORK}")
set(program "${WORK}/process-output")
if(CMAKE_HOST_WIN32)
    string(APPEND program ".exe")
endif()
execute_process(
    COMMAND "${COMPILER}" build "${SOURCE}" --backend "${BACKEND}" -o "${program}"
    RESULT_VARIABLE result
    OUTPUT_VARIABLE output
    ERROR_VARIABLE error
)
if(NOT result EQUAL 0)
    message(FATAL_ERROR "program build failed: ${result}\n${output}${error}")
endif()

set(lines "")
foreach(number RANGE 1 20)
    string(APPEND lines "line ${number}\n")
endforeach()
set(foreground "${lines}child\nend\n")
set(pipeline "${lines}child\nend\n")
set(capture "${lines}end\n")
set(replace "${lines}child\n")
set(missing "${lines}missing\nend\n")
set(modes foreground capture)
if(NOT CMAKE_HOST_WIN32)
    list(APPEND modes pipeline replace missing)
endif()

set(failures "")
foreach(mode IN LISTS modes)
    execute_process(
        COMMAND "${program}" "${mode}"
        RESULT_VARIABLE pipe_result
        OUTPUT_VARIABLE pipe_output
        ERROR_VARIABLE pipe_error
        TIMEOUT 20
    )
    execute_process(
        COMMAND "${program}" "${mode}"
        RESULT_VARIABLE file_result
        OUTPUT_FILE "${WORK}/${mode}.txt"
        ERROR_VARIABLE file_error
        TIMEOUT 20
    )
    file(READ "${WORK}/${mode}.txt" file_output)
    foreach(target IN ITEMS pipe file)
        string(REPLACE "\r\n" "\n" actual "${${target}_output}")
        if(NOT "${${target}_result}" STREQUAL "0" OR NOT actual STREQUAL "${${mode}}")
            string(APPEND failures "${mode} to a ${target}: exit ${${target}_result}\n"
                "${actual}${${target}_error}")
        endif()
    endforeach()
endforeach()
if(NOT failures STREQUAL "")
    message(FATAL_ERROR "the lines are lost, twice there, or in the wrong order:\n${failures}")
endif()
message(STATUS "every line is there once and in order")
