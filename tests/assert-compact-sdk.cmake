# The compact SDK keeps Forge and refuses the backends it does not ship with a clear
# message; the same compiler in the same root without the marker keeps today's behavior.
# The marker path and text must agree with tools/release/package-sdk.cmake.
if(NOT DEFINED BUILD_DIR OR NOT DEFINED SDK_DIR OR NOT DEFINED EXECUTABLE_SUFFIX OR
   NOT DEFINED SELFHOST OR NOT DEFINED SOURCE_DIR)
    message(FATAL_ERROR
        "BUILD_DIR, SDK_DIR, EXECUTABLE_SUFFIX, SELFHOST, and SOURCE_DIR are required")
endif()
if(NOT EXISTS "${SELFHOST}")
    message(STATUS "self-hosted compiler is not built; build foundation_selfhost_bootstrap")
    return()
endif()

function(make_sdk_root root)
    file(REMOVE_RECURSE "${root}")
    file(MAKE_DIRECTORY "${root}/bin" "${root}/share/foundation")
    file(COPY_FILE "${SELFHOST}" "${root}/bin/foundationc${EXECUTABLE_SUFFIX}")
    file(COPY "${SOURCE_DIR}/std" "${SOURCE_DIR}/foundation" DESTINATION "${root}")
    file(COPY "${SOURCE_DIR}/LICENSE-MIT" "${SOURCE_DIR}/LICENSE-APACHE" DESTINATION "${root}")
    file(GLOB native_runtime
        "${BUILD_DIR}/runtime/native/*/libfoundation_runtime.a"
        "${BUILD_DIR}/runtime/native/*/foundation_runtime.lib")
    foreach(archive IN LISTS native_runtime)
        get_filename_component(runtime_dir "${archive}" DIRECTORY)
        get_filename_component(triple "${runtime_dir}" NAME)
        file(MAKE_DIRECTORY "${root}/runtime/native/${triple}")
        file(COPY "${archive}" DESTINATION "${root}/runtime/native/${triple}")
    endforeach()
    if(EXISTS "${SOURCE_DIR}/runtime/local/local.fn")
        file(MAKE_DIRECTORY "${root}/runtime/local")
        file(COPY "${SOURCE_DIR}/runtime/local/local.fn" DESTINATION "${root}/runtime/local")
    endif()
endfunction()

set(compact "${SDK_DIR}")
set(plain "${SDK_DIR}-plain")
make_sdk_root("${compact}")
make_sdk_root("${plain}")
file(WRITE "${compact}/share/foundation/compact-sdk.txt"
    "compact Foundation SDK: Forge backend only, no LLVM library and no C toolchain\n")

set(work "${SDK_DIR}-work")
file(REMOVE_RECURSE "${work}")
file(MAKE_DIRECTORY "${work}")
file(WRITE "${work}/hello.fn" [=[fn main() i32 {
    print("compact ok")
    0
}
]=])

function(run_compiler root label expected_status expected_text absent_text)
    execute_process(
        COMMAND "${CMAKE_COMMAND}" -E env --unset=FOUNDATION_SDK_ROOT
                --unset=FOUNDATION_C_RUNTIME_ARCHIVE --unset=FOUNDATION_TEST_RUNTIME_BITCODE
                "${root}/bin/foundationc${EXECUTABLE_SUFFIX}" ${ARGN}
        WORKING_DIRECTORY "${work}"
        RESULT_VARIABLE status
        OUTPUT_VARIABLE output
        ERROR_VARIABLE error
        TIMEOUT 120
    )
    if(NOT status EQUAL expected_status)
        message(FATAL_ERROR "${label}: exit ${status}, expected ${expected_status}:\n${output}${error}")
    endif()
    if(NOT expected_text STREQUAL "" AND NOT "${output}${error}" MATCHES "${expected_text}")
        message(FATAL_ERROR "${label}: missing \"${expected_text}\":\n${output}${error}")
    endif()
    if(NOT absent_text STREQUAL "" AND "${output}${error}" MATCHES "${absent_text}")
        message(FATAL_ERROR "${label}: unexpected \"${absent_text}\":\n${output}${error}")
    endif()
endfunction()

set(hello "${work}/hello.fn")
run_compiler("${compact}" "compact forge build" 0 "" ""
    build "${hello}" --backend forge -o "${work}/hello-forge")
run_compiler("${compact}" "compact default backend" 1
    "the compact SDK has no LLVM backend; use --backend forge" ""
    build "${hello}" -o "${work}/hello-default")
run_compiler("${compact}" "compact llvm build" 1
    "the compact SDK has no LLVM backend; use --backend forge" ""
    build "${hello}" --backend llvm -o "${work}/hello-llvm")
run_compiler("${compact}" "compact c build" 1
    "the compact SDK has no C backend; use --backend forge" ""
    build "${hello}" --backend c -o "${work}/hello-c")
run_compiler("${compact}" "compact emit-llvm" 1
    "the compact SDK has no LLVM backend; use --backend forge" ""
    emit-llvm "${hello}" -o "${work}/hello.ll")
run_compiler("${plain}" "plain forge build" 0 "" ""
    build "${hello}" --backend forge -o "${work}/plain-forge")
run_compiler("${plain}" "plain llvm build" 1 "" "the compact SDK"
    build "${hello}" --backend llvm -o "${work}/plain-llvm")

file(REMOVE_RECURSE "${compact}" "${plain}" "${work}")
