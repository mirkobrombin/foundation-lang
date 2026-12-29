# Every program of tests/forms writes what its .out file holds, on every backend. Every program of
# tests/forms/reject is refused with the code on its first line, and every program of
# tests/forms/panic stops with the message on its first line.
if(NOT COMPILER OR NOT FORMS OR NOT WORK OR NOT BACKENDS)
    message(FATAL_ERROR "forms test requires COMPILER, FORMS, WORK and BACKENDS")
endif()

string(REPLACE "," ";" backends "${BACKENDS}")
file(REMOVE_RECURSE "${WORK}")
file(MAKE_DIRECTORY "${WORK}")

if(NAME STREQUAL "reject")
    file(GLOB programs "${FORMS}/reject/*.fn")
    if(NOT programs)
        message(FATAL_ERROR "no rejected programs in ${FORMS}")
    endif()
    foreach(program IN LISTS programs)
        file(STRINGS "${program}" code LIMIT_COUNT 1)
        string(REPLACE "// " "" code "${code}")
        execute_process(COMMAND "${COMPILER}" check "${program}"
            RESULT_VARIABLE status OUTPUT_QUIET ERROR_VARIABLE errors TIMEOUT 60)
        if(NOT status EQUAL 1 OR NOT errors MATCHES "error\\[${code}\\]")
            message(SEND_ERROR "${program}: expected ${code}, got ${status}\n${errors}")
        endif()
    endforeach()
    return()
endif()

if(NAME STREQUAL "panic")
    file(GLOB programs "${FORMS}/panic/*.fn")
    foreach(program IN LISTS programs)
        file(STRINGS "${program}" expected LIMIT_COUNT 1)
        string(REPLACE "// " "" expected "${expected}")
        get_filename_component(name "${program}" NAME_WE)
        foreach(backend IN LISTS backends)
            execute_process(COMMAND "${COMPILER}" build "${program}" --backend ${backend}
                -o "${WORK}/${name}-${backend}"
                RESULT_VARIABLE status ERROR_VARIABLE errors TIMEOUT 120)
            if(NOT status STREQUAL "0")
                message(FATAL_ERROR "${name}: ${backend} build failed: ${errors}")
            endif()
            execute_process(COMMAND "${WORK}/${name}-${backend}"
                RESULT_VARIABLE status OUTPUT_QUIET ERROR_VARIABLE errors TIMEOUT 30)
            string(FIND "${errors}" "${expected}" found)
            if(status STREQUAL "0" OR found EQUAL -1)
                message(SEND_ERROR "${name}: ${backend} exit ${status}, expected '${expected}'\n${errors}")
            endif()
        endforeach()
    endforeach()
    return()
endif()

file(READ "${FORMS}/${NAME}.out" expected)
foreach(backend IN LISTS backends)
    execute_process(COMMAND "${COMPILER}" build "${FORMS}/${NAME}.fn" --backend ${backend}
        -o "${WORK}/${backend}"
        RESULT_VARIABLE status ERROR_VARIABLE errors TIMEOUT 120)
    if(NOT status STREQUAL "0")
        message(FATAL_ERROR "${NAME}: ${backend} build failed: ${errors}")
    endif()
    execute_process(COMMAND "${WORK}/${backend}"
        RESULT_VARIABLE status OUTPUT_VARIABLE output ERROR_VARIABLE errors TIMEOUT 30)
    if(NOT status STREQUAL "0" OR NOT output STREQUAL expected)
        message(FATAL_ERROR
            "${NAME}: ${backend} exit ${status}\nexpected ${expected}\nactual ${output}\n${errors}")
    endif()
endforeach()
