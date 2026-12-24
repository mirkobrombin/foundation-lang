# Every write to a bitfield checks that the value fits, with the same trace on every backend.
file(MAKE_DIRECTORY "${WORK}")
set(first "7 -16 8589934591 -549755813888 255")
set(second "7 15 8589934591 549755813887 255")
set(backends c forge)
if(WITH_LLVM)
    list(APPEND backends llvm)
endif()
foreach(backend IN LISTS backends)
    set(program "${WORK}/bitfields-${backend}")
    execute_process(COMMAND "${COMPILER}" build "${SOURCE}" --backend "${backend}" -o "${program}"
        RESULT_VARIABLE status ERROR_VARIABLE trace)
    if(NOT status EQUAL 0)
        message(FATAL_ERROR "${backend}: ${trace}")
    endif()
    execute_process(COMMAND "${program}" fits
        RESULT_VARIABLE status OUTPUT_VARIABLE output ERROR_VARIABLE trace)
    if(NOT status EQUAL 0 OR NOT output STREQUAL "${first}\n${second}\n${second}\n")
        message(FATAL_ERROR "${backend} fits: ${status}, ${output}, ${trace}")
    endif()
    foreach(sample IN ITEMS "unsigned|36:29" "above|37:26" "below|38:26" "wide|39:25"
            "wide-signed|40:32" "compound|41:29" "literal|47:22")
        string(REPLACE "|" ";" sample "${sample}")
        list(GET sample 0 name)
        list(GET sample 1 place)
        execute_process(COMMAND "${program}" "${name}"
            RESULT_VARIABLE status OUTPUT_VARIABLE output ERROR_VARIABLE trace)
        if(NOT status EQUAL 1 OR
           NOT trace MATCHES "^foundation panic: arithmetic error: bitfield overflow\n  at main\\.main [^\n]*bitfields\\.fn:${place}\\)\n$")
            message(FATAL_ERROR "${backend} ${name}: ${status}, ${output}, ${trace}")
        endif()
    endforeach()
endforeach()
message(STATUS "bitfields verified")
