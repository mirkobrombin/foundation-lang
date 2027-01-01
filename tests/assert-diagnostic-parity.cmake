if(NOT DEFINED COMPILER OR NOT DEFINED STAGE0 OR NOT DEFINED ROOT OR
   NOT DEFINED SHARED_LIBRARY OR NOT DEFINED WORK)
    message(FATAL_ERROR
        "diagnostic parity requires COMPILER, STAGE0, ROOT, SHARED_LIBRARY, and WORK")
endif()
set(WITH_SHARED_LIBRARY "${CMAKE_COMMAND}" -E env "FOUNDATION_SDK_ROOT=${SHARED_LIBRARY}")

set(differences "")
set(compared 0)
set(checked_updates 0)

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
        COMMAND ${WITH_SHARED_LIBRARY} "${STAGE0}" check ${ARGN}
        RESULT_VARIABLE expected_status
        OUTPUT_VARIABLE expected_output
        ERROR_VARIABLE expected_error
    )
    if(DEFINED project_source)
        file(REMOVE_RECURSE "${project_copy}")
        file(COPY "${project_source}/" DESTINATION "${project_copy}")
    endif()
    execute_process(
        COMMAND ${WITH_SHARED_LIBRARY} "${COMPILER}" check ${ARGN}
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

# Intentional self-host diagnostic changes carry their own exact locations
# and messages. Keep comparing all other fixtures to the historical compiler.
file(STRINGS "${ROOT}/tests/fixtures/selfhost-reject-diagnostics.txt" updated_rejections)
foreach(entry IN LISTS updated_rejections)
    string(FIND "${entry}" "|" separator)
    string(SUBSTRING "${entry}" 0 "${separator}" name)
    math(EXPR start "${separator} + 1")
    string(SUBSTRING "${entry}" "${start}" -1 diagnostic)
    list(APPEND "updated_rejection_${name}" "${diagnostic}")
endforeach()

function(check_updated_rejection name source)
    execute_process(
        COMMAND "${COMPILER}" check "${source}"
        RESULT_VARIABLE status
        OUTPUT_VARIABLE output
        ERROR_VARIABLE error
    )
    string(REGEX MATCHALL "[0-9]+:[0-9]+: error\\[FDN[0-9]+\\]: [^\r\n]+" diagnostics "${error}")
    if(NOT status EQUAL 1 OR NOT output STREQUAL "" OR
       NOT diagnostics STREQUAL "${updated_rejection_${name}}")
        message(FATAL_ERROR
            "${name} expected ${updated_rejection_${name}}, exited with ${status}:\n"
            "${output}${error}")
    endif()
endfunction()

file(GLOB rejected "${ROOT}/tests/cases/reject/*.fn")
list(SORT rejected)
foreach(source IN LISTS rejected)
    get_filename_component(name "${source}" NAME_WE)
    if(DEFINED "updated_rejection_${name}")
        check_updated_rejection("${name}" "${source}")
        math(EXPR checked_updates "${checked_updates} + 1")
    else()
        compare_check("reject/${name}" "${source}")
    endif()
endforeach()

file(GLOB freestanding "${ROOT}/tests/cases/freestanding-reject/*.fn")
list(SORT freestanding)
foreach(source IN LISTS freestanding)
    get_filename_component(name "${source}" NAME_WE)
    compare_check("freestanding-reject/${name}" "${source}" --target freestanding)
endforeach()

# These projects use language features that the historical compiler lacks, so
# only the self-hosted compiler checks them, and it must accept them. One with
# a diagnostic after its name must be rejected, and its errors begin with that.
set(updated_projects "")
file(STRINGS "${ROOT}/tests/fixtures/selfhost-projects.txt" project_entries)
foreach(entry IN LISTS project_entries)
    string(FIND "${entry}" "|" separator)
    string(SUBSTRING "${entry}" 0 "${separator}" name)
    list(APPEND updated_projects "${name}")
    if(NOT separator EQUAL -1)
        math(EXPR start "${separator} + 1")
        string(SUBSTRING "${entry}" "${start}" -1 "updated_project_${name}")
    endif()
endforeach()

function(check_updated_project name)
    file(REMOVE_RECURSE "${project_copy}")
    file(COPY "${project_source}/" DESTINATION "${project_copy}")
    execute_process(
        COMMAND "${COMPILER}" check "${project_copy}"
        RESULT_VARIABLE status
        OUTPUT_VARIABLE output
        ERROR_VARIABLE error
    )
    if(DEFINED "updated_project_${name}")
        string(FIND "${error}" "${updated_project_${name}}" found)
        if(NOT status EQUAL 1 OR NOT output STREQUAL "" OR NOT found EQUAL 0)
            message(FATAL_ERROR "projects/${name} expected ${updated_project_${name}}, "
                "exited with ${status}:\n${output}${error}")
        endif()
        return()
    endif()
    if(NOT status EQUAL 0 OR NOT output STREQUAL "" OR NOT error STREQUAL "")
        message(FATAL_ERROR
            "projects/${name} expected no diagnostics, exited with ${status}:\n${output}${error}")
    endif()
endfunction()

file(GLOB projects LIST_DIRECTORIES true "${ROOT}/tests/projects/*")
list(SORT projects)
foreach(project_source IN LISTS projects)
    if(IS_DIRECTORY "${project_source}")
        get_filename_component(name "${project_source}" NAME)
        set(project_copy "${WORK}/${name}")
        list(FIND updated_projects "${name}" index)
        if(NOT index EQUAL -1)
            check_updated_project("${name}")
            math(EXPR checked_updates "${checked_updates} + 1")
        else()
            compare_check("projects/${name}" "${project_copy}")
        endif()
    endif()
endforeach()
file(REMOVE_RECURSE "${WORK}")

if(NOT differences STREQUAL "")
    message(FATAL_ERROR "diagnostics differ from stage0:\n${differences}")
endif()
message(STATUS "diagnostics of ${compared} inputs match stage0 byte for byte")
message(STATUS "diagnostics of ${checked_updates} updated inputs match their expected results")
