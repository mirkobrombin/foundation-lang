if(NOT DEFINED COMPILER OR NOT DEFINED SOURCE OR NOT DEFINED CLANG OR NOT DEFINED WORK)
    message(FATAL_ERROR "LLVM toolchain assertion requires COMPILER, SOURCE, CLANG, and WORK")
endif()
if(NOT DEFINED EXECUTABLE_SUFFIX)
    set(EXECUTABLE_SUFFIX "")
endif()

file(REMOVE_RECURSE "${WORK}")
set(linker_path "${WORK}/linker-path")
file(MAKE_DIRECTORY "${linker_path}" "${WORK}/isolated")
file(WRITE "${WORK}/transform.fn" [=[
fn advance(input [16]i32) [16]i32 {
    var values = input
    var i usize = 0
    while i < 16 {
        values[i] = input[i] + 1
        i += 1
    }
    values
}

fn recurse(input [16]i32) [16]i32 {
    if input[0] == 3 return input
    recurse(advance(input))
}

fn main() i32 {
    const initial = [0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15]
    const after = recurse(initial)
    if initial[0] != 0 || after[0] != 3 || after[15] != 18 return 1
    0
}
]=])
execute_process(COMMAND "${COMPILER}" emit-llvm "${WORK}/transform.fn" -o "${WORK}/transform.ll"
    COMMAND_ERROR_IS_FATAL ANY)
file(STRINGS "${WORK}/transform.ll" transforms REGEX "^define .*@fdn_fn_(advance|recurse)_")
foreach(name IN ITEMS advance recurse)
    set(definition ${transforms})
    list(FILTER definition INCLUDE REGEX "@fdn_fn_${name}_")
    if(NOT definition)
        message(FATAL_ERROR "missing array transform ${name}")
    endif()
    if(name STREQUAL "advance" AND NOT definition MATCHES "alwaysinline")
        message(FATAL_ERROR "array transform passes all elements by value")
    elseif(name STREQUAL "recurse" AND definition MATCHES "alwaysinline")
        message(FATAL_ERROR "recursive transform forced inline")
    endif()
endforeach()

file(WRITE "${WORK}/wide.fn" [=[
struct Block {
    rows [5] [16]i32
    label String
}

enum Slot {
    Empty
    Full(Block)
}

struct Batch {
    slots [2]Slot
}

fn wrap(row [16]i32) own Batch {
    own Batch {
        slots = [Slot.Full(block(row)), Slot.Empty]
    }
}

fn block(row [16]i32) Block {
    Block {
        rows = [row, row, row, row, row]
        label = "wi" + "de"
    }
}

fn inspect(slot Slot) i32 {
    match slot {
        Empty: 1
        Full(value): {
            if value.rows[4][15] != 15 return 2
            if value.label != "wide" return 3
            0
        }
    }
}

fn main() i32 {
    const row = [0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15]
    const batch = wrap(row)
    inspect(batch.slots[0])
}
]=])
execute_process(COMMAND "${COMPILER}" emit-llvm "${WORK}/wide.fn" -o "${WORK}/wide.ll"
    COMMAND_ERROR_IS_FATAL ANY)
file(STRINGS "${WORK}/wide.ll" transfers REGEX "call void @llvm[.]memmove[.]")
list(LENGTH transfers transfer_count)
# Block is returned by value, so one load and one store of it remain.
file(STRINGS "${WORK}/wide.ll" values REGEX "call .*@fdn[.](load|store)[.]fdn[.](struct|enum)")
list(LENGTH values value_count)
if(transfer_count LESS 3 OR value_count GREATER 2)
    message(FATAL_ERROR "wide initializers still pass aggregates by value")
endif()
execute_process(COMMAND "${COMPILER}" build "${WORK}/wide.fn" --backend llvm
    -o "${WORK}/wide${EXECUTABLE_SUFFIX}" COMMAND_ERROR_IS_FATAL ANY)
execute_process(COMMAND "${WORK}/wide${EXECUTABLE_SUFFIX}" COMMAND_ERROR_IS_FATAL ANY)

if(CMAKE_HOST_APPLE)
    # Homebrew puts Clang and lld in separate packages.
    get_filename_component(clang_directory "${CLANG}" DIRECTORY)
    find_program(lld NAMES ld64.lld HINTS "${clang_directory}" REQUIRED)
    file(CREATE_LINK "${lld}" "${linker_path}/ld64.lld" SYMBOLIC)
endif()

file(WRITE "${WORK}/driver-input.c" "#define MESSAGE cc_driver_ok\nMESSAGE\n")
execute_process(
    COMMAND "${CMAKE_COMMAND}" -E env "FOUNDATION_CLANG=${CLANG}"
        "${COMPILER}" cc -E -P -x c -
    INPUT_FILE "${WORK}/driver-input.c"
    RESULT_VARIABLE status
    OUTPUT_VARIABLE output
    ERROR_VARIABLE error
)
string(STRIP "${output}" output)
if(NOT status EQUAL 0 OR NOT output STREQUAL "cc_driver_ok")
    message(FATAL_ERROR "cc did not forward standard streams: ${status}\n${output}${error}")
endif()

file(WRITE "${WORK}/driver-input.cpp" "template<int N> struct Value { int value = N; };\nValue<1> x;\n")
execute_process(
    COMMAND "${CMAKE_COMMAND}" -E env "FOUNDATION_CLANG=${CLANG}"
        "${COMPILER}" c++ -fsyntax-only -x c++ -
    INPUT_FILE "${WORK}/driver-input.cpp"
    RESULT_VARIABLE status
    ERROR_VARIABLE error
)
if(NOT status EQUAL 0)
    message(FATAL_ERROR "c++ rejected valid C++ input: ${status}\n${error}")
endif()

function(require_hello label executable)
    execute_process(
        COMMAND "${executable}"
        RESULT_VARIABLE status
        OUTPUT_VARIABLE output
        ERROR_VARIABLE error
    )
    if(NOT status EQUAL 0 OR NOT output STREQUAL "hello from foundation\n")
        message(FATAL_ERROR "${label} program failed with ${status}:\n${output}${error}")
    endif()
endfunction()

execute_process(
    COMMAND "${CMAKE_COMMAND}" -E env "PATH=${linker_path}" "FOUNDATION_CLANG=${CLANG}"
        "${COMPILER}" build "${SOURCE}" -o "${WORK}/hello${EXECUTABLE_SUFFIX}"
    RESULT_VARIABLE status
    OUTPUT_VARIABLE output
    ERROR_VARIABLE error
)
if(NOT status EQUAL 0)
    message(FATAL_ERROR "build without a C compiler on PATH failed with ${status}:\n${output}${error}")
endif()
require_hello("build without a C compiler on PATH" "${WORK}/hello${EXECUTABLE_SUFFIX}")

if(CMAKE_HOST_APPLE OR CMAKE_HOST_WIN32)
    set(repro "${WORK}/repro${EXECUTABLE_SUFFIX}")
    function(build_repro digest)
        execute_process(
            COMMAND "${CMAKE_COMMAND}" -E env "PATH=${linker_path}" "FOUNDATION_CLANG=${CLANG}"
                "${COMPILER}" build "${SOURCE}" -o "${repro}"
            COMMAND_ERROR_IS_FATAL ANY
        )
        file(SHA256 "${repro}" hash)
        set("${digest}" "${hash}" PARENT_SCOPE)
    endfunction()
    build_repro(first_digest)
    build_repro(second_digest)
    if(NOT first_digest STREQUAL second_digest)
        message(FATAL_ERROR "identical builds produced different executables")
    endif()
endif()

get_filename_component(compiler_name "${COMPILER}" NAME)
file(COPY "${COMPILER}" DESTINATION "${WORK}/isolated")
get_filename_component(compiler_directory "${COMPILER}" DIRECTORY)
set(llvm_library "${compiler_directory}/libexec/foundation/foundation-llvm.so")
if(EXISTS "${llvm_library}")
    file(COPY "${llvm_library}" DESTINATION "${WORK}/isolated/libexec/foundation")
endif()
set(isolated "${WORK}/isolated/${compiler_name}")

execute_process(
    COMMAND "${CMAKE_COMMAND}" -E env "FOUNDATION_CLANG=${CLANG}"
        "${isolated}" build "${SOURCE}" -o "${WORK}/hello-sources${EXECUTABLE_SUFFIX}"
    RESULT_VARIABLE status
    OUTPUT_VARIABLE output
    ERROR_VARIABLE error
)
if(NOT status EQUAL 0)
    message(FATAL_ERROR "build from runtime sources failed with ${status}:\n${output}${error}")
endif()
require_hello("build from runtime sources" "${WORK}/hello-sources${EXECUTABLE_SUFFIX}")

execute_process(
    COMMAND "${CMAKE_COMMAND}" -E env "FOUNDATION_CLANG=${WORK}/missing-clang"
        "${isolated}" build "${SOURCE}" -o "${WORK}/hello-missing${EXECUTABLE_SUFFIX}"
    RESULT_VARIABLE status
    OUTPUT_VARIABLE output
    ERROR_VARIABLE error
)
if(status EQUAL 0 OR NOT error MATCHES "error\\[FDN8014\\]: no runtime bitcode for ")
    message(FATAL_ERROR "missing Clang without runtime bitcode did not report FDN8014:\n${output}${error}")
endif()

if(CMAKE_HOST_SYSTEM_NAME STREQUAL "Linux")
    set(project "${WORK}/incremental")
    set(cache "${WORK}/incremental cache")
    set(executable "${project}/app")
    file(MAKE_DIRECTORY "${project}/src")
    file(WRITE "${project}/foundation.package"
        "format foundation.package/v1\nname example.incremental\nversion 1.0.0\nsdk ^0.1.0\nsource src\n")
    file(WRITE "${project}/src/main.fn"
        "package example.incremental\nfn main() i32 { changed() + stable() }\n")
    file(WRITE "${project}/src/changed.fn"
        "package example.incremental\nfn changed() i32 { 9 }\n")
    file(WRITE "${project}/src/stable.fn"
        "package example.incremental\nfn stable() i32 {\n    const n = 6\n    const read = fn() i32 capture(n) { n }\n    read()\n}\n")
    set(probe "${WORK}/limited clang")
    file(WRITE "${probe}" [=[#!/bin/sh
for arg do
    if [ "$arg" = "-flto=thin" ]; then
        ulimit -v >"$FOUNDATION_TEST_LINK_LIMIT"
        if [ -n "$FOUNDATION_TEST_LTO_TRACE" ]; then
            "$FOUNDATION_TEST_CLANG" -### "$@" 2>"$FOUNDATION_TEST_LTO_TRACE"
        fi
    fi
    case "$arg" in
        */program.bc|*/program.bc.*.bc)
            cp "$arg" "$FOUNDATION_TEST_PARTS/${arg##*/}"
            ;;
    esac
done
exec "$FOUNDATION_TEST_CLANG" "$@"
]=])
    file(CHMOD "${probe}" PERMISSIONS OWNER_READ OWNER_WRITE OWNER_EXECUTE)
    set(ENV{FOUNDATION_TEST_CLANG} "${CLANG}")
    file(MAKE_DIRECTORY "${WORK}/parts")
    set(ENV{FOUNDATION_TEST_PARTS} "${WORK}/parts")
    set(ENV{FOUNDATION_TEST_LINK_LIMIT} "${WORK}/linker-limit")
    set(ENV{FOUNDATION_CLANG} "${probe}")
    execute_process(COMMAND "${COMPILER}" package resolve "${project}" --target linux
        COMMAND_ERROR_IS_FATAL ANY)

    function(build_incremental expected)
        execute_process(COMMAND "${COMPILER}" build "${project}" -o "${executable}"
            --incremental-cache "${cache}" --codegen-jobs 2 --codegen-memory-mib 512
            COMMAND_ERROR_IS_FATAL ANY)
        execute_process(COMMAND "${executable}" RESULT_VARIABLE actual)
        if(NOT actual EQUAL expected)
            message(FATAL_ERROR "incremental executable returned ${actual}; expected ${expected}")
        endif()
    endfunction()

    build_incremental(15)
    file(STRINGS "${WORK}/linker-limit" actual_limit LIMIT_COUNT 1)
    if(NOT actual_limit STREQUAL "524288")
        message(FATAL_ERROR "Clang received address-space limit '${actual_limit}', expected 524288 KiB")
    endif()
    file(GLOB cold "${cache}/llvmcache-*")
    build_incremental(15)
    file(GLOB warm "${cache}/llvmcache-*")
    if(NOT cold OR NOT cold STREQUAL warm)
        message(FATAL_ERROR "identical build missed the LLVM cache")
    endif()

    file(WRITE "${project}/src/changed.fn"
        "package example.incremental\nfn changed() i32 {\n    const n = 10\n    const read = fn() i32 capture(n) { n }\n    read()\n}\n")
    build_incremental(16)
    file(GLOB edited "${cache}/llvmcache-*")
    list(REMOVE_ITEM edited ${cold})
    list(LENGTH cold cold_count)
    list(LENGTH edited edited_count)
    # Without runtime bitcode every part of this small program imports from another one.
    if(edited_count EQUAL 0 OR
       ("$ENV{FOUNDATION_TEST_SANITIZER}" STREQUAL "" AND edited_count GREATER_EQUAL cold_count))
        message(FATAL_ERROR "editing one source did not reuse LLVM cache entries")
    endif()

    file(GLOB parts "${WORK}/parts/program.bc.*.bc")
    if(NOT parts)
        message(FATAL_ERROR "missing per-source LLVM bitcode")
    endif()
    foreach(part IN LISTS parts)
        file(SHA256 "${part}" hash)
        list(APPEND before "${hash}")
    endforeach()
    file(WRITE "${project}/src/changed.fn"
        "package example.incremental\nfn added() i32 { 4 }\nfn changed() i32 {\n    const n = added() + 6\n    const read = fn() i32 capture(n) { n }\n    read()\n}\n")
    build_incremental(16)
    set(reused 0)
    foreach(part IN LISTS parts)
        file(SHA256 "${part}" hash)
        list(FIND before "${hash}" found)
        if(NOT found EQUAL -1)
            math(EXPR reused "${reused} + 1")
        endif()
    endforeach()
    if(reused LESS 2)
        message(FATAL_ERROR "adding a function invalidated an unrelated closure or caller")
    endif()

    set(preferred_cache "${WORK}/preferred cache")
    execute_process(COMMAND "${CMAKE_COMMAND}" -E env "FOUNDATION_LLVM_CACHE=${preferred_cache}"
        "${COMPILER}" build "${project}" -o "${executable}"
        COMMAND_ERROR_IS_FATAL ANY)
    file(GLOB preferred "${preferred_cache}/llvmcache-*")
    if(NOT preferred)
        message(FATAL_ERROR "a normal build did not use the preferred LLVM cache")
    endif()

    set(toolchain_cache "${WORK}/toolchain cache")
    execute_process(COMMAND "${COMPILER}" build "${project}" -o "${executable}"
        --cc "${CLANG}" --incremental-cache "${toolchain_cache}"
        COMMAND_ERROR_IS_FATAL ANY)
    execute_process(COMMAND "${executable}" RESULT_VARIABLE actual)
    if(NOT actual EQUAL 16)
        message(FATAL_ERROR "toolchain incremental executable returned ${actual}; expected 16")
    endif()
    file(GLOB toolchain_entries "${toolchain_cache}/llvmcache-*")
    if(NOT toolchain_entries)
        message(FATAL_ERROR "a toolchain build with an incremental cache did not link through ThinLTO")
    endif()

    execute_process(COMMAND "${CLANG}" -dumpmachine OUTPUT_VARIABLE host OUTPUT_STRIP_TRAILING_WHITESPACE)
    if(host MATCHES "^x86_64-")
        set(trace "${WORK}/cpu-link.txt")
        execute_process(COMMAND "${CMAKE_COMMAND}" -E env "FOUNDATION_TEST_LTO_TRACE=${trace}"
            "${COMPILER}" build "${project}" -o "${executable}"
            --cpu x86-64-v3 --incremental-cache "${toolchain_cache}"
            COMMAND_ERROR_IS_FATAL ANY)
        file(READ "${trace}" invocation)
        if(NOT invocation MATCHES "plugin-opt=mcpu=x86-64-v3")
            message(FATAL_ERROR "Clang did not pass the selected CPU to LLD")
        endif()
        set(thin_runtime "$ENV{FOUNDATION_TEST_RUNTIME_BITCODE}/${host}/foundation-runtime.thin.bc")
        if(EXISTS "${thin_runtime}" AND "$ENV{FOUNDATION_TEST_SANITIZER}" STREQUAL "" AND
           NOT invocation MATCHES "foundation-runtime[.]thin[.]bc")
            message(FATAL_ERROR "incremental link did not select the indexed runtime")
        endif()
    endif()

    file(WRITE "${project}/src/main.fn"
        "package example.incremental\nfn main() i32 {\n    print(\"shared\")\n    changed()\n    0\n}\n")
    foreach(message IN ITEMS first third second)
        file(WRITE "${project}/src/changed.fn"
            "package example.incremental\nfn changed() void {\n    print(\"shared\")\n    print(\"${message}\")\n}\n")
        execute_process(COMMAND "${COMPILER}" build "${project}" -o "${executable}"
            --incremental-cache "${cache}" COMMAND_ERROR_IS_FATAL ANY)
        execute_process(COMMAND "${executable}" OUTPUT_VARIABLE actual COMMAND_ERROR_IS_FATAL ANY)
        if(NOT actual STREQUAL "shared\nshared\n${message}\n")
            message(FATAL_ERROR "incorrect literal after incremental link: ${actual}")
        endif()
        file(SHA256 "${WORK}/parts/program.bc" current)
        file(GLOB current_entries "${cache}/llvmcache-*")
        if(message STREQUAL "third" AND NOT current_entries STREQUAL previous_entries)
            message(FATAL_ERROR "a same-length literal edit invalidated cached code")
        endif()
        set(previous_entries "${current_entries}")
        if(message STREQUAL "second" AND NOT current STREQUAL previous)
            message(FATAL_ERROR "a source-local string changed the shared LLVM partition")
        endif()
        set(previous "${current}")
    endforeach()

    file(WRITE "${WORK}/requests" "\n")
    execute_process(COMMAND "${COMPILER}" build "${project}" -o "${executable}"
        --resident --incremental-cache "${cache}" INPUT_FILE "${WORK}/requests"
        OUTPUT_VARIABLE replies TIMEOUT 90 COMMAND_ERROR_IS_FATAL ANY)
    if(NOT replies STREQUAL "ok\nok\n")
        message(FATAL_ERROR "unexpected resident replies: ${replies}")
    endif()
    file(WRITE "${project}/src/changed.fn" "package example.incremental\n")
    execute_process(COMMAND "${COMPILER}" build "${project}" -o "${executable}"
        --resident --incremental-cache "${cache}" INPUT_FILE "${WORK}/requests"
        OUTPUT_VARIABLE replies ERROR_QUIET RESULT_VARIABLE status TIMEOUT 90)
    if(NOT status EQUAL 1 OR NOT replies STREQUAL "error\nerror\n")
        message(FATAL_ERROR "unexpected resident error result: ${status} ${replies}")
    endif()

    include("${CMAKE_CURRENT_LIST_DIR}/check-test-cache.cmake")
    check_test_cache(llvm "llvmcache-*")
endif()

message(STATUS "the LLVM backend links with Clang and lld, without a system C compiler")
