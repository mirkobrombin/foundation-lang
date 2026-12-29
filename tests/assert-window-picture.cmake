if(NOT DEFINED COMPILER OR NOT DEFINED ROOT OR NOT DEFINED SOURCE OR NOT DEFINED COMPARE OR
   NOT DEFINED OUTPUT_DIRECTORY OR NOT DEFINED TARGET OR NOT DEFINED EXECUTABLE_SUFFIX)
    message(FATAL_ERROR
        "window picture assertion requires COMPILER, ROOT, SOURCE, COMPARE, OUTPUT_DIRECTORY, "
        "TARGET, and EXECUTABLE_SUFFIX"
    )
endif()

function(run_checked label)
    execute_process(
        COMMAND ${CMAKE_COMMAND} -E env "FOUNDATION_SDK_ROOT=${ROOT}" ${ARGN}
        RESULT_VARIABLE status
        OUTPUT_VARIABLE output
        ERROR_VARIABLE error
    )
    # The program returns 77 on a system that has no graphics card and no driver in its place. With
    # FOUNDATION_REQUIRE_PICTURES that is a failure, so a machine that should draw cannot be silent.
    if(status EQUAL 77 AND NOT "$ENV{FOUNDATION_REQUIRE_PICTURES}" STREQUAL "1")
        message("SKIPPED: ${output}")
        return(PROPAGATE status)
    endif()
    if(NOT status EQUAL 0)
        message(FATAL_ERROR "${label} exited with ${status}:\n${output}${error}")
    endif()
endfunction()

set(project "${OUTPUT_DIRECTORY}/project")
set(program "${OUTPUT_DIRECTORY}/window${EXECUTABLE_SUFFIX}")
file(REMOVE_RECURSE "${OUTPUT_DIRECTORY}")
file(COPY "${SOURCE}/" DESTINATION "${project}")
run_checked("resolve" "${COMPILER}" package resolve "${project}" --target "${TARGET}")
run_checked("build" "${COMPILER}" build "${project}" -o "${program}")
run_checked("picture" "${program}" "${OUTPUT_DIRECTORY}/expected.png"
    "${OUTPUT_DIRECTORY}/used.png")
if(status EQUAL 0)
    foreach(picture IN ITEMS expected used)
        run_checked("compare ${picture}" "${COMPARE}" "${SOURCE}/${picture}.png"
            "${OUTPUT_DIRECTORY}/${picture}.png")
    endforeach()
endif()
