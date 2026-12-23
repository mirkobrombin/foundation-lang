# A call to C on the slow path of an inlined body keeps every frame of the trace.
file(MAKE_DIRECTORY "${WORK}")
set(callers "main.add main.addTwice main.fill main.run main.main")
foreach(backend IN ITEMS c forge)
    set(program "${WORK}/slow-calls-${backend}")
    execute_process(COMMAND "${COMPILER}" build "${SOURCE}" --backend "${backend}" -o "${program}"
        RESULT_VARIABLE status ERROR_VARIABLE trace)
    if(NOT status EQUAL 0)
        message(FATAL_ERROR "${backend}: ${trace}")
    endif()
    execute_process(COMMAND "${program}" grows
        RESULT_VARIABLE status OUTPUT_VARIABLE output ERROR_VARIABLE trace)
    if(NOT status EQUAL 0 OR NOT output STREQUAL "277575947176\n")
        message(FATAL_ERROR "${backend} grows: ${status}, ${output}, ${trace}")
    endif()
    foreach(sample IN ITEMS "calls-back|unlucky|main.compareItems ${callers}"
            "wraps-after|arithmetic error: u64 overflow|main.fill main.run main.main"
            "wraps-inside|arithmetic error: u64 overflow|main.addTwice main.fill main.run main.main")
        string(REPLACE "|" ";" sample "${sample}")
        list(GET sample 0 name)
        list(GET sample 1 message)
        list(GET sample 2 expected)
        execute_process(COMMAND "${program}" "${name}"
            RESULT_VARIABLE status OUTPUT_VARIABLE output ERROR_VARIABLE trace)
        string(REGEX MATCHALL "at main\\.[A-Za-z]+" frames "${trace}")
        string(REPLACE "at " "" frames "${frames}")
        string(REPLACE ";" " " frames "${frames}")
        string(FIND "${trace}" "foundation panic: ${message}\n" found)
        if(status EQUAL 0 OR NOT found EQUAL 0 OR NOT frames STREQUAL expected)
            message(FATAL_ERROR "${backend} ${name}: ${status}, ${output}, ${trace}")
        endif()
    endforeach()
endforeach()
message(STATUS "slow calls verified")
