# A build that goes on from a whole one makes only what an edit touches: no closures or tests
# because the files of the library got other numbers, and no tests because a text holds a number
# that stands in their names.
if(NOT COMPILER OR NOT CC OR NOT WORK OR NOT RUNTIME)
    message(FATAL_ERROR "resume assertion requires COMPILER, CC, RUNTIME and WORK")
endif()

file(REMOVE_RECURSE "${WORK}")
file(MAKE_DIRECTORY "${WORK}/src" "${WORK}/tests")
file(WRITE "${WORK}/foundation.package" "format foundation.package/v1
name resumed
version 0.1.0
language 2
source src
test_source tests
")
set(mix [=[package resumed

fn mix(seed u64, steps u64) u64 {
    var x = seed
    for i in 0..steps { x = (x ^ x >> 17) * 31 + i & 65535 }
    x
}
]=])
file(WRITE "${WORK}/src/mix.fn" "${mix}")
file(WRITE "${WORK}/src/order.fn" [=[package resumed

import std.array
import std.json
import foundation.serializer

@serializer.Serializable()
struct Pair {
    Left u32
    Right u32
}

fn ordered(count u32) String {
    var pairs = array.New<Pair>()
    for i in 0..count { pairs.Push(Pair { Left = (i * 7) % 5 Right = i }) }
    array.SortBy(&pairs, fn(pair Pair) u64 { u64.From(pair.Left) })
    var text = ""
    for pair in pairs { text += f"{pair.Left}:{pair.Right} " }
    text
}
]=])
file(WRITE "${WORK}/src/main.fn" "package resumed

import std.io

fn main() i32 {
    discard io.WriteStdoutText(ordered(4))
    if mix(3, 9) == 0 { 1 } else { 0 }
}
")
foreach(i RANGE 1 9)
    file(WRITE "${WORK}/tests/part${i}_test.fn"
        "package resumed\n\ntest \"part ${i}\" {\n    expect(ordered(${i}) != \"\")\n}\n")
endforeach()
file(WRITE "${WORK}/tests/mix_test.fn"
    "package resumed\n\ntest \"mix\" {\n    expect(mix(3, 9) < 65536)\n}\n")
set(run "${CMAKE_COMMAND}" -E env "FOUNDATION_C_RUNTIME_ARCHIVE=${RUNTIME}"
    "FOUNDATION_C_COMPILER=${CC}" "FOUNDATION_CLANG=/nonexistent-clang"
    "FOUNDATION_BUILD_TIMINGS=1" "${COMPILER}")

execute_process(COMMAND ${run} package resolve . WORKING_DIRECTORY "${WORK}"
    RESULT_VARIABLE status ERROR_VARIABLE trace OUTPUT_QUIET TIMEOUT 60)
if(NOT status EQUAL 0)
    message(FATAL_ERROR "package resolve: ${status}: ${trace}")
endif()

function(check_resumed kind most)
    # A whole result would hide what the build makes.
    file(REMOVE_RECURSE "${WORK}/${kind}-cache/result-v1")
    set(output "")
    if(kind STREQUAL "build")
        set(output -o program)
    endif()
    execute_process(COMMAND ${run} ${kind} . --backend forge --incremental-cache ${kind}-cache ${output}
        WORKING_DIRECTORY "${WORK}" RESULT_VARIABLE status ERROR_VARIABLE trace OUTPUT_VARIABLE said
        TIMEOUT 120)
    if(NOT status EQUAL 0)
        message(FATAL_ERROR "${kind}: ${status}: ${said}${trace}")
    endif()
    if(most STREQUAL "whole")
        return()
    endif()
    if(NOT trace MATCHES "resume makes ([0-9]+) of [0-9]+ with ([0-9]+) bodies")
        message(FATAL_ERROR "${kind} did not go on from the earlier one: ${trace}")
    endif()
    if(CMAKE_MATCH_1 GREATER most OR CMAKE_MATCH_2 GREATER 8)
        message(FATAL_ERROR "${kind} made ${CMAKE_MATCH_1} functions with ${CMAKE_MATCH_2} bodies")
    endif()
endfunction()

foreach(kind IN ITEMS build test)
    file(WRITE "${WORK}/src/mix.fn" "${mix}")
    check_resumed(${kind} whole)
    check_resumed(${kind} 0)
    string(REPLACE "* 31" "* 37" edited "${mix}")
    file(WRITE "${WORK}/src/mix.fn" "${edited}")
    check_resumed(${kind} 2)
endforeach()
file(REMOVE_RECURSE "${WORK}")
