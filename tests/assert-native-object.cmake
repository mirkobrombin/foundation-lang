if(NOT COMPILER OR NOT CC OR NOT WORK OR NOT RUNTIME)
    message(FATAL_ERROR "native object assertion requires COMPILER, CC, RUNTIME and WORK")
endif()
file(MAKE_DIRECTORY "${WORK}")
set(cases "${CMAKE_CURRENT_LIST_DIR}/native")
set(link "${CC}")
if(NOT "$ENV{FOUNDATION_TEST_SANITIZER}" STREQUAL "")
    list(APPEND link "-fsanitize=$ENV{FOUNDATION_TEST_SANITIZER}")
endif()

function(check_status expected)
    execute_process(COMMAND ${ARGN} WORKING_DIRECTORY "${WORK}"
        RESULT_VARIABLE status ERROR_VARIABLE errors TIMEOUT 30)
    if(NOT "${status}" STREQUAL "${expected}")
        message(FATAL_ERROR "${ARGN}: expected ${expected}, got ${status}: ${errors}")
    endif()
    if(expected STREQUAL "0" AND errors)
        message(FATAL_ERROR "${ARGN}: unexpected diagnostic: ${errors}")
    endif()
endfunction()

function(check_entry name expected)
    check_status(0 "${COMPILER}" emit-native "${cases}/${name}.fn" -o main.o)
    check_status(0 ${link} main.o "${RUNTIME}" -pthread -ldl -lm -o program)
    check_status("${expected}" "${WORK}/program")
endfunction()

check_entry(answer 42)
check_entry(zero 0)
check_entry(maximum 255)
check_entry(negative 249)
check_entry(locals 42)
function(check_large_stream)
    string(REPEAT "abcdefgh" 16384 chunk)
    file(WRITE "${WORK}/large.fn" "fn main() i32 {\n")
    file(WRITE "${WORK}/large.expected" "")
    foreach(i RANGE 1 128)
        file(APPEND "${WORK}/large.fn" "    print(\"${i}:${chunk}\")\n")
        file(APPEND "${WORK}/large.expected" "${i}:${chunk}\n")
    endforeach()
    file(APPEND "${WORK}/large.fn" "    0\n}\n")
    check_status(0 "${COMPILER}" emit-native large.fn -o large.o)
    file(SIZE "${WORK}/large.o" size)
    if(size LESS_EQUAL 16777216)
        message(FATAL_ERROR "large stream did not cross 16 MiB")
    endif()
    check_status(0 ${link} large.o "${RUNTIME}" -lm -pthread -o large)
    execute_process(COMMAND "${WORK}/large" RESULT_VARIABLE status
        ERROR_VARIABLE trace OUTPUT_FILE "${WORK}/large.actual" TIMEOUT 10)
    if(NOT status EQUAL 0 OR trace)
        message(FATAL_ERROR "large native stream failed: ${status} ${trace}")
    endif()
    check_status(0 "${CMAKE_COMMAND}" -E compare_files large.expected large.actual)
    file(REMOVE "${WORK}/large.fn" "${WORK}/large.o" "${WORK}/large"
        "${WORK}/large.expected" "${WORK}/large.actual")
endfunction()

function(check_native_program name expected text)
    set(source "${cases}/${name}.fn")
    set(native "${CMAKE_COMMAND}" -E env "FOUNDATION_C_RUNTIME_ARCHIVE=${RUNTIME}"
        "FOUNDATION_C_COMPILER=${CC}" "FOUNDATION_CLANG=/nonexistent-clang" "${COMPILER}")
    check_status(0 ${native} build "${source}" --backend forge -o program)
    set(run "${WORK}/program")
    if(name MATCHES "^channel-" AND CMAKE_HOST_SYSTEM_NAME STREQUAL "Linux")
        set(run "${CMAKE_COMMAND}" -E env "MALLOC_PERTURB_=77" "${WORK}/program")
    endif()
    execute_process(COMMAND ${run} RESULT_VARIABLE status
        ERROR_VARIABLE trace OUTPUT_VARIABLE output TIMEOUT 10)
    if(NOT status STREQUAL expected OR NOT output STREQUAL text OR trace)
        message(FATAL_ERROR "${name}: status ${status}, stdout ${output}, stderr ${trace}")
    endif()
    check_status("${expected}" ${native} run "${source}" --backend native)
endfunction()

cmake_host_system_information(RESULT host_processor QUERY OS_PLATFORM)
function(check_arithmetic_panic name message)
    check_status(0 "${COMPILER}" emit-native "${cases}/${name}.fn" -o main.o)
    check_status(0 ${link} main.o "${RUNTIME}" -lm -pthread -o program)
    execute_process(COMMAND "${WORK}/program" RESULT_VARIABLE status
        ERROR_VARIABLE diagnostic TIMEOUT 10)
    if(NOT status STREQUAL "1" OR NOT diagnostic MATCHES "arithmetic error: ${message}")
        message(FATAL_ERROR "${name}: expected ${message}, got ${status}: ${diagnostic}")
    endif()
endfunction()
function(check_reference name expected)
    set(backends c)
    if(WITH_LLVM)
        list(APPEND backends llvm)
    endif()
    foreach(backend IN LISTS backends)
        check_status(0 "${CMAKE_COMMAND}" -E env "FOUNDATION_C_RUNTIME_ARCHIVE=${RUNTIME}"
            "FOUNDATION_C_COMPILER=${CC}" "${COMPILER}" build "${cases}/${name}.fn"
            --backend "${backend}" -o program)
        execute_process(COMMAND "${WORK}/program" RESULT_VARIABLE status
            OUTPUT_VARIABLE output ERROR_VARIABLE trace TIMEOUT 10)
        if(NOT status STREQUAL "0" OR NOT output STREQUAL expected OR trace)
            message(FATAL_ERROR "${name} (${backend}): ${status}, ${output}, ${trace}")
        endif()
    endforeach()
endfunction()
function(check_evaluation name expected)
    check_native_program("${name}" 0 "${expected}")
    check_reference("${name}" "${expected}")
endfunction()
# How often something stands in the listing of the code and of its relocations. The patterns are
# instructions of x86-64.
function(check_listing name least most pattern)
    if(NOT host_processor STREQUAL "x86_64")
        return()
    endif()
    find_program(objdump NAMES objdump REQUIRED)
    check_status(0 "${COMPILER}" emit-native "${cases}/${name}.fn" -o listing.o ${ARGN})
    execute_process(COMMAND "${CMAKE_COMMAND}" -E env LC_ALL=C
        "${objdump}" -dr --no-show-raw-insn listing.o WORKING_DIRECTORY "${WORK}"
        RESULT_VARIABLE status OUTPUT_VARIABLE listing TIMEOUT 10)
    string(REGEX MATCHALL "${pattern}" found "${listing}")
    list(LENGTH found count)
    if(NOT status STREQUAL "0" OR count LESS least OR count GREATER most)
        message(FATAL_ERROR "${name}: ${count} times ${pattern}, not ${least} to ${most}")
    endif()
endfunction()
function(check_code name pattern)
    check_status(0 "${COMPILER}" emit-native "${cases}/${name}.fn" -o code.o ${ARGN})
    file(READ "${WORK}/code.o" code HEX)
    if(NOT code MATCHES "${pattern}")
        message(FATAL_ERROR "${name}: the code has no ${pattern}")
    endif()
endfunction()
function(check_count name most pattern)
    check_status(0 "${COMPILER}" emit-native "${cases}/${name}.fn" -o count.o ${ARGN})
    file(READ "${WORK}/count.o" code HEX)
    string(REGEX MATCHALL "${pattern}" found "${code}")
    list(LENGTH found count)
    if(count GREATER most)
        message(FATAL_ERROR "${name}: ${count} times ${pattern}, more than ${most}")
    endif()
endfunction()
# The names of an inlined body list the places of what they stand for only there.
function(check_places name most)
    find_program(readelf NAMES readelf REQUIRED)
    check_status(0 "${COMPILER}" emit-native "${cases}/${name}.fn" -o places.o)
    execute_process(COMMAND "${CMAKE_COMMAND}" -E env LC_ALL=C "${readelf}" -WS places.o
        WORKING_DIRECTORY "${WORK}" RESULT_VARIABLE status OUTPUT_VARIABLE elf TIMEOUT 10)
    if(NOT status STREQUAL "0" OR NOT elf MATCHES
            "[.]debug_loclists +PROGBITS +[0-9a-f]+ +[0-9a-f]+ +([0-9a-f]+)")
        message(FATAL_ERROR "missing places of names: ${elf}")
    endif()
    math(EXPR size "0x${CMAKE_MATCH_1}")
    if(size GREATER most)
        message(FATAL_ERROR "${name}: ${size} bytes of places, more than ${most}")
    endif()
endfunction()
function(check_place name variable)
    find_program(readelf NAMES readelf REQUIRED)
    check_status(0 "${COMPILER}" emit-native "${cases}/${name}.fn" -o place.o)
    execute_process(COMMAND "${CMAKE_COMMAND}" -E env LC_ALL=C
        "${readelf}" --debug-dump=info place.o WORKING_DIRECTORY "${WORK}"
        RESULT_VARIABLE status OUTPUT_VARIABLE dwarf TIMEOUT 10)
    set(line "[^\n]*\n[^\n]*")
    if(NOT status STREQUAL "0" OR NOT dwarf MATCHES
            "DW_AT_name +: ${variable}${line}_file${line}_line${line}_type${line}_location")
        message(FATAL_ERROR "${name}: a debugger finds no ${variable}: ${dwarf}")
    endif()
endfunction()

# With PART a run makes only a quarter of the checks. Every part has its own directory of work.
if(NOT PART OR PART EQUAL 1)
check_large_stream()

function(check_blocking_read)
    set(source "${CMAKE_CURRENT_LIST_DIR}/cases/accept/filesystem-read-text")
    check_status(0 "${CMAKE_COMMAND}" -E env "FOUNDATION_C_RUNTIME_ARCHIVE=${RUNTIME}"
        "FOUNDATION_C_COMPILER=${CC}" "FOUNDATION_CLANG=/nonexistent-clang"
        "${COMPILER}" build "${source}.fn" --backend forge -o read-text)
    execute_process(COMMAND "${WORK}/read-text" "${CMAKE_CURRENT_LIST_DIR}/fixtures/fs/lines.jsonl"
        RESULT_VARIABLE status ERROR_VARIABLE trace OUTPUT_VARIABLE actual TIMEOUT 10)
    file(READ "${source}.out" expected)
    if(NOT status STREQUAL "0" OR NOT actual STREQUAL expected OR trace)
        message(FATAL_ERROR "filesystem-read-text: ${status}, stdout ${actual}, stderr ${trace}")
    endif()
endfunction()
check_blocking_read()

function(check_native_import case fixture)
    set(source "${CMAKE_CURRENT_LIST_DIR}/cases/accept/${case}")
    check_status(0 "${CMAKE_COMMAND}" -E env "FOUNDATION_C_RUNTIME_ARCHIVE=${RUNTIME}"
        "FOUNDATION_C_COMPILER=${CC}" "FOUNDATION_CLANG=/nonexistent-clang"
        "${COMPILER}" build "${source}.fn" --backend native
        --native "${CMAKE_CURRENT_LIST_DIR}/fixtures/${fixture}" -o mixed)
    execute_process(COMMAND "${WORK}/mixed" RESULT_VARIABLE status
        ERROR_VARIABLE trace OUTPUT_VARIABLE actual TIMEOUT 10)
    file(READ "${source}.out" expected)
    if(NOT status STREQUAL "0" OR NOT actual STREQUAL expected OR trace)
        message(FATAL_ERROR "${case}: ${status}, stdout ${actual}, stderr ${trace}")
    endif()
endfunction()
check_native_import(native-systems native_systems.c)
check_native_import(blocking-native blocking_native.c)
check_native_import(callback-native callback_native.c)
check_native_import(text-boundary text_boundary.c)
check_native_import(fs-watch watch_native.c)
check_native_import(c-variadic c_variadic.c)
check_native_import(c-variadic-pointer c_variadic.c)
check_native_import(c-variadic-pointer-cast c_variadic.c)

function(check_native_cache)
    include("${CMAKE_CURRENT_LIST_DIR}/assert-native-cache.cmake")
endfunction()
check_native_cache()
check_status(0 "${CMAKE_COMMAND}" -E env "FOUNDATION_C_RUNTIME_ARCHIVE=${RUNTIME}"
    "FOUNDATION_C_COMPILER=${CC}" "${CMAKE_COMMAND}" "-DCOMPILER=${COMPILER}"
    "-DDIRECTORY=${CMAKE_CURRENT_LIST_DIR}/cases/panic/locations"
    -DBACKEND=forge -P "${CMAKE_CURRENT_LIST_DIR}/assert-panic-locations.cmake")
check_native_program(division 0 "")
execute_process(COMMAND "${CMAKE_COMMAND}" -E env "FOUNDATION_C_RUNTIME_ARCHIVE=${RUNTIME}"
    "FOUNDATION_C_COMPILER=${CC}" "FOUNDATION_CLANG=/nonexistent-clang"
    "${COMPILER}" test "${cases}/runner.fn" --backend native --shard 2/2
    OUTPUT_VARIABLE summary ERROR_VARIABLE errors RESULT_VARIABLE status TIMEOUT 30)
if(NOT status EQUAL 0 OR errors OR NOT summary STREQUAL
    "test owned\nok owned\ntest last\nok last\n2 passed; 0 failed\n")
    message(FATAL_ERROR "unexpected native test selection: ${status}: ${summary} ${errors}")
endif()
execute_process(COMMAND "${CMAKE_COMMAND}" -E env "FOUNDATION_C_RUNTIME_ARCHIVE=${RUNTIME}"
    "FOUNDATION_C_COMPILER=${CC}" "FOUNDATION_CLANG=/nonexistent-clang"
    "${COMPILER}" test "${cases}/ownedarrays.fn" --backend forge
    OUTPUT_VARIABLE summary ERROR_VARIABLE errors RESULT_VARIABLE status TIMEOUT 30)
if(NOT status EQUAL 0 OR errors OR NOT summary MATCHES "2 passed; 0 failed")
    message(FATAL_ERROR "owned array cleanup: ${status}: ${summary} ${errors}")
endif()
check_native_program(logic 0 "called\ntrue\ncalled\n")
check_native_program(booltrap 0 "")
check_native_program(leaftrace 0 "")
foreach(line IN ITEMS 10 11)
    set(inputs one)
    if(line EQUAL 11)
        list(APPEND inputs two)
    endif()
    execute_process(COMMAND "${WORK}/program" ${inputs} RESULT_VARIABLE status
        ERROR_VARIABLE trace OUTPUT_VARIABLE output TIMEOUT 10)
    if(NOT status STREQUAL "1" OR output OR NOT trace MATCHES
       "i32 overflow.*main.checked .*leaftrace.fn:2:6.*main.outer .*leaftrace.fn:6:5.*main.main .*leaftrace.fn:${line}:30")
        message(FATAL_ERROR "incorrect leaf panic (${line}): ${trace}")
    endif()
endforeach()
check_native_program(dropchain 0 "")
check_native_program(strings 0 "hello\nhello!\nhello\n")
check_native_program(stringmove 0 "hello world\n")
check_native_program(stringreturn 0 "value: 42\nvalue: 28!\n-42\n")
check_native_program(predicate 0 "first\nthird\nfirst\nthird\nfirst\nsecond\nthird\n")
check_native_program(predpanic 0 "")
check_status(0 "${COMPILER}" emit-native "${cases}/message.fn" -o main.o)
check_status(0 ${link} main.o "${RUNTIME}" -lm -pthread -o program)
execute_process(COMMAND "${WORK}/program" RESULT_VARIABLE status
    ERROR_VARIABLE diagnostic TIMEOUT 10)
if(NOT status STREQUAL "1" OR NOT diagnostic MATCHES "panic: -42.*message.fn:4:5")
    message(FATAL_ERROR "incorrect formatted panic: ${diagnostic}")
endif()
check_status(0 "${COMPILER}" emit-native "${cases}/predfail.fn" -o main.o)
check_status(0 ${link} main.o "${RUNTIME}" -lm -pthread -o program)
execute_process(COMMAND "${WORK}/program" RESULT_VARIABLE status
    ERROR_VARIABLE diagnostic TIMEOUT 10)
if(NOT status STREQUAL "1" OR NOT diagnostic MATCHES "predicate failed.*predfail.fn:2:")
    message(FATAL_ERROR "incorrect predicate panic: ${diagnostic}")
endif()
check_status(0 "${COMPILER}" emit-native "${cases}/taskpanic.fn" -o main.o)
check_status(0 ${link} main.o "${RUNTIME}" -lm -pthread -o program)
execute_process(COMMAND "${WORK}/program" RESULT_VARIABLE status
    ERROR_VARIABLE diagnostic TIMEOUT 10)
if(NOT status STREQUAL "1" OR NOT diagnostic MATCHES "panic: missing.*taskpanic[.]fn:2:5.*taskpanic[.]fn:7:5")
    message(FATAL_ERROR "incorrect task panic: ${diagnostic}")
endif()
check_native_program(widecall 0 "18446744073709551615\n")
check_native_program(shift 0 "")
check_native_program(widths 0 "")
check_native_program(choice 0 "")
check_native_program(valuejoin 0 "")
endif()

if(NOT PART OR PART EQUAL 2)
function(check_acceptance_cases)
    set(cases "${CMAKE_CURRENT_LIST_DIR}/cases/accept")
    foreach(sample IN ITEMS auth-web caching fsm-machine fsm-concurrent httpx-client shared-owner
            adapters hosting service-actions workflows saga-runtime plugin-wasm-policy linux-syscall
            worker-pool-function web-middleware web-routing checked-arithmetic channels cancellation tasks task-suspension
            methods-contracts borrowed-values contract-owned-read-parameters
            ownership-markers contract-constraints enum-shared-storage
            generic-owned-payload contract-inheritance owned-temporary-borrows for-iterators
            owned-value-kinds index-temporary-order
            channel-close-cancel channel-operations channel-sender-clone
            channel-else channel-else-fallback channel-select channel-select-match match-exits
            aggregate-transfer function-values generic-copy-callback-option enum-equality named-enum-payloads field-borrows sequences match-read-parameter supervisor task-group
            worker-pool worker-pool-channel datagram-halves task-function-value secrets-concurrent call-next-line raw-pointer-c-record
            pending-drop-order unread-operand-leave select-limit-leave text-operand-never whole-channels
            owned-option-arrays)
        file(READ "${cases}/${sample}.out" expected)
        check_evaluation("${sample}" "${expected}")
    endforeach()
    check_evaluation(contract-default-managed-closure "")
    check_evaluation(read-owned-generic "")
    check_evaluation(named-arguments "")
endfunction()
check_acceptance_cases()
endif()

if(NOT PART OR PART EQUAL 3)
check_evaluation(forward "drop guard\ndrop guard\ndrop guard\ndrop guard\nresult\ndrop result\n")
check_evaluation(sequenceborrow "abcd\nxyz\ndrop owned\nok\n")
check_evaluation(recordstride "")
check_evaluation(cdatawrite "scalar ok
i32 element ok
i32 computed ok
u64 element ok
u64 compound ok
field ok
element field ok
element record ok
pointer ok
pointer element ok
pointer computed ok
pointer target ok
pointer first ok
")
check_evaluation(cdatatable "null\nnull\ndisplay\nregistry\ndisplay\nregistry\n")
check_evaluation(rawplace "nested element ok
through next ok
record in array ok
flag ok
sum ok
edit slice ok
borrow ok
edit record ok
loop ok
copy ok
whole row ok
replace ok
address of element ok
address of record ok
whole copy ok
whole store ok
")
check_evaluation(genericpresent "")
check_evaluation(arrayoption "ab/cd\nnone\nx1\ny2 three\nm1+n2\n")
check_evaluation(endpointloan "<five>\n<edit>\n<s1>\n")
check_evaluation(contractcapture "area!area!\n")
check_evaluation(localedit "text value\ncdef\nab\ninner none\ngreen\n")
check_evaluation(genericslot "ab!\nwx?\n")
check_evaluation(ownerequal "different
different
itself
drop
drop
different
drop
different
different
different
drop
drop
")
check_evaluation(selfcompare "n\norder\nx\nnan\nfield\nword\nshade\nflag\n")
check_evaluation(loopexit "early\nstop\nskip\n")
check_evaluation(loopleave "left\n")
check_evaluation(realmoves "moved\n")
check_evaluation(framekeep "kept\n")
check_evaluation(farplaces "")
check_evaluation(farfields "")
# LLVM takes minutes for a value of this size.
check_native_program(farvalue 0 "")

# A select waits for any number of channels.
set(arms "")
foreach(arm RANGE 1 1500)
    string(APPEND arms "        const event${arm} = events.receive(): {
            discard event${arm}
            return 1
        }
")
endforeach()
file(WRITE "${WORK}/wideselect.fn" "task pick($events Receiver<String>) i32 {
    select {
${arms}        else error: {
            discard error
            return 0
        }
    }
}

fn main() i32 {
    const Channel { sender receiver } = channel<String>(1)
    discard sender
    const running = spawn pick($receiver)
    $running.wait()
}
")
# A compiler built with sanitizers needs more than a minute for this source.
execute_process(COMMAND "${CMAKE_COMMAND}" -E env "FOUNDATION_C_RUNTIME_ARCHIVE=${RUNTIME}"
    "FOUNDATION_C_COMPILER=${CC}" "${COMPILER}" build "${WORK}/wideselect.fn"
    --backend forge -o "${WORK}/wideselect"
    RESULT_VARIABLE status ERROR_VARIABLE errors TIMEOUT 400)
if(NOT status EQUAL 0 OR errors)
    message(FATAL_ERROR "wide select: ${status}: ${errors}")
endif()
check_status(0 "${WORK}/wideselect")
check_evaluation(argumentexit "stop\ndrop a!\na!b!\ndrop b!\ndrop a!\n")
check_evaluation(alignedvalues "")
check_evaluation(alignedtasks "")
check_evaluation(packedwords "")
check_evaluation(bitlead "")
check_evaluation(tailcalls "")
check_evaluation(realchoices "")
check_native_program(floattiny 0 "")
check_evaluation(constantrecords "")
check_evaluation(realtests "")
check_evaluation(bitshifts "")
check_evaluation(countones "")
# The counts use the instruction, and ask first whether the processor has it.
check_listing(countones 40 90 "popcnt")
check_listing(countones 40 90 "fdn_processor_wide")
# With x86-64-v3 they do not ask. This is the name of the byte.
check_count(countones 0 "66646e5f70726f636573736f725f77696465"
    --triple x86_64-unknown-linux-gnu --cpu x86-64-v3)
# cnt and addv
check_code(countones "de5b200edebb310e" --triple aarch64-unknown-linux-gnu)
# The steps for processors without the instruction, which only x86-64 has.
if(host_processor STREQUAL "x86_64")
    check_status(0 "${COMPILER}" emit-native "${cases}/countones.fn" -o main.o)
    check_status(0 ${link} -std=c11 -O2 main.o "${RUNTIME}" "${cases}/countones.c" -lm
        -pthread -o program)
    check_status(0 "${WORK}/program")
endif()
function(check_count_facts)
    set(backends forge c)
    if(WITH_LLVM)
        list(APPEND backends llvm)
    endif()
    foreach(backend IN LISTS backends)
        check_status(0 "${CMAKE_COMMAND}" -E env "FOUNDATION_C_RUNTIME_ARCHIVE=${RUNTIME}"
            "FOUNDATION_C_COMPILER=${CC}" "${COMPILER}" build "${cases}/countfacts.fn"
            --backend "${backend}" -o facts)
        foreach(fact IN ITEMS "index=index out of bounds" "below=u64 overflow"
                "divide=division by zero" "multiply=u64 overflow")
            string(REPLACE "=" ";" fact "${fact}")
            list(GET fact 0 mode)
            list(GET fact 1 reason)
            execute_process(COMMAND "${WORK}/facts" "${mode}" RESULT_VARIABLE status
                OUTPUT_VARIABLE output ERROR_VARIABLE trace TIMEOUT 10)
            if(NOT status STREQUAL "1" OR output OR NOT trace MATCHES "${reason}.*main[.]${mode} ")
                message(FATAL_ERROR "${mode} of a count (${backend}): ${status}, ${trace}")
            endif()
            check_status(0 "${WORK}/facts" "${mode}" passes)
        endforeach()
    endforeach()
endfunction()
check_count_facts()
check_evaluation(stepranges "")
function(check_step_ranges)
    check_status(0 "${COMPILER}" emit-native "${cases}/stepranges.fn" -o ranges.o)
    check_status(0 ${link} ranges.o "${RUNTIME}" -lm -pthread -o ranges)
    foreach(mode IN ITEMS climb ring sum grow double narrow)
        execute_process(COMMAND "${WORK}/ranges" "${mode}" RESULT_VARIABLE status
            ERROR_VARIABLE trace OUTPUT_VARIABLE output TIMEOUT 10)
        if(NOT status STREQUAL "1" OR output OR NOT trace MATCHES
           "u(64|32) overflow.*main[.]${mode} .*main[.]main ")
            message(FATAL_ERROR "missing overflow in ${mode}: ${status}: ${trace}")
        endif()
    endforeach()
endfunction()
check_step_ranges()
function(check_native_kinds name expected)
    set(backends forge c)
    if(WITH_LLVM)
        list(APPEND backends llvm)
    endif()
    foreach(backend IN LISTS backends)
        check_status(0 "${CMAKE_COMMAND}" -E env "FOUNDATION_C_RUNTIME_ARCHIVE=${RUNTIME}"
            "FOUNDATION_C_COMPILER=${CC}" "${COMPILER}" build "${cases}/${name}.fn"
            --backend "${backend}"
            --native "${CMAKE_CURRENT_LIST_DIR}/fixtures/blocking_kinds.c" -o program)
        execute_process(COMMAND "${WORK}/program" RESULT_VARIABLE status
            OUTPUT_VARIABLE output ERROR_VARIABLE trace TIMEOUT 10)
        if(NOT status STREQUAL "0" OR NOT output STREQUAL expected OR trace)
            message(FATAL_ERROR "${name} (${backend}): ${status}, ${output}, ${trace}")
        endif()
    endforeach()
endfunction()
check_native_kinds(blockingkinds "1199
-121 135 903 903 4294902663
-121 135 903 903 4294902663
-64633 18446744073709486983 -64633 18446744073709486983 true
2.5 1.25
-121 135 903 903
3 false 6 10
8.75 1.5 6 6
scaled text
scaled
")
check_native_kinds(callbackkinds "112.75\n42\n")
check_native_kinds(bareblocking "")
check_native_kinds(pointerfactory "made here\nscaled\n")
check_native_kinds(callbacktext "it is really big and scaled\nit is really small\n")
check_native_kinds(rawoffset "")
check_evaluation(loopscopes "")
check_evaluation(terminalcount "")
check_evaluation(editforward "read!!\n")
check_evaluation(workflowtag "")
check_evaluation(workflowundo "batch
batch
attempt
attempt
attempt
batch original
batch second
batch first
")
check_evaluation(functionrecord "")
check_evaluation(functionfactory "")

check_evaluation(temporaryslices "")
check_evaluation(endpoints "")
check_evaluation(publisher "")
check_evaluation(taskrecord "")
check_evaluation(emptyrecords "released\n")
function(check_graph_cases name native)
    set(backends c)
    if(native)
        list(APPEND backends native)
    endif()
    if(WITH_LLVM)
        list(APPEND backends llvm)
    endif()
    foreach(backend IN LISTS backends)
        check_status(0 "${CMAKE_COMMAND}" -E env "FOUNDATION_C_RUNTIME_ARCHIVE=${RUNTIME}"
            "FOUNDATION_C_COMPILER=${CC}" "${COMPILER}" build ${name}.fn
            --backend "${backend}" -o ${name})
        check_status(0 "${WORK}/${name}")
        set(args "")
        foreach(reason IN LISTS ARGN)
            list(APPEND args x)
            execute_process(COMMAND "${WORK}/${name}" ${args} RESULT_VARIABLE status
                OUTPUT_VARIABLE output ERROR_VARIABLE trace TIMEOUT 10)
            if(NOT status STREQUAL "1" OR output OR NOT trace MATCHES "^foundation panic: ${reason}\n")
                message(FATAL_ERROR "${backend} ${args}: expected ${reason}, got ${status} ${trace}")
            endif()
        endforeach()
    endforeach()
endfunction()

check_evaluation(vectors "ok\n")
check_evaluation(vectorlife "ok\n")
file(COPY "${cases}/vectorpanic.fn" DESTINATION "${WORK}")
check_graph_cases(vectorpanic TRUE "simd: shuffle index must be below 8"
    "simd: shuffle index must be below 8" "simd: lane outside the i32 range"
    "simd: lane outside the i32 range" "simd: lane outside the i32 range"
    "simd: lane outside the i32 range")
file(COPY "${cases}/vectorcells.fn" DESTINATION "${WORK}")
check_graph_cases(vectorcells TRUE "a cell before the prices" "a cell before the prices"
    "a cell before the prices" "a cell before the prices" "index out of bounds"
    "a cell before the prices" "simd: lane outside the i32 range"
    "simd: lane outside the i32 range" "simd: lane outside the i32 range"
    "a cell before the prices")
file(COPY "${cases}/vectorrows.fn" DESTINATION "${WORK}")
check_graph_cases(vectorrows TRUE "a cell before the prices" "a cell too early")

function(check_division_graph)
    set(src "${CMAKE_CURRENT_LIST_DIR}/../compiler/selfhost/src")
    file(READ "${src}/fir_division.fn" division)
    string(REGEX MATCH "enum firDivisionOpcode [^}]*}" source "${division}")
    foreach(module fir_edge fir_guard)
        file(READ "${src}/${module}.fn" definitions)
        string(REPLACE "\r\n" "\n" definitions "${definitions}")
        string(REGEX REPLACE "^package foundation[.]compiler\n\n" "" definitions "${definitions}")
        string(APPEND source "\n\n${definitions}")
    endforeach()
    file(WRITE "${WORK}/guards.fn" "${source}\n" [=[
fn main(args [String]) i32 {
    const mode = len(args)
    if mode == 0 {
        discard firCheckedDivision(false, false)
        discard firCheckedDivision(true, false)
        discard firCheckedDivision(false, true)
        discard firCheckedDivision(true, true)
        print("valid")
        return 0
    }
    var graph = lowerDivisionGuards(true, true)
    const source = graph.extra else { return 1 }
    var branch = match source.ending {
        Branch(found): found
        Jump(edge): { discard edge return 2 }
    }
    if mode == 1 { graph.result = 1 }
    if mode == 2 { branch.condition = 4 }
    if mode == 3 { branch.positive.argument = 2 }
    if mode == 4 { branch.negative.argument = 0 }
    if mode == 5 { branch.positive.argument = 1 }
    if mode == 6 { graph.operation = .SignedDivide }
    if mode == 7 { branch.negative.target = 9 }
    if mode == 8 { graph.operation = .Mask }
    graph.extra = .Some(firGuardBlock {
        definition = source.definition
        test = source.test
        ending = .Branch(branch)
    })
    discard firValidateDivision(graph)
    3
}
]=])
    check_graph_cases(guards FALSE "invalid division topology" "invalid guard definition"
                "redundant conditional branch" "invalid guard operand" "invalid guard exit"
                "invalid guard exit" "invalid guard operand" "invalid checked division operation")
endfunction()
check_division_graph()

function(check_predicate_graph)
    set(src "${CMAKE_CURRENT_LIST_DIR}/../compiler/selfhost/src")
    file(READ "${src}/fir_edge.fn" edges)
    file(READ "${src}/fir_predicate.fn" source)
    string(REPLACE "\r\n" "\n" edges "${edges}")
    string(REGEX REPLACE "^package foundation[.]compiler\n\n" "" edges "${edges}")
    string(REPLACE "\r\n" "\n" source "${source}")
    string(FIND "${source}" "fn predicateTarget(" start)
    string(FIND "${source}" "fn predicateTake(" stop)
    if(start LESS 0 OR stop LESS_EQUAL start)
        message(FATAL_ERROR "missing predicate graph definitions")
    endif()
    math(EXPR length "${stop} - ${start}")
    string(SUBSTRING "${source}" ${start} ${length} graph)
    file(WRITE "${WORK}/edges.fn" "${edges}\n${graph}" [=[
fn main(args [String]) i32 {
    const good = predicateEdge(0, 3)
    const next = predicateEdge(2, 3)
    if len(args) == 1 { predicateValidate(predicateEdge(3, 3), 3, 1) }
    if len(args) == 2 { predicateValidate(predicateEdge(0, 1), 3, 1) }
    const jump = firLayoutTerminator(.Jump(good), 2)
    const adjacent = firLayoutTerminator(.Jump(next), 2)
    if jump.fallthrough || !adjacent.fallthrough || !firPassesValue(jump) return 2
    if firPassesValue(adjacent) || jump.next.target != 0 return 3
    if len(args) == 3 {
        predicateValidate(firPrimitiveEdge { target = 2 argument = 3 }, 3, 1)
    }
    predicateValidate(predicateTarget(0, 3, 2), 3, 2)
    if len(args) == 7 { predicateValidate(good, 3, 2) }
    if len(args) == 8 { discard predicateTarget(0, 3, 3) }
    const condition u64 = if len(args) == 4 { 0 } else { 3 }
    const right = if len(args) == 5 { good } else { next }
    const target u64 = if len(args) == 6 { 1 } else { 2 }
    const layout = firLayoutTerminator(.Branch(firPrimitiveBranch {
        condition = condition
        positive = good
        negative = right
    }), target)
    if !layout.onTrue || !firPassesValue(layout) return 1
    0
}
]=])
    check_graph_cases(edges TRUE "invalid predicate successor" "invalid predicate block argument"
        "invalid predicate block argument" "missing branch condition" "redundant conditional branch"
        "missing fallthrough successor" "invalid predicate block argument" "invalid predicate exits")
endfunction()
check_predicate_graph()

function(check_resume_graph)
    file(READ "${CMAKE_CURRENT_LIST_DIR}/../compiler/selfhost/src/fir_dispatch.fn" source)
    string(REPLACE "\r\n" "\n" source "${source}")
    string(FIND "${source}" "struct firDispatchEdge" start)
    string(FIND "${source}" "fn firDispatchPlan(" stop)
    if(start LESS 0 OR stop LESS_EQUAL start)
        message(FATAL_ERROR "missing resume graph definitions")
    endif()
    math(EXPR length "${stop} - ${start}")
    string(SUBSTRING "${source}" ${start} ${length} graph)
    file(WRITE "${WORK}/resume.fn" "${graph}" [=[
fn main(args [String]) i32 {
    const mode = len(args)
    var graph = firResumeGraph {}
    if graph.suspend() != 1 || graph.suspend() != 2 return 2
    const plan = graph.dispatch()
    if plan.limit != 3 || plan.edge(0).block != 0 || plan.edge(2).value != 2 return 3
    var upper = firResumeGraph { count = 4294967294 }
    if upper.suspend() != 4294967295 return 4
    if mode == 1 { discard upper.suspend() }
    if mode == 2 { discard graph.dispatch() }
    if mode == 3 { discard graph.suspend() }
    if mode == 4 { discard plan.edge(3) }
    const last = upper.dispatch()
    if last.limit != 4294967296 || last.edge(4294967295).block != 4294967295 return 5
    print("valid")
    0
}
]=])
    check_graph_cases(resume TRUE "task state overflow" "duplicate resume dispatch"
        "closed resume graph" "invalid task state")
endfunction()
check_resume_graph()

function(check_compiler_arena)
    file(READ "${CMAKE_CURRENT_LIST_DIR}/../compiler/selfhost/src/arena.fn" source)
    string(REPLACE "\r\n" "\n" source "${source}")
    string(REGEX REPLACE "^package foundation[.]compiler\n\n" "" source "${source}")
    set(cases "${WORK}")
    file(WRITE "${cases}/arena.fn" "${source}\n\n" [=[
struct Item {
    id u64
    text String
}

fn main() i32 {
    var values = newArena<Item>()
    var i u64 = 0
    while i < 73 {
        const id = values.add(Item { id = i text = "it" + "em" })
        if id != i return 1
        i += 1
    }
    if values.len() != 73 return 2
    while i > 0 {
        i -= 1
        const item = values.take(i) else { return 3 }
        if item.id != i || item.text != "item" return 4
        match values.take(i) {
            Some(other): { discard other return 5 }
            None: {}
        }
        values.restore(i, $item)
    }
    values.truncate(9)
    if values.len() != 9 return 6
    const id = values.add(Item { id = 100 text = "ne" + "w" })
    if id != 9 return 7
    const item = values.take(9) else { return 8 }
    if item.id != 100 return 9
    const saved = values.take(1) else { return 11 }
    const last = values.take(8) else { return 12 }
    values.restore(1, $saved)
    values.truncate(8)
    if values.add($last) != 8 return 13
    const first = values.take(0) else { return 14 }
    if first.id != 0 return 15
    const restored = values.take(8) else { return 16 }
    if restored.id != 8 || restored.text != "item" return 17
    print(item.text)
    values.clear()
    if values.len() != 0 return 10
    0
}
]=])
    check_evaluation(arena "new\n")
    file(READ "${CMAKE_CURRENT_LIST_DIR}/../compiler/selfhost/src/package_collection.fn" collection)
    string(REPLACE "\r\n" "\n" collection "${collection}")
    string(REGEX REPLACE "^package foundation[.]compiler\n\n" "" collection "${collection}")
    file(WRITE "${cases}/sortarena.fn" "${source}\n${collection}\n" [=[
struct Item {
    id u64
    text String
}

fn byKey(a Item, b Item) i32 {
    if a.id % 7 < b.id % 7 return -1
    if a.id % 7 > b.id % 7 return 1
    0
}

fn verify(count u64) bool {
    var values = newArena<Item>()
    var i u64 = 0
    while i < count {
        discard values.add(Item { id = i text = "it" + "em" })
        i += 1
    }
    sortArena<Item>(&values, byKey)
    if values.len() != count return false
    var key u64 = 0
    var position u64 = 0
    while key < 7 {
        var expected = key
        while expected < count {
            const item = values.take(position) else { return false }
            if item.id != expected || item.text != "item" return false
            position += 1
            expected += 7
        }
        key += 1
    }
    position == count
}

fn main() i32 {
    if !verify(0) || !verify(1) || !verify(64) return 1
    if !verify(65) || !verify(257) return 2
    print("stable")
    0
}
]=])
    check_evaluation(sortarena "stable\n")
endfunction()
check_compiler_arena()
check_reference(bitorder "index\nvalue\n")
check_evaluation(closurestore "")
check_evaluation(closureloan "")
check_evaluation(closurevariant "")
check_evaluation(closuretext "")
check_evaluation(contractdispatch "")
check_evaluation(contractdelegate "")
check_evaluation(contractorigin "")
check_evaluation(ownrecord
    "use text 4\ncount text 5\ncount text 7\ncount text 7\ncount text 5\ndrop text 4\n")
check_evaluation(contractoption "read twice\nreleased\n")
check_evaluation(genericview "")
check_evaluation(capturedpair "")
check_evaluation(capturedrecord "alpha\nalpha\ndrop alpha\ndone\n")
check_evaluation(discardblocking "A\n")
check_evaluation(fieldbeforemove "")
check_evaluation(ownedchannel "queued\nclosed\nreceived\n")
check_evaluation(heldpayload "item 1!\ndrop item 1\ndrop item 2\nreceived\ndrop item 3\n")
check_evaluation(nestedwait "")
check_status(0 "${CMAKE_COMMAND}" -E env "FOUNDATION_C_RUNTIME_ARCHIVE=${RUNTIME}"
    "FOUNDATION_C_COMPILER=${CC}" "${COMPILER}" build "${cases}/blockingstack.fn"
    --backend native --native "${CMAKE_CURRENT_LIST_DIR}/fixtures/blocking_stack.c" -o blockingstack)
check_status(0 "${WORK}/blockingstack")
check_evaluation(capturedfield "captured!\ncaptured!\ncaptured!\n")
check_evaluation(contractfield "read twice\nreleased\n")
check_evaluation(contractreturn
    "drop item!\nitem! read\ndrop item!\nfirst! read\ndrop first!\nfirst! done\nsecond! read\ndrop second!\ndrop last!\n")
check_evaluation(ownerread "temporary\nafter\nlocal\n")
check_evaluation(iteratordrop
    "drop token\nread\ndrop token\nread\ndrop token\ndrop token\ndrop token\ndrop token\ndrop token\n")
check_evaluation(variantalign "")
check_reference(tagdrop "done\n")
check_evaluation(flow "live\nnext\nnext\ntrue\nfalse\n")
check_evaluation(argvlength "0\n")
check_evaluation(argv "")
check_evaluation(forargs "done\n")
check_evaluation(sliceloop "ok\n")
check_evaluation(editloop "ok\n")
check_evaluation(enumcopy "rule\n")
check_evaluation(textkept "ok\n")
check_evaluation(guardunread "ok\n")
check_evaluation(captureunread "ok\n")
check_evaluation(comparelimit "ok\n")
check_evaluation(splitrecord "payload\nnode\nlast\ndone\n")
check_evaluation(integercast "once\nok\n")
check_evaluation(word "ok\n")
check_evaluation(wordcopy "")
check_evaluation(signedwide "ok\n")
check_evaluation(narrow "ok\n")
check_evaluation(stringjoin "path\ndefault\nok:path\ndrop\npath\n")
check_evaluation(polarity "no\nyes\n")
check_evaluation(siblings "ok\n")
check_evaluation(stringexit "early\nleft!\nok\n")
check_evaluation(stringchain "a\na\nb\na\nb\nc\nd\np\np\np\nok\n")
check_evaluation(payloadvalue "ok\n")
check_evaluation(stringjump "left!\nok\n")
check_evaluation(editindex "index\nadjust\n")
check_evaluation(fixedshift "once\nok\n")
check_evaluation(waylimits "")
check_evaluation(deepplace "leaf\n")
check_reference(bitowner "")
check_evaluation(nestedreject "")
check_evaluation(recordexchange "second\nthird\ndone\nfourth\nfirst\n")
check_evaluation(nestedvalue "value\ndrop\ndone\n")
check_evaluation(taskframe "message\ndrop\nfinish\ndrop\n")
check_evaluation(waitplan "finish\ndone\n")
check_evaluation(tagstore "second\n")
check_evaluation(pollframe "done\ndone\n")
check_status(0 "${CMAKE_COMMAND}" -E env "FOUNDATION_C_RUNTIME_ARCHIVE=${RUNTIME}"
    "FOUNDATION_C_COMPILER=${CC}" "FOUNDATION_CLANG=/nonexistent-clang"
    "${COMPILER}" build "${cases}/blockingline.fn" --backend native -o reader)
foreach(input IN ITEMS "caffè\n" "")
    file(WRITE "${WORK}/line.txt" "${input}")
    execute_process(COMMAND "${WORK}/reader" INPUT_FILE "${WORK}/line.txt"
        RESULT_VARIABLE status OUTPUT_VARIABLE output ERROR_VARIABLE trace TIMEOUT 10)
    if(input STREQUAL "")
        set(input "eof\n")
    endif()
    if(NOT status STREQUAL "0" OR NOT output STREQUAL "sibling\n${input}" OR trace)
        message(FATAL_ERROR "Native stdin: ${status}, ${output}, ${trace}")
    endif()
endforeach()
check_evaluation(waithandle "start\nstart\ndone\n")
endif()

if(NOT PART OR PART EQUAL 4)
check_reference(suspendexit "")
check_reference(suspendlive "")
check_evaluation(offsetlimit "ok\n")
check_evaluation(swapbuilder "first second\n")
check_evaluation(swaptext "first!\nsecond\nnew\nfirst!\nthird\nend.\n")
check_evaluation(swapword "value\nindex\ndone\n")
check_evaluation(stringupdate "rhs\nold:suffix\nrowold:suffix!\nold:suffix\nearly\noriginal!!\n")
check_evaluation(looptest "body\nbody\ndone\n")
check_evaluation(fieldcopy "kept\n")
check_evaluation(sliceresult "fè\n")
check_evaluation(localresult "caffè!\n")
check_evaluation(fallbackvalue "original\nkept\nerror\nsubstitute\nfresh\n")
check_evaluation(effectedge "first\nsecond\nthird\nfourth\nouter\nlast\nfirst\nsecond\nthird\nfourth\nouter\ninner\nlast\n")
check_evaluation(namedcode "ordered\n")
check_evaluation(ownerswap "changed\nfirst!\ndone\nsecond!\nfourth!\nthird!\n")
check_evaluation(spawnframe "seven\none\ndrop\ndone!\n")
check_evaluation(taskrefill
    "drop passed!\ndrop itself!\neat\ndrop old!\ndrop new!\ndrop old!\ndrop new!\ndrop first.\ndrop second.\ndrop round!\n235576\n")
check_evaluation(spawnexit "drop\nagain\ncalled\ndrop\n")
check_evaluation(spentowner
    "drop 1\nreplaced\ndrop 1\nelement\ndrop 2\ntext\ndrop 3\nbits\ndrop 4\nadded\n")
check_evaluation(lengthvalue "made\nmade\ncaffè\n")
check_evaluation(fieldmeasure "a\nb\nb2\nb1\nok\na2\na1\n")
check_evaluation(pooled "BB\nAa\nAa\nBB\ncaffè\ncaffè\nAa\n")
check_evaluation(discardloan "index\ntemp\ndone\nitem\n")
check_evaluation(restorevalue "first\nfirst!\nkept\nsecond\ndone\nfinal\n")
check_evaluation(emptyvalue "row\nrow\nvalue\n")
check_evaluation(enumtemp "first!\nfirst\ndone\n")
check_evaluation(fieldorder "other\nselected\ndone\n")
check_evaluation(fieldtext "ok\n")
check_evaluation(ownstore "first\nnew\nfirst\nnew\nsecond!\ndone\nlast!\n")
check_evaluation(projectscalar "left!\nright!\nleft!\nright!\nlast!\n")
check_evaluation(smallclass "pair\npair\nok\n")
check_evaluation(timer "state timeout ok\n")
check_evaluation(syntheticbody "")
check_evaluation(literalorder "live\ndone\n")
check_evaluation(managedpair "return\nfirst\nsecond\nreturn\nthird\ndone\n")
check_evaluation(transition "rejected\nclose\nstored\nclosed\ndone\n")
check_evaluation(ownerpair "spill\ninside\nsome\nspill\nnone\ndefault\ninside\nsome\nkept\nsome\nunused\nother\ndone\n")
check_evaluation(ownerjoin "none\ndefault\ninside\nsome\nkept\nsome\nunused\nother\ndone\n")
check_evaluation(discardstorage "record\nowner\nfresh\nheap\nvariant\ndone\n")
check_evaluation(memberlayout "test\n")
check_evaluation(arrayplace "index\nindex\namount\n")
check_evaluation(indexedplace "label\nindex\nold\nindex\nlabel\nnew\ndone\n")
check_evaluation(unwrap "item\nok\n")
check_evaluation(nextscalar "temp\ntemp\ntemp\ndone\nlocal\n")
set(program_backends native c)
if(WITH_LLVM)
    list(APPEND program_backends llvm)
endif()
foreach(backend IN LISTS program_backends)
    set(driver "${CMAKE_COMMAND}" -E env "FOUNDATION_C_RUNTIME_ARCHIVE=${RUNTIME}"
        "FOUNDATION_C_COMPILER=${CC}" "${COMPILER}")
    check_status(0 ${driver} build "${cases}/forargs.fn" --backend "${backend}" -o program)
    execute_process(COMMAND "${WORK}/program" "été" skip "" stop "ignored"
        RESULT_VARIABLE status OUTPUT_VARIABLE output ERROR_VARIABLE trace TIMEOUT 10)
    if(NOT status STREQUAL "0" OR NOT output STREQUAL "été\nété\n\ndone\n" OR trace)
        message(FATAL_ERROR "forargs (${backend}): ${status}, ${output}, ${trace}")
    endif()
    check_status(0 ${driver} build "${cases}/indexedtrap.fn" --backend "${backend}" -o program)
    execute_process(COMMAND "${WORK}/program" RESULT_VARIABLE status ERROR_VARIABLE trace OUTPUT_VARIABLE events TIMEOUT 10)
    if(NOT status STREQUAL "1" OR NOT trace MATCHES "index out of bounds.*indexedtrap.fn:15:16" OR NOT events STREQUAL "")
        message(FATAL_ERROR "indexed field (${backend}): ${status}, ${trace}, ${events}")
    endif()
    if(NOT backend STREQUAL "native")
        check_status(0 ${driver} build "${cases}/minimumcast.fn" --backend "${backend}" -o program)
        check_status(0 "${WORK}/program")
    endif()
    check_status(0 ${driver} build "${cases}/nevercall.fn" --backend "${backend}" -o program)
    execute_process(COMMAND "${WORK}/program" RESULT_VARIABLE status ERROR_VARIABLE trace TIMEOUT 10)
    if(NOT status STREQUAL "1" OR NOT trace MATCHES "bad input.*nevercall.fn:2:5.*nevercall.fn:7:9.*nevercall.fn:14:5")
        message(FATAL_ERROR "never call (${backend}): ${status}, ${trace}")
    endif()
    check_status(0 ${driver} build "${cases}/rawbounds.fn" --backend "${backend}" -o program)
    execute_process(COMMAND "${WORK}/program" RESULT_VARIABLE status ERROR_VARIABLE trace TIMEOUT 10)
    if(NOT status STREQUAL "1" OR NOT trace MATCHES "index out of bounds.*rawbounds.fn:10:22")
        message(FATAL_ERROR "raw bounds (${backend}): ${status}, ${trace}")
    endif()
    check_status(0 ${driver} build "${cases}/editbounds.fn" --backend "${backend}" -o program)
    execute_process(COMMAND "${WORK}/program" RESULT_VARIABLE status ERROR_VARIABLE trace TIMEOUT 10)
    if(NOT status STREQUAL "1" OR NOT trace MATCHES "index out of bounds.*editbounds.fn:10:22")
        message(FATAL_ERROR "edit bounds (${backend}): ${status}, ${trace}")
    endif()
    check_status(0 ${driver} build "${cases}/slicetrap.fn" --backend "${backend}" -o program)
    execute_process(COMMAND "${WORK}/program" RESULT_VARIABLE status ERROR_VARIABLE trace TIMEOUT 10)
    if(NOT status STREQUAL "1" OR NOT trace MATCHES "index out of bounds.*slicetrap.fn:2:11")
        message(FATAL_ERROR "slice bounds (${backend}): ${status}, ${trace}")
    endif()
    check_status(0 ${driver} build "${cases}/argv.fn" --backend "${backend}" -o program)
    execute_process(COMMAND "${WORK}/program" "été" "" "third word"
        RESULT_VARIABLE status OUTPUT_VARIABLE output ERROR_VARIABLE trace TIMEOUT 10)
    if(NOT status STREQUAL "0" OR NOT output STREQUAL "été\n\nthird word\n" OR trace)
        message(FATAL_ERROR "argv (${backend}): ${status}, ${output}, ${trace}")
    endif()
    check_status(0 ${driver} build "${cases}/argvbounds.fn" --backend "${backend}" -o program)
    execute_process(COMMAND "${WORK}/program" "first" RESULT_VARIABLE status
        ERROR_VARIABLE trace TIMEOUT 10)
    if(NOT status STREQUAL "1" OR NOT trace MATCHES "index out of bounds.*argvbounds.fn:2:15")
        message(FATAL_ERROR "argv bounds (${backend}): ${status}, ${trace}")
    endif()
    check_status(0 ${driver} build "${cases}/shiftways.fn" --backend "${backend}" -o program)
    check_status(0 "${WORK}/program")
    execute_process(COMMAND "${WORK}/program" "lost" RESULT_VARIABLE status
        ERROR_VARIABLE trace TIMEOUT 10)
    if(NOT status STREQUAL "1" OR NOT trace MATCHES "u64 overflow.*shiftways.fn:")
        message(FATAL_ERROR "lost bits (${backend}): ${status}, ${trace}")
    endif()
    check_status(0 ${driver} build "${cases}/raisedtrap.fn" --backend "${backend}" -o program)
    check_status(0 "${WORK}/program")
    set(inputs "")
    foreach(lost IN ITEMS u64:9 u64:10 u64:11 u32:12 u32:13 i64:14 i64:15 i32:16 i32:17
            u8:26 u8:27 i8:28 i8:29 i8:30 u16:31 i16:32 i16:33 i64:40 i64:40)
        string(REPLACE ":" " overflow.*raisedtrap[.]fn:" expected "${lost}")
        list(APPEND inputs more)
        execute_process(COMMAND "${WORK}/program" ${inputs} RESULT_VARIABLE status
            ERROR_VARIABLE trace TIMEOUT 10)
        if(NOT status STREQUAL "1" OR NOT trace MATCHES "${expected}:")
            message(FATAL_ERROR "lost bits ${lost} (${backend}): ${status}, ${trace}")
        endif()
    endforeach()
    check_status(0 ${driver} build "${cases}/waylimits.fn" --backend "${backend}" -o program)
    check_status(0 "${WORK}/program")
    check_status(0 ${driver} build "${cases}/waypanics.fn" --backend "${backend}" -o program)
    check_status(0 "${WORK}/program")
    set(inputs "")
    foreach(expected IN ITEMS "i32 overflow.*main.low " "u64 overflow.*main.later "
            "u64 overflow.*main.raised ")
        list(APPEND inputs more)
        execute_process(COMMAND "${WORK}/program" ${inputs} RESULT_VARIABLE status
            ERROR_VARIABLE trace TIMEOUT 10)
        if(NOT status STREQUAL "1" OR NOT trace MATCHES "${expected}")
            message(FATAL_ERROR "lost overflow (${backend}): ${status}, ${trace}")
        endif()
    endforeach()
    check_status(0 ${driver} build "${cases}/dividendpanic.fn" --backend "${backend}" -o program)
    execute_process(COMMAND "${WORK}/program" RESULT_VARIABLE status
        ERROR_VARIABLE trace OUTPUT_VARIABLE output TIMEOUT 10)
    if(NOT status STREQUAL "1" OR output OR NOT trace MATCHES "dividend.*dividendpanic[.]fn:2:")
        message(FATAL_ERROR "discarded dividend (${backend}): ${status}, ${output}, ${trace}")
    endif()
    check_status(0 ${driver} build "${cases}/ordertrap.fn" --backend "${backend}" -o program)
    execute_process(COMMAND "${WORK}/program" RESULT_VARIABLE status
        ERROR_VARIABLE trace OUTPUT_VARIABLE output TIMEOUT 10)
    if(NOT status STREQUAL "1" OR output OR trace MATCHES "value evaluated" OR
       NOT trace MATCHES "index out of bounds.*ordertrap[.]fn:11:10")
        message(FATAL_ERROR "assignment order (${backend}): ${status}, ${output}, ${trace}")
    endif()
endforeach()
check_evaluation(stride "")
check_evaluation(divisor "once\nonce\n")
check_evaluation(record "mark\n")
check_evaluation(orderprobe "index\nvalue\n")
check_evaluation(partialowner "hello\n")
check_evaluation(matchowner "first\nlast\nfirst\nlast\n")
check_evaluation(treeowner "node\nnode\nroot\n")
check_evaluation(tagowner "ok\n")
check_evaluation(slots "ok\n")
check_evaluation(receiver "stack\nheap\n")
check_evaluation(fresh "first\nouter\nlast\n")
check_evaluation(hooks "local\nsecond\nfirst\nparent\nsecond\nfirst\nlocal\n")
check_evaluation(exchange "heap\nclear\nend\nclear\n")
check_evaluation(recordpayload "last\nfirst\nok\n")
check_evaluation(resident "index\nok\n")
check_evaluation(aggregateexit "second\nfirst\nagain\ncalled\nsecond\nfirst\n")
check_evaluation(pairjoin "drop\ndrop\ndone\n")
check_evaluation(matchphi "join\ndrop\ndrop\njoin\ndrop\njoin\n")
check_evaluation(guardexit "guard\ndrop\nguard\ndrop\nguard\ndrop\ndone\n")
check_evaluation(guardreturn "return\ndrop\ndone\n")
check_evaluation(guardowner
    "drop 4\nfour\nleft\ndrop 5\ndrop 5\nfive\ndrop 8\ndrop 8\ndrop 6\ndrop 9\ndrop 9\nnext\ndrop 7\ndrop 7\n")
check_evaluation(fieldloan "stack\nheap\nstack\nheap\n")
check_evaluation(transferjumps "last\nmoved\nfirst\ncalled\nmoved\nlast\nfirst\nlast\nmoved\nfirst\n")
check_evaluation(valueedges "scalar\nscalar\nstored\ntest\ndone\n")
check_evaluation(permutation "nine\nthree\none\nseven\ndone\n")
check_evaluation(memoryargs "send\nright\nleft\nitem\ndone\n")
check_evaluation(aggregatemove "drop\nagain\ndrop\ndone\n")
check_evaluation(recordjoin "drop\nother\ndrop\ndone\n")
check_evaluation(moveexit "drop\nagain\ncalled\ndrop\n")
check_evaluation(namedexit "drop\nagain\ncall\ndrop\n")
check_evaluation(delivered "consume\ndrop\nconsume\ndrop\nshow\n")
check_evaluation(nestedloan "relay\ntemp\nrelay\ntemp!?\ntemp\n")
check_evaluation(freshmatch "guard\ndrop\nguard\naccepted\ndrop\nany\ndrop\nnone\ndone\n")
check_evaluation(viewmatch "item\nitem\ntext\ntext\nnone\ndrop\n")
check_evaluation(variantresult "ready\nlast\nfirst\nempty\nend\nlast\nfirst\n")
check_evaluation(tagfield "ok\n")
check_evaluation(regindex "ok\n")
check_evaluation(enumloan "full\n")
check_evaluation(enumstore "kept\nfirst\nchanged\nsecond\ndone\n")
check_evaluation(stringplace "local\nnext\nfinal\nnext\nfinal\nnext\nfinal\n")
check_evaluation(literalcall "called\ncalled\nlive\n")
check_evaluation(loanexit "temp\nread\ntemp\n")
foreach(case loanjump loanregs)
    check_evaluation(${case} "last\nfirst\nread\nlast\nfirst\nlast\nfirst\n")
endforeach()
check_evaluation(loopedges "test\ntest\ntest\ntest\nbody\ntest\ntest\ntest\ntest\nbody\ntest\n")
check_evaluation(recordloan "sum\nshow\nb2\na1\nsum\nd4\nc3\nshow\n")
check_evaluation(largereturn "record\ntail\n")
check_evaluation(jumpprefix "item\n")
check_evaluation(jumpnested "inner\nouter\n")
check_evaluation(pointed "last\nmiddle\nfirst\nlast\nmiddle\nfirst\n")
check_evaluation(embedded "mark\nsecond\nfirst\nrow\nmark\nsecond\nfirst\n")
check_evaluation(replaceexit "new\nnew\none\nnew\n")
check_evaluation(armif "yes\nno\n")
check_evaluation(fieldpair "once\nok\n")
check_evaluation(arrayloop "a\na1\na3\nb\nb1\nc\nc1\n")
check_evaluation(arraynested "x\nx1\nx12\nx2\nx21\n")
check_evaluation(arrayabi "ok\n")
check_evaluation(matchreplace "ok\n")
check_evaluation(arraydiscard "a2\na1\nb2\nb1\n")
check_evaluation(arraypending "a2\na1\nb2\nb1\n")
check_evaluation(enumcompare "ordered\n")
check_evaluation(arrayargs "ok\n")
check_evaluation(arraytransfer "a2\na1\nb2\nb1\n")
check_evaluation(singlearray "ok\n")
check_evaluation(terminalmatch "a0\nbm\nb1\ncm\nc0\n")
check_evaluation(leavingrecord "")
check_evaluation(mixedmatch "ok\n")
check_native_program(floatcompare 7 "must not be discarded\n")
check_evaluation(wordrule "ok\n")
check_evaluation(floatrule "ok\n")
check_evaluation(floatmath "ok\n")
check_evaluation(floatsign "")
check_listing(floatsign 0 4 "movabs")
check_listing(besides 0 0 "movup[sd] [^\n]*[)],%xmm")
check_evaluation(abreast "")
check_listing(abreast 1 4 "movup[sd] [^\n]*[)],%xmm")
check_evaluation(floatround "")
check_listing(floatround 0 30 "call ")
# fabs and frintp
check_code(floatround "c[0-3]601e" --triple aarch64-unknown-linux-gnu)
check_code(floatround "c[0-3]641e" --triple aarch64-unknown-linux-gnu)
check_evaluation(floatparse "ok\n")
check_evaluation(floatbits "ok\n")
check_evaluation(floatwiden "ok\n")
check_evaluation(floatchecked "ok\n")
check_evaluation(floatabi "ok\n")
check_evaluation(floatpressure "ok\n")
# movss and movsd into the frame
check_count(floatpressure 40 "f[23](44)?0f11[4-9ab][5d]" --triple x86_64-unknown-linux-gnu)
check_evaluation(copyjoin "ok\n")
# movaps between registers, 48 of them from two swaps that run eight rounds at a time, and fmov
check_count(copyjoin 100 "0f28[c-f]" --triple x86_64-unknown-linux-gnu)
check_count(copyjoin 60 "4[0-3]601e" --triple aarch64-unknown-linux-gnu)
check_evaluation(namedloan "")
check_place(namedloan from)
function(check_native_inputs)
    set(native "${CMAKE_COMMAND}" -E env "FOUNDATION_C_RUNTIME_ARCHIVE=${RUNTIME}"
        "FOUNDATION_C_COMPILER=${CC}" "FOUNDATION_CLANG=/nonexistent-clang" "${COMPILER}")
    file(WRITE "${WORK}/header.c" "#include \"foundation_abi.h\"\n")
    check_status(0 "${CC}" -std=c11 -O2 -c "${cases}/floatforeign.c" -o foreign.o)
    foreach(input IN ITEMS "${cases}/floatforeign.c" "${WORK}/foreign.o")
        check_status(0 ${native} build "${cases}/floatforeign.fn" --backend native
            --native "${input}" --native "${WORK}/header.c" -o foreign)
        check_status(0 "${WORK}/foreign")
    endforeach()
endfunction()
check_native_inputs()

check_status(0 "${COMPILER}" emit-native "${cases}/floatforeign.fn" -o main.o)
check_status(0 ${link} -std=c11 -O2 "${cases}/floatforeign.c" main.o "${RUNTIME}"
    -lm -pthread -o program)
check_status(0 "${WORK}/program")
check_evaluation(rawcopy "ok\n")
check_evaluation(layoutquery "ok\n")
check_evaluation(pointerops "ok\n")
check_evaluation(lateread
    "sum 111 11\ncall 1121 21\nlist 21 31\npair 31 41\ntarget 5 9\nmoved 506 9\nstep 12 9\n")
check_evaluation(unsafescope "")
check_evaluation(indexcheck "")
check_evaluation(guardframe "")
check_evaluation(wordfields "")
check_evaluation(hashfacts "")
check_evaluation(composedmask "")
check_evaluation(turnedhalf "")
check_listing(turnedhalf 3 3 "ror ")
check_evaluation(slotcompare "")
check_evaluation(storecheck "")
check_evaluation(dynamicfill "")
check_evaluation(fillfirst "")
check_listing(fillfirst 2 2 "memset")
check_evaluation(inlineexit "")
check_evaluation(wideregisters "")
function(check_wide_registers)
    check_status(0 "${COMPILER}" emit-native "${cases}/wideregisters.fn" -o wide.o)
    check_status(0 ${link} wide.o "${RUNTIME}" -lm -pthread -o wide)
    foreach(mode IN ITEMS unsigned signed)
        execute_process(COMMAND "${WORK}/wide" "${mode}" RESULT_VARIABLE status
            ERROR_VARIABLE trace OUTPUT_VARIABLE output TIMEOUT 10)
        if(mode STREQUAL "signed")
            set(pattern "i64 overflow.*main[.]signedOverflow .*main[.]main ")
        else()
            set(pattern "u64 overflow.*main[.]unsignedOverflow .*main[.]main ")
        endif()
        if(NOT status STREQUAL "1" OR output OR NOT trace MATCHES "${pattern}")
            message(FATAL_ERROR "incorrect ${mode} register trace: ${trace}")
        endif()
    endforeach()
endfunction()
check_wide_registers()
check_evaluation(inlinetail "")
check_places(inlinetail 3500)
function(check_inline_tail)
    set(source "${cases}/inlinetail.fn")
    check_status(0 "${COMPILER}" emit-native "${source}" -o tail.o)
    check_status(0 ${link} tail.o "${RUNTIME}" -lm -pthread -o tail)
    foreach(mode IN ITEMS tail long refill)
        execute_process(COMMAND "${WORK}/tail" "${mode}" RESULT_VARIABLE status
            ERROR_VARIABLE trace OUTPUT_VARIABLE output TIMEOUT 10)
        if(mode STREQUAL "refill")
            set(pattern "refill refused.*main[.]refill .*main[.]bump .*main[.]main ")
        elseif(mode STREQUAL "long")
            set(pattern "usize overflow.*main[.]long .*main[.]main ")
        else()
            set(pattern "usize overflow.*main[.]bump .*main[.]main ")
        endif()
        if(NOT status STREQUAL "1" OR output OR NOT trace MATCHES "${pattern}")
            message(FATAL_ERROR "incorrect unsafe tail trace for ${mode}: ${trace}")
        endif()
    endforeach()
    find_program(copy_text NAMES objcopy llvm-objcopy)
    if(copy_text)
        file(READ "${source}" wrapped)
        string(REPLACE "unsafe {\n        const next" "\n        const next" flat "${wrapped}")
        string(REPLACE "c.used += 1\n    }\n}\n\nfn hollow" "c.used += 1\n\n}\n\nfn hollow"
            flat "${flat}")
        if(flat STREQUAL wrapped)
            message(FATAL_ERROR "missing unsafe tail in bump")
        endif()
        foreach(form IN ITEMS wrapped flat)
            file(WRITE "${WORK}/counter.fn" "${${form}}")
            check_status(0 "${COMPILER}" emit-native "${WORK}/counter.fn" -o counter.o)
            check_status(0 "${copy_text}" -O binary --only-section=.text counter.o ${form}.bin)
        endforeach()
        check_status(0 "${CMAKE_COMMAND}" -E compare_files wrapped.bin flat.bin)
    endif()
endfunction()
check_inline_tail()
check_evaluation(calllive "")
check_evaluation(indexvariant "ok\n")
foreach(backend IN LISTS program_backends)
    check_status(0 "${CMAKE_COMMAND}" -E env "FOUNDATION_C_RUNTIME_ARCHIVE=${RUNTIME}"
        "FOUNDATION_C_COMPILER=${CC}" "${COMPILER}" build "${cases}/callbackaddr.fn"
        --backend "${backend}" --native "${CMAKE_CURRENT_LIST_DIR}/fixtures/native_systems.c"
        -o callback)
    check_status(0 "${WORK}/callback")
    check_status(0 "${CMAKE_COMMAND}" -E env "FOUNDATION_C_RUNTIME_ARCHIVE=${RUNTIME}"
        "FOUNDATION_C_COMPILER=${CC}" "${COMPILER}" build "${cases}/mixedcallback.fn"
        --backend "${backend}" --native "${cases}/mixedcallback.c" -o callback)
    check_status(0 "${WORK}/callback")
    check_status(0 "${CMAKE_COMMAND}" -E env "FOUNDATION_C_RUNTIME_ARCHIVE=${RUNTIME}"
        "FOUNDATION_C_COMPILER=${CC}" "${COMPILER}" build "${cases}/packedstack.fn"
        --backend "${backend}" --native "${cases}/packedstack.c" -o packed)
    check_status(0 "${WORK}/packed")
    check_status(0 "${CMAKE_COMMAND}" -E env "FOUNDATION_C_RUNTIME_ARCHIVE=${RUNTIME}"
        "FOUNDATION_C_COMPILER=${CC}" "${COMPILER}" build "${cases}/nativeheld.fn"
        --backend "${backend}" --native "${cases}/nativeheld.c" -o held)
    execute_process(COMMAND "${WORK}/held" RESULT_VARIABLE status
        ERROR_VARIABLE trace OUTPUT_VARIABLE output TIMEOUT 10)
    if(NOT status STREQUAL "0" OR trace OR
       NOT output STREQUAL "621\n6\n567\ntrue\n103\n103\n133\n55\n6\n6\n6\n9\n6\n")
        message(FATAL_ERROR "${backend}: native code that keeps a loan: ${output}${trace}")
    endif()
endforeach()
check_evaluation(threaddata "")
function(check_native_callbacks)
    set(driver "${CMAKE_COMMAND}" -E env "FOUNDATION_C_RUNTIME_ARCHIVE=${RUNTIME}"
        "FOUNDATION_C_COMPILER=${CC}" "${CMAKE_COMMAND}" "-DCOMPILER=${COMPILER}"
        "-DCC=${CC}" "-DBACKEND=forge")
    set(sample "${CMAKE_CURRENT_LIST_DIR}/cases/accept/c-callback")
    check_status(0 ${driver} "-DSOURCE=${sample}.fn" "-DEXPECTED=${sample}.out"
        "-DNATIVE=${CMAKE_CURRENT_LIST_DIR}/fixtures/c_callback.c"
        -P "${CMAKE_CURRENT_LIST_DIR}/assert-run-native-single.cmake")
    find_program(callback_pkg_config pkg-config)
    if(callback_pkg_config)
        execute_process(COMMAND "${callback_pkg_config}" --exists gio-2.0
            RESULT_VARIABLE gio_result)
        if(gio_result EQUAL 0)
            check_status(0 ${driver} "-DWORK=${WORK}/callback-glib"
                -P "${CMAKE_CURRENT_LIST_DIR}/assert-c-callback-glib.cmake")
        endif()
    endif()
endfunction()
check_native_callbacks()
check_evaluation(ignoredscalar "ok\n")
check_evaluation(ignoredvalue "ok\n")
check_evaluation(arraydrops "a2\na1\nb3\nb2\nb1\n")
check_evaluation(owner "hello\nhello\n")
check_evaluation(ownerstack "packet\n")
check_evaluation(fieldwrite "next\nnext\nabcd\n")
check_evaluation(fielddrop "left\nright\nleft\nleft\nright\nleft\n")
check_status(0 "${COMPILER}" emit-native "${cases}/nestedio.fn" -o main.o)
check_status(0 ${link} main.o "${RUNTIME}" -lm -pthread -o program)
execute_process(COMMAND "${WORK}/program" RESULT_VARIABLE status
    OUTPUT_VARIABLE output ERROR_VARIABLE trace TIMEOUT 10)
if(NOT status STREQUAL "0" OR output OR NOT trace STREQUAL "discardborrow")
    message(FATAL_ERROR "nested I/O result: ${status}, ${output}, ${trace}")
endif()
check_evaluation(tags "temporary\nguard\npositive\nguard\n")
check_evaluation(optioncall "")
check_evaluation(tagstack "")
check_arithmetic_panic(tagtrap "i32 overflow")
check_arithmetic_panic(fieldtrap "i32 overflow")
check_arithmetic_panic(fieldpairtrap "usize overflow")
check_evaluation(fold "")
check_arithmetic_panic(foldtrap "i32 overflow")
check_arithmetic_panic(foldzero "division by zero")
check_evaluation(rangeloops "other\none\nother\nother\nother\n")
check_listing(rangeloops 0 60 "jmp ")
check_arithmetic_panic(rangetrap "i32 overflow")
check_evaluation(liftedwords "")
check_evaluation(turnedloops "")
# Sixteen of them lead from the rounds that run several at a time to the single ones.
check_listing(turnedloops 0 36 "jmp ")
check_evaluation(roundlimits "")
check_listing(roundlimits 65 85 "jo ")
if(WITH_LLVM)
    # Only the function that reads the rounded float again calls C.
    check_status(0 "${COMPILER}" emit-llvm "${cases}/roundlimits.fn" -o roundlimits.ll)
    file(READ "${WORK}/roundlimits.ll" listing)
    string(REGEX MATCHALL "call double @trunc\\(" found "${listing}")
    list(LENGTH found count)
    if(NOT count EQUAL 1)
        message(FATAL_ERROR "roundlimits: LLVM calls trunc ${count} times")
    endif()
    # The function of std.math passes its value on, so no caller needs C here.
    check_status(0 "${COMPILER}" emit-llvm "${cases}/trunclimits.fn" -o trunclimits.ll)
    file(READ "${WORK}/trunclimits.ll" listing)
    string(REGEX MATCHALL "call double @(trunc|fdn_fn_std_math_Trunc)" found "${listing}")
    list(LENGTH found count)
    if(count GREATER 1)
        message(FATAL_ERROR "trunclimits: LLVM calls trunc ${count} times")
    endif()
endif()
check_evaluation(trunclimits "")
check_evaluation(answers "")
check_listing(answers 0 14 "set[a-z]+ ")
check_evaluation(textbyte "")
check_listing(textbyte 0 0 "string_byte_at")
check_evaluation(sumzero "")
check_evaluation(lateround "1335010\n")
check_evaluation(addressed "")
check_listing(addressed 1 9 "lea +0x[0-9a-f]+\\(%r[a-z0-9]+,%r[a-z0-9]+,8\\)")
check_evaluation(maskpicks "")
check_listing(maskpicks 1 20 "test +\\$0x1,")
check_evaluation(crowdedmasks "")
check_evaluation(keptrow "")
check_listing(keptrow 1 9 "lea +\\(%r[a-z0-9]+,%r[a-z0-9]+,8\\),")
check_evaluation(movedrow "")
check_evaluation(integerlanes "")
check_listing(integerlanes 1 80 "psadbw")
check_evaluation(shortlanes "")
check_evaluation(orderlanes "")
check_evaluation(leavelanes "")
check_evaluation(chosenlanes "")
check_evaluation(wrapsums "")
check_arithmetic_panic(fulltotal "i32 overflow")
check_evaluation(turns "")
if(CMAKE_HOST_SYSTEM_NAME STREQUAL "Linux")
    check_evaluation(guardedlanes "4724519698\n5331276994\n14222035671\n")
endif()
check_evaluation(packedloops "")
function(check_packed_panics)
    foreach(backend IN ITEMS forge c)
        check_status(0 "${CMAKE_COMMAND}" -E env "FOUNDATION_C_RUNTIME_ARCHIVE=${RUNTIME}"
            "FOUNDATION_C_COMPILER=${CC}" "${COMPILER}" build "${cases}/packedloops.fn"
            --backend "${backend}" -o program)
        foreach(place IN ITEMS limit:wordsUp:14:26 start:wordsUp:14:26 source:copyUp:19:41
                push:pushUp:54:26 pull:pullUp:59:35 row:rowFillUp:66:28
                scale:scaleUp:24:36)
            string(REGEX MATCH "^([a-z]+):([a-zA-Z]+):(.*)$" matched "${place}")
            set(mode "${CMAKE_MATCH_1}")
            set(pattern "main[.]${CMAKE_MATCH_2} .*fn:${CMAKE_MATCH_3}.*main[.]main ")
            set(pattern "index out of bounds.*${pattern}")
            execute_process(COMMAND "${WORK}/program" "${mode}" RESULT_VARIABLE status
                ERROR_VARIABLE trace OUTPUT_VARIABLE output TIMEOUT 10)
            if(NOT status STREQUAL "1" OR output OR NOT trace MATCHES "${pattern}")
                message(FATAL_ERROR "incorrect ${mode} loop (${backend}): ${status}, ${trace}")
            endif()
        endforeach()
    endforeach()
endfunction()
check_packed_panics()
check_evaluation(rowloops "106.75 13250811 5175606800\n5109304501938368 6396944596603680 8517833170831452 951814361000405\n")
check_listing(rowloops 1 60 "mulpd")
check_evaluation(besidelanes "4636218444374.2188\n10.875890267830085\n")
check_listing(besidelanes 1 4 "sqrtpd")
check_listing(besidelanes 8 95 "ymm")
check_listing(besidelanes 1 30 "mov +-0x[0-9a-f]+\\(%rbp\\),%r")
check_evaluation(besidefields "0.5\n12\n3.0413773287675516\n0.5\n1.3907063762841263\n22.19387054995201\n-0.046875\n0.0033915133948241305\n0.5\n3.4575574704207281\n18.416531022515926\n0.85645551913647655\n16.351438385889583\n0.5\n2.609375\n3.7934434460572013\n0.64234163935235744\n10.966275047306397\n1.5\n1.4779946541601929\n0.5\n8.3064446554810036\n3.264577994257496\n1.5\n2.3938872691724038\n2.4497903575503877\n-0.047253547291804546\n5.7187958332584437\n1.5\n2.8572597770891153\n2.8882331549073483\n0.6433104746209265\n6.1423706915754375\n2\n1.2941593907869531\n0.75729792427839948\n0.84293447291352297\n7.3296699262682674\n2\n2.2587129270552033\n0.5\n6.7041081635902051\n3.2643287362304307\n2\n2.8938797624786874\n0.79415939078695308 0.6322008546851422 0.5 0.25289991232664194 0.78802130243073609 1.0061439497455562\n0.7587129270552031 0.6945202806731634 1.5 0.24766354555810616 0.79144313937620714 0.0045436470723917302\n0.89387976247868739 -0.047254441849350085 2 1.7557862444065553 1.7520236898632005 0.47248085661854855\n")
check_listing(besidefields 6 60 "(add|sub|mul|sqrt)pd")
check_evaluation(floatcopies "3501\n24041.591826916454\n")
check_listing(floatcopies 0 32 "movaps +%xmm[0-9]+,%xmm")
check_listing(floatcopies 1 20 "(add|sub|mul)pd +-0x[0-9a-f]+\\(%rbp\\)")
# What a call into C borrows is only in its reach while it runs, but for a raw pointer.
check_evaluation(nativeloans "504\n5782\n")
check_listing(nativeloans 0 0 "cmpq? +%r[a-z0-9]+,-0x[0-9a-f]+\\(%rbp\\)")
check_evaluation(nativekept "true\n")
check_evaluation(samehome "499500 1000\n20 28617910 1897774983866343\n")
check_listing(samehome 1 140 "mov +%r[a-z0-9]*,%r")
check_evaluation(liftedwords "")
# Two of the loops stay functions of their own, and each of them stores in packs.
check_listing(liftedwords 36 1000 "vmovupd ")
check_evaluation(pushes "")
check_listing(pushes 0 17 "ud2")
check_evaluation(longfactor "")
check_listing(longfactor 0 12 "movabs")
check_evaluation(ownstack "")
check_listing(ownstack 7 7 "sub +[$]0x8[0-9a-f][0-9a-f],%rsp")
check_evaluation(ownstackwide "")
check_listing(ownstackwide 4 4 "sub +[$]0x8[0-9a-f][0-9a-f],%rsp")
check_listing(endlesscalls 3 3 "sub +[$]0x8[0-9a-f][0-9a-f],%rsp")
check_evaluation(joinedbits "")
check_listing(joinedbits 0 60 "and ")
check_evaluation(fixedmasks "")
check_listing(fixedmasks 16 20 "and ")
check_evaluation(widenedways "")
check_listing(widenedways 1 12 "cmov")
check_evaluation(betweenliterals "")
check_listing(betweenliterals 8 40 "cmov")
# The lower end is taken away, so nothing compares with it.
check_listing(betweenliterals 0 0 "cmp +[$]0x41,")
check_evaluation(raisedbits "")
check_listing(raisedbits 0 20 "shr ")
check_listing(raisedbits 40 200 "vmovupd ")
check_evaluation(naturalindex "")
check_listing(naturalindex 0 10 "movslq")
check_evaluation(constlist "")
check_listing(constlist 0 0 "fdn_alloc|fdn_dealloc|memory_allocate")
check_evaluation(tableloops "")
check_evaluation(resultflags "")
check_listing(resultflags 0 50 "test ")
check_evaluation(inlinedanswers "")
check_evaluation(innerroom "")
check_evaluation(vectorroom "")
check_evaluation(grouploops "15161009439890260871\n")
check_listing(grouploops 4 40 "vpcmpeqb")
check_listing(grouploops 1 45 "vmulpd")
check_evaluation(onwardcalls "2987567004\n")
check_evaluation(counterloops "7790228886493945429\n")
check_listing(counterloops 4 40 "vpsadbw")
check_listing(counterloops 2 40 "vsqrtpd")
# The factor of the product in a chain is loaded once.
check_listing(counterloops 1 1 "movabs.*0xff51afd7ed558ccd")
# CNT of sixteen bytes on ARM64
check_code(counterloops "[0-9a-f][0-9a-f]5[89ab]204e" --triple aarch64-unknown-linux-gnu)
# UMAX and MUL of four numbers on ARM64
check_code(grouploops "[0-9a-f][0-9a-f]6[4-7][ab][0-9a-f]6e" --triple aarch64-unknown-linux-gnu)
check_code(grouploops "[0-9a-f][0-9a-f]9[c-f][ab][0-9a-f]4e" --triple aarch64-unknown-linux-gnu)
# ADD of an index into X16, for one access alone. The accesses of a round to one list share a sum in
# another register.
check_count(grouploops 40 "[13579bdf]0[06][0-9a-f][0-3][0-9a-f]8b" --triple aarch64-unknown-linux-gnu)
check_count(packedloops 400 "[13579bdf]0[06][0-9a-f][0-3][0-9a-f]8b" --triple aarch64-unknown-linux-gnu)
check_evaluation(smalltotals "")
# PMADDWD for products of bytes and for sums of halves with a sign, PMULHW and PMULHUW for those of
# halves
check_listing(smalltotals 200 700 "vpmaddwd ")
check_listing(smalltotals 7 28 "vpmulhw ")
check_listing(smalltotals 3 14 "vpmulhuw ")
# SADALP and UADALP into lanes of 32 and of 64 bits, also behind SMULL2 and UMULL2
foreach(pattern IN ITEMS "6[89ab]604e" "6[89ab]a04e" "6[89ab]606e" "6[89ab]a06e"
        "c[0-3][23][0-9a-f]4e" "c[0-3][23][0-9a-f]6e" "c[0-3][67][0-9a-f]4e"
        "c[0-3][67][0-9a-f]6e")
    check_code(smalltotals "[0-9a-f][0-9a-f]${pattern}" --triple aarch64-unknown-linux-gnu)
endforeach()
function(check_total_panics)
    foreach(backend IN ITEMS forge c)
        check_status(0 "${CMAKE_COMMAND}" -E env "FOUNDATION_C_RUNTIME_ARCHIVE=${RUNTIME}"
            "FOUNDATION_C_COMPILER=${CC}" "${COMPILER}" build "${cases}/smalltotals.fn"
            --backend "${backend}" -o program)
        foreach(mode IN ITEMS returning rising short long limit head wrapped unsigned high
                past from late low deep top edge)
            set(pattern "i32 overflow.*main[.]shortsUp .*fn:21:39.*main[.]returning ")
            if(mode STREQUAL "rising")
                set(pattern "u64 overflow.*main[.]bytesUp .*fn:5:27.*main[.]rising ")
            elseif(mode STREQUAL "long")
                set(pattern "i32 overflow.*main[.]dotUp .*fn:73:9.*main[.]main ")
            elseif(mode STREQUAL "limit")
                set(pattern "index out of bounds.*main[.]partUp .*main[.]main ")
            elseif(mode STREQUAL "head")
                set(pattern "index out of bounds.*main[.]headUp .*main[.]main ")
            elseif(mode STREQUAL "wrapped")
                set(pattern "index out of bounds.*main[.]onceUp .*main[.]main ")
            elseif(mode STREQUAL "unsigned")
                set(pattern "u32 overflow.*main[.]pixelsUp .*main[.]main ")
            elseif(mode STREQUAL "high")
                set(pattern "i32 overflow.*main[.]highUp .*main[.]main ")
            elseif(mode STREQUAL "past" OR mode STREQUAL "from")
                set(pattern "index out of bounds.*main[.]${mode}Up .*main[.]main ")
            elseif(mode STREQUAL "late")
                set(pattern "index out of bounds.*main[.]onceUp .*main[.]main ")
            elseif(mode STREQUAL "low" OR mode STREQUAL "edge")
                set(pattern "i32 overflow.*main[.]${mode}Up .*main[.]main ")
            elseif(mode STREQUAL "deep")
                set(pattern "i64 overflow.*main[.]deepUp .*main[.]main ")
            elseif(mode STREQUAL "top")
                set(pattern "u32 overflow.*main[.]topUp .*main[.]main ")
            elseif(mode STREQUAL "short")
                set(pattern "index out of bounds.*main[.]dotUp .*fn:73:45.*main[.]main ")
            endif()
            execute_process(COMMAND "${WORK}/program" "${mode}" RESULT_VARIABLE status
                ERROR_VARIABLE trace OUTPUT_VARIABLE output TIMEOUT 10)
            if(NOT status STREQUAL "1" OR output OR NOT trace MATCHES "${pattern}")
                message(FATAL_ERROR "incorrect ${mode} total (${backend}): ${status}, ${trace}")
            endif()
        endforeach()
    endforeach()
endfunction()
check_total_panics()
check_evaluation(longtotals "")
function(check_long_total_panics)
    foreach(backend IN ITEMS forge c)
        check_status(0 "${CMAKE_COMMAND}" -E env "FOUNDATION_C_RUNTIME_ARCHIVE=${RUNTIME}"
            "FOUNDATION_C_COMPILER=${CC}" "${COMPILER}" build "${cases}/longtotals.fn"
            --backend "${backend}" -o program)
        foreach(mode IN ITEMS full least)
            execute_process(COMMAND "${WORK}/program" "${mode}" RESULT_VARIABLE status
                ERROR_VARIABLE trace OUTPUT_VARIABLE output TIMEOUT 10)
            if(NOT status STREQUAL "1" OR output OR
                    NOT trace MATCHES "i32 overflow.*main[.]shortsUp .*fn:9:27.*main[.]main ")
                message(FATAL_ERROR "incorrect ${mode} total (${backend}): ${status}, ${trace}")
            endif()
        endforeach()
    endforeach()
endfunction()
check_long_total_panics()
# ADDP of sixteen bytes joins the bits of a mask on ARM64.
check_code(vectorlife "[0-9a-f][0-9a-f]b[c-f][23][0-9a-f]4e" --triple aarch64-unknown-linux-gnu)
check_evaluation(vectorframe "")
check_evaluation(vectorcopy "")
check_evaluation(vectorsigned "")
check_evaluation(vectorjoined "")
check_evaluation(onecaller "")
check_evaluation(products "")
check_listing(products 0 65 "mov ")
check_evaluation(widedivisor "")
check_listing(widedivisor 0 0 "idiv ")
check_evaluation(literaldivisor "")
# movabs of the inverse of ten
check_code(literaldivisor "cdcccccccccccccc" --triple x86_64-unknown-linux-gnu)
check_evaluation(generic "generic\n")
check_evaluation(edgebody "selected\nother\n")
check_evaluation(edgecounter "")
check_evaluation(loopbounds "")
check_evaluation(edgestring "hello!\nother\n")
check_evaluation(edgeargs "")
check_evaluation(widebits "")
check_evaluation(arrayloans "left\nright\nleft\nright\nrightleft\nab\ncd\nx\nright\nleft-right\nq+r\nright\ndrop two\nend\ndrop three!\ndrop one\n")
check_evaluation(argorder "first\nsecond\nC2\nB0\nA1\nB0\n")
check_evaluation(stringargs "label\nlabel\nlabel\nanswer: 21\nanswer: 21\n")
check_status(0 "${COMPILER}" emit-native "${cases}/joinpanic.fn" -o main.o)
check_status(0 ${link} main.o "${RUNTIME}" -lm -pthread -o program)
execute_process(COMMAND "${WORK}/program" RESULT_VARIABLE status
    ERROR_VARIABLE diagnostic TIMEOUT 10)
if(NOT status STREQUAL "1" OR NOT diagnostic MATCHES "selected edge.*joinpanic.fn:2:")
    message(FATAL_ERROR "incorrect conditional panic: ${diagnostic}")
endif()
check_arithmetic_panic(widetrap "u64 overflow")
check_arithmetic_panic(shiftloss "i32 overflow")
check_arithmetic_panic(guardedshift "i32 overflow")
check_arithmetic_panic(badshift "shift count out of range")
check_arithmetic_panic(ushift "u64 overflow")
check_arithmetic_panic(ushiftcount "shift count out of range")
check_arithmetic_panic(negate "i32 overflow")
check_status(0 "${COMPILER}" emit-native "${cases}/skipcheck.fn" -o main.o)
check_status(0 ${link} main.o "${RUNTIME}" -lm -pthread -o program)
execute_process(COMMAND "${WORK}/program" RESULT_VARIABLE status
    ERROR_VARIABLE diagnostic TIMEOUT 10)
if(NOT status STREQUAL "1" OR NOT diagnostic MATCHES "index out of bounds.*skipcheck.fn:7:13")
    message(FATAL_ERROR "incorrect short-circuit bounds check: ${diagnostic}")
endif()
check_arithmetic_panic(divoverflow "i32 overflow")
check_arithmetic_panic(divzero "division by zero")
check_arithmetic_panic(remzero "remainder by zero")
check_native_program(bitops 0 "")
check_native_program(compare 0 "")
check_status(0 "${COMPILER}" emit-native "${cases}/badcompare.fn" -o main.o)
check_status(0 ${link} main.o "${RUNTIME}" -lm -pthread -o program)
execute_process(COMMAND "${WORK}/program" RESULT_VARIABLE status
    ERROR_VARIABLE diagnostic TIMEOUT 10)
if(NOT status STREQUAL "1" OR NOT diagnostic MATCHES "index out of bounds.*badcompare.fn:5:")
    message(FATAL_ERROR "incorrect comparison bounds check: ${diagnostic}")
endif()
check_native_program(recursive 120 "")
check_native_program(selfcalls 0 "")
# The body of a short function that calls itself lies once inside itself.
check_listing(selfcalls 2 4 "0x5a5a5a")
check_native_program(stack 87 "")
check_native_program(signed 9 "")
check_native_program(preserve 0 "60\n")
check_native_program(mutual 2 "")
check_native_program(array 1 "-9\n")
check_status(0 "${COMPILER}" emit-native "${cases}/panic.fn" -o main.o)
check_status(0 ${link} main.o "${RUNTIME}" -lm -pthread -o program)
execute_process(COMMAND "${WORK}/program" RESULT_VARIABLE status
    ERROR_VARIABLE diagnostic OUTPUT_VARIABLE output TIMEOUT 10)
if(NOT status STREQUAL "1" OR output OR
   NOT diagnostic MATCHES "foundation panic: échec.*main[.]check .*main[.]main ")
    message(FATAL_ERROR "incorrect explicit panic: ${diagnostic}")
endif()
check_status(0 "${COMPILER}" emit-native "${cases}/crowdedcall.fn" -o main.o)
check_status(0 ${link} main.o "${RUNTIME}" -lm -pthread -o program)
execute_process(COMMAND "${WORK}/program" RESULT_VARIABLE status
    ERROR_VARIABLE diagnostic OUTPUT_VARIABLE output TIMEOUT 10)
if(NOT status STREQUAL "1" OR output OR
   NOT diagnostic MATCHES "foundation panic: deep enough.*main[.]total .*main[.]total .*main[.]main ")
    message(FATAL_ERROR "incorrect trace through a call with much on the stack: ${diagnostic}")
endif()
check_native_program(control 34 "résultat\n")
check_native_program(effect 7 "side effect\n")

check_status(0 "${COMPILER}" emit-native "${cases}/trace.fn" -o main.o)
check_status(0 ${link} main.o "${RUNTIME}" -lm -pthread -o program)
execute_process(COMMAND "${WORK}/program" RESULT_VARIABLE status
    ERROR_VARIABLE trace OUTPUT_VARIABLE output TIMEOUT 10)
if(NOT status STREQUAL "1" OR output OR
   NOT trace MATCHES "i32 overflow.*main[.]product .*main[.]twice .*main[.]main ")
    message(FATAL_ERROR "incorrect nested call trace: ${trace}")
endif()
check_status(0 "${COMPILER}" emit-native "${cases}/guardtrap.fn" -o main.o)
check_status(0 ${link} main.o "${RUNTIME}" -lm -pthread -o program)
execute_process(COMMAND "${WORK}/program" RESULT_VARIABLE status
    ERROR_VARIABLE trace OUTPUT_VARIABLE output TIMEOUT 10)
if(NOT status STREQUAL "1" OR output OR
   NOT trace MATCHES "i32 overflow.*main[.]step .*main[.]adjust .*main[.]main ")
    message(FATAL_ERROR "incorrect guarded call trace: ${trace}")
endif()
check_status(0 "${COMPILER}" emit-native "${cases}/inlinetrap.fn" -o main.o)
check_status(0 ${link} main.o "${RUNTIME}" -lm -pthread -o program)
execute_process(COMMAND "${WORK}/program" RESULT_VARIABLE status
    ERROR_VARIABLE trace OUTPUT_VARIABLE output TIMEOUT 10)
if(NOT status STREQUAL "1" OR output OR
   NOT trace MATCHES "usize overflow.*main[.]update .*inlinetrap[.]fn:11:16.*main[.]main ")
    message(FATAL_ERROR "incorrect inline call trace: ${trace}")
endif()
foreach(name IN ITEMS add sub mul unused)
    set(source "${cases}/${name}.fn")
    check_status(0 "${COMPILER}" emit-native "${source}" -o main.o)
    check_status(0 ${link} main.o "${RUNTIME}" -lm -pthread -o program)
    execute_process(COMMAND "${WORK}/program" RESULT_VARIABLE status
        ERROR_VARIABLE trace OUTPUT_VARIABLE output TIMEOUT 10)
    if(NOT status STREQUAL "1" OR output OR
       NOT trace MATCHES "foundation panic: arithmetic error: i32 overflow" OR
       NOT trace MATCHES "main.main .*${name}[.]fn:3:[0-9]+")
        message(FATAL_ERROR "${name}: incorrect overflow diagnostic: ${trace}")
    endif()
endforeach()
foreach(name IN ITEMS loop live bounds read scale underflow partial skips short overrun mask wide wrap)
    set(source "${cases}/${name}.fn")
    check_status(0 "${COMPILER}" emit-native "${source}" -o main.o)
    check_status(0 ${link} main.o "${RUNTIME}" -lm -pthread -o program)
    execute_process(COMMAND "${WORK}/program" RESULT_VARIABLE status
        ERROR_VARIABLE trace OUTPUT_VARIABLE output TIMEOUT 10)
    if(name MATCHES "^(loop|live|partial|skips|short|mask|wide)$")
        set(expected "42\n")
        if(name STREQUAL "live")
            set(expected "15\n59\n")
        elseif(name STREQUAL "partial")
            set(expected "3\n11\n4\n")
        elseif(name STREQUAL "skips")
            set(expected "13\n3\n")
        elseif(name STREQUAL "short")
            set(expected "41\n5\n")
        elseif(name STREQUAL "mask")
            set(expected "173\n256\n")
        elseif(name STREQUAL "wide")
            set(expected "2147483648\n")
        endif()
        if(NOT status STREQUAL "0" OR trace OR NOT output STREQUAL expected)
            message(FATAL_ERROR "${name}: incorrect output: ${output} ${trace}")
        endif()
    else()
        set(message "usize overflow")
        if(name MATCHES "^(bounds|read|overrun)$")
            set(message "index out of bounds")
        endif()
        if(NOT status STREQUAL "1" OR output OR NOT trace MATCHES "${message}" OR
           NOT trace MATCHES "main[.]main .*${name}[.]fn:[0-9]+:[0-9]+")
            message(FATAL_ERROR "${name}: incorrect diagnostic: ${trace}")
        endif()
    endif()
endforeach()
function(check_bounds name expected diagnostic)
    check_status(0 "${COMPILER}" emit-native "${cases}/${name}.fn" -o main.o)
    check_status(0 ${link} main.o "${RUNTIME}" -lm -pthread -o program)
    execute_process(COMMAND "${WORK}/program" RESULT_VARIABLE status
        ERROR_VARIABLE trace OUTPUT_VARIABLE output TIMEOUT 10)
    if(NOT output STREQUAL expected)
        message(FATAL_ERROR "${name}: incorrect output: ${output}")
    endif()
    if(diagnostic STREQUAL "")
        if(NOT status STREQUAL "0" OR trace)
            message(FATAL_ERROR "${name}: unexpected failure: ${trace}")
        endif()
    elseif(NOT status STREQUAL "1" OR NOT trace MATCHES "${diagnostic}" OR
           NOT trace MATCHES "main[.]main .*${name}[.]fn:[0-9]+:[0-9]+")
        message(FATAL_ERROR "${name}: incorrect diagnostic: ${trace}")
    endif()
endfunction()
function(check_fitting_sums)
    check_evaluation(sumsfit
        "0\n1007\n18446744073709551615\n0\n18446744073709551615\n0\n18446744073709551615\n")
    check_listing(sumsfit 1 2
        "movb +\\$0x7,[^\n]*\n[^\n]*add +\\$0x1,[^\n]*\n[^\n]*cmp ")
    check_status(0 "${COMPILER}" emit-native "${cases}/sumsfit.fn" -o sums.o)
    check_status(0 ${link} sums.o "${RUNTIME}" -lm -pthread -o sums)
    foreach(case add:38:5 take:44:5 twice:52:5)
        string(REGEX MATCH "^([a-z]+):(.*)" case "${case}")
        set(mode "${CMAKE_MATCH_1}")
        set(place "${CMAKE_MATCH_2}")
        execute_process(COMMAND "${WORK}/sums" "${mode}" RESULT_VARIABLE status
            ERROR_VARIABLE trace OUTPUT_VARIABLE output TIMEOUT 10)
        if(NOT status STREQUAL "1" OR output OR NOT trace MATCHES
           "u64 overflow.*sumsfit.fn:${place}")
            message(FATAL_ERROR "sumsfit ${mode}: ${status}, ${output}, ${trace}")
        endif()
    endforeach()
endfunction()
function(check_least_length)
    check_evaluation(leastlength "")
    check_listing(leastlength 0 36 "j(ae|be) ")
    check_status(0 "${COMPILER}" emit-native "${cases}/leastlength.fn" -o length.o)
    check_status(0 ${link} length.o "${RUNTIME}" -lm -pthread -o length)
    check_status(0 "${WORK}/length" exact)
    foreach(case above:32:29 beyond:39:18 other:44:18 empty:49:18 moved:55:18 joined:62:18
            forward:66:44 shrinking:74:29 largest:83:18)
        string(REGEX MATCH "^([a-z]+):(.*)" case "${case}")
        set(mode "${CMAKE_MATCH_1}")
        set(place "${CMAKE_MATCH_2}")
        execute_process(COMMAND "${WORK}/length" "${mode}" RESULT_VARIABLE status
            ERROR_VARIABLE trace OUTPUT_VARIABLE output TIMEOUT 10)
        if(NOT status STREQUAL "1" OR output OR NOT trace MATCHES
           "index out of bounds.*leastlength.fn:${place}")
            message(FATAL_ERROR "missing bounds check in ${mode}: ${status}: ${trace}")
        endif()
    endforeach()
endfunction()
# A length that reached a number covers every index below it, and no other one.
function(check_filled_length)
    check_listing(filledlength 0 72 "j(ae|be) ")
    check_status(0 "${COMPILER}" emit-native "${cases}/filledlength.fn" -o filled.o)
    check_status(0 ${link} filled.o "${RUNTIME}" -lm -pthread -o filled)
    check_status(0 "${WORK}/filled" exact)
    foreach(case beyond:31:20 shorter:43:20 removed:56:20 moved:69:20 last:77:9)
        string(REGEX MATCH "^([a-z]+):(.*)" case "${case}")
        set(mode "${CMAKE_MATCH_1}")
        set(place "${CMAKE_MATCH_2}")
        execute_process(COMMAND "${WORK}/filled" "${mode}" RESULT_VARIABLE status
            ERROR_VARIABLE trace OUTPUT_VARIABLE output TIMEOUT 10)
        if(NOT status STREQUAL "1" OR output OR NOT trace MATCHES
           "index out of bounds.*filledlength.fn:${place}")
            message(FATAL_ERROR "missing bounds check in ${mode}: ${status}: ${trace}")
        endif()
    endforeach()
endfunction()
# An index that only falls is tested once, in front of its loop.
function(check_falling_index)
    check_evaluation(turnback "87654321\n12654378\n12345678\n12345678\n")
    check_listing(turnback 0 0 "cmp +[$]0x8,%r[^\n]*\n[^\n]*jae[^\n]*\n[^\n]*mov +-0x[0-9a-f]+\\(%rbp,%r")
    check_status(0 "${COMPILER}" emit-native "${cases}/turnback.fn" -o turnback.o)
    check_status(0 ${link} turnback.o "${RUNTIME}" -lm -pthread -o turnback)
    execute_process(COMMAND "${WORK}/turnback" beyond RESULT_VARIABLE status
        ERROR_VARIABLE trace OUTPUT_VARIABLE output TIMEOUT 10)
    if(NOT status STREQUAL "1" OR output OR NOT trace MATCHES
       "index out of bounds.*turnback.fn:10:24")
        message(FATAL_ERROR "missing bounds check of a falling index: ${status}: ${trace}")
    endif()
endfunction()
function(check_joined_bytes)
    # The numbers with the highest byte first are read at once and turned around.
    check_listing(bytesjoined 3 6 "bswap")
    check_status(0 "${COMPILER}" emit-native "${cases}/bytesjoined.fn" -o joined.o)
    check_status(0 ${link} joined.o "${RUNTIME}" -lm -pthread -o joined)
    foreach(case one:20:23 one,two:14:54)
        string(REGEX MATCH "^([a-z,]+):(.*)" case "${case}")
        string(REPLACE "," ";" arguments "${CMAKE_MATCH_1}")
        set(place "${CMAKE_MATCH_2}")
        execute_process(COMMAND "${WORK}/joined" ${arguments} RESULT_VARIABLE status
            ERROR_VARIABLE trace OUTPUT_VARIABLE output TIMEOUT 10)
        if(NOT status STREQUAL "1" OR output OR NOT trace MATCHES
           "index out of bounds.*bytesjoined.fn:${place}")
            message(FATAL_ERROR "missing bounds check for ${arguments}: ${status}: ${trace}")
        endif()
    endforeach()
endfunction()
check_fitting_sums()
check_least_length()
check_filled_length()
check_evaluation(bytesjoined "2193091617 9419256773598757109 569161602 46978\n2193078049 2193031201 2181688353 553760642\n3070304598 13186857839513105706 1445003703 439\n3070296406 3070296150 3070828886 1442906551\n16864907 72434227252374111 2337669377 257\n16843147 16842891 17389195 2332098817\n16878528 72492729877815188 3230335233 257\n16843200 16842944 17402816 3221291265\n")
check_joined_bytes()
# A program that stops in each of these ways, given as the argument and the place.
function(check_stops name diagnostic)
    check_status(0 "${COMPILER}" emit-native "${cases}/${name}.fn" -o stops.o)
    check_status(0 ${link} stops.o "${RUNTIME}" -lm -pthread -o stops)
    foreach(case ${ARGN})
        string(REGEX MATCH "^([a-z]+):(.*)" case "${case}")
        set(mode "${CMAKE_MATCH_1}")
        set(place "${CMAKE_MATCH_2}")
        execute_process(COMMAND "${WORK}/stops" "${mode}" RESULT_VARIABLE status
            ERROR_VARIABLE trace OUTPUT_VARIABLE output TIMEOUT 10)
        if(NOT status STREQUAL "1" OR output OR NOT trace MATCHES "main[.]${mode} " OR
           NOT trace MATCHES "${diagnostic}.*${name}[.]fn:${place}[)]")
            message(FATAL_ERROR "missing check in ${name} ${mode}: ${status}: ${trace}")
        endif()
    endforeach()
endfunction()
check_evaluation(namehash "")
check_listing(namehash 0 7 "fffe6d027a")
check_stops(namehash "u64 overflow" wide:3:36 word:3:36 choice:3:36 taken:3:36 literal:3:36
    otherwise:3:36 joined:81:17)
check_evaluation(choicefit "")
check_listing(choicefit 0 10 "cmp +[$]0xa,")
check_evaluation(choiceindex "")
check_stops(choiceindex "index out of bounds" first:12:30 second:27:30 literal:42:30
    extended:54:30)
check_evaluation(endloops "")
check_listing(endloops 0 23 "ud2")
check_evaluation(loopends "")
check_stops(loopends "index out of bounds" moved:9:29 shrunk:21:29 other:33:29 beyond:44:29
    opposite:55:29 reached:66:29 joined:79:29 exchanged:92:29 halved:104:29 signed:117:29
    numbered:128:29 tabled:140:21)
check_evaluation(loophead "")
check_bounds(variantbounds "" "index out of bounds.*variantbounds.fn:7:27")
check_bounds(guarded "24\n" "")
check_bounds(constant "8\n" "")
check_bounds(mutable "9\n" "")
check_bounds(offset "" "usize overflow")
check_bounds(offsetunder "" "usize overflow")
check_bounds(offsetwrite "" "index out of bounds")
check_bounds(intermediate "" "usize overflow")
check_bounds(reassign "" "index out of bounds")
check_bounds(join "" "index out of bounds")
check_bounds(wordtrap "" "u32 overflow")
check_bounds(narrowtrap "" "i8 overflow")
check_bounds(fixedtrap "" "i32 overflow")
check_bounds(sibling "" "index out of bounds")
check_bounds(repeat "" "index out of bounds")
check_bounds(smaller "" "index out of bounds")
check_bounds(backedge "" "index out of bounds")
check_falling_index()
check_bounds(earlytrap "" "u64 overflow.*main[.]doubled.*main[.]between")
check_bounds(besides "" "index out of bounds")
check_bounds(overwrite "" "usize overflow")
# A function that never stops calling itself runs out of stack. The test sets how much there is,
# because without a limit the end is gigabytes away.
check_status(0 "${COMPILER}" emit-native "${cases}/endlesscalls.fn" -o main.o)
check_status(0 ${link} main.o "${RUNTIME}" -lm -pthread -o program)
foreach(mode "" "one" "one;two")
    execute_process(COMMAND sh -c "ulimit -s 8192 && exec \"$@\"" sh "${WORK}/program" ${mode}
        RESULT_VARIABLE status OUTPUT_QUIET ERROR_VARIABLE trace TIMEOUT 30)
    # A sanitizer catches the signal first and has a message of its own.
    if(NOT "${status} ${trace}" MATCHES "^1 foundation panic: stack is used up|Sanitizer: stack-overflow")
        message(FATAL_ERROR "endlesscalls ${mode}: expected the end of the stack, got ${status}")
    endif()
endforeach()
endif()

if(NOT PART OR PART EQUAL 1)
function(check_native_exports)
    find_program(objcopy NAMES objcopy REQUIRED)
    find_program(readelf NAMES readelf REQUIRED)
    check_status(0 "${COMPILER}" emit-native "${cases}/exportfunctions.fn" -o exports.o)
    execute_process(COMMAND "${CMAKE_COMMAND}" -E env LC_ALL=C "${readelf}" -WrsS exports.o
        WORKING_DIRECTORY "${WORK}" RESULT_VARIABLE status OUTPUT_VARIABLE elf TIMEOUT 10)
    if(NOT status STREQUAL "0" OR NOT elf MATCHES "[.]text +PROGBITS +[0-9a-f]+ +([0-9a-f]+)")
        message(FATAL_ERROR "missing native text section: ${elf}")
    endif()
    set(text_offset "0x${CMAKE_MATCH_1}")
    set(expected main exported_add exported_adjust exported_sum exported_measure exported_message)
    string(REGEX MATCHALL "[0-9a-f]+ +[0-9]+ +FUNC +GLOBAL +DEFAULT +1 +[a-zA-Z0-9_]+"
        definitions "${elf}")
    set(next 0)
    foreach(row IN LISTS definitions)
        string(REGEX MATCH "^([0-9a-f]+) +([0-9]+) +FUNC +GLOBAL +DEFAULT +1 +(.+)$" match "${row}")
        math(EXPR offset "0x${CMAKE_MATCH_1}")
        set(size "${CMAKE_MATCH_2}")
        set(name "${CMAKE_MATCH_3}")
        list(FIND expected "${name}" index)
        if(index LESS 0 OR NOT offset EQUAL next OR size LESS 2)
            message(FATAL_ERROR "unexpected export or extent: ${row} in ${elf}")
        endif()
        list(REMOVE_ITEM expected "${name}")
        math(EXPR next "${offset} + ${size}")
        if(NOT host_processor STREQUAL "x86_64")
            continue()
        endif()
        math(EXPR start "${text_offset} + ${offset}")
        file(READ "${WORK}/exports.o" body OFFSET ${start} LIMIT ${size} HEX)
        # An empty main needs no frame: xor eax, eax and ret are its whole body. The place of
        # the call in a wrapper follows the code, and the table of returns finds it.
        set(shape "31c0c3$")
        if(NOT name STREQUAL "main")
            set(shape "e8.*c9c3..")
        endif()
        if(NOT body MATCHES "${shape}" OR body MATCHES "0f1f80")
            message(FATAL_ERROR "${name} does not look like ${shape}: ${row} ${body}")
        endif()
    endforeach()
    set(boundaries 0)
    if(host_processor STREQUAL "x86_64")
        string(REGEX MATCHALL "R_X86_64_PLT32 +[0-9a-f]+ +fdn_frame_enter_native " entries "${elf}")
        list(LENGTH entries boundaries)
    endif()
    if(expected OR boundaries)
        message(FATAL_ERROR "missing native wrappers or a frame linked by one: ${elf}")
    endif()
    # The body of a function stands after the wrappers, which only call it.
    string(REGEX MATCHALL
        "[0-9a-f]+ +[0-9a-f]+ +R_(X86_64_PLT32|AARCH64_CALL26) +[0-9a-f]+ +check_export_frame "
        probes "${elf}")
    if(NOT probes)
        message(FATAL_ERROR "missing body: ${elf}")
    endif()
    foreach(probe IN LISTS probes)
        string(REGEX MATCH "^[0-9a-f]+" place "${probe}")
        math(EXPR place "0x${place}")
        if(place LESS next)
            message(FATAL_ERROR "a wrapper holds a body: ${elf}")
        endif()
    endforeach()
    check_status(0 "${objcopy}" --redefine-sym main=foundation_entry exports.o caller.o)
    check_status(0 ${link} -std=c11 -O2 "-I${CMAKE_CURRENT_LIST_DIR}/../runtime/include"
        "${cases}/exportfunctions.c" caller.o "${RUNTIME}" -lm -pthread -o caller)
    check_status(0 "${WORK}/caller")
    check_status(0 "${COMPILER}" emit-native "${cases}/exportresult.fn" -o result.o)
    check_status(0 "${objcopy}" --redefine-sym main=foundation_entry result.o result-entry.o)
    check_status(0 ${link} -std=c11 -O2 -DCHECK_EXPORTS "${cases}/exportresult.c"
        result-entry.o "${RUNTIME}" -lm -pthread -o result-caller)
    check_status(0 "${WORK}/result-caller")
    check_status(0 "${COMPILER}" emit-native "${cases}/deepframe.fn" -o deepframe.o)
    check_status(0 ${link} -std=c11 -O2 "${cases}/deepframe.c" deepframe.o "${RUNTIME}"
        -lm -pthread -o deepframe)
    check_status(0 "${WORK}/deepframe")
endfunction()
check_native_exports()

function(check_native_data)
    set(samples "${CMAKE_CURRENT_LIST_DIR}/cases/accept")
    check_status(0 "${COMPILER}" emit-native "${samples}/c-data-header.fn" -o data-header.o)
    check_status(0 ${link} -std=c11 -O2 -Wall -Wextra -Werror -Wl,--wrap=main
        -Wl,--fatal-warnings "${cases}/data.c" data-header.o "${RUNTIME}" -lm -pthread -o data-caller)
    check_status(0 "${WORK}/data-caller")
    check_native_program(exports 0 "")
    set(cases "${samples}")
    file(READ "${samples}/c-data-symbols.out" expected)
    check_native_program(c-data-symbols 0 "${expected}")
    check_status(0 "${COMPILER}" emit-native "${samples}/c-union-bitfield.fn" -o bits.o)
    check_status(0 ${link} -std=c11 -O2 "${CMAKE_CURRENT_LIST_DIR}/fixtures/c_union_bitfield.c"
        bits.o "${RUNTIME}" -lm -pthread -o bits)
    file(READ "${samples}/c-union-bitfield.out" expected)
    execute_process(COMMAND "${WORK}/bits" RESULT_VARIABLE status
        ERROR_VARIABLE errors OUTPUT_VARIABLE output TIMEOUT 10)
    if(NOT status STREQUAL "0" OR NOT output STREQUAL expected OR errors)
        message(FATAL_ERROR "union and bitfield ABI: ${status}, ${output}, ${errors}")
    endif()
endfunction()
check_native_data()

check_status(0 "${CMAKE_COMMAND}" -E env "FOUNDATION_C_RUNTIME_ARCHIVE=${RUNTIME}"
    "FOUNDATION_C_COMPILER=${CC}" "${COMPILER}" build "${cases}/exports.fn"
    --backend c -o program)
check_status(0 "${WORK}/program")
file(SHA256 "${WORK}/main.o" before)
function(check_native_rejection name code)
    execute_process(COMMAND "${COMPILER}" emit-native "${cases}/${name}.fn" -o main.o
        WORKING_DIRECTORY "${WORK}" RESULT_VARIABLE status ERROR_VARIABLE errors TIMEOUT 30)
    file(SHA256 "${WORK}/main.o" current)
    if(NOT status STREQUAL "1" OR NOT errors MATCHES "${code}" OR NOT current STREQUAL before)
        message(FATAL_ERROR "${name}: expected ${code} without replacing the object: ${errors}")
    endif()
endfunction()
function(check_processor_levels)
    set(x86_options --triple x86_64-unknown-linux-gnu)
    set(arm_options --triple aarch64-unknown-linux-gnu)
    set(source "${cases}/floatforeign.fn")
    foreach(target IN ITEMS x86 arm)
        check_status(0 "${COMPILER}" emit-native "${source}" -o plain.o ${${target}_options})
        foreach(cpu IN ITEMS generic x86-64 x86-64-v3 native no-such-cpu)
            file(REMOVE "${WORK}/level.o")
            execute_process(COMMAND "${COMPILER}" emit-native "${source}" -o level.o
                ${${target}_options} --cpu "${cpu}"
                WORKING_DIRECTORY "${WORK}" RESULT_VARIABLE status ERROR_VARIABLE errors TIMEOUT 30)
            if(cpu STREQUAL "generic" OR (target STREQUAL "x86" AND cpu MATCHES "^x86"))
                if(NOT status STREQUAL "0" OR errors)
                    message(FATAL_ERROR "${target} ${cpu}: ${status}, ${errors}")
                endif()
                # The level with AVX writes even single floats in the newer form, checked below.
                if(NOT cpu STREQUAL "x86-64-v3")
                    check_status(0 "${CMAKE_COMMAND}" -E compare_files plain.o level.o)
                endif()
            elseif(NOT status STREQUAL "1" OR NOT errors MATCHES "FDN8006.*${cpu}" OR
                   EXISTS "${WORK}/level.o")
                message(FATAL_ERROR "${target} ${cpu}: expected FDN8006: ${status}, ${errors}")
            endif()
        endforeach()
    endforeach()
    execute_process(COMMAND "${COMPILER}" emit-native "${source}" -o level.o ${x86_options}
        --cpu x86-64-v3 --features +avx2
        WORKING_DIRECTORY "${WORK}" RESULT_VARIABLE status ERROR_VARIABLE errors TIMEOUT 30)
    if(NOT status STREQUAL "1" OR NOT errors MATCHES "FDN8007" OR EXISTS "${WORK}/level.o")
        message(FATAL_ERROR "expected FDN8007: ${status}, ${errors}")
    endif()
endfunction()
check_processor_levels()

# A program for AVX2 has only instructions of AVX, and a function with a wide register clears the
# upper halves right before it calls or returns. The instructions are counted, not the functions,
# because small functions are written in place.
function(check_wide_code name most)
    find_program(objdump NAMES objdump REQUIRED)
    check_status(0 "${COMPILER}" emit-native "${cases}/${name}.fn" -o wide.o
        --triple x86_64-unknown-linux-gnu --cpu x86-64-v3)
    execute_process(COMMAND "${objdump}" -d --no-show-raw-insn wide.o WORKING_DIRECTORY "${WORK}"
        RESULT_VARIABLE status OUTPUT_VARIABLE text TIMEOUT 30)
    string(REGEX MATCHALL "\t[a-z][^\n]*" lines "${text}")
    set(wide 0)
    set(open FALSE)
    set(last "")
    foreach(line IN LISTS lines)
        set(before "${last}")
        set(last "${line}")
        if(line MATCHES "^\tv")
            math(EXPR wide "${wide} + 1")
        endif()
        # Behind a function stand its tables, which are no code.
        if(line MATCHES "^\tmov +%rsp,%rbp" AND before MATCHES "^\tpush +%rbp")
            set(open TRUE)
            set(old "")
            set(bare "")
            set(rows FALSE)
        elseif(NOT open)
            continue()
        elseif(line MATCHES "%[xy]mm" AND NOT line MATCHES "^\tv")
            set(old "${line}")
        elseif(line MATCHES "^\t(call|ret)" AND NOT before MATCHES "^\tvzeroupper")
            set(bare "${line}")
        elseif(line MATCHES "^\tud2")
            set(open FALSE)
        endif()
        if(line MATCHES "%ymm")
            set(rows TRUE)
        endif()
        if(line MATCHES "^\tret")
            set(open FALSE)
            # Only 32 bytes leave something in the upper halves.
            if(old OR (rows AND bare))
                message(FATAL_ERROR "${name}: code for AVX2 with${old}${bare}")
            endif()
        endif()
    endforeach()
    foreach(instruction IN LISTS ARGN)
        if(NOT text MATCHES "\t${instruction} ")
            message(FATAL_ERROR "${name}: no ${instruction} in AVX code")
        endif()
    endforeach()
    if(wide LESS most)
        message(FATAL_ERROR "${name}: ${wide} instructions of AVX")
    endif()
endfunction()
# Fail in the same place with and without registers of 256 bits.
function(check_wide_traces name count)
    set(level "")
    foreach(form IN ITEMS plain wide)
        check_status(0 "${CMAKE_COMMAND}" -E env "FOUNDATION_C_RUNTIME_ARCHIVE=${RUNTIME}"
            "FOUNDATION_C_COMPILER=${CC}" "${COMPILER}" build "${cases}/${name}.fn"
            --backend forge ${level} -o ${name}-${form})
        set(level --cpu x86-64-v3)
    endforeach()
    set(args "")
    foreach(mode RANGE 1 ${count})
        list(APPEND args x)
        foreach(form IN ITEMS plain wide)
            execute_process(COMMAND "${WORK}/${name}-${form}" ${args} RESULT_VARIABLE status
                ERROR_VARIABLE ${form} TIMEOUT 10)
            if(NOT status STREQUAL "1" OR NOT ${form} MATCHES "^foundation panic: ")
                message(FATAL_ERROR "${name} ${form} ${args}: ${status}, ${${form}}")
            endif()
        endforeach()
        if(NOT plain STREQUAL wide)
            message(FATAL_ERROR "${name} with AVX2 ${args}: ${wide}, not ${plain}")
        endif()
    endforeach()
endfunction()
function(check_wide_vectors)
    if(NOT host_processor STREQUAL "x86_64")
        return()
    endif()
    check_wide_code(floatforeign 10 vmovsd vmovq)
    check_wide_code(vectors 500)
    check_wide_code(vectorlife 1500 vpabsd vpmovsxdq popcnt tzcnt vpermd)
    # Copies of records go away beside vectors that are rounded.
    check_listing(vectorframe 100 360 "\\(%rbp" --triple x86_64-unknown-linux-gnu --cpu x86-64-v3)
    # A vector that is read whole is not copied word by word.
    check_listing(vectorcopy 0 8 "mov +%r[a-z0-9]+,-0x[0-9a-f]+\\(%rbp\\)"
        --triple x86_64-unknown-linux-gnu --cpu x86-64-v3)
    # Cells of a table have one test for their signs, and only the code for negative ones
    # extends them. Integers that can be negative keep the test of their sizes, and so do those
    # with a rare way that does not fail or too much code before the last cell.
    set(level --triple x86_64-unknown-linux-gnu --cpu x86-64-v3)
    # Each copy of the body of total has one conversion with its test right behind it, and four
    # reads in the code for negative cells.
    check_listing(vectorcells 1 4 "vcvttpd2dq[^\n]*\n[^\n]*vmovmskps" ${level})
    check_listing(vectorcells 4 16 "movslq +-0x" ${level})
    check_listing(vectorsigned 0 0 "vcvttpd2dq[^\n]*\n[^\n]*vmovmskps" ${level})
    check_listing(vectorsigned 0 0 "movslq +-0x" ${level})
    # One conversion for each function with four prices, all of them with one test. The two that do
    # nothing but read the integers one by one could hold them with 32 bits, but a vector beside
    # them in the frame has an alignment of its own, so nothing says who reads the array.
    check_listing(vectorrows 7 7 "vcvttpd2dq[^\n]*\n[^\n]*vmovmskps" ${level})
    check_listing(vectorrows 0 8 "movslq +-0x" ${level})
    # Numbers for a vector are joined in registers, four at once.
    check_listing(vectorjoined 7 24 "vinsertf128" ${level})
    check_listing(vectorjoined 2 24 "vpinsrq" ${level})
    file(STRINGS /proc/cpuinfo flags REGEX "^flags.* avx2( |$)" LIMIT_COUNT 1)
    if(NOT flags)
        return()
    endif()
    set(names vectors vectorlife vectorpanic vectorroom grouploops counterloops countones smalltotals longtotals
        vectorcopy vectorframe vectorcells vectorsigned vectorrows vectorjoined)
    foreach(type IN LISTS vector_types)
        list(APPEND names shapes-${type})
    endforeach()
    foreach(name IN LISTS names)
        set(source "${cases}/${name}.fn")
        if(name MATCHES "^shapes-")
            set(source "${WORK}/${name}.fn")
        endif()
        check_status(0 "${CMAKE_COMMAND}" -E env "FOUNDATION_C_RUNTIME_ARCHIVE=${RUNTIME}"
            "FOUNDATION_C_COMPILER=${CC}" "${COMPILER}" build "${source}"
            --backend forge --cpu x86-64-v3 -o ${name})
        execute_process(COMMAND "${WORK}/${name}" RESULT_VARIABLE status
            OUTPUT_VARIABLE output ERROR_VARIABLE trace TIMEOUT 10)
        if(NOT status STREQUAL "0" OR trace OR NOT output MATCHES "^(ok\n|15161009439890260871\n|7790228886493945429\n)?$")
            message(FATAL_ERROR "${name} with AVX2: ${status}, ${output}, ${trace}")
        endif()
    endforeach()
    set(args "")
    foreach(reason IN ITEMS shuffle shuffle lane lane lane lane)
        list(APPEND args x)
        execute_process(COMMAND "${WORK}/vectorpanic" ${args} RESULT_VARIABLE status
            ERROR_VARIABLE trace TIMEOUT 10)
        if(NOT status STREQUAL "1" OR NOT trace MATCHES "^foundation panic: simd: ${reason} ")
            message(FATAL_ERROR "vectorpanic with AVX2 ${args}: ${status}, ${trace}")
        endif()
    endforeach()
    check_wide_traces(vectorcells 10)
    check_wide_traces(vectorrows 2)
endfunction()
# A program with every operation of every shape of Vector.
include("${CMAKE_CURRENT_LIST_DIR}/native/vectorshapes.cmake")
set(vector_types u8 i8 u16 i16 u32 i32 u64 i64 f32 f64)
function(check_vector_shapes)
    set(cases "${WORK}")
    foreach(type IN LISTS vector_types)
        write_vector_shapes("${WORK}/shapes-${type}.fn" ${type})
        check_evaluation(shapes-${type} "ok\n")
    endforeach()
endfunction()
check_vector_shapes()
# A function with vectors of 32 bytes has a body for processors with AVX2 and one for the others,
# which this processor runs only when the program is told that it lacks the registers.
function(check_narrow_vectors)
    if(NOT host_processor STREQUAL "x86_64" OR WIN32 OR APPLE)
        return()
    endif()
    file(WRITE "${WORK}/narrow.c" "#include <unistd.h>
extern unsigned char fdn_processor_wide;
__attribute__((constructor)) static void narrow(void) { fdn_processor_wide = 0; }
__attribute__((destructor)) static void check(void) { if (fdn_processor_wide) _exit(3); }
")
    set(names vectors vectorlife vectorroom grouploops counterloops smalltotals
        longtotals)
    foreach(type IN LISTS vector_types)
        list(APPEND names shapes-${type})
    endforeach()
    foreach(name IN LISTS names)
        set(source "${cases}/${name}.fn")
        if(name MATCHES "^shapes-")
            set(source "${WORK}/${name}.fn")
        endif()
        check_status(0 "${COMPILER}" emit-native "${source}" -o narrow.o)
        check_status(0 ${link} narrow.o "${RUNTIME}" narrow.c -pthread -ldl -lm -o narrow)
        execute_process(COMMAND "${WORK}/narrow" RESULT_VARIABLE status
            OUTPUT_VARIABLE output ERROR_VARIABLE trace TIMEOUT 10)
        if(NOT status STREQUAL "0" OR trace OR NOT output MATCHES "^(ok\n|15161009439890260871\n|7790228886493945429\n)?$")
            message(FATAL_ERROR "${name} without AVX2: ${status}, ${output}, ${trace}")
        endif()
    endforeach()
    # The entry reads the answer of the runtime, and both bodies follow it.
    check_listing(vectorlife 1 200 "fdn_processor_wide")
endfunction()
check_narrow_vectors()
check_wide_vectors()
check_status(0 "${COMPILER}" check "${cases}/exportresult.fn")
check_native_rejection(ignoredresult FDN2051)
check_native_rejection(ignoredowner FDN2076)
check_status(0 "${COMPILER}" check "${cases}/rejectreturn.fn")
execute_process(COMMAND "${COMPILER}" emit-native "${cases}/rejectreturn.fn" -o main.o
    WORKING_DIRECTORY "${WORK}" RESULT_VARIABLE status ERROR_VARIABLE errors TIMEOUT 30)
string(REGEX MATCHALL "unsupported native statement" failures "${errors}")
list(LENGTH failures count)
if(NOT "${status}" STREQUAL "1" OR NOT count EQUAL 1 OR
    NOT errors MATCHES "rejectreturn[.]fn:9:9")
    message(FATAL_ERROR "expected the innermost return location: ${errors}")
endif()
file(SHA256 "${WORK}/main.o" after)
if(NOT before STREQUAL after)
    message(FATAL_ERROR "failed emission replaced an existing object")
endif()
file(MAKE_DIRECTORY "${WORK}/directory")
check_status(1 "${COMPILER}" emit-native "${cases}/answer.fn" -o directory)
file(GLOB staging "${WORK}/.foundationc-*")
if(staging)
    message(FATAL_ERROR "native object staging directories left behind: ${staging}")
endif()
endif()
