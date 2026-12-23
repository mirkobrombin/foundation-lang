# Counters may only lose the overflow checks that their loop makes redundant.
file(MAKE_DIRECTORY "${WORK}")
foreach(backend IN ITEMS c forge)
    set(program "${WORK}/steps-${backend}")
    execute_process(COMMAND "${COMPILER}" build "${SOURCE}" --backend "${backend}" -o "${program}"
        RESULT_VARIABLE status ERROR_VARIABLE trace)
    if(NOT status EQUAL 0)
        message(FATAL_ERROR "${backend}: ${trace}")
    endif()
    foreach(sample IN ITEMS up-near:2 up-wraps:u64 twice-even:8 twice-wraps:u64 moved-stays:21
            moved-wraps:u64 down-stays:0 down-wraps:u64 positive:0 signed-stays:2 signed-wraps:i32
            signed-down:1 signed-down-wraps:i32 mixed-stays:2 mixed-wraps:i64 small-stays:9
            small-wraps:u32 fill-all:17400690130481 fill-part:9302666655099
            fill-none:20854257143756 fill-equal:20854257143756 fill-ranges:1 bytes:116811451130564)
        string(REPLACE ":" ";" sample "${sample}")
        list(GET sample 0 name)
        list(GET sample 1 expected)
        execute_process(COMMAND "${program}" "${name}"
            RESULT_VARIABLE status OUTPUT_VARIABLE output ERROR_VARIABLE trace)
        if(expected MATCHES "^[ui]")
            if(status EQUAL 0 OR NOT trace MATCHES "arithmetic error: ${expected} overflow")
                message(FATAL_ERROR "${backend} ${name}: ${status}, ${output}, ${trace}")
            endif()
        elseif(NOT status EQUAL 0 OR NOT output STREQUAL "${expected}\n")
            message(FATAL_ERROR "${backend} ${name}: ${status}, ${output}, ${trace}")
        endif()
    endforeach()
endforeach()
message(STATUS "loop steps verified")
