if(NOT COMPILER OR NOT CC OR NOT WORK OR NOT RUNTIME)
    message(FATAL_ERROR "native cache assertion requires COMPILER, CC, RUNTIME and WORK")
endif()

string(RANDOM LENGTH 12 ALPHABET 0123456789abcdef suffix)
set(cache "${WORK}/function-cache-${suffix}")
set(input "${WORK}/incremental.fn")
set(output "${WORK}/incremental")
file(MAKE_DIRECTORY "${WORK}")
set(native_build "${CMAKE_COMMAND}" -E env "FOUNDATION_C_RUNTIME_ARCHIVE=${RUNTIME}"
    "FOUNDATION_C_COMPILER=${CC}" "FOUNDATION_CLANG=/nonexistent-clang"
    "FOUNDATION_BUILD_TIMINGS=1" "${COMPILER}" build "${input}" --backend native)

function(check_reuse hits misses result)
    set(expected_output "${ARGV3}")
    execute_process(COMMAND ${native_build} --incremental-cache "${cache}" -o "${output}"
        WORKING_DIRECTORY "${WORK}" RESULT_VARIABLE status ERROR_VARIABLE trace TIMEOUT 60)
    if(NOT status EQUAL 0 OR NOT trace MATCHES
        "native cache hits ${hits} misses ${misses} writes ${misses} skipped 0")
        message(FATAL_ERROR "unexpected native reuse: ${status}: ${trace}")
    endif()
    execute_process(COMMAND "${output}" RESULT_VARIABLE status
        OUTPUT_VARIABLE actual ERROR_VARIABLE errors TIMEOUT 10)
    if(NOT status STREQUAL result OR NOT actual STREQUAL expected_output OR errors)
        message(FATAL_ERROR "incremental program: ${status}: ${actual} ${errors}")
    endif()
endfunction()

set(source [=[fn leaf(n i32) i32 {
    n + 2
}

fn wrap(n i32) i32 {
    leaf(n) + 1
}

fn other(n i32) i32 {
    n + 4
}

fn main() i32 {
    wrap(7) + other(3)
}
]=])
file(WRITE "${input}" "${source}")
check_reuse(0 4 17)
file(GLOB fragments "${cache}/native-v1/*.fnu")
list(LENGTH fragments count)
if(NOT count EQUAL 4)
    message(FATAL_ERROR "expected four native fragments, found ${count}")
endif()
check_reuse(4 0 17)
list(GET fragments 0 damaged)
file(SHA256 "${damaged}" original)
file(WRITE "${damaged}" "incomplete")
check_reuse(3 1 17)
file(SHA256 "${damaged}" repaired)
if(NOT original STREQUAL repaired)
    message(FATAL_ERROR "damaged fragment was not reconstructed")
endif()

string(REPLACE "n + 2" "n + 5" edited "${source}")
file(WRITE "${input}" "${edited}")
check_reuse(3 1 20)
string(REPLACE "wrap(7) + other(3)" "other(3) + wrap(7)" moved "${edited}")
file(WRITE "${input}" "${moved}")
check_reuse(3 1 20)
check_reuse(4 0 20)
execute_process(COMMAND ${native_build} -o "${output}-direct" WORKING_DIRECTORY "${WORK}"
    COMMAND_ERROR_IS_FATAL ANY ERROR_QUIET TIMEOUT 60)
execute_process(COMMAND "${CMAKE_COMMAND}" -E compare_files "${output}" "${output}-direct"
    COMMAND_ERROR_IS_FATAL ANY)

set(record [=[struct Pair {
    first i32
    other i32
}

fn get(pair Pair) i32 {
    pair.first
}

fn stable(n i32) i32 {
    n - 1
}

fn main() i32 {
    const pair = Pair { first = 41 other = 17 }
    get(pair) + stable(2)
}
]=])
file(WRITE "${input}" "${record}")
check_reuse(0 3 42)
string(REPLACE "first i32\n    other i32" "other i32\n    first i32" changed "${record}")
file(WRITE "${input}" "${changed}")
check_reuse(1 2 42)
check_reuse(3 0 42)

file(SHA256 "${output}" before)
foreach(option IN ITEMS --codegen-jobs --codegen-memory-mib)
    execute_process(COMMAND ${native_build} -o "${output}" --incremental-cache "${cache}"
        "${option}" 512 WORKING_DIRECTORY "${WORK}" RESULT_VARIABLE status
        ERROR_VARIABLE trace TIMEOUT 30)
    if(NOT status EQUAL 2 OR NOT trace MATCHES "parallel code generation controls require")
        message(FATAL_ERROR "unexpected ${option} result: ${status}: ${trace}")
    endif()
endforeach()
file(WRITE "${WORK}/not-a-directory" "unchanged")
execute_process(COMMAND ${native_build} -o "${output}" --incremental-cache "${WORK}/not-a-directory"
    WORKING_DIRECTORY "${WORK}" RESULT_VARIABLE status ERROR_VARIABLE trace TIMEOUT 30)
if(NOT status EQUAL 1 OR NOT trace MATCHES "cannot initialize native cache")
    message(FATAL_ERROR "unexpected invalid cache result: ${status}: ${trace}")
endif()
file(SHA256 "${output}" after)
file(READ "${WORK}/not-a-directory" marker)
if(NOT before STREQUAL after OR NOT marker STREQUAL "unchanged")
    message(FATAL_ERROR "failed cache request modified existing output")
endif()
set(channel_source [=[fn capacity() u64 {
    2
}

fn main() i32 {
    const Channel { sender receiver } = channel<String>(capacity())
    0
}
]=])
file(WRITE "${input}" "${channel_source}")
check_reuse(0 2 0)
check_reuse(2 0 0)
string(REPLACE "    2" "    3" resized "${channel_source}")
file(WRITE "${input}" "${resized}")
check_reuse(1 1 0)

set(transfer [=[task put($sender Sender<i32>) Result<void, ChannelError> {
    const sent = sender.send(31)
    sent
}

task takeNumber($receiver Receiver<i32>) i32 {
    const received = receiver.receive() else problem {
        return 2
    }
    received
}

fn main() i32 {
    const Channel { sender receiver } = channel<i32>(0)
    const writer = spawn put($sender)
    const reader = spawn takeNumber($receiver)
    discard $writer.wait()
    $reader.wait()
}
]=])
file(WRITE "${input}" "${transfer}")
check_reuse(0 3 31)
check_reuse(3 0 31)
string(REPLACE "send(31)" "send(42)" edited "${transfer}")
file(WRITE "${input}" "${edited}")
check_reuse(2 1 42)
file(WRITE "${input}" "${transfer}")
check_reuse(3 0 31)

function(check_cached_edits)
    file(READ "${CMAKE_CURRENT_LIST_DIR}/native/functionrecord.fn" original)
    file(WRITE "${input}" "${original}")
    check_reuse(0 4 0)
    check_reuse(4 0 0)
    string(REPLACE "value + 1" "value + 3" changed "${original}")
    file(WRITE "${input}" "${changed}")
    check_reuse(3 1 1)
    file(WRITE "${input}" "${original}")
    check_reuse(4 0 0)

    file(READ "${CMAKE_CURRENT_LIST_DIR}/native/recordstride.fn" original)
    file(WRITE "${input}" "${original}")
    check_reuse(0 2 0)
    check_reuse(2 0 0)
    string(REPLACE "middle u32" "middle u32
    pad u32 = 0" changed "${original}")
    file(WRITE "${input}" "${changed}")
    check_reuse(0 3 0)
    file(WRITE "${input}" "${original}")
    check_reuse(2 0 0)
endfunction()
check_cached_edits()

function(check_cached_callback)
    set(source "${CMAKE_CURRENT_LIST_DIR}/cases/accept/c-variadic-pointer")
    file(READ "${source}.out" expected)
    file(READ "${CMAKE_CURRENT_LIST_DIR}/fixtures/c_variadic.c" provider)
    foreach(pass RANGE 0 1)
        file(WRITE "${WORK}/provider.c" "${provider}")
        execute_process(COMMAND "${CMAKE_COMMAND}" -E env
            "FOUNDATION_C_RUNTIME_ARCHIVE=${RUNTIME}" "FOUNDATION_C_COMPILER=${CC}"
            "FOUNDATION_BUILD_TIMINGS=1" "${COMPILER}" build "${source}.fn"
            --backend native --native "${WORK}/provider.c"
            --incremental-cache "${cache}-callback" -o "${output}"
            WORKING_DIRECTORY "${WORK}" RESULT_VARIABLE status ERROR_VARIABLE trace TIMEOUT 60)
        if(NOT status EQUAL 0 OR (pass AND NOT trace MATCHES
            "native cache hits [1-9][0-9]* misses 0 writes 0 skipped 0"))
            message(FATAL_ERROR "callback reuse: ${status}: ${trace}")
        endif()
        execute_process(COMMAND "${output}" RESULT_VARIABLE status
            OUTPUT_VARIABLE actual ERROR_VARIABLE errors TIMEOUT 10)
        if(NOT status STREQUAL "0" OR NOT actual STREQUAL expected OR errors)
            message(FATAL_ERROR "callback provider: ${status}: ${actual} ${errors}")
        endif()
        string(REPLACE "return count;" "return count + 1;" provider "${provider}")
        string(REPLACE "3 0" "4 1" expected "${expected}")
    endforeach()
endfunction()
check_cached_callback()
function(check_cached_data)
    set(source [=[
export c var sample i32 as regular = 13

fn get() i32 {
    // SAFETY: this program reads the static variable on its only thread.
    unsafe {
        return sample
    }
}

fn main() i32 {
    get()
}
]=])
    set(cache "${cache}-data")
    file(WRITE "${input}" "\n${source}")
    check_reuse(0 2 13)
    string(REPLACE "= 13" "= 29" source "${source}")
    file(WRITE "${input}" "\n${source}")
    check_reuse(2 0 29)
    file(WRITE "${input}" "@threadlocal\n${source}")
    check_reuse(1 1 29)
    string(REPLACE "regular" "renamed" source "${source}")
    file(WRITE "${input}" "@threadlocal\n${source}")
    check_reuse(1 1 29)
endfunction()
check_cached_data()
function(check_cached_contract)
    set(cache "${cache}-contract")
    file(READ "${CMAKE_CURRENT_LIST_DIR}/native/contractdelegate.fn" source)
    file(WRITE "${input}" "${source}")
    check_reuse(0 5 0)
    check_reuse(5 0 0)
    string(REPLACE "padding usize" "padding usize\n    extra usize" edited "${source}")
    string(REPLACE "padding = 7" "padding = 7\n        extra = 15" edited "${edited}")
    file(WRITE "${input}" "${edited}")
    check_reuse(3 2 0)
    string(REPLACE "fn read(self) i32\n    fn bump(&self) void"
        "fn bump(&self) void\n    fn read(self) i32" edited "${source}")
    set(cache "${cache}-order")
    file(WRITE "${input}" "${source}")
    check_reuse(0 5 0)
    file(WRITE "${input}" "${edited}")
    check_reuse(2 3 0)
    file(WRITE "${input}" "${source}")
    check_reuse(5 0 0)
endfunction()
check_cached_contract()
function(check_cached_owned_contract)
    set(cache "${cache}-owned")
    file(READ "${CMAKE_CURRENT_LIST_DIR}/native/contractoption.fn" source)
    set(expected "read twice\nreleased\n")
    file(WRITE "${input}" "${source}")
    check_reuse(0 5 0 "${expected}")
    check_reuse(5 0 0 "${expected}")
    string(REPLACE "    fn drop(&self) void { print(\"released\") }" "" edited "${source}")
    file(WRITE "${input}" "${edited}")
    check_reuse(2 2 0 "read twice\n")
    string(REPLACE "    value i32" "    pad usize\n    value i32" edited "${source}")
    string(REPLACE "value = n" "pad = 17 value = n" edited "${edited}")
    file(WRITE "${input}" "${edited}")
    check_reuse(0 5 0 "${expected}")
    file(WRITE "${input}" "${source}")
    check_reuse(5 0 0 "${expected}")
endfunction()
check_cached_owned_contract()
function(check_cached_reactor)
    set(source "${CMAKE_CURRENT_LIST_DIR}/cases/accept/callback-native")
    file(READ "${source}.fn" original)
    file(READ "${source}.out" expected)
    file(READ "${CMAKE_CURRENT_LIST_DIR}/fixtures/callback_native.c" provider)
    set(cache "${cache}-reactor")
    list(APPEND native_build --native "${WORK}/reactor.c")
    file(WRITE "${input}" "${original}")
    file(WRITE "${WORK}/reactor.c" "${provider}")
    check_reuse(0 5 0 "${expected}")
    check_reuse(5 0 0 "${expected}")
    string(REPLACE "foundation_native_read_cancel" "changed_cancel" edited "${original}")
    string(REPLACE "foundation_native_read_cancel" "changed_cancel" updated "${provider}")
    file(WRITE "${input}" "${edited}")
    file(WRITE "${WORK}/reactor.c" "${updated}")
    check_reuse(4 1 0 "${expected}")
    file(WRITE "${input}" "${original}")
    file(WRITE "${WORK}/reactor.c" "${provider}")
    check_reuse(5 0 0 "${expected}")
endfunction()
check_cached_reactor()
function(check_cached_workflow)
    file(READ "${CMAKE_CURRENT_LIST_DIR}/native/workflowundo.fn" original)
    set(tail "batch original\nbatch second\nbatch first\n")
    set(expected "batch\nbatch\nattempt\nattempt\nattempt\n${tail}")
    file(WRITE "${input}" "${original}")
    check_reuse(0 6 0 "${expected}")
    check_reuse(6 0 0 "${expected}")
    string(REPLACE "max = 3" "max = 2" edited "${original}")
    file(WRITE "${input}" "${edited}")
    check_reuse(5 1 0 "batch\nbatch\nattempt\nattempt\n${tail}")
    file(WRITE "${input}" "${original}")
    check_reuse(6 0 0 "${expected}")
endfunction()
check_cached_workflow()
message(STATUS "native function cache verified")
