# Builds tests/projects/ui-access and uses its window as a screen reader of the system does.
foreach(required IN ITEMS COMPILER ROOT WORK TARGET EXECUTABLE_SUFFIX CLIENT)
    if(NOT DEFINED ${required})
        message(FATAL_ERROR "window reader assertion requires ${required}")
    endif()
endforeach()

function(run_checked label)
    execute_process(
        COMMAND ${CMAKE_COMMAND} -E env "FOUNDATION_SDK_ROOT=${ROOT}" ${ARGN}
        RESULT_VARIABLE status
        OUTPUT_VARIABLE output
        ERROR_VARIABLE error
        TIMEOUT 600
    )
    # The client returns 77 where the system has nothing for screen readers.
    if(status EQUAL 77 AND NOT "$ENV{FOUNDATION_REQUIRE_READERS}" STREQUAL "1")
        message("SKIPPED: ${output}")
        return()
    endif()
    if(NOT status EQUAL 0)
        message(FATAL_ERROR "${label} exited with ${status}:\n${output}${error}")
    endif()
endfunction()

set(program "${WORK}/access${EXECUTABLE_SUFFIX}")
file(REMOVE_RECURSE "${WORK}")
file(COPY "${ROOT}/tests/projects/ui-access/" DESTINATION "${WORK}/project")
run_checked("resolve" "${COMPILER}" package resolve "${WORK}/project" --target "${TARGET}")
run_checked("build" "${COMPILER}" build "${WORK}/project" -o "${program}")
run_checked("the screen reader" ${CLIENT} "${program}")
