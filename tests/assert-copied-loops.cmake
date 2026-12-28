# A loop that has a faster form fails where the program says, with the same trace on every backend.
file(REMOVE_RECURSE "${WORK}")
file(MAKE_DIRECTORY "${WORK}")
string(REPLACE "," ";" backends "${BACKENDS}")
foreach(backend IN LISTS backends)
    execute_process(COMMAND "${COMPILER}" build "${SOURCE}" --backend "${backend}"
        -o "${WORK}/loops-${backend}" RESULT_VARIABLE status ERROR_VARIABLE errors)
    if(NOT status EQUAL 0)
        message(FATAL_ERROR "${backend}: ${errors}")
    endif()
endforeach()
# The name of a case with its result, or with the message and the line of the failure.
set(cases
    "mix|1974224317"
    "mix-first|arithmetic error: u64 overflow|9"
    "mix-second|arithmetic error: u64 overflow|9"
    "mix-sum|arithmetic error: u64 overflow|9"
    "mix-none|0"
    "schedule|1073228319"
    "schedule-first|arithmetic error: u64 overflow|9"
    "schedule-third|arithmetic error: u64 overflow|9"
    "schedule-short|index out of bounds|32"
    "schedule-shorter|index out of bounds|32"
    "window|39"
    "window-past|index out of bounds|42"
    "window-one|index out of bounds|42"
    "window-none|0"
    "fixed|54"
    "fixed-equal|54"
    "fixed-short|index out of bounds|52"
    "total|17"
    "total-over|arithmetic error: u64 overflow|62"
    "total-past|index out of bounds|62"
    "quotients|156"
    "quotients-zero|arithmetic error: division by zero|72"
    "halves|24"
    "halves-large|too large|82"
    "limit-first|24"
    "limit-short|index out of bounds|92"
    "limit-reached|outside|91"
    "limit-none|outside|91"
    "beyond|24"
    "beyond-short|index out of bounds|121"
    "row|45"
    "row-part|21"
    "row-past|past the row|147"
    "row-through|past the row|147"
    "row-none|0"
    "row-empty|past the row|147"
    "shares|70"
    "shares-even|60"
    "shares-short|index out of bounds|134"
)
foreach(case IN LISTS cases)
    string(REPLACE "|" ";" fields "${case}")
    list(LENGTH fields count)
    list(GET fields 0 name)
    list(GET fields 1 expected)
    set(first "")
    foreach(backend IN LISTS backends)
        execute_process(COMMAND "${WORK}/loops-${backend}" "${name}"
            RESULT_VARIABLE status OUTPUT_VARIABLE output ERROR_VARIABLE trace)
        if(count EQUAL 2)
            if(NOT status EQUAL 0 OR NOT output STREQUAL "${expected}\n")
                message(FATAL_ERROR "${backend} ${name}: ${status}, ${output}, ${trace}")
            endif()
            continue()
        endif()
        list(GET fields 2 line)
        string(FIND "${trace}" "foundation panic: ${expected}\n" message)
        if(status EQUAL 0 OR NOT message EQUAL 0 OR NOT trace MATCHES "copied-loops\\.fn:${line}:")
            message(FATAL_ERROR "${backend} ${name}: ${status}, ${output}, ${trace}")
        endif()
        if(first STREQUAL "")
            set(first "${trace}")
        elseif(NOT trace STREQUAL first)
            message(FATAL_ERROR "${backend} ${name}: traces differ\n${first}${trace}")
        endif()
    endforeach()
endforeach()
message(STATUS "copied loops verified")
