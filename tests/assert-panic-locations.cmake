if(NOT DEFINED COMPILER OR NOT DEFINED DIRECTORY OR NOT DEFINED BACKEND)
    message(FATAL_ERROR "panic location assertion requires COMPILER, DIRECTORY, and BACKEND")
endif()

file(GLOB sources RELATIVE "${DIRECTORY}" "${DIRECTORY}/*.fn")
list(SORT sources)
if(sources STREQUAL "")
    message(FATAL_ERROR "no panic location programs in ${DIRECTORY}")
endif()

set(reference "${BACKEND}")
if(BACKEND STREQUAL "forge")
    set(reference llvm)
endif()

foreach(source IN LISTS sources)
    get_filename_component(name "${source}" NAME_WE)
    set(expected_file "${DIRECTORY}/${name}.${reference}.stderr")
    if(NOT EXISTS "${expected_file}")
        message(FATAL_ERROR "missing expected trace ${expected_file}")
    endif()
    file(READ "${expected_file}" expected)
    execute_process(
        COMMAND "${COMPILER}" run "${source}" --backend "${BACKEND}"
        WORKING_DIRECTORY "${DIRECTORY}"
        RESULT_VARIABLE status
        OUTPUT_VARIABLE output
        ERROR_VARIABLE error
    )
    string(REPLACE "\r\n" "\n" error "${error}")
    if(status EQUAL 0)
        message(FATAL_ERROR "${source} did not panic with the ${BACKEND} backend:\n${output}")
    endif()
    if(NOT error STREQUAL expected)
        message(FATAL_ERROR
            "${source} trace differs with the ${BACKEND} backend:\n"
            "expected:\n${expected}\nactual:\n${error}")
    endif()
endforeach()
