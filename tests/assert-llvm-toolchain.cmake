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

message(STATUS "the LLVM backend links with Clang and lld, without a system C compiler")
