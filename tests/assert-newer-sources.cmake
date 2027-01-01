# The comparison with stage0 leaves out the sources that need a newer language. Each of them has to
# be one that stage0 refuses, and one that the self-hosted compiler accepts in its own format.
# A library source is tried in its place, because it can be refused only for a package that is left out.
file(REMOVE_RECURSE "${WORK}")
file(MAKE_DIRECTORY "${WORK}")
file(WRITE "${WORK}/main.fn" "fn main() i32 { 0 }\n")

function(check_stage0 label root expected)
    execute_process(
        COMMAND "${CMAKE_COMMAND}" -E env "FOUNDATION_SDK_ROOT=${root}" "${STAGE0}" ${ARGN}
        RESULT_VARIABLE status OUTPUT_VARIABLE output ERROR_VARIABLE errors)
    if(NOT status EQUAL expected OR (expected AND NOT errors MATCHES "error\\[FDN[0-9]+\\]"))
        message(FATAL_ERROR
            "stage0 exited with ${status} for ${label}, expected ${expected}\n${output}${errors}")
    endif()
endfunction()

check_stage0("the remaining library" "${STAGE0_ROOT}" 0 check "${WORK}/main.fn")
file(COPY "${STAGE0_ROOT}/std" "${STAGE0_ROOT}/foundation" DESTINATION "${WORK}/sdk")
file(STRINGS "${ROOT}/tests/fixtures/selfhost-sources.txt" newer_sources)
foreach(source IN LISTS newer_sources)
    if(EXISTS "${STAGE0_ROOT}/${source}" OR NOT EXISTS "${ROOT}/${source}")
        message(FATAL_ERROR "${source} is not a source that the comparison leaves out")
    endif()
    if(IS_DIRECTORY "${ROOT}/${source}")
        file(GLOB_RECURSE files "${ROOT}/${source}/*.fn")
    else()
        set(files "${ROOT}/${source}")
    endif()
    if(source MATCHES "^(std|foundation)/")
        cmake_path(GET source PARENT_PATH parent)
        file(COPY "${ROOT}/${source}" DESTINATION "${WORK}/sdk/${parent}")
        check_stage0("${source}" "${WORK}/sdk" 1 check "${WORK}/main.fn")
        file(REMOVE_RECURSE "${WORK}/sdk/${source}")
    else()
        check_stage0("${source}" "${STAGE0_ROOT}" 1 format --check "${ROOT}/${source}")
    endif()
    foreach(file IN LISTS files)
        execute_process(COMMAND "${COMPILER}" format --check "${file}"
            RESULT_VARIABLE status OUTPUT_VARIABLE output ERROR_VARIABLE errors)
        if(NOT status EQUAL 0)
            message(FATAL_ERROR "${file} is not formatted:\n${output}${errors}")
        endif()
    endforeach()
endforeach()
file(REMOVE_RECURSE "${WORK}")
