# A program of LLVM that runs out of memory in the runtime names the calls that led there.
file(REMOVE_RECURSE "${WORK}")
file(MAKE_DIRECTORY "${WORK}")
unset(ENV{FOUNDATION_TEST_SANITIZER})
unset(ENV{FOUNDATION_C_RUNTIME_ARCHIVE})
unset(ENV{FOUNDATION_TEST_RUNTIME_ARCHIVE})
# Without a named Clang the compiler writes the object itself, with its table of calls.
unset(ENV{FOUNDATION_CLANG})
execute_process(
    COMMAND "${COMPILER}" build "${SOURCE}" --backend llvm -o "${WORK}/program"
    RESULT_VARIABLE status
    ERROR_VARIABLE error
)
if(NOT status EQUAL 0)
    message(FATAL_ERROR "the program does not build:\n${error}")
endif()
file(STRINGS "${WORK}/program" table REGEX "fdn[.]calls")
if(LISTED AND NOT table)
    message(FATAL_ERROR "the program has no table of its calls")
endif()
set(copied_path "std[.]text[.]copyPart" "std[.]text[.]Copy" "main[.]copied" "main[.]main")
set(sliced_path "std[.]text[.]pieceOf" "std[.]text[.]Slice" "main[.]sliced" "main[.]main")
foreach(mode copied sliced)
    set(trace "foundation panic: allocation failed\n")
    foreach(name IN LISTS ${mode}_path)
        string(APPEND trace "  at ${name} [^\n]*\n")
    endforeach()
    execute_process(
        COMMAND sh -c "ulimit -v 250000 && exec \"$@\"" sh "${WORK}/program" ${mode}
        RESULT_VARIABLE status
        ERROR_VARIABLE error
    )
    if(status EQUAL 0 OR NOT error MATCHES "^${trace}$")
        message(FATAL_ERROR "${mode}: the trace exited with ${status}:\n${error}")
    endif()
endforeach()
