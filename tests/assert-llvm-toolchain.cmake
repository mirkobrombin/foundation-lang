if(NOT DEFINED COMPILER OR NOT DEFINED SOURCE OR NOT DEFINED CLANG OR NOT DEFINED WORK)
    message(FATAL_ERROR "LLVM toolchain assertion requires COMPILER, SOURCE, CLANG, and WORK")
endif()
if(NOT DEFINED EXECUTABLE_SUFFIX)
    set(EXECUTABLE_SUFFIX "")
endif()

file(REMOVE_RECURSE "${WORK}")
set(linker_path "${WORK}/linker-path")
file(MAKE_DIRECTORY "${linker_path}" "${WORK}/isolated")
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
        "package example.incremental\nfn stable() i32 { 6 }\n")
    set(probe "${WORK}/limited clang")
    file(WRITE "${probe}" [=[#!/bin/sh
for arg do
    if [ "$arg" = "-flto=thin" ]; then
        ulimit -v >"$FOUNDATION_TEST_LINK_LIMIT"
    fi
    case "$arg" in
        */program.bc.*.bc)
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
        "package example.incremental\nfn changed() i32 { 10 }\n")
    build_incremental(16)
    file(GLOB edited "${cache}/llvmcache-*")
    list(REMOVE_ITEM edited ${cold})
    list(LENGTH cold cold_count)
    list(LENGTH edited edited_count)
    if(edited_count EQUAL 0 OR edited_count GREATER_EQUAL cold_count)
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
        "package example.incremental\nfn added() i32 { 4 }\nfn changed() i32 { added() + 6 }\n")
    build_incremental(16)
    set(reused FALSE)
    foreach(part IN LISTS parts)
        file(SHA256 "${part}" hash)
        list(FIND before "${hash}" found)
        if(NOT found EQUAL -1)
            set(reused TRUE)
        endif()
    endforeach()
    if(NOT reused)
        message(FATAL_ERROR "adding a function changed all source partitions")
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
endif()

message(STATUS "the LLVM backend links with Clang and lld, without a system C compiler")
