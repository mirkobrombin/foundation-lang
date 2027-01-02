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
    # The functions are the subject here, so no build may reuse a whole result.
    file(REMOVE_RECURSE "${cache}/result-v1")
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

# A function inlined into its caller has no fragment. Its body belongs to the key of the caller.
set(inlined [=[fn leaf(n i32) i32 {
    n + 2
}

fn main() i32 {
    leaf(7)
}
]=])
file(WRITE "${input}" "${inlined}")
check_reuse(0 1 9)
check_reuse(1 0 9)
string(REPLACE "n + 2" "n + 5" edited "${inlined}")
file(WRITE "${input}" "${edited}")
check_reuse(0 1 12)
string(REPLACE "    leaf(7)" "    leaf(6) + 1" edited "${edited}")
file(WRITE "${input}" "${edited}")
check_reuse(0 1 12)
file(WRITE "${input}" "${inlined}")
check_reuse(1 0 9)
file(REMOVE_RECURSE "${cache}")

# Recursive functions keep their own fragments.
set(source [=[fn leaf(n i32) i32 {
    if n > 1000 return leaf(n - 1) + leaf(n - 1)
    n + 2
}

fn wrap(n i32) i32 {
    if n > 1000 return wrap(n - 1) + wrap(n - 1)
    leaf(n) + 1
}

fn other(n i32) i32 {
    if n > 1000 return other(n - 1) + other(n - 1)
    n + 4
}

fn main() i32 {
    wrap(7) + other(3)
}
]=])
file(WRITE "${input}" "${source}")
check_reuse(0 4 17)
file(GLOB fragments "${cache}/native-v2/*.fnu")
list(LENGTH fragments count)
if(NOT count EQUAL 4)
    message(FATAL_ERROR "expected four native fragments, found ${count}")
endif()
check_reuse(4 0 17)
list(GET fragments 0 damaged)
file(SHA256 "${damaged}" original)
file(WRITE "${damaged}" "incomplete")
# The kept plans hold every function. Without them each one is read from its fragment.
check_reuse(4 0 17)
file(WRITE "${cache}/native-v2/plans" "incomplete")
file(REMOVE "${cache}/native-v2/resume-program")
check_reuse(3 1 17)
check_reuse(4 0 17)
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

# A function that C can call changes the layout of optional owners in the whole program.
set(optional [=[struct Item {
    size i32
}

fn make(n i32) Option<own Item> {
    if n > 1000 return make(n - 1)
    if n == 0 return .None
    .Some(own Item { size = n })
}

fn main() i32 {
    const first = match make(0) {
        None: 4
        Some(item): item.size
    }
    const second = match make(3) {
        None: 40
        Some(item): item.size
    }
    first + second
}
]=])
file(WRITE "${input}" "${optional}")
check_reuse(0 2 7)
file(WRITE "${input}" "${optional}
extern c fn twice(n i32) i32 as test_twice {
    n * 2
}
")
check_reuse(0 3 7)
file(WRITE "${input}" "${optional}")
check_reuse(2 0 7)
file(REMOVE_RECURSE "${cache}")

# Debug ranges of code that is never written come out the same from the cache.
set(adapters "${CMAKE_CURRENT_LIST_DIR}/cases/accept/adapters.fn")
foreach(kind IN ITEMS clean cold warm)
    set(cached --incremental-cache "${WORK}/ranges-${suffix}")
    if(kind STREQUAL "clean")
        set(cached "")
    endif()
    file(REMOVE_RECURSE "${WORK}/ranges-${suffix}/result-v1")
    execute_process(COMMAND "${CMAKE_COMMAND}" -E env "FOUNDATION_C_RUNTIME_ARCHIVE=${RUNTIME}"
        "FOUNDATION_C_COMPILER=${CC}" "FOUNDATION_CLANG=/nonexistent-clang"
        "${COMPILER}" build "${adapters}" --backend native ${cached} -o "${WORK}/ranges-${kind}"
        COMMAND_ERROR_IS_FATAL ANY ERROR_QUIET TIMEOUT 60)
    execute_process(COMMAND "${CMAKE_COMMAND}" -E compare_files
        "${WORK}/ranges-clean" "${WORK}/ranges-${kind}" RESULT_VARIABLE differs)
    if(differs)
        message(FATAL_ERROR "the ${kind} build of adapters.fn differs from the clean one")
    endif()
endforeach()
file(REMOVE_RECURSE "${WORK}/ranges-${suffix}")

# The padding before a function follows the function alone, so a build that starts from an empty cache is the same file as one without a cache.
set(aligned "${CMAKE_CURRENT_LIST_DIR}/cases/accept/raw-pointer-field.fn")
foreach(kind IN ITEMS clean cold warm)
    set(cachearg --incremental-cache "${WORK}/aligned-${suffix}")
    if(kind STREQUAL "clean")
        set(cachearg "")
    endif()
    execute_process(COMMAND "${CMAKE_COMMAND}" -E env "FOUNDATION_C_RUNTIME_ARCHIVE=${RUNTIME}"
        "FOUNDATION_C_COMPILER=${CC}" "FOUNDATION_CLANG=/nonexistent-clang"
        "${COMPILER}" build "${aligned}" --backend native ${cachearg} -o "${WORK}/aligned-${kind}"
        COMMAND_ERROR_IS_FATAL ANY ERROR_QUIET TIMEOUT 60)
endforeach()
foreach(kind IN ITEMS cold warm)
    execute_process(COMMAND "${CMAKE_COMMAND}" -E compare_files
        "${WORK}/aligned-clean" "${WORK}/aligned-${kind}" RESULT_VARIABLE differs)
    if(differs)
        message(FATAL_ERROR "the ${kind} build of raw-pointer-field.fn differs from the clean one")
    endif()
endforeach()
file(REMOVE_RECURSE "${WORK}/aligned-${suffix}")

set(record [=[struct Pair {
    first i32
    other i32
}

fn get(pair Pair) i32 {
    if pair.first > 1000 {
        const next = Pair { first = pair.first - 1 other = pair.other }
        return get(next) + get(next)
    }
    pair.first
}

fn stable(n i32) i32 {
    if n > 1000 return stable(n - 1) + stable(n - 1)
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
set(channel_source [=[fn capacity(n u64) u64 {
    if n > 1000 return capacity(n - 1) + capacity(n - 1)
    2
}

fn main() i32 {
    const Channel { sender receiver } = channel<String>(capacity(1))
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
    # The function that calls a value goes into its caller, but not on ARM64.
    set(others 2)
    if(host_processor MATCHES "^(aarch64|arm64|ARM64)$")
        set(others 3)
    endif()
    math(EXPR all "${others} + 1")
    file(READ "${CMAKE_CURRENT_LIST_DIR}/native/functionrecord.fn" original)
    file(WRITE "${input}" "${original}")
    check_reuse(0 ${all} 0)
    check_reuse(${all} 0 0)
    string(REPLACE "value + 1" "value + 3" changed "${original}")
    file(WRITE "${input}" "${changed}")
    check_reuse(${others} 1 1)
    # Its caller has to change with it, if it holds the function.
    string(REPLACE "    f(value)" "    f(value) + 1" changed "${original}")
    file(WRITE "${input}" "${changed}")
    check_reuse(${others} 1 1)
    file(WRITE "${input}" "${original}")
    check_reuse(${all} 0 0)

    file(READ "${CMAKE_CURRENT_LIST_DIR}/native/recordstride.fn" original)
    file(WRITE "${input}" "${original}")
    check_reuse(0 1 0)
    check_reuse(1 0 0)
    string(REPLACE "middle u32" "middle u32
    pad u32 = 0" changed "${original}")
    file(WRITE "${input}" "${changed}")
    check_reuse(0 1 0)
    file(WRITE "${input}" "${original}")
    check_reuse(1 0 0)
endfunction()
check_cached_edits()

function(check_cached_callback)
    set(source "${CMAKE_CURRENT_LIST_DIR}/cases/accept/c-variadic-pointer")
    file(READ "${source}.out" expected)
    file(READ "${CMAKE_CURRENT_LIST_DIR}/fixtures/c_variadic.c" provider)
    foreach(pass RANGE 0 1)
        file(WRITE "${WORK}/provider.c" "${provider}")
        file(REMOVE_RECURSE "${cache}-callback/result-v1")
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

fn get(n i32) i32 {
    if n > 1000 return get(n - 1) + get(n - 1)
    // SAFETY: this program reads the static variable on its only thread.
    unsafe {
        return sample
    }
}

fn main() i32 {
    get(1)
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
function(check_fresh_binary)
    execute_process(COMMAND ${native_build} -o "${output}-direct" WORKING_DIRECTORY "${WORK}"
        COMMAND_ERROR_IS_FATAL ANY ERROR_QUIET TIMEOUT 60)
    execute_process(COMMAND "${CMAKE_COMMAND}" -E compare_files "${output}" "${output}-direct"
        COMMAND_ERROR_IS_FATAL ANY)
endfunction()
function(check_cached_contract)
    set(cache "${cache}-contract")
    file(READ "${CMAKE_CURRENT_LIST_DIR}/native/contractdelegate.fn" source)
    file(WRITE "${input}" "${source}")
    check_reuse(0 5 0)
    check_reuse(5 0 0)
    string(REPLACE "padding usize" "padding usize\n    extra usize" edited "${source}")
    string(REPLACE "padding = 7" "padding = 7\n        extra = 15" edited "${edited}")
    file(WRITE "${input}" "${edited}")
    check_reuse(4 1 0)
    check_fresh_binary()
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
    check_reuse(2 3 0 "${expected}")
    check_fresh_binary()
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
function(check_guarded_call)
    set(original [=[struct Data {
    length usize
    limit usize
}

fn update(&d Data, n usize) void {
    if d.length == d.limit {
        d.length = 5
    }
    const next = d.length + n
    d.length = next + 1
}

fn main() i32 {
    var d = Data { length = 9 limit = 9 }
    const n usize = 2
    update(&d, n)
    if d.length == 8 return 8
    if d.length == 6 return 6
    0
}
]=])
    string(REPLACE "length = 5" "length = 3" cold "${original}")
    string(REPLACE "next + 1" "next + 3" hot "${cold}")
    set(cache "${cache}-whole")
    file(WRITE "${input}" "${original}")
    check_reuse(0 1 8)
    check_reuse(1 0 8)
    file(WRITE "${input}" "${cold}")
    check_reuse(0 1 6)
    file(WRITE "${input}" "${hot}")
    check_reuse(0 1 8)
    file(WRITE "${input}" "${original}")
    check_reuse(1 0 8)

    # A caller that prints has a frame, and inlines the callee all the same.
    set(cache "${cache}-guard")
    foreach(program IN ITEMS original cold hot)
        string(REPLACE "    update(&d, n)" "    update(&d, n)\n    print(\"updated\")"
            ${program} "${${program}}")
    endforeach()
    file(WRITE "${input}" "${original}")
    check_reuse(0 1 8 "updated\n")
    check_reuse(1 0 8 "updated\n")
    file(WRITE "${input}" "${cold}")
    check_reuse(0 1 6 "updated\n")
    file(WRITE "${input}" "${hot}")
    check_reuse(0 1 8 "updated\n")
    file(WRITE "${input}" "${original}")
    check_reuse(1 0 8 "updated\n")
endfunction()
check_guarded_call()
function(check_shifted_trace label units body)
    set(cache "${cache}-lines-${label}")
    set(hits 0)
    set(misses ${units})
    foreach(lines IN ITEMS 3 0 7)
        string(REPEAT "\n" ${lines} prefix)
        file(WRITE "${input}" "${prefix}${body}")
        execute_process(COMMAND ${native_build} --incremental-cache "${cache}" -o "${output}"
            WORKING_DIRECTORY "${WORK}" RESULT_VARIABLE status ERROR_VARIABLE trace TIMEOUT 60)
        if(NOT status EQUAL 0 OR NOT trace MATCHES
            "native cache hits ${hits} misses ${misses} writes ${misses} skipped 0")
            message(FATAL_ERROR "shifted function reuse failed: ${trace}")
        endif()
        check_fresh_binary()
        execute_process(COMMAND "${output}" RESULT_VARIABLE result ERROR_VARIABLE panic TIMEOUT 10)
        math(EXPR inner "11 + ${lines}")
        math(EXPR outer "17 + ${lines}")
        if(NOT result STREQUAL "1" OR NOT panic MATCHES
            "usize overflow.*main[.]update .*incremental[.]fn:${inner}:16.*main[.]main .*incremental[.]fn:${outer}:5")
            message(FATAL_ERROR "shifted panic locations: ${panic}")
        endif()
        set(hits ${units})
        set(misses 0)
    endforeach()
endfunction()
file(READ "${CMAKE_CURRENT_LIST_DIR}/native/inlinetrap.fn" trap)
check_shifted_trace(whole 1 "${trap}")
string(REPLACE "    0\n}" "    print(\"unreachable\")\n    0\n}" guarded "${trap}")
check_shifted_trace(guard 1 "${guarded}")

function(check_nested_layout)
    set(cache "${cache}-nested")
    set(body [=[struct Leaf {
    first i32
    other i32

    fn drop(&self) void {
        if self.first == 0 { print("zero") }
    }
}

struct Branch {
    leaf Leaf
}

struct Root {
    branch Branch
}

fn read(root Root) i32 {
    if root.branch.leaf.first > 1000 return read(root) + read(root)
    root.branch.leaf.first
}

fn stable(n i32) i32 {
    if n > 1000 return stable(n - 1) + stable(n - 1)
    n
}

fn main() i32 {
    const leaf = Leaf { first = 3 other = 8 }
    const branch = Branch { leaf = leaf }
    const root = Root { branch = branch }
    read(root) + stable(4)
}
]=])
    file(WRITE "${input}" "${body}")
    check_reuse(0 4 7)
    check_reuse(4 0 7)
    string(REPLACE "first i32\n    other i32" "other i32\n    first i32" swapped "${body}")
    file(WRITE "${input}" "${swapped}")
    check_reuse(1 3 7)
    check_fresh_binary()
    string(REPLACE "leaf.first" "leaf.other" edited "${swapped}")
    file(WRITE "${input}" "${edited}")
    check_reuse(3 1 12)
    check_fresh_binary()
endfunction()
check_nested_layout()

# A layout query in a callee must not make inlining depend on which fragments were reused.
function(check_layout_query)
    file(REMOVE_RECURSE "${cache}")
    file(WRITE "${input}" [=[fn width(n usize) usize {
    n * sizeOf<usize>()
}

fn count(n usize) usize {
    if n > 1000 return count(n - 1) + count(n - 1)
    width(n) + 1
}

fn main() i32 {
    if width(2) + count(3) == 41 return 5
    1
}
]=])
    check_reuse(0 2 5)
    check_reuse(2 0 5)
    check_fresh_binary()
endfunction()
check_layout_query()

include("${CMAKE_CURRENT_LIST_DIR}/check-test-cache.cmake")
check_test_cache(forge "native-v2/*.fnu")
include("${CMAKE_CURRENT_LIST_DIR}/assert-build-result.cmake")
message(STATUS "native function cache verified")
