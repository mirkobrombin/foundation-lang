# Forge for macOS on ARM64. Every system can write the objects, and a Mac also runs the programs.
if(NOT COMPILER OR NOT WORK)
    message(FATAL_ERROR "native macOS assertion requires COMPILER and WORK")
endif()
file(MAKE_DIRECTORY "${WORK}")
set(cases "${CMAKE_CURRENT_LIST_DIR}/native")

function(run expected)
    execute_process(COMMAND ${ARGN} WORKING_DIRECTORY "${WORK}"
        RESULT_VARIABLE status OUTPUT_VARIABLE output ERROR_VARIABLE errors TIMEOUT 120)
    if(NOT "${status}" STREQUAL "${expected}")
        message(FATAL_ERROR "${ARGN}: expected ${expected}, got ${status}: ${output}${errors}")
    endif()
    set(errors "${errors}" PARENT_SCOPE)
endfunction()

run(0 "${COMPILER}" emit-native "${cases}/packedstack.fn" -o packed.o --triple aarch64-apple-darwin)
# A relocatable object for ARM64 without subsections.
file(READ "${WORK}/packed.o" header LIMIT 32 HEX)
if(NOT header MATCHES "^cffaedfe0c000001000000000100000004000000[0-9a-f]+0000000000000000$")
    message(FATAL_ERROR "wrong Mach-O header: ${header}")
endif()
run(2 "${COMPILER}" emit-native "${cases}/packedstack.fn" -o packed.o --triple x86_64-apple-darwin)
if(NOT errors MATCHES "emit-native requires Linux or Windows on x86-64 or ARM64, or macOS on ARM64")
    message(FATAL_ERROR "wrong refusal: ${errors}")
endif()
# The system of the target and that of the triple have to agree.
foreach(system IN ITEMS linux freestanding)
    run(2 "${COMPILER}" emit-native "${cases}/packedstack.fn" -o packed.o
        --target "${system}" --triple aarch64-apple-darwin)
endforeach()
run(2 "${COMPILER}" emit-native "${cases}/packedstack.fn" -o packed.o
    --target macos --triple aarch64-unknown-linux-gnu)
run(1 "${COMPILER}" emit-native "${CMAKE_CURRENT_LIST_DIR}/cases/accept/c-data-symbols.fn"
    -o data.o --triple aarch64-apple-darwin)
if(NOT errors MATCHES "Forge does not support @section on macOS: sample_registry_first")
    message(FATAL_ERROR "wrong refusal of a section: ${errors}")
endif()
if(NOT RUNTIME)
    return()
endif()

set(driver "${CMAKE_COMMAND}" -E env "FOUNDATION_C_RUNTIME_ARCHIVE=${RUNTIME}"
    "FOUNDATION_C_COMPILER=${CC}" "${COMPILER}")
run(0 ${driver} build "${cases}/packedstack.fn" --backend forge
    --native "${cases}/packedstack.c" -o program)
run(0 "${WORK}/program")
foreach(name stack kinds)
    run(0 ${driver} build "${cases}/blocking${name}.fn" --backend forge
        --native "${CMAKE_CURRENT_LIST_DIR}/fixtures/blocking_${name}.c" -o program)
    run(0 "${WORK}/program")
endforeach()
foreach(name alignedtasks bitops closurestore contractdispatch countones division dynamicfill
    edgecounter floatround liftedwords literaldivisor loopbounds packedloops realtests
    recordstride resultflags selfcalls smalltotals suspendlive tailcalls taskrecord threaddata
    turnedloops variantalign vectorroom widebits workflowtag)
    run(0 ${driver} build "${cases}/${name}.fn" --backend forge -o program)
    run(0 "${WORK}/program")
endforeach()
run(0 ${driver} build "${cases}/rawbounds.fn" --backend forge -o program)
run(1 "${WORK}/program")
if(NOT errors MATCHES "index out of bounds.*rawbounds.fn:10:22")
    message(FATAL_ERROR "wrong trace: ${errors}")
endif()

run(0 ${driver} build "${cases}/packedloops.fn" --backend forge -o program)
foreach(place limit:14:26 source:19:41 push:54:26 row:66:28 scale:24:36)
    string(REGEX MATCH "^([a-z]+):(.*)$" matched "${place}")
    set(line "${CMAKE_MATCH_2}")
    run(1 "${WORK}/program" "${CMAKE_MATCH_1}")
    if(NOT errors MATCHES "index out of bounds.*packedloops.fn:${line}")
        message(FATAL_ERROR "wrong trace of packed rounds: ${errors}")
    endif()
endforeach()

run(0 ${driver} build "${cases}/smalltotals.fn" --backend forge -o program)
foreach(place "returning:i32 overflow:shortsUp:21:39" "rising:u64 overflow:bytesUp:5:27"
    "long:i32 overflow:dotUp:73:9" "short:index out of bounds:dotUp:73:45"
    "limit:index out of bounds:partUp:258:33" "head:index out of bounds:headUp:288:33"
    "wrapped:index out of bounds:onceUp:299:33" "late:index out of bounds:onceUp:299:33"
    "past:index out of bounds:pastUp:321:33" "from:index out of bounds:fromUp:331:33"
    "high:i32 overflow:highUp:352:27" "top:u32 overflow:topUp:364:27"
    "low:i32 overflow:lowUp:370:27" "deep:i64 overflow:deepUp:376:27"
    "edge:i32 overflow:edgeUp:395:9" "unsigned:u32 overflow:pixelsUp:217:9")
    string(REGEX MATCH "^([a-z]+):([^:]+):([a-zA-Z]+):(.*)$" matched "${place}")
    set(message "${CMAKE_MATCH_2}.*main[.]${CMAKE_MATCH_3} [^\n]*smalltotals.fn:${CMAKE_MATCH_4}[)]")
    run(1 "${WORK}/program" "${CMAKE_MATCH_1}")
    if(NOT errors MATCHES "${message}")
        message(FATAL_ERROR "wrong trace of a total: ${errors}")
    endif()
endforeach()

run(0 ${driver} run "${cases}/threaddata.fn" --backend forge)
run(0 ${driver} test "${CMAKE_CURRENT_LIST_DIR}/cases/accept/test-declarations.fn" --backend forge)

# Every function finds its code again, also one that reaches a value of its thread.
file(REMOVE_RECURSE "${WORK}/cache")
foreach(misses "[1-9][0-9]*" 0)
    run(0 "${CMAKE_COMMAND}" -E env FOUNDATION_BUILD_TIMINGS=1 ${driver} build
        "${cases}/threaddata.fn" --backend forge --incremental-cache "${WORK}/cache" -o program)
    if(NOT errors MATCHES "native cache hits [0-9]+ misses ${misses} writes [0-9]+ skipped 0")
        message(FATAL_ERROR "wrong reuse: ${errors}")
    endif()
    run(0 "${WORK}/program")
    # The functions are the subject, so no build may reuse a whole result.
    file(REMOVE_RECURSE "${WORK}/cache/result-v1")
endforeach()

# The debugger reads values and sources after the objects are gone.
find_program(LLDB lldb)
if(LLDB)
    run(0 ${driver} debug "${CMAKE_CURRENT_LIST_DIR}/cases/debug/values.fn" --backend forge
        -o "${WORK}/values")
    run(0 dwarfdump --verify "${WORK}/values.dSYM")
    set(scripts "${CMAKE_CURRENT_LIST_DIR}/../tools/debugger/foundation_lldb.py")
    execute_process(
        COMMAND "${LLDB}" -b --no-lldbinit -o "command script import \"${scripts}\""
            -o "breakpoint set -F std.map.Place" -o "breakpoint set -F main.seen" -o run -o up
            -o "breakpoint delete 1" -o continue -o up -o "frame variable" "${WORK}/values"
        OUTPUT_VARIABLE shown ERROR_VARIABLE shown TIMEOUT 120)
    foreach(expected "fn Place\\(" "label = tag\\(12\\)" "\\] = main.double"
            "prices = length 2 {[^}]*Some\\(5\\)[^}]*None" "main.seen\\(name=\"quoted")
        if(NOT shown MATCHES "${expected}")
            message(FATAL_ERROR "lldb does not show ${expected}:\n${shown}")
        endif()
    endforeach()

    # dsymutil finds a function by its symbol, so functions of one name need different ones.
    set(names "${CMAKE_CURRENT_LIST_DIR}/projects/debug-names")
    run(0 ${driver} debug "${names}" --backend forge -o "${WORK}/names")
    execute_process(
        COMMAND "${LLDB}" -b --no-lldbinit -o "breakpoint set -f book.fn -l 9"
            -o "breakpoint set -f book.fn -l 19" -o run -o "breakpoint delete 1" -o continue
            "${WORK}/names"
        OUTPUT_VARIABLE shown ERROR_VARIABLE shown TIMEOUT 120)
    foreach(line 9 19)
        if(NOT shown MATCHES "ledger.book.Settle\\([^\n]* at book.fn:${line}")
            message(FATAL_ERROR "lldb does not stop in line ${line}:\n${shown}")
        endif()
    endforeach()
endif()

set(project "${WORK}/project")
file(COPY "${CMAKE_CURRENT_LIST_DIR}/projects/native-interface/" DESTINATION "${project}")
run(0 ${driver} package resolve "${project}")
foreach(kind static shared)
    set(bundle "${WORK}/${kind}")
    run(0 ${driver} build-library "${project}" --backend forge --kind "${kind}" --abi c
        -o "${bundle}")
    run(0 "${CC}" -std=c11 "${project}/consumer.c" "-I${bundle}/include" "-L${bundle}/lib"
        -lsample_native "-Wl,-rpath,${bundle}/lib" -framework ApplicationServices -lm
        -o "${bundle}/consumer")
    run(0 "${bundle}/consumer")
endforeach()
run(2 ${driver} build-library "${project}" --backend forge --kind shared --abi fn
    -o "${WORK}/package")
if(NOT errors MATCHES "package shared libraries require an ELF target")
    message(FATAL_ERROR "wrong refusal of a package: ${errors}")
endif()
