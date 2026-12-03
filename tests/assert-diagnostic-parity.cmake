if(NOT DEFINED COMPILER OR NOT DEFINED STAGE0 OR NOT DEFINED ROOT OR NOT DEFINED WORK)
    message(FATAL_ERROR "diagnostic parity requires COMPILER, STAGE0, ROOT, and WORK")
endif()

set(differences "")
set(compared 0)

# Checks one input with both compilers and records any difference in status,
# standard output, or standard error. Only line endings are normalized. A
# project input is copied fresh before each run, so files one compiler writes
# never reach the other.
function(compare_check label)
    if(DEFINED project_source)
        file(REMOVE_RECURSE "${project_copy}")
        file(COPY "${project_source}/" DESTINATION "${project_copy}")
    endif()
    execute_process(
        COMMAND "${STAGE0}" check ${ARGN}
        RESULT_VARIABLE expected_status
        OUTPUT_VARIABLE expected_output
        ERROR_VARIABLE expected_error
    )
    if(DEFINED project_source)
        file(REMOVE_RECURSE "${project_copy}")
        file(COPY "${project_source}/" DESTINATION "${project_copy}")
    endif()
    execute_process(
        COMMAND "${COMPILER}" check ${ARGN}
        RESULT_VARIABLE actual_status
        OUTPUT_VARIABLE actual_output
        ERROR_VARIABLE actual_error
    )
    foreach(stream IN ITEMS expected_output expected_error actual_output actual_error)
        string(REPLACE "\r\n" "\n" ${stream} "${${stream}}")
    endforeach()
    math(EXPR count "${compared} + 1")
    set(compared "${count}" PARENT_SCOPE)
    if(actual_status EQUAL expected_status AND actual_output STREQUAL expected_output AND
       actual_error STREQUAL expected_error)
        return()
    endif()
    string(APPEND differences
        "${label}: stage0 status ${expected_status}, self-hosted status ${actual_status}\n"
        "stage0 stdout:\n${expected_output}self-hosted stdout:\n${actual_output}"
        "stage0 stderr:\n${expected_error}self-hosted stderr:\n${actual_error}\n")
    set(differences "${differences}" PARENT_SCOPE)
endfunction()

file(GLOB rejected "${ROOT}/tests/cases/reject/*.fn")
list(SORT rejected)
foreach(source IN LISTS rejected)
    get_filename_component(name "${source}" NAME_WE)
    compare_check("reject/${name}" "${source}")
endforeach()

file(GLOB freestanding "${ROOT}/tests/cases/freestanding-reject/*.fn")
list(SORT freestanding)
foreach(source IN LISTS freestanding)
    get_filename_component(name "${source}" NAME_WE)
    compare_check("freestanding-reject/${name}" "${source}" --target freestanding)
endforeach()

file(GLOB projects LIST_DIRECTORIES true "${ROOT}/tests/projects/*")
list(SORT projects)
foreach(project_source IN LISTS projects)
    if(IS_DIRECTORY "${project_source}")
        get_filename_component(name "${project_source}" NAME)
        set(project_copy "${WORK}/${name}")
        compare_check("projects/${name}" "${project_copy}")
    endif()
endforeach()
file(REMOVE_RECURSE "${WORK}")

if(NOT differences STREQUAL "")
    message(FATAL_ERROR "diagnostics differ from stage0:\n${differences}")
endif()
message(STATUS "diagnostics of ${compared} inputs match stage0 byte for byte")
