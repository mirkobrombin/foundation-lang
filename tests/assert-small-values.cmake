if(NOT COMPILER OR NOT CLANG OR NOT BACKEND OR NOT WORK)
    message(FATAL_ERROR "small value assertion requires COMPILER, CLANG, BACKEND, and WORK")
endif()
set(sources "${CMAKE_CURRENT_LIST_DIR}/native")
file(MAKE_DIRECTORY "${WORK}")

# Clang reads the whole register of a small argument, so the caller has to extend it.
execute_process(COMMAND "${CLANG}" -std=c11 -O2 -Wall -Wextra -Wpedantic -Werror
        -c "${sources}/smallvalues.c" -o "${WORK}/smallvalues.o"
    RESULT_VARIABLE status ERROR_VARIABLE errors)
if(NOT status EQUAL 0)
    message(FATAL_ERROR "cannot build the small value fixture:\n${errors}")
endif()
execute_process(COMMAND "${COMPILER}" run "${sources}/smallvalues.fn" --backend "${BACKEND}"
        --native "${WORK}/smallvalues.o"
    RESULT_VARIABLE status OUTPUT_VARIABLE output ERROR_VARIABLE errors TIMEOUT 60)
if(NOT status EQUAL 0)
    message(FATAL_ERROR "C received wrong values from ${BACKEND}:\n${output}${errors}")
endif()
