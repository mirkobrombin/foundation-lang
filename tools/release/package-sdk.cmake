if(NOT DEFINED BUILD_DIRECTORY OR NOT DEFINED OUTPUT_DIRECTORY OR
   NOT DEFINED ARCHIVE_NAME OR NOT DEFINED EXECUTABLE_SUFFIX)
    message(FATAL_ERROR
        "BUILD_DIRECTORY, OUTPUT_DIRECTORY, ARCHIVE_NAME, and EXECUTABLE_SUFFIX are required")
endif()
if(NOT ARCHIVE_NAME MATCHES "^foundation-[A-Za-z0-9._-]+$")
    message(FATAL_ERROR "ARCHIVE_NAME is not a safe release name")
endif()
if(CMAKE_HOST_WIN32 AND EXECUTABLE_SUFFIX STREQUAL "")
    set(EXECUTABLE_SUFFIX ".exe")
endif()

file(MAKE_DIRECTORY "${OUTPUT_DIRECTORY}")
set(staging "${OUTPUT_DIRECTORY}/${ARCHIVE_NAME}")
file(REMOVE_RECURSE "${staging}")

set(install_command
    "${CMAKE_COMMAND}" --install "${BUILD_DIRECTORY}" --prefix "${staging}")
if(DEFINED CONFIG AND NOT CONFIG STREQUAL "")
    list(APPEND install_command --config "${CONFIG}")
endif()
execute_process(
    COMMAND ${install_command}
    RESULT_VARIABLE install_status
    OUTPUT_VARIABLE install_output
    ERROR_VARIABLE install_error
)
if(NOT install_status EQUAL 0)
    message(FATAL_ERROR "SDK install failed:\n${install_output}${install_error}")
endif()

if(DEFINED FOUNDATION_BUILD_SOURCE)
    include("${CMAKE_CURRENT_LIST_DIR}/build-foundation.cmake")
    build_foundation_cli("${FOUNDATION_BUILD_SOURCE}" "${staging}" "${EXECUTABLE_SUFFIX}")
endif()

# The SDK names the packages that the registry has on the day it is made.
execute_process(
    COMMAND "${CMAKE_COMMAND}" "-DOUTPUT=${staging}/share/foundation/packages.txt"
        -P "${CMAKE_CURRENT_LIST_DIR}/../registry/packages.cmake"
    RESULT_VARIABLE packages_status
)
if(NOT packages_status EQUAL 0)
    message(WARNING "the SDK keeps the package list of the source tree")
endif()

foreach(path IN ITEMS
        "bin/foundationc${EXECUTABLE_SUFFIX}"
        "bin/foundationc-selfhost${EXECUTABLE_SUFFIX}"
        "bin/foundation-ls${EXECUTABLE_SUFFIX}"
        "bin/foundation-mcp${EXECUTABLE_SUFFIX}"
        "share/foundation/bootstrap/foundationc.c.tar.xz"
        "share/foundation/debugger/foundation_gdb.py"
        "share/foundation/debugger/foundation_lldb.py"
        "share/foundation/mcp/reference.txt"
        "share/foundation/packages.txt"
        "share/foundation/mcp/templates/application.fn.in"
        "include/foundation/ui.h"
        "runtime/include/foundation/library.h"
        "std"
        "foundation"
        "providers/openssl/foundation_openssl.c"
        "providers/openssl/foundation_openssl.h"
        "providers/openssl/foundation_openssl_bindings.c"
        "providers/openssl/foundation_openssl_quic.c"
        "providers/sdl"
        "providers/window/letters/LICENSE-HARFBUZZ.txt"
        "std/unicode/LICENSE-UNICODE.txt"
        "docs"
        "README.md"
        "CONTRIBUTING.md"
        "SECURITY.md"
        "LICENSE-MIT"
        "LICENSE-APACHE")
    if(NOT EXISTS "${staging}/${path}")
        message(FATAL_ERROR "installed SDK is missing ${path}")
    endif()
endforeach()

if(CMAKE_HOST_SYSTEM_NAME STREQUAL "Linux" AND
        NOT EXISTS "${staging}/libexec/foundation/foundation-llvm.so")
    message(FATAL_ERROR "installed SDK is missing its LLVM library")
endif()
file(GLOB native_runtime
    "${staging}/runtime/native/*/libfoundation_runtime.a"
    "${staging}/runtime/native/*/foundation_runtime.lib")
if(NOT native_runtime)
    message(FATAL_ERROR "installed SDK is missing its native runtime")
endif()

file(GLOB window_letters
    "${staging}/runtime/native/*/libfoundation_letters.a"
    "${staging}/runtime/native/*/foundation_letters.lib")
if(NOT window_letters)
    message(FATAL_ERROR
        "installed SDK is missing its window letters; set FOUNDATION_BUILD_WINDOW_LETTERS=ON")
endif()

execute_process(
    COMMAND "${CMAKE_COMMAND}" -E compare_files
        "${staging}/bin/foundationc${EXECUTABLE_SUFFIX}"
        "${staging}/bin/foundationc-selfhost${EXECUTABLE_SUFFIX}"
    RESULT_VARIABLE alias_different
)
if(NOT alias_different EQUAL 0)
    message(FATAL_ERROR "foundationc-selfhost is not an alias of the SDK foundationc")
endif()

if(WIN32)
    set(asset "${OUTPUT_DIRECTORY}/${ARCHIVE_NAME}.zip")
    execute_process(
        COMMAND "${CMAKE_COMMAND}" -E tar cf "${asset}" --format=zip "${ARCHIVE_NAME}"
        WORKING_DIRECTORY "${OUTPUT_DIRECTORY}"
        RESULT_VARIABLE archive_status
        ERROR_VARIABLE archive_error
    )
else()
    set(asset "${OUTPUT_DIRECTORY}/${ARCHIVE_NAME}.tar.gz")
    execute_process(
        COMMAND "${CMAKE_COMMAND}" -E tar czf "${asset}" "${ARCHIVE_NAME}"
        WORKING_DIRECTORY "${OUTPUT_DIRECTORY}"
        RESULT_VARIABLE archive_status
        ERROR_VARIABLE archive_error
    )
endif()
if(NOT archive_status EQUAL 0)
    message(FATAL_ERROR "SDK archive failed:\n${archive_error}")
endif()

file(SHA256 "${asset}" digest)
get_filename_component(asset_name "${asset}" NAME)
file(WRITE "${asset}.sha256" "${digest}  ${asset_name}\n")

# The compact SDK: the same build without the LLVM library, the editor tools, the
# bootstrap C and the C toolchain files. Forge is its only backend, and the compiler
# says so when a build asks for LLVM or C; share/foundation/compact-sdk.txt marks it.
set(compact_name "${ARCHIVE_NAME}-compact")
set(compact "${OUTPUT_DIRECTORY}/${compact_name}")
file(REMOVE_RECURSE "${compact}")
file(MAKE_DIRECTORY "${compact}/bin" "${compact}/share/foundation")
foreach(name IN ITEMS "foundationc${EXECUTABLE_SUFFIX}" "foundation${EXECUTABLE_SUFFIX}")
    if(EXISTS "${staging}/bin/${name}")
        file(COPY "${staging}/bin/${name}" DESTINATION "${compact}/bin")
    endif()
endforeach()
if(NOT EXISTS "${compact}/bin/foundationc${EXECUTABLE_SUFFIX}")
    message(FATAL_ERROR "compact SDK is missing its compiler")
endif()
foreach(name IN ITEMS "std" "foundation" "LICENSE-MIT" "LICENSE-APACHE")
    if(EXISTS "${staging}/${name}")
        file(COPY "${staging}/${name}" DESTINATION "${compact}")
    endif()
endforeach()
file(GLOB compact_runtime
    "${staging}/runtime/native/*/libfoundation_runtime.a"
    "${staging}/runtime/native/*/foundation_runtime.lib")
foreach(archive IN LISTS compact_runtime)
    get_filename_component(runtime_dir "${archive}" DIRECTORY)
    get_filename_component(triple "${runtime_dir}" NAME)
    file(MAKE_DIRECTORY "${compact}/runtime/native/${triple}")
    file(COPY "${archive}" DESTINATION "${compact}/runtime/native/${triple}")
endforeach()
if(NOT compact_runtime)
    message(FATAL_ERROR "compact SDK is missing its native runtime")
endif()
# Programs that declare thread-local or task-local storage read this support file.
if(EXISTS "${staging}/runtime/local/local.fn")
    file(MAKE_DIRECTORY "${compact}/runtime/local")
    file(COPY "${staging}/runtime/local/local.fn" DESTINATION "${compact}/runtime/local")
endif()
file(WRITE "${compact}/share/foundation/compact-sdk.txt"
    "compact Foundation SDK: Forge backend only, no LLVM library and no C toolchain\n")

if(WIN32)
    set(compact_asset "${OUTPUT_DIRECTORY}/${compact_name}.zip")
    execute_process(
        COMMAND "${CMAKE_COMMAND}" -E tar cf "${compact_asset}" --format=zip "${compact_name}"
        WORKING_DIRECTORY "${OUTPUT_DIRECTORY}"
        RESULT_VARIABLE compact_status
        ERROR_VARIABLE compact_error
    )
else()
    set(compact_asset "${OUTPUT_DIRECTORY}/${compact_name}.tar.gz")
    execute_process(
        COMMAND "${CMAKE_COMMAND}" -E tar czf "${compact_asset}" "${compact_name}"
        WORKING_DIRECTORY "${OUTPUT_DIRECTORY}"
        RESULT_VARIABLE compact_status
        ERROR_VARIABLE compact_error
    )
endif()
if(NOT compact_status EQUAL 0)
    message(FATAL_ERROR "compact SDK archive failed:\n${compact_error}")
endif()

file(SHA256 "${compact_asset}" compact_digest)
get_filename_component(compact_asset_name "${compact_asset}" NAME)
file(WRITE "${compact_asset}.sha256" "${compact_digest}  ${compact_asset_name}\n")
file(REMOVE_RECURSE "${compact}")
message(STATUS "compact SDK: ${compact_asset_name}")

file(REMOVE_RECURSE "${staging}")
