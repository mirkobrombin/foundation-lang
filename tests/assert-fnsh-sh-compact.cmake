file(MAKE_DIRECTORY "${TEST_DIRECTORY}")

function(compact_case line expected_status expected_output)
    execute_process(
        COMMAND "${COMPACT}" -c "${line}"
        WORKING_DIRECTORY "${TEST_DIRECTORY}"
        RESULT_VARIABLE status
        OUTPUT_VARIABLE output
        ERROR_VARIABLE diagnostics
        TIMEOUT 5
    )
    if(NOT status STREQUAL expected_status OR NOT output STREQUAL expected_output)
        message(FATAL_ERROR "Unexpected status or stdout for '${line}': ${status}; ${output}; ${diagnostics}")
    endif()
    if(expected_status EQUAL 2 AND NOT diagnostics MATCHES "fnsh-sh-compact:")
        message(FATAL_ERROR "Rejected line did not produce a diagnostic")
    endif()
endfunction()

compact_case([[false && printf bad || printf good; printf done]] 0 gooddone)
compact_case([[true || false && printf yes]] 0 yes)
compact_case([[false; exit; printf skipped]] 1 "")
compact_case([[exit 23; printf skipped]] 23 "")
execute_process(
    COMMAND "${COMPACT}" -c -- "printf glibc"
    RESULT_VARIABLE status
    OUTPUT_VARIABLE output
    TIMEOUT 5
)
if(NOT status EQUAL 0 OR NOT output STREQUAL "glibc")
    message(FATAL_ERROR "The argument separator used by glibc was rejected")
endif()
compact_case([[printf '<%s>' '' 'a b' q"u"ote 'x&y']] 0 "<><a b><quote><x&y>")
compact_case([[printf start >out; printf tail >>out; cat <out]] 0 starttail)
compact_case([[printf ciao | tr a-z A-Z]] 0 CIAO)
compact_case([[printf ciao | tr a-z A-Z | cat >out; cat <out]] 0 CIAO)
compact_case([[false | true && printf yes; true | false || printf no]] 0 yesno)
compact_case([[cat missing-compact-input 2>err; printf ok]] 0 ok)
file(READ "${TEST_DIRECTORY}/err" diagnostics)
if(NOT diagnostics MATCHES "missing-compact-input")
    message(FATAL_ERROR "Expected stderr in the redirected file")
endif()

compact_case([[touch partial; printf broken |]] 2 "")
compact_case([[touch partial; printf broken | exit]] 2 "")
compact_case([[touch partial; echo "unterminated]] 2 "")
compact_case([[touch partial; for x in x; do true; done]] 2 "")
compact_case([[touch partial; printf bad 3>out]] 2 "")
compact_case([[touch partial; printf bad &]] 2 "")
compact_case([[touch partial; echo $(printf x)]] 2 "")
if(EXISTS "${TEST_DIRECTORY}/partial")
    message(FATAL_ERROR "A rejected line executed an earlier command")
endif()

file(WRITE "${TEST_DIRECTORY}/no-interpreter" "touch partial\n")
file(CHMOD "${TEST_DIRECTORY}/no-interpreter"
    PERMISSIONS OWNER_READ OWNER_WRITE OWNER_EXECUTE)
compact_case([[./no-interpreter]] 126 "")
compact_case([[./no-interpreter; true]] 0 "")
if(EXISTS "${TEST_DIRECTORY}/partial")
    message(FATAL_ERROR "An executable file without a shebang invoked a shell")
endif()

compact_case([[cd / && pwd]] 0 "/\n")
compact_case([[cd missing-compact-directory || printf moved]] 0 moved)

function(interactive_case input expected_status expected_output)
    file(WRITE "${TEST_DIRECTORY}/typed" "${input}")
    execute_process(
        COMMAND "${COMPACT}"
        INPUT_FILE "${TEST_DIRECTORY}/typed"
        WORKING_DIRECTORY "${TEST_DIRECTORY}"
        RESULT_VARIABLE status
        OUTPUT_VARIABLE output
        ERROR_VARIABLE diagnostics
        TIMEOUT 5
    )
    if(NOT status STREQUAL expected_status OR NOT output STREQUAL expected_output)
        message(FATAL_ERROR "Unexpected interactive status or stdout: ${status}; ${output}; ${diagnostics}")
    endif()
endfunction()

interactive_case("printf ciao | tr a-z A-Z\n\nprintf x >typed-out; cat <typed-out\n" 0 CIAOx)
interactive_case("echo \"open\nprintf next\n" 0 next)
interactive_case("cd /\npwd\nexit 7\nprintf never\n" 7 "/\n")
interactive_case("false\n" 1 "")
