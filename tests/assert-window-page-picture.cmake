# Compares the page that the test providers.window.page built with the pictures of a native window.
foreach(required IN ITEMS ROOT SOURCE NODE BROWSER COMPARE PAGE WORK PICTURES)
    if(NOT DEFINED ${required})
        message(FATAL_ERROR "window page picture assertion requires ${required}")
    endif()
endforeach()

get_filename_component(name "${SOURCE}" NAME)
file(REMOVE_RECURSE "${WORK}")
file(MAKE_DIRECTORY "${WORK}")
execute_process(
    COMMAND "${NODE}" "${ROOT}/tests/javascript/window-picture.mjs" "${BROWSER}" "${PAGE}"
        "${name}" "${WORK}"
    RESULT_VARIABLE status
    OUTPUT_VARIABLE output
    ERROR_VARIABLE error
)
if(status EQUAL 77 AND NOT "$ENV{FOUNDATION_REQUIRE_PICTURES}" STREQUAL "1")
    message("SKIPPED: ${output}")
    return()
endif()
if(NOT status EQUAL 0)
    message(FATAL_ERROR "the page made no pictures (${status}):\n${output}${error}")
endif()
foreach(picture IN LISTS PICTURES)
    execute_process(
        COMMAND "${COMPARE}" "${SOURCE}/${picture}.png" "${WORK}/${picture}.png" ${BLOCK}
        RESULT_VARIABLE status
        OUTPUT_VARIABLE output
        ERROR_VARIABLE error
    )
    if(NOT status EQUAL 0)
        message(FATAL_ERROR "the picture ${picture} is wrong (${status}):\n${output}${error}")
    endif()
endforeach()
