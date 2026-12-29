foreach(required IN ITEMS COMPILER ROOT SOURCE CLANG LINKER NODE WORK)
    if(NOT DEFINED ${required})
        message(FATAL_ERROR "window page assertion requires ${required}")
    endif()
endforeach()

file(REMOVE_RECURSE "${WORK}")
file(MAKE_DIRECTORY "${WORK}")
execute_process(
    COMMAND ${CMAKE_COMMAND} -E env "FOUNDATION_SDK_ROOT=${ROOT}" "FOUNDATIONC=${COMPILER}"
        "CLANG=${CLANG}" "WASM_LD=${LINKER}" "TMPDIR=${WORK}"
        sh "${ROOT}/providers/window/web/build.sh" "${SOURCE}" "${WORK}/page"
    RESULT_VARIABLE status
    OUTPUT_VARIABLE output
    ERROR_VARIABLE error
)
if(NOT status EQUAL 0)
    message(FATAL_ERROR "the page did not build (${status}):\n${output}${error}")
endif()
if(NOT PAGE_TEST)
    return()
endif()
execute_process(
    COMMAND "${NODE}" "${ROOT}/tests/javascript/window-page.mjs" "${WORK}/page/program.wasm"
    RESULT_VARIABLE status
    OUTPUT_VARIABLE output
    ERROR_VARIABLE error
)
if(NOT status EQUAL 0 OR NOT output MATCHES "page ok")
    message(FATAL_ERROR "the page is wrong (${status}):\n${output}${error}")
endif()
