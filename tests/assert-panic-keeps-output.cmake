if(NOT COMPILER OR NOT SOURCE OR NOT WORK OR NOT BACKEND)
    message(FATAL_ERROR "panic output assertion requires COMPILER, SOURCE, WORK, and BACKEND")
endif()
file(REMOVE_RECURSE "${WORK}")
file(MAKE_DIRECTORY "${WORK}")

foreach(mode IN ITEMS debug release)
    set(options "")
    if(mode STREQUAL "release")
        set(options --release)
    endif()
    set(program "${WORK}/printed-lines-${mode}")
    execute_process(
        COMMAND "${COMPILER}" build "${SOURCE}" --backend ${BACKEND} ${options}
            -o "${program}"
        RESULT_VARIABLE status ERROR_VARIABLE errors OUTPUT_QUIET)
    if(NOT status EQUAL 0)
        message(FATAL_ERROR "${mode} build failed:\n${errors}")
    endif()
    # Standard output is a file, so the runtime buffer holds the lines until the panic.
    execute_process(COMMAND "${program}"
        RESULT_VARIABLE status OUTPUT_FILE "${program}.out" ERROR_FILE "${program}.err")
    file(READ "${program}.out" output)
    file(READ "${program}.err" errors)
    if(NOT status EQUAL 1)
        message(FATAL_ERROR "${mode} ended with ${status}:\n${output}\n${errors}")
    endif()
    if(NOT output STREQUAL "one\ntwo\nthree\n")
        message(FATAL_ERROR "${mode} lost the printed text:\n${output}")
    endif()
    string(FIND "${errors}" "foundation panic: index out of bounds\n" message)
    if(message LESS 0)
        message(FATAL_ERROR "${mode} lost the panic message:\n${errors}")
    endif()
endforeach()

message(STATUS "panic keeps the printed text with the ${BACKEND} backend")
