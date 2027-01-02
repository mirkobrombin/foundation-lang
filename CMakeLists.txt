cmake_minimum_required(VERSION 3.25)

option(FOUNDATION_WITH_LLVM "Build the LLVM backend and interactive sessions" ON)
set(FOUNDATION_HOST_BOOTSTRAP_BACKEND "c" CACHE STRING
    "Backend used by the bootstrap compiler for the Linux host profile")
set_property(CACHE FOUNDATION_HOST_BOOTSTRAP_BACKEND PROPERTY STRINGS c native)
if(NOT FOUNDATION_HOST_BOOTSTRAP_BACKEND MATCHES "^(c|native)$")
    message(FATAL_ERROR "FOUNDATION_HOST_BOOTSTRAP_BACKEND must be c or native")
endif()
if(FOUNDATION_WITH_LLVM AND FOUNDATION_HOST_BOOTSTRAP_BACKEND STREQUAL "native")
    message(FATAL_ERROR "Native host bootstrap requires FOUNDATION_WITH_LLVM=OFF")
endif()
set(FOUNDATION_COMPILER_BACKEND "c" CACHE STRING
    "Backend that translates the installed compiler: c, or forge on Linux and Windows")
set_property(CACHE FOUNDATION_COMPILER_BACKEND PROPERTY STRINGS c forge)
if(NOT FOUNDATION_COMPILER_BACKEND MATCHES "^(c|forge)$")
    message(FATAL_ERROR "FOUNDATION_COMPILER_BACKEND must be c or forge")
endif()
project(foundation_lang VERSION 1.8.0 LANGUAGES C)
if(FOUNDATION_WITH_LLVM)
    enable_language(CXX)
endif()

find_package(Threads REQUIRED)
if(FOUNDATION_WITH_LLVM)
find_package(LLVM 21.1 CONFIG QUIET)
if(NOT LLVM_FOUND)
    find_program(FOUNDATION_LLVM_CONFIG NAMES llvm-config llvm-config-21 REQUIRED)
    execute_process(
        COMMAND ${FOUNDATION_LLVM_CONFIG} --cmakedir
        OUTPUT_VARIABLE FOUNDATION_LLVM_CMAKE_DIR
        OUTPUT_STRIP_TRAILING_WHITESPACE
        COMMAND_ERROR_IS_FATAL ANY
    )
    find_package(LLVM 21.1 REQUIRED CONFIG PATHS ${FOUNDATION_LLVM_CMAKE_DIR} NO_DEFAULT_PATH)
endif()

# Official Windows LLVM archives can embed the build machine's DIA SDK path.
if(MSVC AND TARGET LLVMDebugInfoPDB)
    get_target_property(FOUNDATION_LLVM_PDB_LINKS
        LLVMDebugInfoPDB INTERFACE_LINK_LIBRARIES)
    set(FOUNDATION_LLVM_PDB_NEEDS_DIA_REPAIR OFF)
    foreach(FOUNDATION_LLVM_PDB_LINK IN LISTS FOUNDATION_LLVM_PDB_LINKS)
        if(FOUNDATION_LLVM_PDB_LINK MATCHES "[/\\\\]diaguids\\.lib$" AND
           NOT EXISTS "${FOUNDATION_LLVM_PDB_LINK}")
            set(FOUNDATION_LLVM_PDB_NEEDS_DIA_REPAIR ON)
        endif()
    endforeach()
    if(FOUNDATION_LLVM_PDB_NEEDS_DIA_REPAIR)
        set(FOUNDATION_DIA_LIBRARY_SUFFIX "DIA SDK/lib")
        if(CMAKE_GENERATOR_PLATFORM STREQUAL "ARM64")
            string(APPEND FOUNDATION_DIA_LIBRARY_SUFFIX "/arm64")
        elseif(CMAKE_SIZEOF_VOID_P EQUAL 8)
            string(APPEND FOUNDATION_DIA_LIBRARY_SUFFIX "/amd64")
        endif()
        find_library(FOUNDATION_DIAGUIDS_LIBRARY
            NAMES diaguids
            HINTS "${CMAKE_GENERATOR_INSTANCE}" "$ENV{VSINSTALLDIR}"
            PATH_SUFFIXES "${FOUNDATION_DIA_LIBRARY_SUFFIX}"
            NO_CACHE
        )
        if(NOT FOUNDATION_DIAGUIDS_LIBRARY)
            message(FATAL_ERROR "LLVM requires the Visual Studio DIA SDK diaguids library")
        endif()
        set(FOUNDATION_LLVM_PDB_REPAIRED_LINKS)
        foreach(FOUNDATION_LLVM_PDB_LINK IN LISTS FOUNDATION_LLVM_PDB_LINKS)
            if(FOUNDATION_LLVM_PDB_LINK MATCHES "[/\\\\]diaguids\\.lib$" AND
               NOT EXISTS "${FOUNDATION_LLVM_PDB_LINK}")
                list(APPEND FOUNDATION_LLVM_PDB_REPAIRED_LINKS
                    "${FOUNDATION_DIAGUIDS_LIBRARY}")
            else()
                list(APPEND FOUNDATION_LLVM_PDB_REPAIRED_LINKS
                    "${FOUNDATION_LLVM_PDB_LINK}")
            endif()
        endforeach()
        set_property(TARGET LLVMDebugInfoPDB PROPERTY INTERFACE_LINK_LIBRARIES
            "${FOUNDATION_LLVM_PDB_REPAIRED_LINKS}")
    endif()
endif()

endif() # FOUNDATION_WITH_LLVM

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(MSVC)
    add_compile_options(
        "$<$<COMPILE_LANGUAGE:C>:/std:c11>"
        "$<$<COMPILE_LANGUAGE:C>:/experimental:c11atomics>"
    )
endif()

option(FOUNDATION_WARNINGS_AS_ERRORS "Treat compiler warnings as errors" ON)
option(FOUNDATION_BUILD_FUZZERS "Build Clang libFuzzer targets" OFF)
option(FOUNDATION_BUILD_FNSH_COMPACT "Build the static fnsh-sh-compact launcher" OFF)
option(FOUNDATION_BUILD_OPENSSL_PROVIDER "Build the optional OpenSSL 3.5.6 provider" OFF)
option(FOUNDATION_OPENSSL_TSAN "Build the OpenSSL provider native test with ThreadSanitizer" OFF)
option(FOUNDATION_BUILD_SDL_PROVIDER "Build the optional SDL 3 UI provider" OFF)
option(FOUNDATION_BUILD_WAMR_PROVIDER "Build the optional WAMR 2.4.5 provider" OFF)
option(FOUNDATION_WAMR_SANITIZERS "Instrument the WAMR provider path with ASan and UBSan" OFF)
option(FOUNDATION_WAMR_TSAN "Instrument the WAMR provider path with ThreadSanitizer" OFF)
option(FOUNDATION_ENABLE_WINDOWS_WINE_MATRIX
    "Register the local MinGW and Wine platform matrix" OFF)
set(FOUNDATION_WAMR_SOURCE "" CACHE PATH "Path to the pinned WAMR 2.4.5 source")
set(FOUNDATION_WAMR_LIBRARY "" CACHE FILEPATH "Path to the pinned WAMR 2.4.5 iwasm library")
set(FOUNDATION_V2_SOURCE "" CACHE PATH
    "Path to the pinned go-foundation v2 source used by compatibility tests")
set(FOUNDATION_BOOTSTRAP_SOURCE "" CACHE FILEPATH
    "Generated compiler C source for the host, used in place of a bootstrap executable")
set(FOUNDATION_BOOTSTRAP_COMPILER "" CACHE FILEPATH
    "foundationc of the previous minor SDK release, which compiles the first self-hosted stage")
set(FOUNDATION_STAGE0_SOURCE "" CACHE PATH
    "Path to the historical checkout for stage0 comparison tests")
if(FOUNDATION_COLD_BOOTSTRAP)
    message(FATAL_ERROR "Use FOUNDATION_BOOTSTRAP_SOURCE with a generated compiler C file")
endif()
option(FOUNDATION_SELFHOST_VERIFY_WITH_CTEST
    "Schedule self-hosted parity checks with the CTest suite" OFF)
set(FOUNDATION_BOOTSTRAP_VERSION "1.7.8")
set(FOUNDATION_BOOTSTRAP_RELEASES
    "https://github.com/mirkobrombin/foundation-lang/releases/download")

add_library(foundation_runtime STATIC
    runtime/src/core.c
    runtime/src/runtime.c
    runtime/src/fs_host.c
    runtime/src/process.c
    runtime/src/process_stream_posix.c
    runtime/src/process_stream_windows.c
    runtime/src/pty_posix.c
    runtime/src/pty_windows.c
    runtime/src/terminal.c
    runtime/src/desktop.c
    runtime/src/crypto.c
    runtime/src/parse.c
    runtime/src/task.c
    runtime/src/cancellation.c
    runtime/src/channel.c
    runtime/src/blocking.c
    runtime/src/pool.c
    runtime/src/reactor.c
    runtime/src/watch.c
    runtime/src/resiliency.c
    runtime/src/net.c
    runtime/src/plugin.c
    runtime/src/plugin_sandbox.c
)
target_include_directories(foundation_runtime PUBLIC runtime/include)
# A program takes only the functions and the data of the runtime that it reaches.
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    target_compile_options(foundation_runtime PRIVATE -ffunction-sections -fdata-sections)
endif()
target_link_libraries(foundation_runtime PUBLIC Threads::Threads ${CMAKE_DL_LIBS})
if(CMAKE_SYSTEM_NAME STREQUAL "Linux" OR CMAKE_SYSTEM_NAME STREQUAL "FreeBSD")
    target_link_libraries(foundation_runtime PUBLIC util)
endif()
if(WIN32)
    target_link_libraries(foundation_runtime PUBLIC bcrypt gdi32 iphlpapi user32 ws2_32)
elseif(APPLE)
    target_link_libraries(foundation_runtime PUBLIC "-framework ApplicationServices")
endif()

if(NOT FOUNDATION_WITH_LLVM)
    include(compiler/host/Build.cmake)
    return()
endif()

if(FOUNDATION_WAMR_SANITIZERS AND FOUNDATION_WAMR_TSAN)
    message(FATAL_ERROR "FOUNDATION_WAMR_SANITIZERS and FOUNDATION_WAMR_TSAN are separate runs")
endif()
if((FOUNDATION_WAMR_SANITIZERS OR FOUNDATION_WAMR_TSAN) AND
   NOT FOUNDATION_BUILD_WAMR_PROVIDER)
    message(FATAL_ERROR "WAMR sanitizer runs require FOUNDATION_BUILD_WAMR_PROVIDER=ON")
endif()
if(FOUNDATION_WAMR_SANITIZERS OR FOUNDATION_WAMR_TSAN)
    if(NOT CMAKE_C_COMPILER_ID MATCHES "Clang|GNU")
        message(FATAL_ERROR "WAMR sanitizer runs require Clang or GCC")
    endif()
    if(FOUNDATION_WAMR_SANITIZERS)
        target_compile_options(foundation_runtime PRIVATE -fsanitize=address,undefined)
        target_link_options(foundation_runtime PUBLIC -fsanitize=address,undefined)
    else()
        target_compile_options(foundation_runtime PRIVATE -fsanitize=thread)
        target_link_options(foundation_runtime PUBLIC -fsanitize=thread)
    endif()
endif()

if(FOUNDATION_BUILD_WAMR_PROVIDER)
    if(NOT EXISTS "${FOUNDATION_WAMR_SOURCE}/core/version.h" OR
       NOT EXISTS "${FOUNDATION_WAMR_SOURCE}/core/iwasm/include/wasm_export.h")
        message(FATAL_ERROR
            "FOUNDATION_WAMR_SOURCE must point to the pinned WAMR 2.4.5 source"
        )
    endif()
    if(NOT EXISTS "${FOUNDATION_WAMR_LIBRARY}")
        message(FATAL_ERROR
            "FOUNDATION_WAMR_LIBRARY must point to the pinned WAMR 2.4.5 iwasm library"
        )
    endif()
    file(READ "${FOUNDATION_WAMR_SOURCE}/core/version.h" FOUNDATION_WAMR_VERSION_HEADER)
    if(NOT FOUNDATION_WAMR_VERSION_HEADER MATCHES "#define WAMR_VERSION_MAJOR 2" OR
       NOT FOUNDATION_WAMR_VERSION_HEADER MATCHES "#define WAMR_VERSION_MINOR 4" OR
       NOT FOUNDATION_WAMR_VERSION_HEADER MATCHES "#define WAMR_VERSION_PATCH 5")
        message(FATAL_ERROR "FOUNDATION_WAMR_SOURCE must be WAMR 2.4.5")
    endif()
    add_library(foundation_wamr_provider SHARED
        runtime/providers/wamr/wamr_provider.c
    )
    target_include_directories(foundation_wamr_provider PRIVATE
        runtime/include
        "${FOUNDATION_WAMR_SOURCE}/core"
        "${FOUNDATION_WAMR_SOURCE}/core/iwasm/include"
    )
    target_compile_definitions(foundation_wamr_provider PRIVATE FOUNDATION_WAMR_PROVIDER_BUILD=1)
    target_link_libraries(foundation_wamr_provider PRIVATE
        "${FOUNDATION_WAMR_LIBRARY}"
        Threads::Threads
        ${CMAKE_DL_LIBS}
    )
    if(NOT WIN32)
        target_link_libraries(foundation_wamr_provider PRIVATE m)
    else()
        target_link_libraries(foundation_wamr_provider PRIVATE ntdll)
    endif()
    if(MSVC)
        target_compile_definitions(foundation_wamr_provider PRIVATE WASM_RUNTIME_API_EXTERN=)
        target_compile_options(foundation_wamr_provider PRIVATE /W4)
        if(FOUNDATION_WARNINGS_AS_ERRORS)
            target_compile_options(foundation_wamr_provider PRIVATE /WX)
        endif()
    else()
        target_compile_options(foundation_wamr_provider PRIVATE
            -Wall -Wextra -Wpedantic
        )
        if(FOUNDATION_WARNINGS_AS_ERRORS)
            target_compile_options(foundation_wamr_provider PRIVATE -Werror)
        endif()
    endif()
    if(FOUNDATION_WAMR_SANITIZERS)
        target_compile_options(foundation_wamr_provider PRIVATE -fsanitize=address,undefined)
        target_link_options(foundation_wamr_provider PRIVATE -fsanitize=address,undefined)
    elseif(FOUNDATION_WAMR_TSAN)
        target_compile_options(foundation_wamr_provider PRIVATE -fsanitize=thread)
        target_link_options(foundation_wamr_provider PRIVATE -fsanitize=thread)
    endif()
endif()

if(FOUNDATION_BUILD_OPENSSL_PROVIDER)
    find_package(OpenSSL 3.5.6 EXACT REQUIRED COMPONENTS SSL Crypto)
    add_library(foundation_openssl_provider STATIC
        providers/openssl/foundation_openssl.c
        providers/openssl/foundation_openssl_quic.c
    )
    add_library(foundation_openssl_bindings STATIC
        providers/openssl/foundation_openssl_bindings.c
        providers/openssl/foundation_openssl_quic.c
    )
    foreach(target IN ITEMS foundation_openssl_provider foundation_openssl_bindings)
        target_include_directories(${target}
            PUBLIC providers/openssl
            PRIVATE runtime/include
        )
        target_link_libraries(${target}
            PUBLIC foundation_runtime OpenSSL::SSL OpenSSL::Crypto
        )
        if(MSVC)
            target_compile_options(${target} PRIVATE /W4)
            if(FOUNDATION_WARNINGS_AS_ERRORS)
                target_compile_options(${target} PRIVATE /WX)
            endif()
        else()
            target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic)
            if(FOUNDATION_WARNINGS_AS_ERRORS)
                target_compile_options(${target} PRIVATE -Werror)
            endif()
        endif()
        if(FOUNDATION_BUILD_FUZZERS)
            target_compile_options(${target} PRIVATE -fsanitize=address,undefined)
            target_link_options(${target} PRIVATE -fsanitize=address,undefined)
        elseif(FOUNDATION_OPENSSL_TSAN)
            target_compile_options(${target} PRIVATE -fsanitize=thread)
            target_link_options(${target} PRIVATE -fsanitize=thread)
        endif()
    endforeach()
endif()

if(FOUNDATION_BUILD_SDL_PROVIDER)
    find_package(SDL3 3.4 CONFIG REQUIRED)
    add_library(foundation_sdl_provider STATIC
        providers/sdl/native/sdl_ui.c
        providers/sdl/native/sdl_layout.c
        providers/sdl/native/sdl_controls.c
        providers/sdl/native/sdl_dialog.c
        providers/sdl/native/sdl_edit.c
        providers/sdl/native/sdl_icons.c
        providers/sdl/native/sdl_surface.c
        providers/sdl/native/sdl_terminal.c
        providers/sdl/native/sdl_tray.c
        providers/sdl/native/sdl_widgets.c
        providers/sdl/native/terminal_emulator.c
    )
    target_include_directories(foundation_sdl_provider
        PUBLIC providers/sdl/include
        PRIVATE runtime/include providers/sdl/native
    )
    target_link_libraries(foundation_sdl_provider
        PUBLIC foundation_runtime SDL3::SDL3
    )
    if(NOT MSVC)
        target_link_libraries(foundation_sdl_provider PRIVATE m)
    endif()
    if(MSVC)
        target_compile_options(foundation_sdl_provider PRIVATE /W4 /wd5287)
        if(FOUNDATION_WARNINGS_AS_ERRORS)
            target_compile_options(foundation_sdl_provider PRIVATE /WX)
        endif()
    else()
        target_compile_options(foundation_sdl_provider PRIVATE -Wall -Wextra -Wpedantic)
        if(FOUNDATION_WARNINGS_AS_ERRORS)
            target_compile_options(foundation_sdl_provider PRIVATE -Werror)
        endif()
    endif()
endif()

separate_arguments(FOUNDATION_LLVM_DEFINITIONS NATIVE_COMMAND "${LLVM_DEFINITIONS}")
if(LLVM_LINK_LLVM_DYLIB AND TARGET LLVM)
    set(FOUNDATION_LLVM_LIBRARIES LLVM)
else()
    llvm_map_components_to_libnames(FOUNDATION_LLVM_LIBRARIES
        BitWriter
        Core
        IRReader
        Object
        OrcJIT
        Passes
        Support
        Target
        TargetParser
        AllTargetsAsmParsers
        ${LLVM_TARGETS_TO_BUILD}
    )
endif()
find_program(FOUNDATION_SELFHOST_CLANG
    NAMES clang-${LLVM_VERSION_MAJOR} clang
    HINTS "${LLVM_TOOLS_BINARY_DIR}"
)
if(NOT FOUNDATION_SELFHOST_CLANG)
    set(FOUNDATION_SELFHOST_CLANG clang)
endif()
if(FOUNDATION_STAGE0_SOURCE)
    include(compiler/stage0.cmake)
endif()

file(GLOB_RECURSE FOUNDATION_REFERENCE_PAGES CONFIGURE_DEPENDS
     RELATIVE "${CMAKE_CURRENT_SOURCE_DIR}/docs" "${CMAKE_CURRENT_SOURCE_DIR}/docs/*.md")
list(SORT FOUNDATION_REFERENCE_PAGES)
list(JOIN FOUNDATION_REFERENCE_PAGES "\n" FOUNDATION_REFERENCE_INDEX)
file(GENERATE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/mcp-assets/reference.txt"
     CONTENT "${FOUNDATION_REFERENCE_INDEX}\n")


if(WIN32)
    set(FOUNDATION_SELFHOST_TARGET windows)
elseif(APPLE)
    set(FOUNDATION_SELFHOST_TARGET macos)
elseif(CMAKE_SYSTEM_NAME STREQUAL "FreeBSD")
    set(FOUNDATION_SELFHOST_TARGET freebsd)
else()
    set(FOUNDATION_SELFHOST_TARGET linux)
endif()
find_program(FOUNDATION_GDB NAMES gdb)
find_program(FOUNDATION_LLVM_LINK
    NAMES llvm-link-${LLVM_VERSION_MAJOR} llvm-link
    HINTS "${LLVM_TOOLS_BINARY_DIR}"
)
execute_process(
    COMMAND "${FOUNDATION_SELFHOST_CLANG}" -dumpmachine
    OUTPUT_VARIABLE FOUNDATION_RUNTIME_BITCODE_TRIPLE
    OUTPUT_STRIP_TRAILING_WHITESPACE
    RESULT_VARIABLE FOUNDATION_RUNTIME_BITCODE_TRIPLE_RESULT
)
if(FOUNDATION_LLVM_LINK AND FOUNDATION_RUNTIME_BITCODE_TRIPLE_RESULT EQUAL 0 AND
   FOUNDATION_RUNTIME_BITCODE_TRIPLE)
    get_target_property(FOUNDATION_RUNTIME_BITCODE_SOURCES foundation_runtime SOURCES)
    file(GLOB FOUNDATION_RUNTIME_BITCODE_HEADERS CONFIGURE_DEPENDS
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/include/foundation/*.h"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/*.h"
    )
    set(FOUNDATION_RUNTIME_BITCODE_PIC)
    if(NOT WIN32)
        set(FOUNDATION_RUNTIME_BITCODE_PIC -fPIC)
    endif()

    set(FOUNDATION_RUNTIME_BITCODE_TRIPLES "${FOUNDATION_RUNTIME_BITCODE_TRIPLE}")

    if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND
       FOUNDATION_RUNTIME_BITCODE_TRIPLE MATCHES "^(x86_64|aarch64)-(pc|unknown)-linux-gnu$")
        set(runtime_arch "${CMAKE_MATCH_1}")
        if(CMAKE_MATCH_2 STREQUAL "pc")
            list(APPEND FOUNDATION_RUNTIME_BITCODE_TRIPLES "${runtime_arch}-unknown-linux-gnu")
        else()
            list(APPEND FOUNDATION_RUNTIME_BITCODE_TRIPLES "${runtime_arch}-pc-linux-gnu")
        endif()
    endif()

    if(APPLE OR CMAKE_SYSTEM_NAME STREQUAL "Linux")
        find_program(FOUNDATION_LLVM_OPT
            NAMES opt-${LLVM_VERSION_MAJOR} opt
            HINTS "${LLVM_TOOLS_BINARY_DIR}"
        )
        if(FOUNDATION_LLVM_OPT)
            execute_process(COMMAND "${FOUNDATION_LLVM_OPT}" --version
                OUTPUT_VARIABLE opt_version RESULT_VARIABLE opt_status)
            if(opt_status EQUAL 0 AND opt_version MATCHES "LLVM version ${LLVM_VERSION_MAJOR}[.]")
                set(FOUNDATION_THIN_RUNTIME ON)
            endif()
        endif()
    endif()
    set(FOUNDATION_RUNTIME_BITCODE_OUTPUTS)
    foreach(runtime_triple IN LISTS FOUNDATION_RUNTIME_BITCODE_TRIPLES)
        set(FOUNDATION_RUNTIME_BITCODE_DIRECTORY
            "${CMAKE_CURRENT_BINARY_DIR}/runtime/bitcode/${runtime_triple}")
        set(FOUNDATION_RUNTIME_BITCODE "${FOUNDATION_RUNTIME_BITCODE_DIRECTORY}/foundation-runtime.bc")
        set(FOUNDATION_RUNTIME_BITCODE_OBJECT_DIRECTORY
            "${CMAKE_CURRENT_BINARY_DIR}/runtime-bitcode-objects")
        set(FOUNDATION_RUNTIME_BITCODE_OBJECTS)
        set(FOUNDATION_RUNTIME_BITCODE_TARGET_OPTIONS)
        if(APPLE)
            # Match the compiler's LLVM triple instead of Clang's rewritten macOS triple.
            set(FOUNDATION_RUNTIME_BITCODE_TARGET_OPTIONS
                -Xclang -triple -Xclang "${runtime_triple}")
        endif()
        if(NOT runtime_triple STREQUAL FOUNDATION_RUNTIME_BITCODE_TRIPLE)
            string(APPEND FOUNDATION_RUNTIME_BITCODE_OBJECT_DIRECTORY "/${runtime_triple}")
            set(FOUNDATION_RUNTIME_BITCODE_TARGET_OPTIONS "--target=${runtime_triple}")
        endif()
        foreach(source IN LISTS FOUNDATION_RUNTIME_BITCODE_SOURCES)
            get_filename_component(name "${source}" NAME_WE)
            set(object "${FOUNDATION_RUNTIME_BITCODE_OBJECT_DIRECTORY}/${name}.bc")
            add_custom_command(
                OUTPUT "${object}"
                COMMAND ${CMAKE_COMMAND} -E make_directory "${FOUNDATION_RUNTIME_BITCODE_OBJECT_DIRECTORY}"
                COMMAND "${FOUNDATION_SELFHOST_CLANG}" -std=c11 -O2 ${FOUNDATION_RUNTIME_BITCODE_PIC}
                    ${FOUNDATION_RUNTIME_BITCODE_TARGET_OPTIONS}
                    -Wall -Wextra -Wpedantic -Werror -emit-llvm -c "${CMAKE_CURRENT_SOURCE_DIR}/${source}"
                    -I "${CMAKE_CURRENT_SOURCE_DIR}/runtime/include"
                    "-ffile-prefix-map=${CMAKE_CURRENT_SOURCE_DIR}=foundation-sdk"
                    -o "${object}"
                DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/${source}" ${FOUNDATION_RUNTIME_BITCODE_HEADERS}
                VERBATIM
            )
            list(APPEND FOUNDATION_RUNTIME_BITCODE_OBJECTS "${object}")
        endforeach()
        add_custom_command(
            OUTPUT "${FOUNDATION_RUNTIME_BITCODE}"
            COMMAND ${CMAKE_COMMAND} -E make_directory "${FOUNDATION_RUNTIME_BITCODE_DIRECTORY}"
            COMMAND "${FOUNDATION_LLVM_LINK}" ${FOUNDATION_RUNTIME_BITCODE_OBJECTS}
                -o "${FOUNDATION_RUNTIME_BITCODE}"
            DEPENDS ${FOUNDATION_RUNTIME_BITCODE_OBJECTS}
            VERBATIM
        )
        list(APPEND FOUNDATION_RUNTIME_BITCODE_OUTPUTS "${FOUNDATION_RUNTIME_BITCODE}")
        install(FILES "${FOUNDATION_RUNTIME_BITCODE}" DESTINATION "runtime/bitcode/${runtime_triple}")
        if(FOUNDATION_THIN_RUNTIME)
            set(thin_runtime "${FOUNDATION_RUNTIME_BITCODE_DIRECTORY}/foundation-runtime.thin.bc")
            add_custom_command(
                OUTPUT "${thin_runtime}"
                COMMAND "${FOUNDATION_LLVM_OPT}" -module-summary -module-hash
                    "${FOUNDATION_RUNTIME_BITCODE}" -o "${thin_runtime}"
                DEPENDS "${FOUNDATION_RUNTIME_BITCODE}" "${FOUNDATION_LLVM_OPT}"
                VERBATIM
            )
            list(APPEND FOUNDATION_RUNTIME_BITCODE_OUTPUTS "${thin_runtime}")
            install(FILES "${thin_runtime}" DESTINATION "runtime/bitcode/${runtime_triple}")
        endif()
    endforeach()
    add_custom_target(foundation_runtime_bitcode ALL DEPENDS ${FOUNDATION_RUNTIME_BITCODE_OUTPUTS})
endif()

include(cmake/NativeRuntime.cmake)
include(cmake/WindowLetters.cmake)
if(MSVC)
    set(FOUNDATION_SELFHOST_C_COMPILER "${FOUNDATION_SELFHOST_CLANG}")
else()
    set(FOUNDATION_SELFHOST_C_COMPILER "${CMAKE_C_COMPILER}")
endif()
set(FOUNDATION_SELFHOST_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/selfhost")
set(FOUNDATION_SELFHOST_PROJECT "${FOUNDATION_SELFHOST_DIRECTORY}/project")
set(FOUNDATION_SELFHOST_STAGE1 "${FOUNDATION_SELFHOST_DIRECTORY}/stage1.c")
set(FOUNDATION_SELFHOST_STAGE2 "${FOUNDATION_SELFHOST_DIRECTORY}/stage2.c")
set(FOUNDATION_SELFHOST_STAGE3 "${FOUNDATION_SELFHOST_DIRECTORY}/stage3.c")
set(FOUNDATION_SELFHOST_STAMP "${FOUNDATION_SELFHOST_DIRECTORY}/bootstrap.stamp")
file(GLOB_RECURSE FOUNDATION_SELFHOST_LIBRARY_INPUTS CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/compiler/selfhost/src/*.fn"
    "${CMAKE_CURRENT_SOURCE_DIR}/foundation/*.fn"
    "${CMAKE_CURRENT_SOURCE_DIR}/std/*.fn"
)
list(APPEND FOUNDATION_SELFHOST_LIBRARY_INPUTS
    "${CMAKE_CURRENT_SOURCE_DIR}/compiler/selfhost/foundation.package"
)
file(GLOB_RECURSE FOUNDATION_SELFHOST_TEST_INPUTS CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/compiler/selfhost/tests/*.fn"
)
set(FOUNDATION_SELFHOST_INPUTS
    ${FOUNDATION_SELFHOST_LIBRARY_INPUTS}
    ${FOUNDATION_SELFHOST_TEST_INPUTS}
)
file(GLOB_RECURSE FOUNDATION_SDK_PACKAGE_SOURCES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/std/*.fn"
    "${CMAKE_CURRENT_SOURCE_DIR}/foundation/*.fn"
)
function(foundation_download_bootstrap_compiler output)
    string(TOLOWER "${CMAKE_HOST_SYSTEM_PROCESSOR}" host_processor)
    if(host_processor MATCHES "^(x86_64|amd64)$")
        set(host_architecture x86_64)
    elseif(host_processor MATCHES "^(aarch64|arm64)$")
        set(host_architecture aarch64)
    else()
        set(host_architecture "${host_processor}")
    endif()
    set(extension tar.gz)
    if(CMAKE_HOST_SYSTEM_NAME STREQUAL "Linux")
        set(host_system linux)
    elseif(CMAKE_HOST_SYSTEM_NAME STREQUAL "Darwin")
        set(host_system macos)
    elseif(CMAKE_HOST_SYSTEM_NAME STREQUAL "Windows")
        set(host_system windows)
        set(extension zip)
    else()
        set(host_system "${CMAKE_HOST_SYSTEM_NAME}")
    endif()
    set(digests
        "linux-x86_64=cb19882bd2e6487aaab2a492aa27e7dbb60dc8423256ef17329424381a9f1e02"
        "linux-aarch64=55c7ea8b31b22be695b303ef1ec818a7ef5e4a3aafaa3759095f2a0cddfbdf36"
        "macos-aarch64=5e366f57bb77a2901f0b6b684dafb6d4e8896524baeb3e9fef2dde0b0720f8c5"
        "macos-x86_64=1bb9ba820f364a963c6df436f4a438ac61ac1502fc6619c0c10b3ead81093f63"
        "windows-x86_64=5ac249bf5c9e4519f1efe0e16d8efb522afa33ca8a9ae36c1bc7590eeff73f16"
        "windows-aarch64=56f9e5d99d7d10b5c41db422af960205325540dc31b68141e47e4144101a6c16")
    set(host "${host_system}-${host_architecture}")
    set(digest "")
    foreach(entry IN LISTS digests)
        if(entry MATCHES "^${host}=(.+)$")
            set(digest "${CMAKE_MATCH_1}")
        endif()
    endforeach()
    if(digest STREQUAL "")
        message(FATAL_ERROR
            "Foundation ${FOUNDATION_BOOTSTRAP_VERSION} has no SDK for ${host}; set "
            "FOUNDATION_BOOTSTRAP_COMPILER or FOUNDATION_BOOTSTRAP_SOURCE")
    endif()
    set(archive_name "foundation-${FOUNDATION_BOOTSTRAP_VERSION}-${host}.${extension}")
    set(directory "${CMAKE_CURRENT_BINARY_DIR}/bootstrap-sdk")
    set(archive "${directory}/${archive_name}")
    set(root "${directory}/${FOUNDATION_BOOTSTRAP_VERSION}")
    if(NOT EXISTS "${root}/complete")
        message(STATUS "Downloading the Foundation ${FOUNDATION_BOOTSTRAP_VERSION} bootstrap SDK")
        file(DOWNLOAD
            "${FOUNDATION_BOOTSTRAP_RELEASES}/v${FOUNDATION_BOOTSTRAP_VERSION}/${archive_name}"
            "${archive}"
            EXPECTED_HASH "SHA256=${digest}"
            STATUS download_status)
        list(GET download_status 0 download_code)
        if(NOT download_code EQUAL 0)
            list(GET download_status 1 download_message)
            message(FATAL_ERROR
                "cannot download ${archive_name}: ${download_message}; set "
                "FOUNDATION_BOOTSTRAP_COMPILER or FOUNDATION_BOOTSTRAP_SOURCE")
        endif()
        file(REMOVE_RECURSE "${root}")
        file(ARCHIVE_EXTRACT INPUT "${archive}" DESTINATION "${root}")
        file(REMOVE "${archive}")
        file(TOUCH "${root}/complete")
    endif()
    file(GLOB_RECURSE compilers "${root}/*/bin/foundationc${CMAKE_EXECUTABLE_SUFFIX}")
    list(LENGTH compilers count)
    if(NOT count EQUAL 1)
        message(FATAL_ERROR "the bootstrap SDK in ${root} has no single bin/foundationc")
    endif()
    set(${output} "${compilers}" PARENT_SCOPE)
endfunction()

if(FOUNDATION_BOOTSTRAP_SOURCE)
    if(FOUNDATION_BOOTSTRAP_COMPILER)
        message(FATAL_ERROR "Select a single bootstrap source or compiler")
    endif()
    if(NOT EXISTS "${FOUNDATION_BOOTSTRAP_SOURCE}" OR IS_DIRECTORY "${FOUNDATION_BOOTSTRAP_SOURCE}")
        message(FATAL_ERROR "Cannot read bootstrap source: ${FOUNDATION_BOOTSTRAP_SOURCE}")
    endif()
    if(FOUNDATION_BOOTSTRAP_SOURCE MATCHES "\\.tar\\.xz$")
        set(unpacked "${CMAKE_CURRENT_BINARY_DIR}/bootstrap-source")
        file(ARCHIVE_EXTRACT INPUT "${FOUNDATION_BOOTSTRAP_SOURCE}" DESTINATION "${unpacked}")
        set(FOUNDATION_BOOTSTRAP_SOURCE "${unpacked}/foundationc.c")
    endif()
    set(FOUNDATION_SELFHOST_SEED $<TARGET_FILE:foundationc_seed>)
    set(FOUNDATION_SELFHOST_SEED_DEPENDENCY foundationc_seed)
    message(STATUS "Self-hosted compiler seed source: ${FOUNDATION_BOOTSTRAP_SOURCE}")
elseif(FOUNDATION_BOOTSTRAP_COMPILER)
    if(NOT EXISTS "${FOUNDATION_BOOTSTRAP_COMPILER}")
        message(FATAL_ERROR
            "FOUNDATION_BOOTSTRAP_COMPILER does not exist: ${FOUNDATION_BOOTSTRAP_COMPILER}")
    endif()
    set(FOUNDATION_SELFHOST_SEED "${FOUNDATION_BOOTSTRAP_COMPILER}")
    set(FOUNDATION_SELFHOST_SEED_DEPENDENCY "${FOUNDATION_BOOTSTRAP_COMPILER}")
    message(STATUS "Self-hosted compiler seed: ${FOUNDATION_BOOTSTRAP_COMPILER}")
else()
    foundation_download_bootstrap_compiler(FOUNDATION_SELFHOST_SEED)
    set(FOUNDATION_SELFHOST_SEED_DEPENDENCY "${FOUNDATION_SELFHOST_SEED}")
    message(STATUS "Self-hosted compiler seed: ${FOUNDATION_SELFHOST_SEED}")
endif()
add_custom_command(
    OUTPUT "${FOUNDATION_SELFHOST_PROJECT}/foundation.package"
    COMMAND ${CMAKE_COMMAND} -E rm -rf "${FOUNDATION_SELFHOST_PROJECT}"
    COMMAND ${CMAKE_COMMAND} -E make_directory "${FOUNDATION_SELFHOST_PROJECT}"
    COMMAND ${CMAKE_COMMAND} -E copy
        "${CMAKE_CURRENT_SOURCE_DIR}/compiler/selfhost/foundation.package"
        "${FOUNDATION_SELFHOST_PROJECT}/foundation.package"
    COMMAND ${CMAKE_COMMAND} -E copy_directory
        "${CMAKE_CURRENT_SOURCE_DIR}/compiler/selfhost/src"
        "${FOUNDATION_SELFHOST_PROJECT}/src"
    COMMAND ${CMAKE_COMMAND} -E copy_directory
        "${CMAKE_CURRENT_SOURCE_DIR}/compiler/selfhost/tests"
        "${FOUNDATION_SELFHOST_PROJECT}/tests"
    DEPENDS ${FOUNDATION_SELFHOST_INPUTS}
    VERBATIM
)
# The library of this tree can need a newer language than the seed reads, so a released compiler
# builds the first stage with the library it came with.
set(FOUNDATION_SELFHOST_SEED_ROOT "${CMAKE_CURRENT_SOURCE_DIR}")
if(NOT FOUNDATION_BOOTSTRAP_SOURCE)
    get_filename_component(seed_root "${FOUNDATION_SELFHOST_SEED}" DIRECTORY)
    get_filename_component(seed_root "${seed_root}" DIRECTORY)
    if(EXISTS "${seed_root}/std/text/text.fn")
        set(FOUNDATION_SELFHOST_SEED_ROOT "${seed_root}")
    endif()
endif()
add_custom_command(
    OUTPUT "${FOUNDATION_SELFHOST_STAGE1}"
    COMMAND ${CMAKE_COMMAND} -E env
        "FOUNDATION_SDK_ROOT=${FOUNDATION_SELFHOST_SEED_ROOT}"
        ${FOUNDATION_SELFHOST_SEED} package resolve
        "${FOUNDATION_SELFHOST_PROJECT}"
        --target "${FOUNDATION_SELFHOST_TARGET}"
    COMMAND ${CMAKE_COMMAND} -E env
        "FOUNDATION_SDK_ROOT=${FOUNDATION_SELFHOST_SEED_ROOT}"
        ${FOUNDATION_SELFHOST_SEED} emit-c
        "${FOUNDATION_SELFHOST_PROJECT}"
        -o "${FOUNDATION_SELFHOST_STAGE1}"
    DEPENDS ${FOUNDATION_SELFHOST_SEED_DEPENDENCY} "${FOUNDATION_SELFHOST_PROJECT}/foundation.package"
    VERBATIM
)
add_library(foundation_selfhost_llvm_target OBJECT
    compiler/src/llvm_target.cpp
    compiler/src/llvm_calls.cpp
    compiler/src/llvm_session.cpp
)
add_library(foundation_shell_cache OBJECT compiler/src/shell_cache.c)
target_include_directories(foundation_shell_cache PRIVATE runtime/include)
add_library(foundation_shell_host OBJECT
    compiler/src/build_helpers.c
    compiler/src/companion_process.c
    compiler/src/native_state.c
    compiler/src/object_file.c
    compiler/src/process_memory.c
    compiler/src/shell_batch.c
    compiler/src/shell_terminal.c
)
target_include_directories(foundation_shell_host PRIVATE runtime/include)
if(WIN32)
    target_link_libraries(foundation_shell_host INTERFACE advapi32)
endif()
target_include_directories(foundation_selfhost_llvm_target PRIVATE compiler/include runtime/include)
target_include_directories(foundation_selfhost_llvm_target SYSTEM PRIVATE ${LLVM_INCLUDE_DIRS})
target_compile_options(foundation_selfhost_llvm_target PRIVATE ${FOUNDATION_LLVM_DEFINITIONS})
if(NOT LLVM_ENABLE_RTTI)
    if(MSVC)
        target_compile_options(foundation_selfhost_llvm_target PRIVATE $<$<COMPILE_LANGUAGE:CXX>:/GR->)
    else()
        target_compile_options(foundation_selfhost_llvm_target PRIVATE $<$<COMPILE_LANGUAGE:CXX>:-fno-rtti>)
    endif()
endif()

function(foundation_bootstrap_tool target source)
    add_executable(${target} EXCLUDE_FROM_ALL "${source}")
    set_target_properties(${target} PROPERTIES LINKER_LANGUAGE CXX)
    target_include_directories(${target} PRIVATE runtime/include)
    target_link_libraries(${target} PRIVATE foundation_runtime
        foundation_selfhost_llvm_target foundation_shell_host foundation_shell_cache
        ${FOUNDATION_LLVM_LIBRARIES})
    if(MSVC)
        target_link_options(${target} PRIVATE /STACK:16777216)
    endif()
endfunction()

if(FOUNDATION_BOOTSTRAP_SOURCE)
    foundation_bootstrap_tool(foundationc_seed "${FOUNDATION_BOOTSTRAP_SOURCE}")
endif()
foundation_bootstrap_tool(foundationc_selfhost_stage1 "${FOUNDATION_SELFHOST_STAGE1}")
set_target_properties(foundationc_selfhost_stage1 PROPERTIES OUTPUT_NAME foundationc-selfhost-stage1)
add_custom_command(
    OUTPUT "${FOUNDATION_SELFHOST_STAGE2}"
    COMMAND ${CMAKE_COMMAND} -E env
        "FOUNDATION_SDK_ROOT=${CMAKE_CURRENT_SOURCE_DIR}"
        $<TARGET_FILE:foundationc_selfhost_stage1> package resolve
        "${FOUNDATION_SELFHOST_PROJECT}"
        --target "${FOUNDATION_SELFHOST_TARGET}"
    COMMAND ${CMAKE_COMMAND} -E env
        "FOUNDATION_SDK_ROOT=${CMAKE_CURRENT_SOURCE_DIR}"
        $<TARGET_FILE:foundationc_selfhost_stage1> emit-c
        "${FOUNDATION_SELFHOST_PROJECT}"
        -o "${FOUNDATION_SELFHOST_STAGE2}"
    DEPENDS foundationc_selfhost_stage1 "${FOUNDATION_SELFHOST_STAGE1}"
        "${FOUNDATION_SELFHOST_PROJECT}/foundation.package"
    VERBATIM
)
if(FOUNDATION_COMPILER_BACKEND STREQUAL "forge")
    set(forge_host OFF)
    if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND
       CMAKE_SYSTEM_PROCESSOR MATCHES "^(x86_64|AMD64|aarch64|arm64)$")
        set(forge_host ON)
    elseif(WIN32 AND CMAKE_SYSTEM_PROCESSOR MATCHES "^(x86_64|AMD64|ARM64|aarch64)$")
        set(forge_host ON)
    endif()
    if(NOT forge_host)
        message(FATAL_ERROR
            "Forge translates the compiler only on Linux and Windows for x86-64 and ARM64")
    endif()
    # The C of the second stage still comes from the first one, and has to match what this
    # compiler emits.
    set(FOUNDATION_SELFHOST_OBJECT
        "${FOUNDATION_SELFHOST_DIRECTORY}/foundationc${CMAKE_C_OUTPUT_EXTENSION}")
    add_custom_command(
        OUTPUT "${FOUNDATION_SELFHOST_OBJECT}"
        COMMAND ${CMAKE_COMMAND} -E env
            "FOUNDATION_SDK_ROOT=${CMAKE_CURRENT_SOURCE_DIR}"
            $<TARGET_FILE:foundationc_selfhost_stage1> emit-native
            "${FOUNDATION_SELFHOST_PROJECT}"
            -o "${FOUNDATION_SELFHOST_OBJECT}"
            --release
        DEPENDS foundationc_selfhost_stage1 "${FOUNDATION_SELFHOST_STAGE2}"
        VERBATIM
    )
    set_source_files_properties("${FOUNDATION_SELFHOST_OBJECT}" PROPERTIES
        EXTERNAL_OBJECT TRUE GENERATED TRUE)
    add_executable(foundationc "${FOUNDATION_SELFHOST_OBJECT}")
else()
    add_executable(foundationc "${FOUNDATION_SELFHOST_STAGE2}")
endif()
set_target_properties(foundationc PROPERTIES
    LINKER_LANGUAGE CXX
)
target_include_directories(foundationc PRIVATE runtime/include)
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    set_target_properties(foundationc PROPERTIES ENABLE_EXPORTS ON)
    target_link_libraries(foundationc PRIVATE "$<LINK_LIBRARY:WHOLE_ARCHIVE,foundation_runtime>")
else()
    target_link_libraries(foundationc PRIVATE foundation_runtime)
endif()
set(FOUNDATION_LIBEXEC_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/libexec/foundation")
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    # LLVM takes longer to load than Forge takes to check a program, so only the
    # commands that need it open its library.
    set_target_properties(foundation_selfhost_llvm_target PROPERTIES POSITION_INDEPENDENT_CODE ON)
    add_library(foundation_llvm MODULE compiler/src/llvm_library.c)
    set_target_properties(foundation_llvm PROPERTIES
        PREFIX "" OUTPUT_NAME foundation-llvm LINKER_LANGUAGE CXX C_VISIBILITY_PRESET hidden
        LIBRARY_OUTPUT_DIRECTORY "${FOUNDATION_LIBEXEC_DIRECTORY}")
    target_include_directories(foundation_llvm PRIVATE compiler/include runtime/include)
    target_link_libraries(foundation_llvm PRIVATE
        foundation_selfhost_llvm_target ${FOUNDATION_LLVM_LIBRARIES})
    target_link_options(foundation_llvm PRIVATE -Wl,--exclude-libs,ALL -Wl,-Bsymbolic)
    target_sources(foundationc PRIVATE compiler/src/llvm_loader.c)
    target_include_directories(foundationc PRIVATE compiler/include)
    target_link_libraries(foundationc PRIVATE
        foundation_shell_host foundation_shell_cache ${CMAKE_DL_LIBS})
    add_dependencies(foundationc foundation_llvm)
else()
    target_link_libraries(foundationc PRIVATE
        foundation_selfhost_llvm_target foundation_shell_host foundation_shell_cache
        ${FOUNDATION_LLVM_LIBRARIES})
endif()
if(TARGET foundation_runtime_bitcode)
    add_dependencies(foundationc foundation_runtime_bitcode)
endif()
if(TARGET foundation_native_runtime)
    add_dependencies(foundationc foundation_native_runtime)
endif()
add_custom_command(
    OUTPUT "${FOUNDATION_SELFHOST_STAMP}"
    BYPRODUCTS "${FOUNDATION_SELFHOST_STAGE3}"
    COMMAND ${CMAKE_COMMAND} -E env
        "FOUNDATION_SDK_ROOT=${CMAKE_CURRENT_SOURCE_DIR}"
        $<TARGET_FILE:foundationc> emit-c
        "${FOUNDATION_SELFHOST_PROJECT}"
        -o "${FOUNDATION_SELFHOST_STAGE3}"
    COMMAND ${CMAKE_COMMAND} -E compare_files
        "${FOUNDATION_SELFHOST_STAGE2}"
        "${FOUNDATION_SELFHOST_STAGE3}"
    COMMAND ${CMAKE_COMMAND} -E touch "${FOUNDATION_SELFHOST_STAMP}"
    DEPENDS foundationc "${FOUNDATION_SELFHOST_STAGE2}"
    VERBATIM
)
set(FOUNDATION_SELFHOST_STAMPS "${FOUNDATION_SELFHOST_STAMP}")
if(FOUNDATION_COMPILER_BACKEND STREQUAL "forge")
    # The compiler that Forge built has to build itself the way the compiler in C did.
    set(forge_stamp "${FOUNDATION_SELFHOST_DIRECTORY}/forge.stamp")
    set(forge_next "${FOUNDATION_SELFHOST_DIRECTORY}/foundationc-next${CMAKE_C_OUTPUT_EXTENSION}")
    add_custom_command(
        OUTPUT "${forge_stamp}"
        BYPRODUCTS "${forge_next}"
        COMMAND ${CMAKE_COMMAND} -E env
            "FOUNDATION_SDK_ROOT=${CMAKE_CURRENT_SOURCE_DIR}"
            $<TARGET_FILE:foundationc> emit-native
            "${FOUNDATION_SELFHOST_PROJECT}"
            -o "${forge_next}"
            --release
        COMMAND ${CMAKE_COMMAND} -E compare_files "${FOUNDATION_SELFHOST_OBJECT}" "${forge_next}"
        COMMAND ${CMAKE_COMMAND} -E touch "${forge_stamp}"
        DEPENDS foundationc "${FOUNDATION_SELFHOST_OBJECT}"
        VERBATIM
    )
    list(APPEND FOUNDATION_SELFHOST_STAMPS "${forge_stamp}")
endif()
add_custom_target(foundation_selfhost_bootstrap
    DEPENDS ${FOUNDATION_SELFHOST_STAMPS}
)
find_program(FOUNDATION_GST_INSPECT gst-inspect-1.0)
# Hosted cross builds for Linux on ARM64 need the target C library: a configured sysroot, or the
# multiarch layout of the build machine. An emulator, when present, runs the outputs.
set(FOUNDATION_CROSS_SYSROOT "" CACHE PATH "Sysroot of aarch64-unknown-linux-gnu for tests")
if(FOUNDATION_CROSS_SYSROOT STREQUAL "" AND
   EXISTS "/usr/lib/aarch64-linux-gnu/crt1.o" AND EXISTS "/usr/lib/aarch64-linux-gnu/crti.o")
    set(FOUNDATION_CROSS_TEST_SYSROOT "/")
else()
    set(FOUNDATION_CROSS_TEST_SYSROOT "${FOUNDATION_CROSS_SYSROOT}")
endif()
find_program(FOUNDATION_QEMU_AARCH64 NAMES qemu-aarch64 qemu-aarch64-static)
set(FOUNDATION_QEMU_AARCH64_PREFIX "/usr/aarch64-linux-gnu" CACHE PATH
    "Library prefix qemu-aarch64 uses to run the cross test outputs")
set(FOUNDATION_CROSS_TESTS OFF)
if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND NOT FOUNDATION_CROSS_TEST_SYSROOT STREQUAL "" AND
   "AArch64" IN_LIST LLVM_TARGETS_TO_BUILD AND
   NOT CMAKE_SYSTEM_PROCESSOR MATCHES "^(aarch64|arm64|ARM64)$")
    set(FOUNDATION_CROSS_TESTS ON)
endif()
if(FOUNDATION_STAGE0_SOURCE)
    # Both compilers read the library that stage0 understands, so their output can be compared.
    set(FOUNDATION_SELFHOST_PARITY_CHECK
        ${CMAKE_COMMAND} -E env
            "FOUNDATION_SDK_ROOT=${FOUNDATION_STAGE0_ROOT}"
            "FOUNDATION_CLANG=${FOUNDATION_SELFHOST_CLANG}"
            "FOUNDATION_C_COMPILER=${FOUNDATION_SELFHOST_C_COMPILER}"
            "FOUNDATION_ARCHIVER=${CMAKE_AR}"
            ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSTAGE0=$<TARGET_FILE:foundationc-stage0>
            -DROOT=${CMAKE_CURRENT_SOURCE_DIR}
            -DPROJECT=${FOUNDATION_SELFHOST_PROJECT}
            -DOUTPUT_DIRECTORY=${FOUNDATION_SELFHOST_DIRECTORY}/verify
            -DEXECUTABLE_SUFFIX=${CMAKE_EXECUTABLE_SUFFIX}
            -DC_COMPILER=${CMAKE_C_COMPILER}
            -DCXX_COMPILER=${CMAKE_CXX_COMPILER}
            -DC_COMPILER_ID=${CMAKE_C_COMPILER_ID}
            -DSYSTEM_NAME=${CMAKE_SYSTEM_NAME}
            -DSYSTEM_PROCESSOR=${CMAKE_SYSTEM_PROCESSOR}
            -DNM=${CMAKE_NM}
            -DAR=${CMAKE_AR}
            -DREADELF=${CMAKE_READELF}
            -DGST_INSPECT=${FOUNDATION_GST_INSPECT}
            -DGDB=${FOUNDATION_GDB}
            -DHOST_TRIPLE=${LLVM_HOST_TRIPLE}
            "-DWASM_LLVM_TARGET=$<IN_LIST:WebAssembly,${LLVM_TARGETS_TO_BUILD}>"
            -DCROSS_TESTS=${FOUNDATION_CROSS_TESTS}
            -DCROSS_SYSROOT=${FOUNDATION_CROSS_TEST_SYSROOT}
            -DQEMU=${FOUNDATION_QEMU_AARCH64}
            -DQEMU_PREFIX=${FOUNDATION_QEMU_AARCH64_PREFIX}
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-selfhost.cmake
    )
    set(parity_command COMMAND ${FOUNDATION_SELFHOST_PARITY_CHECK})
endif()
set(FOUNDATION_SELFHOST_FRAME_CHECK
    ${CMAKE_COMMAND} -E env
        "FOUNDATION_SDK_ROOT=${CMAKE_CURRENT_SOURCE_DIR}"
        "FOUNDATION_CLANG=${FOUNDATION_SELFHOST_CLANG}"
        "FOUNDATION_C_COMPILER=${FOUNDATION_SELFHOST_C_COMPILER}"
        "FOUNDATION_ARCHIVER=${CMAKE_AR}"
        ${CMAKE_COMMAND}
        -DCOMPILER=$<TARGET_FILE:foundationc>
        -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/frames/elision.fn
        -DWORK=${FOUNDATION_SELFHOST_DIRECTORY}/frame-elision-test
        -DCHECK_SELFHOST_OPTIMIZATIONS=ON
        -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-frame-elision.cmake
)
add_custom_target(foundation_selfhost_verify
    ${parity_command}
    COMMAND ${FOUNDATION_SELFHOST_FRAME_CHECK}
    VERBATIM
)
add_dependencies(foundation_selfhost_verify foundation_selfhost_bootstrap)
function(foundation_compiler_tool name)
    set(project "${FOUNDATION_SELFHOST_DIRECTORY}/${name}")
    set(directory "${CMAKE_CURRENT_SOURCE_DIR}/compiler/selfhost/${name}")
    set(json "${CMAKE_CURRENT_SOURCE_DIR}/compiler/selfhost/ls/ls_json.fn")
    file(GLOB inputs CONFIGURE_DEPENDS "${directory}/*.fn")
    # Forge hosts translate the tool as they translate the compiler: emit-native in release.
    # Other hosts keep the C output.
    set(forge_host OFF)
    if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND
       CMAKE_SYSTEM_PROCESSOR MATCHES "^(x86_64|AMD64|aarch64|arm64)$")
        set(forge_host ON)
    endif()
    if(forge_host)
        set(output "${FOUNDATION_SELFHOST_DIRECTORY}/foundation-${name}${CMAKE_C_OUTPUT_EXTENSION}")
        set(emit emit-native "${project}" -o "${output}" --release)
    else()
        set(output "${FOUNDATION_SELFHOST_DIRECTORY}/foundation-${name}.c")
        set(emit emit-c "${project}" -o "${output}")
    endif()
    add_custom_command(
        OUTPUT "${output}"
        COMMAND ${CMAKE_COMMAND} -E rm -rf "${project}"
        COMMAND ${CMAKE_COMMAND} -E make_directory "${project}"
        COMMAND ${CMAKE_COMMAND} -E copy
            "${CMAKE_CURRENT_SOURCE_DIR}/compiler/selfhost/foundation.package" "${project}"
        COMMAND ${CMAKE_COMMAND} -E copy_directory
            "${CMAKE_CURRENT_SOURCE_DIR}/compiler/selfhost/src" "${project}/src"
        COMMAND ${CMAKE_COMMAND} -E rm "${project}/src/main.fn"
        COMMAND ${CMAKE_COMMAND} -E copy "${json}" "${project}/src"
        COMMAND ${CMAKE_COMMAND} -E copy_directory "${directory}" "${project}/src"
        COMMAND ${CMAKE_COMMAND} -E env
            "FOUNDATION_SDK_ROOT=${CMAKE_CURRENT_SOURCE_DIR}"
            $<TARGET_FILE:foundationc> package resolve "${project}"
            --target "${FOUNDATION_SELFHOST_TARGET}"
        COMMAND ${CMAKE_COMMAND} -E env
            "FOUNDATION_SDK_ROOT=${CMAKE_CURRENT_SOURCE_DIR}"
            $<TARGET_FILE:foundationc> ${emit}
        DEPENDS foundationc ${FOUNDATION_SELFHOST_LIBRARY_INPUTS} ${inputs} "${json}"
        VERBATIM
    )
    if(forge_host)
        set_source_files_properties("${output}" PROPERTIES
            EXTERNAL_OBJECT TRUE GENERATED TRUE)
    endif()
    add_executable(foundation-${name} "${output}" ${ARGN})
    target_link_libraries(foundation-${name} PRIVATE foundation_runtime)
endfunction()

foundation_compiler_tool(mcp compiler/src/mcp_transport.c)
target_link_libraries(foundation-mcp PRIVATE foundation_shell_cache)
foundation_compiler_tool(ls)
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    # The server opens the library of LLVM that the compiler has, instead of holding another one.
    target_sources(foundation-ls PRIVATE compiler/src/llvm_loader.c)
    target_include_directories(foundation-ls PRIVATE compiler/include)
    target_link_libraries(foundation-ls PRIVATE
        foundation_shell_host foundation_shell_cache ${CMAKE_DL_LIBS})
    add_dependencies(foundation-ls foundation_llvm)
    # The names of local symbols serve no one who installs these.
    foreach(installed IN ITEMS foundationc foundation_llvm foundation-ls foundation-mcp)
        target_link_options(${installed} PRIVATE $<$<CONFIG:Release>:-s>)
    endforeach()
else()
    set_target_properties(foundation-ls PROPERTIES LINKER_LANGUAGE CXX)
    target_link_libraries(foundation-ls PRIVATE
        foundation_selfhost_llvm_target foundation_shell_host foundation_shell_cache
        ${FOUNDATION_LLVM_LIBRARIES})
endif()
if(MSVC)
    target_link_options(foundation-ls PRIVATE /STACK:16777216)
    target_link_options(foundation-mcp PRIVATE /STACK:16777216)
    target_link_options(foundationc PRIVATE /STACK:16777216)
endif()

set(FOUNDATION_LIBEXEC_OUTPUTS)
function(foundation_libexec_program source_directory build_directory executable)
    file(GLOB_RECURSE program_sources CONFIGURE_DEPENDS "${source_directory}/*.fn")
    add_custom_command(
        OUTPUT "${executable}"
        COMMAND ${CMAKE_COMMAND} -E rm -rf "${build_directory}"
        COMMAND ${CMAKE_COMMAND} -E copy_directory "${source_directory}" "${build_directory}"
        COMMAND ${CMAKE_COMMAND} -E env
            "FOUNDATION_SDK_ROOT=${CMAKE_CURRENT_SOURCE_DIR}"
            $<TARGET_FILE:foundationc> package resolve "${build_directory}"
        COMMAND ${CMAKE_COMMAND} -E env
            "FOUNDATION_SDK_ROOT=${CMAKE_CURRENT_SOURCE_DIR}"
            "FOUNDATION_CLANG=${FOUNDATION_SELFHOST_CLANG}"
            "FOUNDATION_C_COMPILER=${FOUNDATION_SELFHOST_C_COMPILER}"
            $<TARGET_FILE:foundationc> build "${build_directory}" --release -o "${executable}"
        DEPENDS foundationc foundation_runtime "${source_directory}/foundation.package"
            ${program_sources} ${FOUNDATION_SDK_PACKAGE_SOURCES}
        VERBATIM
    )
    set(FOUNDATION_LIBEXEC_OUTPUTS ${FOUNDATION_LIBEXEC_OUTPUTS} "${executable}" PARENT_SCOPE)
endfunction()
foreach(generator IN ITEMS zig rust go-cgo go-dynamic vala)
    foundation_libexec_program(
        "${CMAKE_CURRENT_SOURCE_DIR}/generators/${generator}"
        "${FOUNDATION_LIBEXEC_DIRECTORY}/generators/${generator}"
        "${FOUNDATION_LIBEXEC_DIRECTORY}/generators/${generator}/generator${CMAKE_EXECUTABLE_SUFFIX}"
    )
endforeach()
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    foundation_libexec_program(
        "${CMAKE_CURRENT_SOURCE_DIR}/tools/generator-sandbox"
        "${CMAKE_CURRENT_BINARY_DIR}/generator-sandbox"
        "${FOUNDATION_LIBEXEC_DIRECTORY}/generator-sandbox"
    )
    set(fnsh_source "${CMAKE_CURRENT_SOURCE_DIR}/tools/fnsh")
    set(fnsh_c "${CMAKE_CURRENT_BINARY_DIR}/fnsh.c")
    file(GLOB_RECURSE fnsh_sources CONFIGURE_DEPENDS "${fnsh_source}/src/*.fn")
    add_custom_command(
        OUTPUT "${fnsh_c}"
        COMMAND ${CMAKE_COMMAND} -E env
            "FOUNDATION_SDK_ROOT=${CMAKE_CURRENT_SOURCE_DIR}"
            $<TARGET_FILE:foundationc> emit-c "${fnsh_source}" -o "${fnsh_c}"
        DEPENDS foundationc "${fnsh_source}/foundation.package"
            "${fnsh_source}/foundation.lock" ${fnsh_sources} ${FOUNDATION_SDK_PACKAGE_SOURCES}
        VERBATIM
    )
    add_executable(fnsh "${fnsh_c}")
    set_target_properties(fnsh PROPERTIES
        LINKER_LANGUAGE CXX
        RUNTIME_OUTPUT_DIRECTORY "${FOUNDATION_LIBEXEC_DIRECTORY}"
    )
    target_link_libraries(fnsh PRIVATE foundation_runtime foundation_shell_cache m)
    # The names of local symbols serve no one who installs these.
    target_link_options(fnsh PRIVATE $<$<CONFIG:Release>:-s>)
endif()
add_custom_target(foundation_libexec ALL DEPENDS ${FOUNDATION_LIBEXEC_OUTPUTS})

include(GNUInstallDirs)
if(TARGET fnsh)
    add_dependencies(foundation_libexec fnsh)
    install(TARGETS fnsh RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
endif()
if(FOUNDATION_BUILD_FNSH_COMPACT)
    if(NOT CMAKE_SYSTEM_NAME STREQUAL "Linux")
        message(FATAL_ERROR "fnsh-sh-compact requires a Linux target")
    endif()
    set(compact_source "${CMAKE_CURRENT_SOURCE_DIR}/tools/fnsh-sh-compact")
    set(compact_c "${CMAKE_CURRENT_BINARY_DIR}/fnsh-sh-compact.c")
    file(GLOB_RECURSE compact_sources CONFIGURE_DEPENDS "${compact_source}/src/*.fn")
    add_custom_command(
        OUTPUT "${compact_c}"
        COMMAND ${CMAKE_COMMAND} -E env
            "FOUNDATION_SDK_ROOT=${CMAKE_CURRENT_SOURCE_DIR}"
            $<TARGET_FILE:foundationc> emit-c "${compact_source}" -o "${compact_c}"
        DEPENDS foundationc "${compact_source}/foundation.package"
            "${compact_source}/foundation.lock" ${compact_sources} ${FOUNDATION_SDK_PACKAGE_SOURCES}
        VERBATIM
    )
    add_executable(fnsh-sh-compact "${compact_c}")
    target_include_directories(fnsh-sh-compact PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/runtime/include")
    target_compile_options(fnsh-sh-compact PRIVATE -Os -ffunction-sections -fdata-sections)
    target_link_options(fnsh-sh-compact PRIVATE -static -Wl,--gc-sections -s)
    target_link_libraries(fnsh-sh-compact PRIVATE foundation_runtime m)
    install(TARGETS fnsh-sh-compact RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
endif()
# The C of the compiler is long and repeats itself, so the SDK has it packed.
install(CODE "
    set(place \"\$ENV{DESTDIR}\${CMAKE_INSTALL_PREFIX}/share/foundation/bootstrap\")
    file(MAKE_DIRECTORY \"\${place}\")
    configure_file([[${FOUNDATION_SELFHOST_STAGE2}]] \"\${place}/foundationc.c\" COPYONLY)
    execute_process(
        COMMAND \"\${CMAKE_COMMAND}\" -E tar cJf foundationc.c.tar.xz foundationc.c
        WORKING_DIRECTORY \"\${place}\" COMMAND_ERROR_IS_FATAL ANY)
    file(REMOVE \"\${place}/foundationc.c\")
")
install(TARGETS foundation-ls foundation-mcp RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(PROGRAMS $<TARGET_FILE:foundationc>
        DESTINATION ${CMAKE_INSTALL_BINDIR}
        RENAME foundationc${CMAKE_EXECUTABLE_SUFFIX})
if(WIN32)
    install(PROGRAMS $<TARGET_FILE:foundationc>
            DESTINATION ${CMAKE_INSTALL_BINDIR}
            RENAME foundationc-selfhost${CMAKE_EXECUTABLE_SUFFIX})
else()
    install(CODE "
        file(CREATE_LINK foundationc
            \"\$ENV{DESTDIR}\${CMAKE_INSTALL_PREFIX}/${CMAKE_INSTALL_BINDIR}/foundationc-selfhost\"
            SYMBOLIC)
    ")
endif()
if(TARGET foundation_openssl_provider)
    install(TARGETS foundation_openssl_provider foundation_openssl_bindings
            ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR})
    install(FILES providers/openssl/foundation_openssl.h DESTINATION include/foundation)
endif()
if(TARGET foundation_sdl_provider)
    install(TARGETS foundation_sdl_provider ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR})
endif()
install(FILES providers/sdl/include/foundation/ui.h DESTINATION include/foundation)
if(TARGET foundation_wamr_provider)
    install(TARGETS foundation_wamr_provider
        LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
        RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
    )
endif()
include(cmake/InstallLibrary.cmake)
install(DIRECTORY runtime/js/ DESTINATION runtime/js FILES_MATCHING PATTERN "*.mjs" PATTERN "*.css")
install(DIRECTORY "${FOUNDATION_LIBEXEC_DIRECTORY}/" DESTINATION libexec/foundation
        USE_SOURCE_PERMISSIONS)
install(FILES
        providers/openssl/foundation_openssl.c
        providers/openssl/foundation_openssl.h
        providers/openssl/foundation_openssl_bindings.c
        providers/openssl/foundation_openssl_quic.c
        providers/openssl/README.md
        DESTINATION providers/openssl)
install(DIRECTORY providers/sdl/ DESTINATION providers/sdl)
install(DIRECTORY providers/window/ DESTINATION providers/window PATTERN "tests" EXCLUDE)
install(DIRECTORY skills/foundation/ DESTINATION skills/foundation)
install(DIRECTORY docs/ DESTINATION docs FILES_MATCHING PATTERN "*.md")
install(FILES "${CMAKE_CURRENT_BINARY_DIR}/mcp-assets/reference.txt"
        DESTINATION share/foundation/mcp)
install(DIRECTORY tools/mcp/templates/ DESTINATION share/foundation/mcp/templates)
install(FILES tools/registry/packages.txt DESTINATION share/foundation)
install(DIRECTORY tools/debugger/ DESTINATION share/foundation/debugger
        FILES_MATCHING PATTERN "*.py")
install(DIRECTORY tools/vite/ DESTINATION share/foundation/vite
        USE_SOURCE_PERMISSIONS PATTERN "node_modules" EXCLUDE)
install(FILES tools/fnsh/src/prelude.fn DESTINATION share/foundation/fnsh)

install(DIRECTORY examples/ DESTINATION examples
        FILES_MATCHING
        PATTERN "*.fn"
        PATTERN "*.c"
        PATTERN "*.h"
        PATTERN "*.md"
        PATTERN "*.out"
        PATTERN "CMakeLists.txt"
        PATTERN "foundation.package"
        PATTERN "foundation.lock")

if(MSVC)
    target_compile_options(foundation_runtime PRIVATE /W4)
    target_compile_options(foundation-ls PRIVATE /W4 $<$<NOT:$<CONFIG:Debug>>:/O2>)
    target_compile_options(foundation-mcp PRIVATE /W4 $<$<NOT:$<CONFIG:Debug>>:/O2>)
    target_compile_options(foundationc_selfhost_stage1 PRIVATE
        /W4 /bigobj $<$<NOT:$<CONFIG:Debug>>:/O2>
    )
    target_compile_options(foundationc PRIVATE
        /W4 /bigobj $<$<NOT:$<CONFIG:Debug>>:/O2>
    )
    if(FOUNDATION_WARNINGS_AS_ERRORS)
        target_compile_options(foundation_runtime PRIVATE /WX)
        target_compile_options(foundation-ls PRIVATE /WX)
        target_compile_options(foundation-mcp PRIVATE /WX)
        target_compile_options(foundationc_selfhost_stage1 PRIVATE /WX)
        target_compile_options(foundationc PRIVATE /WX)
    endif()
else()
    target_compile_options(foundation_runtime PRIVATE -Wall -Wextra -Wpedantic)
    target_compile_options(foundation-ls PRIVATE -O2 -Wall -Wextra -Wpedantic)
    target_compile_options(foundation-mcp PRIVATE -Wall -Wextra -Wpedantic)
    target_compile_options(foundationc_selfhost_stage1 PRIVATE -O2 -Wall -Wextra -Wpedantic)
    target_compile_options(foundationc PRIVATE -O2 -Wall -Wextra -Wpedantic)
    # Generated functions pass whole records by value. Inlining the small ones avoids part of the copies.
    if(CMAKE_C_COMPILER_ID STREQUAL "GNU")
        target_compile_options(foundationc PRIVATE
            "SHELL:--param max-inline-insns-auto=60"
            "SHELL:--param early-inlining-insns=40"
            "SHELL:--param inline-unit-growth=100")
        # The string instructions that GCC picks for a record start slowly.
        if(CMAKE_SYSTEM_PROCESSOR MATCHES "^(x86_64|AMD64|amd64)$")
            target_compile_options(foundationc PRIVATE
                -mmemcpy-strategy=vector_loop:512:noalign,libcall:-1:noalign
                -mmemset-strategy=vector_loop:512:noalign,libcall:-1:noalign)
        endif()
    endif()
    if(FOUNDATION_WARNINGS_AS_ERRORS)
        target_compile_options(foundation_runtime PRIVATE -Werror)
        target_compile_options(foundation-ls PRIVATE -Werror)
        target_compile_options(foundation-mcp PRIVATE -Werror)
        target_compile_options(foundationc_selfhost_stage1 PRIVATE -Werror)
        target_compile_options(foundationc PRIVATE -Werror)
    endif()
endif()

if(FOUNDATION_BUILD_FUZZERS)
    if(NOT CMAKE_CXX_COMPILER_ID MATCHES "Clang")
        message(FATAL_ERROR "Foundation fuzz targets require Clang")
    endif()

    target_compile_options(foundation_runtime PRIVATE -fsanitize=address,undefined)
    target_link_options(foundation_runtime PUBLIC -fsanitize=address,undefined)
    target_compile_options(foundation-mcp PRIVATE -fsanitize=address,undefined)
    target_link_options(foundation-mcp PRIVATE -fsanitize=address,undefined)
    target_compile_options(foundation-ls PRIVATE -fsanitize=address,undefined)
    target_link_options(foundation-ls PRIVATE -fsanitize=address,undefined)
    target_compile_options(foundationc_selfhost_stage1 PRIVATE -fsanitize=address,undefined)
    target_link_options(foundationc_selfhost_stage1 PRIVATE -fsanitize=address,undefined)
    target_compile_options(foundationc PRIVATE -fsanitize=address,undefined)
    target_link_options(foundationc PRIVATE -fsanitize=address,undefined)
    foundation_compiler_tool(fuzz)
    set_target_properties(foundation-fuzz PROPERTIES
        OUTPUT_NAME foundation_parser_fuzz LINKER_LANGUAGE CXX)
    target_compile_definitions(foundation-fuzz PRIVATE main=foundation_fuzz_main)
    target_compile_options(foundation-fuzz PRIVATE
        -fsanitize=fuzzer,address,undefined -Wall -Wextra -Wpedantic -Werror)
    target_link_options(foundation-fuzz PRIVATE -fsanitize=fuzzer,address,undefined)

    set(FOUNDATION_FUZZ_CORPUS_DIR "${CMAKE_CURRENT_BINARY_DIR}/fuzz-corpus")
    file(MAKE_DIRECTORY "${FOUNDATION_FUZZ_CORPUS_DIR}")
    configure_file(
        tests/fuzz/corpus/language-baseline.fn
        "${FOUNDATION_FUZZ_CORPUS_DIR}/language-baseline.fn"
        COPYONLY
    )
    configure_file(
        tests/fuzz/corpus/typed-attributes.fn
        "${FOUNDATION_FUZZ_CORPUS_DIR}/typed-attributes.fn"
        COPYONLY
    )
    configure_file(
        tests/fuzz/corpus/serializer.fn
        "${FOUNDATION_FUZZ_CORPUS_DIR}/serializer.fn"
        COPYONLY
    )
    configure_file(
        tests/fuzz/corpus/caching.fn
        "${FOUNDATION_FUZZ_CORPUS_DIR}/caching.fn"
        COPYONLY
    )
    configure_file(
        tests/fuzz/corpus/pooling.fn
        "${FOUNDATION_FUZZ_CORPUS_DIR}/pooling.fn"
        COPYONLY
    )
    configure_file(
        tests/fuzz/corpus/tracing.fn
        "${FOUNDATION_FUZZ_CORPUS_DIR}/tracing.fn"
        COPYONLY
    )
    configure_file(
        tests/fuzz/corpus/telemetry.fn
        "${FOUNDATION_FUZZ_CORPUS_DIR}/telemetry.fn"
        COPYONLY
    )
    configure_file(
        tests/fuzz/corpus/align.fn
        "${FOUNDATION_FUZZ_CORPUS_DIR}/align.fn"
        COPYONLY
    )
    configure_file(
        tests/fuzz/corpus/errors.fn
        "${FOUNDATION_FUZZ_CORPUS_DIR}/errors.fn"
        COPYONLY
    )
    configure_file(
        tests/fuzz/corpus/pipeline-middleware.fn
        "${FOUNDATION_FUZZ_CORPUS_DIR}/pipeline-middleware.fn"
        COPYONLY
    )
    configure_file(
        tests/fuzz/corpus/cancellation.fn
        "${FOUNDATION_FUZZ_CORPUS_DIR}/cancellation.fn"
        COPYONLY
    )
    configure_file(
        tests/fuzz/corpus/task-suspension.fn
        "${FOUNDATION_FUZZ_CORPUS_DIR}/task-suspension.fn"
        COPYONLY
    )
    configure_file(
        tests/fuzz/corpus/task-match-storage.fn
        "${FOUNDATION_FUZZ_CORPUS_DIR}/task-match-storage.fn"
        COPYONLY
    )
    configure_file(
        tests/fuzz/corpus/supervisor.fn
        "${FOUNDATION_FUZZ_CORPUS_DIR}/supervisor.fn"
        COPYONLY
    )
    configure_file(
        tests/fuzz/corpus/callback.fn
        "${FOUNDATION_FUZZ_CORPUS_DIR}/callback.fn"
        COPYONLY
    )
    configure_file(
        tests/fuzz/corpus/closures.fn
        "${FOUNDATION_FUZZ_CORPUS_DIR}/closures.fn"
        COPYONLY
    )
    configure_file(
        tests/fuzz/corpus/transferable-functions.fn
        "${FOUNDATION_FUZZ_CORPUS_DIR}/transferable-functions.fn"
        COPYONLY
    )
    configure_file(
        tests/fuzz/corpus/result-else-without-binding.fn
        "${FOUNDATION_FUZZ_CORPUS_DIR}/result-else-without-binding.fn"
        COPYONLY
    )
    configure_file(
        tests/fuzz/corpus/network.fn
        "${FOUNDATION_FUZZ_CORPUS_DIR}/network.fn"
        COPYONLY
    )
    configure_file(
        tests/fuzz/corpus/generic-lookahead.fn
        "${FOUNDATION_FUZZ_CORPUS_DIR}/generic-lookahead.fn"
        COPYONLY
    )
    configure_file(
        tests/fuzz/corpus/contract-constraints.fn
        "${FOUNDATION_FUZZ_CORPUS_DIR}/contract-constraints.fn"
        COPYONLY
    )
    configure_file(
        tests/fuzz/corpus/compound-assignment.fn
        "${FOUNDATION_FUZZ_CORPUS_DIR}/compound-assignment.fn"
        COPYONLY
    )
    configure_file(
        tests/fuzz/corpus/raw-pointers.fn
        "${FOUNDATION_FUZZ_CORPUS_DIR}/raw-pointers.fn"
        COPYONLY
    )
    configure_file(
        tests/fuzz/corpus/services.fn
        "${FOUNDATION_FUZZ_CORPUS_DIR}/services.fn"
        COPYONLY
    )
    configure_file(
        tests/fuzz/corpus/application-plan.fn
        "${FOUNDATION_FUZZ_CORPUS_DIR}/application-plan.fn"
        COPYONLY
    )
    configure_file(
        tests/fuzz/corpus/match-guards.fn
        "${FOUNDATION_FUZZ_CORPUS_DIR}/match-guards.fn"
        COPYONLY
    )
    configure_file(
        tests/fuzz/corpus/guard-policy.fn
        "${FOUNDATION_FUZZ_CORPUS_DIR}/guard-policy.fn"
        COPYONLY
    )
    configure_file(
        tests/fuzz/corpus/hooks.fn
        "${FOUNDATION_FUZZ_CORPUS_DIR}/hooks.fn"
        COPYONLY
    )
    configure_file(
        tests/fuzz/corpus/httpx-vhost.fn
        "${FOUNDATION_FUZZ_CORPUS_DIR}/httpx-vhost.fn"
        COPYONLY
    )
    configure_file(
        tests/cases/accept/httpx-client.fn
        "${FOUNDATION_FUZZ_CORPUS_DIR}/httpx-client.fn"
        COPYONLY
    )
    configure_file(
        tests/cases/accept/httpx-network.fn
        "${FOUNDATION_FUZZ_CORPUS_DIR}/httpx-network.fn"
        COPYONLY
    )
    configure_file(
        tests/cases/accept/httpx-transport-policy.fn
        "${FOUNDATION_FUZZ_CORPUS_DIR}/httpx-transport-policy.fn"
        COPYONLY
    )
    configure_file(
        tests/cases/accept/httpx-upload.fn
        "${FOUNDATION_FUZZ_CORPUS_DIR}/httpx-upload.fn"
        COPYONLY
    )
    configure_file(
        tests/fuzz/corpus/select-timeout.fn
        "${FOUNDATION_FUZZ_CORPUS_DIR}/select-timeout.fn"
        COPYONLY
    )
    configure_file(
        tests/cases/accept/state-machine.fn
        "${FOUNDATION_FUZZ_CORPUS_DIR}/state-machine.fn"
        COPYONLY
    )
    configure_file(
        tests/cases/accept/state-machine-timeout.fn
        "${FOUNDATION_FUZZ_CORPUS_DIR}/state-machine-timeout.fn"
        COPYONLY
    )
    configure_file(
        tests/cases/accept/generic-state-machine.fn
        "${FOUNDATION_FUZZ_CORPUS_DIR}/generic-state-machine.fn"
        COPYONLY
    )
    configure_file(
        tests/cases/accept/shift-operators.fn
        "${FOUNDATION_FUZZ_CORPUS_DIR}/shift-operators.fn"
        COPYONLY
    )
endif()

include(CTest)
if(BUILD_TESTING)
    if(TARGET foundationc)
        add_test(
            NAME compiler.parser.habits
            COMMAND ${CMAKE_COMMAND}
                "-DCOMPILER=$<TARGET_FILE:foundationc>"
                "-DTEST_DIRECTORY=${CMAKE_CURRENT_BINARY_DIR}/habit-diagnostics"
                -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-habit-diagnostics.cmake"
        )
        add_test(
            NAME compiler.guide
            COMMAND ${CMAKE_COMMAND}
                "-DCOMPILER=$<TARGET_FILE:foundationc>"
                "-DROOT=${CMAKE_CURRENT_SOURCE_DIR}"
                "-DTEST_DIRECTORY=${CMAKE_CURRENT_BINARY_DIR}/guide"
                -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-guide.cmake"
        )
    endif()
    foreach(parser_compiler IN ITEMS foundationc-stage0 foundationc)
        if(TARGET ${parser_compiler})
            add_test(
                NAME compiler.parser.diagnostics.${parser_compiler}
                COMMAND ${CMAKE_COMMAND}
                    "-DCOMPILER=$<TARGET_FILE:${parser_compiler}>"
                    "-DROOT=${CMAKE_CURRENT_SOURCE_DIR}"
                    "-DTEST_DIRECTORY=${CMAKE_CURRENT_BINARY_DIR}/parser-diagnostics-${parser_compiler}"
                    -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-parser-diagnostics.cmake"
            )
        endif()
    endforeach()
    if(FOUNDATION_SELFHOST_VERIFY_WITH_CTEST)
        set(verify_tests compiler.selfhost.verify.frames)
        if(FOUNDATION_STAGE0_SOURCE)
            list(APPEND verify_tests compiler.selfhost.verify.parity)
            add_test(NAME compiler.selfhost.verify.parity
                COMMAND ${FOUNDATION_SELFHOST_PARITY_CHECK})
        endif()
        add_test(NAME compiler.selfhost.verify.frames
            COMMAND ${FOUNDATION_SELFHOST_FRAME_CHECK})
        set_tests_properties(${verify_tests}
            PROPERTIES
                ENVIRONMENT
                    "FOUNDATION_C_RUNTIME_ARCHIVE=$<$<PLATFORM_ID:Linux>:$<TARGET_FILE:foundation_runtime>>"
                TIMEOUT 7200)
    endif()
    if(TARGET fnsh)
        add_test(
            NAME fnsh.stdio
            COMMAND ${CMAKE_COMMAND} -E env
                "FOUNDATION_CLANG=${FOUNDATION_SELFHOST_CLANG}"
                ${CMAKE_COMMAND}
                "-DCOMPILER=$<TARGET_FILE:foundationc>"
                "-DROOT=${CMAKE_CURRENT_SOURCE_DIR}"
                "-DTEST_DIRECTORY=${CMAKE_CURRENT_BINARY_DIR}/fnsh-stdio-test"
                -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-fnsh-stdio.cmake"
        )
        add_test(
            NAME fnsh.bindings
            COMMAND ${CMAKE_COMMAND}
                "-DCOMPILER=$<TARGET_FILE:foundationc>"
                "-DROOT=${CMAKE_CURRENT_SOURCE_DIR}"
                "-DTEST_DIRECTORY=${CMAKE_CURRENT_BINARY_DIR}/fnsh-bindings-test"
                -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-fnsh-bindings.cmake"
        )
        find_package(Python3 QUIET COMPONENTS Interpreter)
        if(Python3_Interpreter_FOUND)
            add_test(
                NAME fnsh.mcp
                COMMAND Python3::Interpreter "${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-fnsh-mcp.py"
                    $<TARGET_FILE:fnsh> "${CMAKE_CURRENT_BINARY_DIR}/fnsh-mcp-test"
                    $<TARGET_FILE:foundationc> $<TARGET_FILE:foundation-mcp>
                    "${CMAKE_CURRENT_SOURCE_DIR}"
                    "${CMAKE_CURRENT_BINARY_DIR}/mcp-assets/reference.txt"
            )
            set_tests_properties(fnsh.mcp PROPERTIES TIMEOUT 90)
        endif()
    endif()
    if(TARGET fnsh-sh-compact)
        add_test(
            NAME fnsh.sh-compact
            COMMAND ${CMAKE_COMMAND}
                "-DCOMPACT=$<TARGET_FILE:fnsh-sh-compact>"
                "-DTEST_DIRECTORY=${CMAKE_CURRENT_BINARY_DIR}/fnsh-sh-compact-test"
                -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-fnsh-sh-compact.cmake"
        )
    endif()
    set(FOUNDATION_SHORT_COMPILE_RUN_TIMEOUT 15)
    set(FOUNDATION_COMPILE_RUN_TIMEOUT 30)
    set(FOUNDATION_SELFHOST_TEST_TIMEOUT 2400)
    if(WIN32)
        set(FOUNDATION_SHORT_COMPILE_RUN_TIMEOUT 60)
        set(FOUNDATION_COMPILE_RUN_TIMEOUT 120)
        set(FOUNDATION_SELFHOST_TEST_TIMEOUT 3600)
    elseif(APPLE)
        # The C backend compiles the whole runtime for each program there.
        set(FOUNDATION_COMPILE_RUN_TIMEOUT 120)
        if(CMAKE_SYSTEM_PROCESSOR STREQUAL "x86_64")
            set(FOUNDATION_SELFHOST_TEST_TIMEOUT 3600)
        endif()
    endif()
    if(FOUNDATION_BUILD_FUZZERS OR FOUNDATION_WAMR_SANITIZERS OR
       FOUNDATION_WAMR_TSAN OR FOUNDATION_OPENSSL_TSAN)
        set(FOUNDATION_SHORT_COMPILE_RUN_TIMEOUT 180)
        set(FOUNDATION_COMPILE_RUN_TIMEOUT 180)
        set(FOUNDATION_SELFHOST_TEST_TIMEOUT 7200)
    endif()
    set(FOUNDATION_WAMR_COMPILE_RUN_TIMEOUT ${FOUNDATION_COMPILE_RUN_TIMEOUT})
    if(FOUNDATION_WAMR_COMPILE_RUN_TIMEOUT LESS 60)
        set(FOUNDATION_WAMR_COMPILE_RUN_TIMEOUT 60)
    endif()
    if(TARGET foundation_openssl_provider)
        find_package(Threads REQUIRED)
        target_compile_definitions(foundation_openssl_provider PRIVATE FOUNDATION_OPENSSL_TESTING=1)
        add_executable(foundation_openssl_provider_test
            providers/openssl/foundation_openssl_test.c
        )
        target_link_libraries(foundation_openssl_provider_test PRIVATE foundation_openssl_provider Threads::Threads)
        if(FOUNDATION_BUILD_FUZZERS)
            target_compile_options(foundation_openssl_provider_test PRIVATE -fsanitize=address,undefined)
            target_link_options(foundation_openssl_provider_test PRIVATE -fsanitize=address,undefined)
        elseif(FOUNDATION_OPENSSL_TSAN)
            target_compile_options(foundation_openssl_provider_test PRIVATE -fsanitize=thread)
            target_link_options(foundation_openssl_provider_test PRIVATE -fsanitize=thread)
        endif()
        add_test(
            NAME providers.openssl.native
            COMMAND foundation_openssl_provider_test
        )
        set_tests_properties(providers.openssl.native PROPERTIES TIMEOUT 30)
        add_test(
            NAME providers.openssl.foundation
            COMMAND ${CMAKE_COMMAND}
                -DCOMPILER=$<TARGET_FILE:foundationc>
                -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/providers-openssl.fn
                -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/providers-openssl.out
                "-DNATIVE_INPUTS=$<TARGET_FILE:foundation_openssl_bindings>;$<TARGET_FILE:OpenSSL::SSL>;$<TARGET_FILE:OpenSSL::Crypto>"
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
        )
        set_tests_properties(providers.openssl.foundation PROPERTIES
            TIMEOUT ${FOUNDATION_COMPILE_RUN_TIMEOUT}
        )
    endif()
    if(TARGET foundation_sdl_provider)
        add_executable(foundation_sdl_abi_test providers/sdl/tests/abi_test.c)
        add_executable(foundation_sdl_header_test providers/sdl/tests/header_test.cpp)
        add_executable(foundation_sdl_dialog_test providers/sdl/tests/dialog_test.c)
        add_executable(foundation_sdl_edit_test providers/sdl/tests/edit_test.c)
        add_executable(foundation_sdl_overlay_identity_test
            providers/sdl/tests/overlay_identity_test.c)
        add_executable(foundation_sdl_hit_test_test providers/sdl/tests/hit_test_test.c)
        add_executable(foundation_sdl_terminal_test
            providers/sdl/tests/terminal_emulator_test.c
            providers/sdl/native/terminal_emulator.c
        )
        target_include_directories(foundation_sdl_hit_test_test PRIVATE providers/sdl/native)
        target_include_directories(foundation_sdl_dialog_test PRIVATE providers/sdl/native)
        target_include_directories(foundation_sdl_terminal_test PRIVATE providers/sdl/native)
        target_link_libraries(foundation_sdl_abi_test PRIVATE foundation_sdl_provider)
        target_link_libraries(foundation_sdl_header_test PRIVATE foundation_sdl_provider)
        target_link_libraries(foundation_sdl_dialog_test PRIVATE foundation_sdl_provider)
        target_link_libraries(foundation_sdl_edit_test PRIVATE foundation_sdl_provider)
        target_link_libraries(foundation_sdl_overlay_identity_test PRIVATE foundation_sdl_provider)
        target_link_libraries(foundation_sdl_hit_test_test PRIVATE foundation_sdl_provider)
        foreach(sdl_test_target IN ITEMS
                foundation_sdl_abi_test
                foundation_sdl_header_test
                foundation_sdl_dialog_test
                foundation_sdl_edit_test
                foundation_sdl_overlay_identity_test
                foundation_sdl_hit_test_test
                foundation_sdl_terminal_test)
            if(MSVC)
                target_compile_options(${sdl_test_target} PRIVATE /W4)
                if(FOUNDATION_WARNINGS_AS_ERRORS)
                    target_compile_options(${sdl_test_target} PRIVATE /WX)
                endif()
            else()
                target_compile_options(${sdl_test_target} PRIVATE -Wall -Wextra -Wpedantic)
                if(FOUNDATION_WARNINGS_AS_ERRORS)
                    target_compile_options(${sdl_test_target} PRIVATE -Werror)
                endif()
            endif()
        endforeach()
        add_test(NAME providers.sdl.abi-c COMMAND foundation_sdl_abi_test)
        add_test(NAME providers.sdl.abi-cpp COMMAND foundation_sdl_header_test)
        add_test(NAME providers.sdl.dialog COMMAND foundation_sdl_dialog_test)
        add_test(NAME providers.sdl.edit COMMAND foundation_sdl_edit_test)
        add_test(NAME providers.sdl.overlay-identity COMMAND foundation_sdl_overlay_identity_test)
        add_test(NAME providers.sdl.hit-test COMMAND foundation_sdl_hit_test_test)
        add_test(NAME providers.sdl.terminal COMMAND foundation_sdl_terminal_test)
        add_test(
            NAME providers.sdl.sdk-consumer
            COMMAND ${CMAKE_COMMAND}
                -DCOMPILER=$<TARGET_FILE:foundationc>
                -DROOT=${CMAKE_CURRENT_SOURCE_DIR}
                -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/projects/sdk-ui-consumer
                -DOUTPUT_DIRECTORY=${CMAKE_CURRENT_BINARY_DIR}/tests/sdk-ui-consumer
                -DTARGET=${FOUNDATION_SELFHOST_TARGET}
                -DEXECUTABLE_SUFFIX=${CMAKE_EXECUTABLE_SUFFIX}
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-sdk-package-consumer.cmake
        )
        set_tests_properties(providers.sdl.sdk-consumer PROPERTIES
            TIMEOUT 180
        )
        add_executable(foundation_window_picture_test providers/window/tests/picture_test.c)
        target_link_libraries(foundation_window_picture_test PRIVATE SDL3::SDL3)
        # The second project has texts that the fonts of the package cannot write.
        foreach(project IN ITEMS ui-window ui-letters ui-big ui-motion ui-tools ui-number)
            if(project STREQUAL "ui-window")
                set(test providers.window.picture)
                set(pictures expected used)
            elseif(project STREQUAL "ui-big")
                set(test providers.window.big)
                set(pictures expected dark)
            elseif(project STREQUAL "ui-motion")
                set(test providers.window.motion)
                set(pictures effects slides)
            elseif(project STREQUAL "ui-tools")
                set(test providers.window.tools)
                set(pictures chosen changed)
            elseif(project STREQUAL "ui-number")
                set(test providers.window.number)
                set(pictures color tip)
            else()
                set(test providers.window.letters)
                set(pictures expected)
            endif()
            add_test(
                NAME ${test}
                COMMAND ${CMAKE_COMMAND}
                    -DCOMPILER=$<TARGET_FILE:foundationc>
                    -DROOT=${CMAKE_CURRENT_SOURCE_DIR}
                    -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/projects/${project}
                    -DCOMPARE=$<TARGET_FILE:foundation_window_picture_test>
                    -DOUTPUT_DIRECTORY=${CMAKE_CURRENT_BINARY_DIR}/tests/${project}
                    -DTARGET=${FOUNDATION_SELFHOST_TARGET}
                    -DEXECUTABLE_SUFFIX=${CMAKE_EXECUTABLE_SUFFIX}
                    "-DPICTURES=${pictures}"
                    -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-window-picture.cmake
            )
            set_tests_properties(${test} PROPERTIES
                TIMEOUT 180
                SKIP_REGULAR_EXPRESSION "SKIPPED:"
            )
        endforeach()
        # The window as a program sees it that reads the screen aloud, with the client of each system.
        set(clients ${CMAKE_CURRENT_SOURCE_DIR}/providers/window/tests)
        if(WIN32)
            set(client powershell -NoProfile -ExecutionPolicy Bypass -File
                ${clients}/reader_windows.ps1)
        elseif(APPLE)
            set(client swift ${clients}/reader_macos.swift)
        else()
            set(client dbus-run-session -- python3 ${clients}/reader_linux.py)
        endif()
        add_test(
            NAME providers.window.reader
            COMMAND ${CMAKE_COMMAND}
                -DCOMPILER=$<TARGET_FILE:foundationc>
                -DROOT=${CMAKE_CURRENT_SOURCE_DIR}
                -DWORK=${CMAKE_CURRENT_BINARY_DIR}/tests/ui-access
                -DTARGET=${FOUNDATION_SELFHOST_TARGET}
                -DEXECUTABLE_SUFFIX=${CMAKE_EXECUTABLE_SUFFIX}
                "-DCLIENT=${client}"
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-window-reader.cmake
        )
        # The keyboard is in one window at a time.
        set_tests_properties(providers.window.reader PROPERTIES
            TIMEOUT 1200
            RUN_SERIAL TRUE
            SKIP_REGULAR_EXPRESSION "SKIPPED:"
        )
    endif()
    if(TARGET foundation_wamr_provider)
        target_compile_definitions(foundation_wamr_provider PRIVATE FOUNDATION_WAMR_TESTING=1)
        add_executable(foundation_wamr_provider_test
            runtime/providers/wamr/wamr_provider_test.c
        )
        target_include_directories(foundation_wamr_provider_test PRIVATE runtime/include)
        target_link_libraries(foundation_wamr_provider_test PRIVATE
            foundation_wamr_provider
            Threads::Threads
        )
        if(MSVC)
            target_compile_options(foundation_wamr_provider_test PRIVATE /W4)
            if(FOUNDATION_WARNINGS_AS_ERRORS)
                target_compile_options(foundation_wamr_provider_test PRIVATE /WX)
            endif()
        else()
            target_compile_options(foundation_wamr_provider_test PRIVATE
                -Wall -Wextra -Wpedantic
            )
            if(FOUNDATION_WARNINGS_AS_ERRORS)
                target_compile_options(foundation_wamr_provider_test PRIVATE -Werror)
            endif()
        endif()
        if(FOUNDATION_WAMR_SANITIZERS)
            target_compile_options(foundation_wamr_provider_test PRIVATE
                -fsanitize=address,undefined
            )
            target_link_options(foundation_wamr_provider_test PRIVATE
                -fsanitize=address,undefined
            )
        elseif(FOUNDATION_WAMR_TSAN)
            target_compile_options(foundation_wamr_provider_test PRIVATE -fsanitize=thread)
            target_link_options(foundation_wamr_provider_test PRIVATE -fsanitize=thread)
        endif()
    endif()
    add_test(
        NAME repository.no-zz-sources
        COMMAND ${CMAKE_COMMAND}
            -DROOT=${CMAKE_CURRENT_SOURCE_DIR}
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-no-zz-sources.cmake
    )
    add_test(
        NAME repository.source-extension
        COMMAND ${CMAKE_COMMAND}
            -DROOT=${CMAKE_CURRENT_SOURCE_DIR}
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-source-extension.cmake
    )
    if(FOUNDATION_ENABLE_WINDOWS_WINE_MATRIX)
        find_program(FOUNDATION_MINGW_C_COMPILER NAMES x86_64-w64-mingw32-gcc REQUIRED)
        find_program(FOUNDATION_WINE NAMES wine wine64 REQUIRED)
        add_test(
            NAME platform.windows-wine
            COMMAND ${CMAKE_COMMAND}
                -DCOMPILER=$<TARGET_FILE:foundationc>
                -DMINGW_C_COMPILER=${FOUNDATION_MINGW_C_COMPILER}
                -DWINE=${FOUNDATION_WINE}
                -DROOT=${CMAKE_CURRENT_SOURCE_DIR}
                -DWORK=${CMAKE_CURRENT_BINARY_DIR}/platform-windows-wine
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-windows-wine.cmake
        )
    endif()
    add_test(
        NAME compiler.check.retired-source-extension
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/hello.fn
            -DWORK=${CMAKE_CURRENT_BINARY_DIR}/retired-source-extension
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-retired-source-extension.cmake
    )
    # Where the tests also run programs that Forge builds.
    set(forge_programs OFF)
    if(CMAKE_SYSTEM_NAME MATCHES "^(Linux|Windows)$" AND
       CMAKE_SYSTEM_PROCESSOR MATCHES "^(x86_64|AMD64|aarch64|arm64|ARM64)$")
        set(forge_programs ON)
    endif()
    add_test(
        NAME compiler.verification
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DROOT=${CMAKE_CURRENT_SOURCE_DIR}
            -DWORK=${CMAKE_CURRENT_BINARY_DIR}/verification
            -DFORGE=${forge_programs}
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-verification.cmake
    )
    if(FOUNDATION_V2_SOURCE)
        if(NOT EXISTS "${FOUNDATION_V2_SOURCE}/go.mod")
            message(FATAL_ERROR "FOUNDATION_V2_SOURCE does not contain go.mod")
        endif()
        find_package(Git REQUIRED)
        find_program(FOUNDATION_GO_EXECUTABLE NAMES go REQUIRED)
        add_test(
            NAME compatibility.validation.v2
            COMMAND ${CMAKE_COMMAND}
                -DCOMPILER=$<TARGET_FILE:foundationc>
                -DGO_EXECUTABLE=${FOUNDATION_GO_EXECUTABLE}
                -DGIT_EXECUTABLE=${GIT_EXECUTABLE}
                -DV2_SOURCE=${FOUNDATION_V2_SOURCE}
                -DFOUNDATION_RUNNER=${CMAKE_CURRENT_SOURCE_DIR}/tests/compatibility/validation/foundation
                -DGO_RUNNER=${CMAKE_CURRENT_SOURCE_DIR}/tests/compatibility/validation/go
                -DCASES=${CMAKE_CURRENT_SOURCE_DIR}/tests/compatibility/validation/cases.tsv
                -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/compatibility/validation/expected.out
                -DWORK=${CMAKE_CURRENT_BINARY_DIR}/compatibility-validation-v2
                -DEXECUTABLE_SUFFIX=${CMAKE_EXECUTABLE_SUFFIX}
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-validation-v2-compatibility.cmake
        )
        add_test(
            NAME compatibility.guard.v2
            COMMAND ${CMAKE_COMMAND}
                -DCOMPILER=$<TARGET_FILE:foundationc>
                -DGO_EXECUTABLE=${FOUNDATION_GO_EXECUTABLE}
                -DGIT_EXECUTABLE=${GIT_EXECUTABLE}
                -DV2_SOURCE=${FOUNDATION_V2_SOURCE}
                -DFOUNDATION_RUNNER=${CMAKE_CURRENT_SOURCE_DIR}/tests/compatibility/guard/foundation
                -DGO_RUNNER=${CMAKE_CURRENT_SOURCE_DIR}/tests/compatibility/guard/go
                -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/compatibility/guard/expected.out
                -DWORK=${CMAKE_CURRENT_BINARY_DIR}/compatibility-guard-v2
                -DEXECUTABLE_SUFFIX=${CMAKE_EXECUTABLE_SUFFIX}
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-guard-v2-compatibility.cmake
        )
        add_test(
            NAME compatibility.logger.v2
            COMMAND ${CMAKE_COMMAND}
                -DCOMPILER=$<TARGET_FILE:foundationc>
                -DGO_EXECUTABLE=${FOUNDATION_GO_EXECUTABLE}
                -DGIT_EXECUTABLE=${GIT_EXECUTABLE}
                -DV2_SOURCE=${FOUNDATION_V2_SOURCE}
                -DFOUNDATION_RUNNER=${CMAKE_CURRENT_SOURCE_DIR}/tests/compatibility/logger/foundation
                -DGO_RUNNER=${CMAKE_CURRENT_SOURCE_DIR}/tests/compatibility/logger/go
                -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/compatibility/logger/expected.out
                -DWORK=${CMAKE_CURRENT_BINARY_DIR}/compatibility-logger-v2
                -DEXECUTABLE_SUFFIX=${CMAKE_EXECUTABLE_SUFFIX}
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-logger-v2-compatibility.cmake
        )
        add_test(
            NAME compatibility.tracing.v2
            COMMAND ${CMAKE_COMMAND}
                -DCOMPILER=$<TARGET_FILE:foundationc>
                -DGO_EXECUTABLE=${FOUNDATION_GO_EXECUTABLE}
                -DGIT_EXECUTABLE=${GIT_EXECUTABLE}
                -DV2_SOURCE=${FOUNDATION_V2_SOURCE}
                -DFOUNDATION_RUNNER=${CMAKE_CURRENT_SOURCE_DIR}/tests/compatibility/tracing/foundation
                -DGO_RUNNER=${CMAKE_CURRENT_SOURCE_DIR}/tests/compatibility/tracing/go
                -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/compatibility/tracing/expected.out
                -DWORK=${CMAKE_CURRENT_BINARY_DIR}/compatibility-tracing-v2
                -DEXECUTABLE_SUFFIX=${CMAKE_EXECUTABLE_SUFFIX}
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-tracing-v2-compatibility.cmake
        )
        add_test(
            NAME compatibility.telemetry.v2
            COMMAND ${CMAKE_COMMAND}
                -DCOMPILER=$<TARGET_FILE:foundationc>
                -DGO_EXECUTABLE=${FOUNDATION_GO_EXECUTABLE}
                -DGIT_EXECUTABLE=${GIT_EXECUTABLE}
                -DV2_SOURCE=${FOUNDATION_V2_SOURCE}
                -DFOUNDATION_RUNNER=${CMAKE_CURRENT_SOURCE_DIR}/tests/compatibility/telemetry/foundation
                -DGO_RUNNER=${CMAKE_CURRENT_SOURCE_DIR}/tests/compatibility/telemetry/go
                -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/compatibility/telemetry/expected.out
                -DWORK=${CMAKE_CURRENT_BINARY_DIR}/compatibility-telemetry-v2
                -DEXECUTABLE_SUFFIX=${CMAKE_EXECUTABLE_SUFFIX}
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-telemetry-v2-compatibility.cmake
        )
        add_test(
            NAME compatibility.hooks.v2
            COMMAND ${CMAKE_COMMAND}
                -DCOMPILER=$<TARGET_FILE:foundationc>
                -DGO_EXECUTABLE=${FOUNDATION_GO_EXECUTABLE}
                -DGIT_EXECUTABLE=${GIT_EXECUTABLE}
                -DV2_SOURCE=${FOUNDATION_V2_SOURCE}
                -DFOUNDATION_RUNNER=${CMAKE_CURRENT_SOURCE_DIR}/tests/compatibility/hooks/foundation
                -DGO_RUNNER=${CMAKE_CURRENT_SOURCE_DIR}/tests/compatibility/hooks/go
                -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/compatibility/hooks/expected.out
                -DWORK=${CMAKE_CURRENT_BINARY_DIR}/compatibility-hooks-v2
                -DEXECUTABLE_SUFFIX=${CMAKE_EXECUTABLE_SUFFIX}
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-hooks-v2-compatibility.cmake
        )
        add_test(
            NAME compatibility.serializer.v2
            COMMAND ${CMAKE_COMMAND}
                -DCOMPILER=$<TARGET_FILE:foundationc>
                -DGO_EXECUTABLE=${FOUNDATION_GO_EXECUTABLE}
                -DGIT_EXECUTABLE=${GIT_EXECUTABLE}
                -DV2_SOURCE=${FOUNDATION_V2_SOURCE}
                -DFOUNDATION_RUNNER=${CMAKE_CURRENT_SOURCE_DIR}/tests/compatibility/serializer/foundation
                -DGO_RUNNER=${CMAKE_CURRENT_SOURCE_DIR}/tests/compatibility/serializer/go
                -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/compatibility/serializer/expected.out
                -DWORK=${CMAKE_CURRENT_BINARY_DIR}/compatibility-serializer-v2
                -DEXECUTABLE_SUFFIX=${CMAKE_EXECUTABLE_SUFFIX}
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-serializer-v2-compatibility.cmake
        )
        add_test(
            NAME compatibility.configuration.v2
            COMMAND ${CMAKE_COMMAND}
                -DCOMPILER=$<TARGET_FILE:foundationc>
                -DGO_EXECUTABLE=${FOUNDATION_GO_EXECUTABLE}
                -DGIT_EXECUTABLE=${GIT_EXECUTABLE}
                -DV2_SOURCE=${FOUNDATION_V2_SOURCE}
                -DFOUNDATION_RUNNER=${CMAKE_CURRENT_SOURCE_DIR}/tests/projects/configuration-migration
                -DGO_RUNNER=${CMAKE_CURRENT_SOURCE_DIR}/tests/compatibility/configuration/go
                -DCONFIG=${CMAKE_CURRENT_SOURCE_DIR}/tests/projects/configuration-migration/config.json
                -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/compatibility/configuration/expected.out
                -DWORK=${CMAKE_CURRENT_BINARY_DIR}/compatibility-configuration-v2
                -DEXECUTABLE_SUFFIX=${CMAKE_EXECUTABLE_SUFFIX}
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-configuration-v2-compatibility.cmake
        )
        add_test(
            NAME compatibility.configuration.directory.v2
            COMMAND ${CMAKE_COMMAND}
                -DCOMPILER=$<TARGET_FILE:foundationc>
                -DGO_EXECUTABLE=${FOUNDATION_GO_EXECUTABLE}
                -DGIT_EXECUTABLE=${GIT_EXECUTABLE}
                -DV2_SOURCE=${FOUNDATION_V2_SOURCE}
                -DFOUNDATION_RUNNER=${CMAKE_CURRENT_SOURCE_DIR}/tests/compatibility/configuration-directory/foundation
                -DGO_RUNNER=${CMAKE_CURRENT_SOURCE_DIR}/tests/compatibility/configuration-directory/go
                -DDIRECTORY=${CMAKE_CURRENT_SOURCE_DIR}/tests/compatibility/configuration-directory/input
                -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/compatibility/configuration-directory/expected.out
                -DWORK=${CMAKE_CURRENT_BINARY_DIR}/compatibility-configuration-directory-v2
                -DEXECUTABLE_SUFFIX=${CMAKE_EXECUTABLE_SUFFIX}
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-configuration-directory-v2-compatibility.cmake
        )
        add_test(
            NAME compatibility.openapi.v2
            COMMAND ${CMAKE_COMMAND}
                -DCOMPILER=$<TARGET_FILE:foundationc>
                -DGO_EXECUTABLE=${FOUNDATION_GO_EXECUTABLE}
                -DGIT_EXECUTABLE=${GIT_EXECUTABLE}
                -DV2_SOURCE=${FOUNDATION_V2_SOURCE}
                -DFOUNDATION_RUNNER=${CMAKE_CURRENT_SOURCE_DIR}/tests/compatibility/openapi/foundation
                -DGO_RUNNER=${CMAKE_CURRENT_SOURCE_DIR}/tests/compatibility/openapi/go
                -DWORK=${CMAKE_CURRENT_BINARY_DIR}/compatibility-openapi-v2
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-openapi-v2-compatibility.cmake
        )
        add_test(
            NAME compatibility.auth.v2
            COMMAND ${CMAKE_COMMAND}
                -DCOMPILER=$<TARGET_FILE:foundationc>
                -DGO_EXECUTABLE=${FOUNDATION_GO_EXECUTABLE}
                -DGIT_EXECUTABLE=${GIT_EXECUTABLE}
                -DV2_SOURCE=${FOUNDATION_V2_SOURCE}
                -DFOUNDATION_RUNNER=${CMAKE_CURRENT_SOURCE_DIR}/tests/compatibility/auth/foundation
                -DGO_RUNNER=${CMAKE_CURRENT_SOURCE_DIR}/tests/compatibility/auth/go
                -DWORK=${CMAKE_CURRENT_BINARY_DIR}/compatibility-auth-v2
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-auth-v2-compatibility.cmake
        )
        add_test(
            NAME compatibility.resiliency.v2
            COMMAND ${CMAKE_COMMAND}
                -DCOMPILER=$<TARGET_FILE:foundationc>
                -DGO_EXECUTABLE=${FOUNDATION_GO_EXECUTABLE}
                -DGIT_EXECUTABLE=${GIT_EXECUTABLE}
                -DV2_SOURCE=${FOUNDATION_V2_SOURCE}
                -DFOUNDATION_RUNNER=${CMAKE_CURRENT_SOURCE_DIR}/tests/compatibility/resiliency/foundation
                -DGO_RUNNER=${CMAKE_CURRENT_SOURCE_DIR}/tests/compatibility/resiliency/go
                -DNATIVE=${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/resiliency_native.c
                -DWORK=${CMAKE_CURRENT_BINARY_DIR}/compatibility-resiliency-v2
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-resiliency-v2-compatibility.cmake
        )
        add_test(
            NAME compatibility.httpx.v2
            COMMAND ${CMAKE_COMMAND}
                -DCOMPILER=$<TARGET_FILE:foundationc>
                -DGO_EXECUTABLE=${FOUNDATION_GO_EXECUTABLE}
                -DGIT_EXECUTABLE=${GIT_EXECUTABLE}
                -DV2_SOURCE=${FOUNDATION_V2_SOURCE}
                -DFOUNDATION_RUNNER=${CMAKE_CURRENT_SOURCE_DIR}/tests/compatibility/httpx/foundation
                -DGO_RUNNER=${CMAKE_CURRENT_SOURCE_DIR}/tests/compatibility/httpx/go
                -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/compatibility/httpx/expected.out
                -DWORK=${CMAKE_CURRENT_BINARY_DIR}/compatibility-httpx-v2
                -DEXECUTABLE_SUFFIX=${CMAKE_EXECUTABLE_SUFFIX}
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-httpx-v2-compatibility.cmake
        )
        add_test(
            NAME compatibility.ring.v2
            COMMAND ${CMAKE_COMMAND}
                -DCOMPILER=$<TARGET_FILE:foundationc>
                -DGO_EXECUTABLE=${FOUNDATION_GO_EXECUTABLE}
                -DGIT_EXECUTABLE=${GIT_EXECUTABLE}
                -DV2_SOURCE=${FOUNDATION_V2_SOURCE}
                -DFOUNDATION_RUNNER=${CMAKE_CURRENT_SOURCE_DIR}/tests/compatibility/ring/foundation
                -DGO_RUNNER=${CMAKE_CURRENT_SOURCE_DIR}/tests/compatibility/ring/go
                -DWORK=${CMAKE_CURRENT_BINARY_DIR}/compatibility-ring-v2
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-ring-v2-compatibility.cmake
        )
        add_test(
            NAME compatibility.pipeline.v2
            COMMAND ${CMAKE_COMMAND}
                -DCOMPILER=$<TARGET_FILE:foundationc>
                -DGO_EXECUTABLE=${FOUNDATION_GO_EXECUTABLE}
                -DGIT_EXECUTABLE=${GIT_EXECUTABLE}
                -DV2_SOURCE=${FOUNDATION_V2_SOURCE}
                -DFOUNDATION_RUNNER=${CMAKE_CURRENT_SOURCE_DIR}/tests/compatibility/pipeline/foundation
                -DGO_RUNNER=${CMAKE_CURRENT_SOURCE_DIR}/tests/compatibility/pipeline/go
                -DWORK=${CMAKE_CURRENT_BINARY_DIR}/compatibility-pipeline-v2
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-pipeline-v2-compatibility.cmake
        )
        add_test(
            NAME compatibility.caching.v2
            COMMAND ${CMAKE_COMMAND}
                -DCOMPILER=$<TARGET_FILE:foundationc>
                -DGO_EXECUTABLE=${FOUNDATION_GO_EXECUTABLE}
                -DGIT_EXECUTABLE=${GIT_EXECUTABLE}
                -DV2_SOURCE=${FOUNDATION_V2_SOURCE}
                -DFOUNDATION_RUNNER=${CMAKE_CURRENT_SOURCE_DIR}/tests/compatibility/caching/foundation
                -DGO_RUNNER=${CMAKE_CURRENT_SOURCE_DIR}/tests/compatibility/caching/go
                -DWORK=${CMAKE_CURRENT_BINARY_DIR}/compatibility-caching-v2
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-caching-v2-compatibility.cmake
        )
        add_test(
            NAME compatibility.pooling.v2
            COMMAND ${CMAKE_COMMAND}
                -DCOMPILER=$<TARGET_FILE:foundationc>
                -DGO_EXECUTABLE=${FOUNDATION_GO_EXECUTABLE}
                -DGIT_EXECUTABLE=${GIT_EXECUTABLE}
                -DV2_SOURCE=${FOUNDATION_V2_SOURCE}
                -DFOUNDATION_RUNNER=${CMAKE_CURRENT_SOURCE_DIR}/tests/compatibility/pooling/foundation
                -DGO_RUNNER=${CMAKE_CURRENT_SOURCE_DIR}/tests/compatibility/pooling/go
                -DWORK=${CMAKE_CURRENT_BINARY_DIR}/compatibility-pooling-v2
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-pooling-v2-compatibility.cmake
        )
        add_test(
            NAME compatibility.align.v2
            COMMAND ${CMAKE_COMMAND}
                -DCOMPILER=$<TARGET_FILE:foundationc>
                -DGO_EXECUTABLE=${FOUNDATION_GO_EXECUTABLE}
                -DGIT_EXECUTABLE=${GIT_EXECUTABLE}
                -DV2_SOURCE=${FOUNDATION_V2_SOURCE}
                -DFOUNDATION_RUNNER=${CMAKE_CURRENT_SOURCE_DIR}/tests/compatibility/align/foundation
                -DGO_RUNNER=${CMAKE_CURRENT_SOURCE_DIR}/tests/compatibility/align/go
                -DWORK=${CMAKE_CURRENT_BINARY_DIR}/compatibility-align-v2
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-align-v2-compatibility.cmake
        )
        add_test(
            NAME compatibility.cpio.v2
            COMMAND ${CMAKE_COMMAND}
                -DCOMPILER=$<TARGET_FILE:foundationc>
                -DGO_EXECUTABLE=${FOUNDATION_GO_EXECUTABLE}
                -DGIT_EXECUTABLE=${GIT_EXECUTABLE}
                -DV2_SOURCE=${FOUNDATION_V2_SOURCE}
                -DFOUNDATION_RUNNER=${CMAKE_CURRENT_SOURCE_DIR}/tests/compatibility/cpio/foundation
                -DGO_RUNNER=${CMAKE_CURRENT_SOURCE_DIR}/tests/compatibility/cpio/go
                -DWORK=${CMAKE_CURRENT_BINARY_DIR}/compatibility-cpio-v2
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-cpio-v2-compatibility.cmake
        )
        add_test(
            NAME compatibility.errutil.v2
            COMMAND ${CMAKE_COMMAND}
                -DCOMPILER=$<TARGET_FILE:foundationc>
                -DGO_EXECUTABLE=${FOUNDATION_GO_EXECUTABLE}
                -DGIT_EXECUTABLE=${GIT_EXECUTABLE}
                -DV2_SOURCE=${FOUNDATION_V2_SOURCE}
                -DFOUNDATION_RUNNER=${CMAKE_CURRENT_SOURCE_DIR}/tests/compatibility/errutil/foundation
                -DGO_RUNNER=${CMAKE_CURRENT_SOURCE_DIR}/tests/compatibility/errutil/go
                -DWORK=${CMAKE_CURRENT_BINARY_DIR}/compatibility-errutil-v2
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-errutil-v2-compatibility.cmake
        )
        add_test(
            NAME compatibility.adapters.v2
            COMMAND ${CMAKE_COMMAND}
                -DCOMPILER=$<TARGET_FILE:foundationc>
                -DGO_EXECUTABLE=${FOUNDATION_GO_EXECUTABLE}
                -DGIT_EXECUTABLE=${GIT_EXECUTABLE}
                -DV2_SOURCE=${FOUNDATION_V2_SOURCE}
                -DFOUNDATION_RUNNER=${CMAKE_CURRENT_SOURCE_DIR}/tests/compatibility/adapters/foundation
                -DGO_RUNNER=${CMAKE_CURRENT_SOURCE_DIR}/tests/compatibility/adapters/go
                -DWORK=${CMAKE_CURRENT_BINARY_DIR}/compatibility-adapters-v2
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-adapters-v2-compatibility.cmake
        )
        add_test(
            NAME compatibility.fsm.machine.v2
            COMMAND ${CMAKE_COMMAND}
                -DCOMPILER=$<TARGET_FILE:foundationc>
                -DGO_EXECUTABLE=${FOUNDATION_GO_EXECUTABLE}
                -DGIT_EXECUTABLE=${GIT_EXECUTABLE}
                -DV2_SOURCE=${FOUNDATION_V2_SOURCE}
                -DFOUNDATION_RUNNER=${CMAKE_CURRENT_SOURCE_DIR}/tests/compatibility/fsm-machine/foundation
                -DGO_RUNNER=${CMAKE_CURRENT_SOURCE_DIR}/tests/compatibility/fsm-machine/go
                -DWORK=${CMAKE_CURRENT_BINARY_DIR}/compatibility-fsm-machine-v2
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-fsm-machine-v2-compatibility.cmake
        )
        add_test(
            NAME compatibility.safemap.v2
            COMMAND ${CMAKE_COMMAND}
                -DCOMPILER=$<TARGET_FILE:foundationc>
                -DGO_EXECUTABLE=${FOUNDATION_GO_EXECUTABLE}
                -DGIT_EXECUTABLE=${GIT_EXECUTABLE}
                -DV2_SOURCE=${FOUNDATION_V2_SOURCE}
                -DFOUNDATION_RUNNER=${CMAKE_CURRENT_SOURCE_DIR}/tests/compatibility/safemap/foundation
                -DGO_RUNNER=${CMAKE_CURRENT_SOURCE_DIR}/tests/compatibility/safemap/go
                -DWORK=${CMAKE_CURRENT_BINARY_DIR}/compatibility-safemap-v2
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-safemap-v2-compatibility.cmake
        )
        add_test(
            NAME compatibility.lock.v2
            COMMAND ${CMAKE_COMMAND}
                -DCOMPILER=$<TARGET_FILE:foundationc>
                -DGO_EXECUTABLE=${FOUNDATION_GO_EXECUTABLE}
                -DGIT_EXECUTABLE=${GIT_EXECUTABLE}
                -DV2_SOURCE=${FOUNDATION_V2_SOURCE}
                -DFOUNDATION_RUNNER=${CMAKE_CURRENT_SOURCE_DIR}/tests/compatibility/lock/foundation
                -DGO_RUNNER=${CMAKE_CURRENT_SOURCE_DIR}/tests/compatibility/lock/go
                -DWORK=${CMAKE_CURRENT_BINARY_DIR}/compatibility-lock-v2
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-lock-v2-compatibility.cmake
        )
        add_test(
            NAME compatibility.worker.v2
            COMMAND ${CMAKE_COMMAND}
                -DCOMPILER=$<TARGET_FILE:foundationc>
                -DGO_EXECUTABLE=${FOUNDATION_GO_EXECUTABLE}
                -DGIT_EXECUTABLE=${GIT_EXECUTABLE}
                -DV2_SOURCE=${FOUNDATION_V2_SOURCE}
                -DFOUNDATION_RUNNER=${CMAKE_CURRENT_SOURCE_DIR}/tests/compatibility/worker/foundation
                -DGO_RUNNER=${CMAKE_CURRENT_SOURCE_DIR}/tests/compatibility/worker/go
                -DWORK=${CMAKE_CURRENT_BINARY_DIR}/compatibility-worker-v2
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-worker-v2-compatibility.cmake
        )
        add_test(
            NAME compatibility.scheduler.v2
            COMMAND ${CMAKE_COMMAND}
                -DCOMPILER=$<TARGET_FILE:foundationc>
                -DGO_EXECUTABLE=${FOUNDATION_GO_EXECUTABLE}
                -DGIT_EXECUTABLE=${GIT_EXECUTABLE}
                -DV2_SOURCE=${FOUNDATION_V2_SOURCE}
                -DFOUNDATION_RUNNER=${CMAKE_CURRENT_SOURCE_DIR}/tests/compatibility/scheduler/foundation
                -DGO_RUNNER=${CMAKE_CURRENT_SOURCE_DIR}/tests/compatibility/scheduler/go
                -DWORK=${CMAKE_CURRENT_BINARY_DIR}/compatibility-scheduler-v2
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-scheduler-v2-compatibility.cmake
        )
        add_test(
            NAME compatibility.secrets.v2
            COMMAND ${CMAKE_COMMAND}
                -DCOMPILER=$<TARGET_FILE:foundationc>
                -DGO_EXECUTABLE=${FOUNDATION_GO_EXECUTABLE}
                -DGIT_EXECUTABLE=${GIT_EXECUTABLE}
                -DV2_SOURCE=${FOUNDATION_V2_SOURCE}
                -DFOUNDATION_RUNNER=${CMAKE_CURRENT_SOURCE_DIR}/tests/compatibility/secrets/foundation
                -DGO_RUNNER=${CMAKE_CURRENT_SOURCE_DIR}/tests/compatibility/secrets/go
                -DWORK=${CMAKE_CURRENT_BINARY_DIR}/compatibility-secrets-v2
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-secrets-v2-compatibility.cmake
        )
        add_test(
            NAME compatibility.app.v2
            COMMAND ${CMAKE_COMMAND}
                -DCOMPILER=$<TARGET_FILE:foundationc>
                -DGO_EXECUTABLE=${FOUNDATION_GO_EXECUTABLE}
                -DGIT_EXECUTABLE=${GIT_EXECUTABLE}
                -DV2_SOURCE=${FOUNDATION_V2_SOURCE}
                -DFOUNDATION_RUNNER=${CMAKE_CURRENT_SOURCE_DIR}/tests/compatibility/app/foundation
                -DGO_RUNNER=${CMAKE_CURRENT_SOURCE_DIR}/tests/compatibility/app/go
                -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/compatibility/app/expected.out
                -DWORK=${CMAKE_CURRENT_BINARY_DIR}/compatibility-app-v2
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-app-v2-compatibility.cmake
        )
        add_test(
            NAME compatibility.saga.v2
            COMMAND ${CMAKE_COMMAND}
                -DCOMPILER=$<TARGET_FILE:foundationc>
                -DGO_EXECUTABLE=${FOUNDATION_GO_EXECUTABLE}
                -DGIT_EXECUTABLE=${GIT_EXECUTABLE}
                -DV2_SOURCE=${FOUNDATION_V2_SOURCE}
                -DFOUNDATION_RUNNER=${CMAKE_CURRENT_SOURCE_DIR}/tests/compatibility/saga/foundation
                -DGO_RUNNER=${CMAKE_CURRENT_SOURCE_DIR}/tests/compatibility/saga/go
                -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/compatibility/saga/expected.out
                -DWORK=${CMAKE_CURRENT_BINARY_DIR}/compatibility-saga-v2
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-saga-v2-compatibility.cmake
        )
        set_tests_properties(
            compatibility.configuration.v2
            PROPERTIES ENVIRONMENT "FOUNDATION_CONFIGURATION_HOST=environment.example"
        )
        set_tests_properties(
            compatibility.secrets.v2
            PROPERTIES ENVIRONMENT "FOUNDATION_SECRET_TEST=environment-value"
        )
    endif()
    add_test(
        NAME tooling.sdk.relocated
        COMMAND ${CMAKE_COMMAND}
            -DBUILD_DIR=${CMAKE_BINARY_DIR}
            -DSDK_DIR=${CMAKE_BINARY_DIR}/sdk-test
            -DEXECUTABLE_SUFFIX=${CMAKE_EXECUTABLE_SUFFIX}
            -DCONFIG=$<CONFIG>
            -DSELFHOST=$<TARGET_FILE:foundationc>
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-sdk-bundle.cmake
    )
    set_tests_properties(tooling.sdk.relocated PROPERTIES
        SKIP_REGULAR_EXPRESSION "self-hosted compiler is not built"
    )
    add_test(
        NAME tooling.sdk.compact
        COMMAND ${CMAKE_COMMAND}
            -DBUILD_DIR=${CMAKE_BINARY_DIR}
            -DSDK_DIR=${CMAKE_BINARY_DIR}/sdk-compact-test
            -DEXECUTABLE_SUFFIX=${CMAKE_EXECUTABLE_SUFFIX}
            -DSELFHOST=$<TARGET_FILE:foundationc>
            -DSOURCE_DIR=${CMAKE_CURRENT_SOURCE_DIR}
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-compact-sdk.cmake
    )
    set_tests_properties(tooling.sdk.compact PROPERTIES
        SKIP_REGULAR_EXPRESSION "self-hosted compiler is not built"
    )
    add_executable(foundation_runtime_panic_test runtime/tests/panic_trace_test.c)
    target_link_libraries(foundation_runtime_panic_test PRIVATE foundation_runtime)
    add_executable(foundation_runtime_allocation_test runtime/tests/allocation_panic_test.c)
    target_link_libraries(foundation_runtime_allocation_test PRIVATE foundation_runtime)
    add_executable(foundation_runtime_counter_test runtime/tests/allocation_counter_test.c)
    target_link_libraries(foundation_runtime_counter_test PRIVATE foundation_runtime)
    add_executable(foundation_runtime_memory_test runtime/tests/memory_test.c)
    target_link_libraries(foundation_runtime_memory_test PRIVATE foundation_runtime)
    add_executable(foundation_runtime_string_test runtime/tests/string_test.c)
    target_link_libraries(foundation_runtime_string_test PRIVATE foundation_runtime)
    add_executable(foundation_runtime_guard_test runtime/tests/guard_test.c)
    target_link_libraries(foundation_runtime_guard_test PRIVATE foundation_runtime)
    add_executable(foundation_runtime_u64_test runtime/tests/u64_test.c)
    target_link_libraries(foundation_runtime_u64_test PRIVATE foundation_runtime)
    add_executable(foundation_runtime_parse_test runtime/tests/parse_test.c)
    target_link_libraries(foundation_runtime_parse_test PRIVATE foundation_runtime)
    add_executable(foundation_runtime_crypto_test runtime/tests/crypto_test.c)
    target_link_libraries(foundation_runtime_crypto_test PRIVATE foundation_runtime)
    add_executable(foundation_runtime_env_test runtime/tests/env_test.c)
    target_link_libraries(foundation_runtime_env_test PRIVATE foundation_runtime)
    add_executable(foundation_runtime_system_test runtime/tests/system_test.c)
    target_link_libraries(foundation_runtime_system_test PRIVATE foundation_runtime)
    add_executable(foundation_runtime_fs_test runtime/tests/fs_test.c)
    target_link_libraries(foundation_runtime_fs_test PRIVATE foundation_runtime)
    add_executable(foundation_runtime_fs_host_test runtime/tests/fs_host_test.c)
    target_link_libraries(foundation_runtime_fs_host_test PRIVATE foundation_runtime)
    add_executable(foundation_runtime_fs_package_test runtime/tests/fs_package_test.c)
    target_link_libraries(foundation_runtime_fs_package_test PRIVATE foundation_runtime)
    add_executable(foundation_runtime_process_test runtime/tests/process_test.c)
    target_link_libraries(foundation_runtime_process_test PRIVATE foundation_runtime)
    add_executable(foundation_runtime_io_test runtime/tests/io_test.c)
    target_link_libraries(foundation_runtime_io_test PRIVATE foundation_runtime)
    add_executable(foundation_runtime_terminal_test runtime/tests/terminal_test.c)
    add_executable(foundation_runtime_desktop_test runtime/tests/desktop_test.c)
    target_link_libraries(foundation_runtime_terminal_test PRIVATE foundation_runtime)
    target_link_libraries(foundation_runtime_desktop_test PRIVATE foundation_runtime)
    set(foundation_host_service_test_targets
        foundation_runtime_fs_host_test
        foundation_runtime_fs_package_test
        foundation_runtime_process_test
        foundation_runtime_io_test
        foundation_runtime_terminal_test
        foundation_runtime_desktop_test
    )
    if(MSVC)
        foreach(host_service_test IN LISTS foundation_host_service_test_targets)
            target_compile_options(${host_service_test} PRIVATE /W4)
            if(FOUNDATION_WARNINGS_AS_ERRORS)
                target_compile_options(${host_service_test} PRIVATE /WX)
            endif()
        endforeach()
    else()
        foreach(host_service_test IN LISTS foundation_host_service_test_targets)
            target_compile_options(${host_service_test} PRIVATE
                -Wall -Wextra -Wpedantic
            )
            if(FOUNDATION_WARNINGS_AS_ERRORS)
                target_compile_options(${host_service_test} PRIVATE -Werror)
            endif()
            if(FOUNDATION_BUILD_FUZZERS)
                target_compile_options(${host_service_test} PRIVATE
                    -fsanitize=address,undefined
                )
                target_link_options(${host_service_test} PRIVATE
                    -fsanitize=address,undefined
                )
            endif()
        endforeach()
    endif()
    add_executable(foundation_runtime_time_test runtime/tests/time_test.c)
    target_link_libraries(foundation_runtime_time_test PRIVATE foundation_runtime)
    add_executable(foundation_runtime_uuid_test runtime/tests/uuid_test.c)
    target_link_libraries(foundation_runtime_uuid_test PRIVATE foundation_runtime)
    add_executable(foundation_runtime_task_test runtime/tests/task_test.c)
    target_link_libraries(foundation_runtime_task_test PRIVATE foundation_runtime)
    add_executable(foundation_runtime_cancellation_test runtime/tests/cancellation_test.c)
    target_link_libraries(foundation_runtime_cancellation_test PRIVATE foundation_runtime)
    add_executable(foundation_runtime_channel_test runtime/tests/channel_test.c)
    target_link_libraries(foundation_runtime_channel_test PRIVATE foundation_runtime)
    add_executable(foundation_runtime_blocking_test runtime/tests/blocking_test.c)
    target_link_libraries(foundation_runtime_blocking_test PRIVATE foundation_runtime)
    add_executable(foundation_runtime_stack_test runtime/tests/stack_test.c)
    target_link_libraries(foundation_runtime_stack_test PRIVATE foundation_runtime)
    add_executable(foundation_runtime_panic_output_test runtime/tests/panic_output_test.c)
    target_link_libraries(foundation_runtime_panic_output_test PRIVATE foundation_runtime)

    # These tests use assert for both checks and calls that exercise the runtime.
    if(MSVC)
        set(foundation_assert_option /UNDEBUG)
    else()
        set(foundation_assert_option -UNDEBUG)
    endif()
    foreach(runtime_assert_test IN ITEMS
        foundation_runtime_crypto_test
        foundation_runtime_desktop_test
        foundation_runtime_task_test
        foundation_runtime_cancellation_test
        foundation_runtime_channel_test
        foundation_runtime_blocking_test
        foundation_runtime_stack_test
        foundation_runtime_panic_output_test
    )
        target_compile_options(${runtime_assert_test} PRIVATE ${foundation_assert_option})
    endforeach()
    add_executable(foundation_runtime_pool_test runtime/tests/pool_test.c)
    target_link_libraries(foundation_runtime_pool_test PRIVATE foundation_runtime)
    add_executable(foundation_runtime_reactor_test runtime/tests/reactor_test.c)
    target_link_libraries(foundation_runtime_reactor_test PRIVATE foundation_runtime)
    add_executable(foundation_runtime_resiliency_test runtime/tests/resiliency_test.c)
    target_link_libraries(foundation_runtime_resiliency_test PRIVATE foundation_runtime)
    add_executable(foundation_runtime_net_test runtime/tests/net_test.c)
    target_link_libraries(foundation_runtime_net_test PRIVATE foundation_runtime)
    add_executable(foundation_runtime_plugin_test runtime/tests/plugin_test.c)
    target_link_libraries(foundation_runtime_plugin_test PRIVATE foundation_runtime)
    add_executable(foundation_runtime_plugin_sandbox_test
        runtime/tests/plugin_sandbox_test.c
    )
    target_link_libraries(foundation_runtime_plugin_sandbox_test PRIVATE foundation_runtime)
    add_executable(foundation_wasm_plugin_abi_test
        runtime/tests/wasm_plugin_abi_test.c
    )
    target_include_directories(foundation_wasm_plugin_abi_test PRIVATE runtime/include)
    add_executable(foundation_plugin_sandbox_helper
        tests/fixtures/plugin_sandbox_helper.c
    )
    if(MSVC)
        target_compile_options(foundation_runtime_plugin_sandbox_test PRIVATE /W4)
        if(FOUNDATION_WARNINGS_AS_ERRORS)
            target_compile_options(foundation_runtime_plugin_sandbox_test PRIVATE /WX)
        endif()
    else()
        target_compile_options(foundation_runtime_plugin_sandbox_test PRIVATE
            -Wall -Wextra -Wpedantic
        )
        if(FOUNDATION_WARNINGS_AS_ERRORS)
            target_compile_options(foundation_runtime_plugin_sandbox_test PRIVATE -Werror)
        endif()
    endif()
    if(MSVC)
        target_compile_options(foundation_plugin_sandbox_helper PRIVATE /W4)
        if(FOUNDATION_WARNINGS_AS_ERRORS)
            target_compile_options(foundation_plugin_sandbox_helper PRIVATE /WX)
        endif()
    else()
        target_compile_options(foundation_plugin_sandbox_helper PRIVATE
            -Wall -Wextra -Wpedantic
        )
        if(FOUNDATION_WARNINGS_AS_ERRORS)
            target_compile_options(foundation_plugin_sandbox_helper PRIVATE -Werror)
        endif()
    endif()
    add_library(foundation_plugin_fixture SHARED tests/fixtures/plugin_fixture.c)
    target_include_directories(foundation_plugin_fixture PRIVATE runtime/include)
    add_library(foundation_plugin_abi_mismatch SHARED tests/fixtures/plugin_fixture.c)
    target_include_directories(foundation_plugin_abi_mismatch PRIVATE runtime/include)
    target_compile_definitions(foundation_plugin_abi_mismatch PRIVATE
        FDN_PLUGIN_FIXTURE_ABI_MISMATCH=1
    )
    add_library(foundation_plugin_start_fail SHARED tests/fixtures/plugin_fixture.c)
    target_include_directories(foundation_plugin_start_fail PRIVATE runtime/include)
    target_compile_definitions(foundation_plugin_start_fail PRIVATE
        FDN_PLUGIN_FIXTURE_START_FAIL=1
    )
    foreach(plugin_failure IN ITEMS query target contract descriptor create)
        add_library(foundation_plugin_${plugin_failure}_failure SHARED
            tests/fixtures/plugin_fixture.c
        )
        target_include_directories(foundation_plugin_${plugin_failure}_failure
            PRIVATE runtime/include
        )
    endforeach()
    target_compile_definitions(foundation_plugin_query_failure PRIVATE
        FDN_PLUGIN_FIXTURE_QUERY_FAIL=1
    )
    add_library(foundation_plugin_sdk_compat SHARED tests/fixtures/plugin_fixture.c)
    target_include_directories(foundation_plugin_sdk_compat PRIVATE runtime/include)
    target_compile_definitions(foundation_plugin_sdk_compat PRIVATE
        FDN_PLUGIN_FIXTURE_OTHER_SDK=1
    )
    target_compile_definitions(foundation_plugin_target_failure PRIVATE
        FDN_PLUGIN_FIXTURE_TARGET_MISMATCH=1
    )
    target_compile_definitions(foundation_plugin_contract_failure PRIVATE
        FDN_PLUGIN_FIXTURE_CONTRACT_MISMATCH=1
    )
    target_compile_definitions(foundation_plugin_descriptor_failure PRIVATE
        FDN_PLUGIN_FIXTURE_INVALID_DESCRIPTOR=1
    )
    target_compile_definitions(foundation_plugin_create_failure PRIVATE
        FDN_PLUGIN_FIXTURE_CREATE_FAIL=1
    )
    add_library(foundation_plugin_missing_query SHARED tests/fixtures/plugin_missing_query.c)
    add_library(foundation_wamr_provider_fake SHARED
        tests/fixtures/wamr_provider_fake.c
    )
    target_compile_definitions(foundation_runtime PRIVATE
        FOUNDATION_WAMR_BRIDGE_TESTING=1
    )
    target_include_directories(foundation_wamr_provider_fake PRIVATE runtime/include)
    target_compile_definitions(foundation_wamr_provider_fake PRIVATE FOUNDATION_WAMR_PROVIDER_BUILD=1)
    target_link_libraries(foundation_wamr_provider_fake PRIVATE Threads::Threads)
    add_executable(foundation_wamr_bridge_test
        runtime/tests/wamr_bridge_test.c
    )
    target_link_libraries(foundation_wamr_bridge_test PRIVATE
        foundation_runtime
        foundation_wamr_provider_fake
        Threads::Threads
    )
    add_test(
        NAME runtime.wamr-bridge
        COMMAND foundation_wamr_bridge_test $<TARGET_FILE:foundation_wamr_provider_fake>
    )
    set_tests_properties(runtime.wamr-bridge PROPERTIES TIMEOUT 30)
    add_library(foundation_example_native_plugin SHARED
        examples/native-plugin/native/plugin.c
    )
    target_include_directories(foundation_example_native_plugin PRIVATE runtime/include)
    set(foundation_native_plugin_fixture_targets
        foundation_plugin_fixture
        foundation_plugin_abi_mismatch
        foundation_plugin_start_fail
        foundation_plugin_query_failure
        foundation_plugin_sdk_compat
        foundation_plugin_target_failure
        foundation_plugin_contract_failure
        foundation_plugin_descriptor_failure
        foundation_plugin_create_failure
        foundation_plugin_missing_query
        foundation_wamr_provider_fake
        foundation_example_native_plugin
    )
    if(CMAKE_C_COMPILER_ID MATCHES "Clang|GNU")
        foreach(plugin_target IN LISTS foundation_native_plugin_fixture_targets)
            target_compile_options(${plugin_target} PRIVATE -fno-sanitize=all)
            target_link_options(${plugin_target} PRIVATE -fno-sanitize=all)
        endforeach()
    endif()
    if(FOUNDATION_WAMR_SANITIZERS)
        target_compile_options(foundation_wamr_provider_fake PRIVATE -fsanitize=address,undefined)
        target_link_options(foundation_wamr_provider_fake PRIVATE -fsanitize=address,undefined)
        target_compile_options(foundation_wamr_bridge_test PRIVATE -fsanitize=address,undefined)
        target_link_options(foundation_wamr_bridge_test PRIVATE -fsanitize=address,undefined)
    elseif(FOUNDATION_WAMR_TSAN)
        target_compile_options(foundation_wamr_provider_fake PRIVATE -fsanitize=thread)
        target_link_options(foundation_wamr_provider_fake PRIVATE -fsanitize=thread)
        target_compile_options(foundation_wamr_bridge_test PRIVATE -fsanitize=thread)
        target_link_options(foundation_wamr_bridge_test PRIVATE -fsanitize=thread)
    endif()
    add_executable(foundation_example_process_plugin
        examples/process-plugin/worker/main.c
    )
    set(foundation_plugin_test_targets
        foundation_runtime_plugin_test
        foundation_wasm_plugin_abi_test
        foundation_plugin_fixture
        foundation_plugin_abi_mismatch
        foundation_plugin_start_fail
        foundation_plugin_query_failure
        foundation_plugin_sdk_compat
        foundation_plugin_target_failure
        foundation_plugin_contract_failure
        foundation_plugin_descriptor_failure
        foundation_plugin_create_failure
        foundation_plugin_missing_query
        foundation_wamr_provider_fake
        foundation_wamr_bridge_test
        foundation_example_native_plugin
        foundation_example_process_plugin
    )
    if(FOUNDATION_BUILD_FUZZERS)
        target_compile_options(foundation_runtime_plugin_test PRIVATE
            -fsanitize=address,undefined
        )
        target_link_options(foundation_runtime_plugin_test PRIVATE
            -fsanitize=address,undefined
        )
        target_compile_options(foundation_runtime_plugin_sandbox_test PRIVATE
            -fsanitize=address,undefined
        )
        target_link_options(foundation_runtime_plugin_sandbox_test PRIVATE
            -fsanitize=address,undefined
        )
    endif()
    if(MSVC)
        foreach(plugin_target IN LISTS foundation_plugin_test_targets)
            target_compile_options(${plugin_target} PRIVATE /W4)
            if(FOUNDATION_WARNINGS_AS_ERRORS)
                target_compile_options(${plugin_target} PRIVATE /WX)
            endif()
        endforeach()
    else()
        foreach(plugin_target IN LISTS foundation_plugin_test_targets)
            target_compile_options(${plugin_target} PRIVATE -Wall -Wextra -Wpedantic)
            if(FOUNDATION_WARNINGS_AS_ERRORS)
                target_compile_options(${plugin_target} PRIVATE -Werror)
            endif()
        endforeach()
    endif()
    if(FOUNDATION_BUILD_FUZZERS)
        foreach(runtime_test IN ITEMS
                foundation_runtime_panic_test
                foundation_runtime_allocation_test
                foundation_runtime_counter_test
                foundation_runtime_memory_test
                foundation_runtime_string_test
                foundation_runtime_guard_test
                foundation_runtime_u64_test
                foundation_runtime_parse_test
                foundation_runtime_crypto_test
                foundation_runtime_env_test
                foundation_runtime_system_test
                foundation_runtime_fs_test
                foundation_runtime_time_test
                foundation_runtime_uuid_test
                foundation_runtime_task_test
                foundation_runtime_cancellation_test
                foundation_runtime_channel_test
                foundation_runtime_blocking_test
                foundation_runtime_stack_test
                foundation_runtime_pool_test
                foundation_runtime_reactor_test
                foundation_runtime_resiliency_test
                foundation_runtime_net_test)
            target_compile_options(${runtime_test} PRIVATE -fsanitize=address,undefined)
            target_link_options(${runtime_test} PRIVATE -fsanitize=address,undefined)
        endforeach()
    endif()
    if(MSVC)
        target_compile_options(foundation_runtime_panic_test PRIVATE /W4)
        target_compile_options(foundation_runtime_allocation_test PRIVATE /W4)
        target_compile_options(foundation_runtime_counter_test PRIVATE /W4)
        target_compile_options(foundation_runtime_memory_test PRIVATE /W4)
        target_compile_options(foundation_runtime_string_test PRIVATE /W4)
        target_compile_options(foundation_runtime_guard_test PRIVATE /W4)
        target_compile_options(foundation_runtime_u64_test PRIVATE /W4)
        target_compile_options(foundation_runtime_parse_test PRIVATE /W4)
        target_compile_options(foundation_runtime_env_test PRIVATE /W4)
        target_compile_options(foundation_runtime_system_test PRIVATE /W4)
        target_compile_options(foundation_runtime_fs_test PRIVATE /W4)
        target_compile_options(foundation_runtime_time_test PRIVATE /W4)
        target_compile_options(foundation_runtime_uuid_test PRIVATE /W4)
        target_compile_options(foundation_runtime_task_test PRIVATE /W4)
        target_compile_options(foundation_runtime_cancellation_test PRIVATE /W4)
        target_compile_options(foundation_runtime_channel_test PRIVATE /W4)
        target_compile_options(foundation_runtime_blocking_test PRIVATE /W4)
        target_compile_options(foundation_runtime_pool_test PRIVATE /W4)
        target_compile_options(foundation_runtime_reactor_test PRIVATE /W4)
        target_compile_options(foundation_runtime_resiliency_test PRIVATE /W4)
        target_compile_options(foundation_runtime_net_test PRIVATE /W4)
        if(FOUNDATION_WARNINGS_AS_ERRORS)
            target_compile_options(foundation_runtime_panic_test PRIVATE /WX)
            target_compile_options(foundation_runtime_allocation_test PRIVATE /WX)
            target_compile_options(foundation_runtime_counter_test PRIVATE /WX)
            target_compile_options(foundation_runtime_memory_test PRIVATE /WX)
            target_compile_options(foundation_runtime_string_test PRIVATE /WX)
            target_compile_options(foundation_runtime_guard_test PRIVATE /WX)
            target_compile_options(foundation_runtime_u64_test PRIVATE /WX)
            target_compile_options(foundation_runtime_parse_test PRIVATE /WX)
            target_compile_options(foundation_runtime_env_test PRIVATE /WX)
            target_compile_options(foundation_runtime_system_test PRIVATE /WX)
            target_compile_options(foundation_runtime_fs_test PRIVATE /WX)
            target_compile_options(foundation_runtime_time_test PRIVATE /WX)
            target_compile_options(foundation_runtime_uuid_test PRIVATE /WX)
            target_compile_options(foundation_runtime_task_test PRIVATE /WX)
            target_compile_options(foundation_runtime_cancellation_test PRIVATE /WX)
            target_compile_options(foundation_runtime_channel_test PRIVATE /WX)
            target_compile_options(foundation_runtime_blocking_test PRIVATE /WX)
            target_compile_options(foundation_runtime_pool_test PRIVATE /WX)
            target_compile_options(foundation_runtime_reactor_test PRIVATE /WX)
            target_compile_options(foundation_runtime_resiliency_test PRIVATE /WX)
            target_compile_options(foundation_runtime_net_test PRIVATE /WX)
        endif()
    else()
        target_compile_options(foundation_runtime_panic_test PRIVATE -Wall -Wextra -Wpedantic)
        target_compile_options(foundation_runtime_allocation_test PRIVATE
            -Wall -Wextra -Wpedantic
        )
        target_compile_options(foundation_runtime_counter_test PRIVATE -Wall -Wextra -Wpedantic)
        target_compile_options(foundation_runtime_memory_test PRIVATE -Wall -Wextra -Wpedantic)
        target_compile_options(foundation_runtime_string_test PRIVATE -Wall -Wextra -Wpedantic)
        target_compile_options(foundation_runtime_guard_test PRIVATE -Wall -Wextra -Wpedantic)
        target_compile_options(foundation_runtime_u64_test PRIVATE -Wall -Wextra -Wpedantic)
        target_compile_options(foundation_runtime_parse_test PRIVATE -Wall -Wextra -Wpedantic)
        target_compile_options(foundation_runtime_env_test PRIVATE -Wall -Wextra -Wpedantic)
        target_compile_options(foundation_runtime_system_test PRIVATE -Wall -Wextra -Wpedantic)
        target_compile_options(foundation_runtime_fs_test PRIVATE -Wall -Wextra -Wpedantic)
        target_compile_options(foundation_runtime_time_test PRIVATE -Wall -Wextra -Wpedantic)
        target_compile_options(foundation_runtime_uuid_test PRIVATE -Wall -Wextra -Wpedantic)
        target_compile_options(foundation_runtime_task_test PRIVATE -Wall -Wextra -Wpedantic)
        target_compile_options(foundation_runtime_cancellation_test PRIVATE -Wall -Wextra -Wpedantic)
        target_compile_options(foundation_runtime_channel_test PRIVATE -Wall -Wextra -Wpedantic)
        target_compile_options(foundation_runtime_blocking_test PRIVATE -Wall -Wextra -Wpedantic)
        target_compile_options(foundation_runtime_pool_test PRIVATE -Wall -Wextra -Wpedantic)
        target_compile_options(foundation_runtime_reactor_test PRIVATE -Wall -Wextra -Wpedantic)
        target_compile_options(foundation_runtime_resiliency_test PRIVATE
                               -Wall -Wextra -Wpedantic)
        target_compile_options(foundation_runtime_net_test PRIVATE -Wall -Wextra -Wpedantic)
        if(FOUNDATION_WARNINGS_AS_ERRORS)
            target_compile_options(foundation_runtime_panic_test PRIVATE -Werror)
            target_compile_options(foundation_runtime_allocation_test PRIVATE -Werror)
            target_compile_options(foundation_runtime_counter_test PRIVATE -Werror)
            target_compile_options(foundation_runtime_memory_test PRIVATE -Werror)
            target_compile_options(foundation_runtime_string_test PRIVATE -Werror)
            target_compile_options(foundation_runtime_guard_test PRIVATE -Werror)
            target_compile_options(foundation_runtime_u64_test PRIVATE -Werror)
            target_compile_options(foundation_runtime_parse_test PRIVATE -Werror)
            target_compile_options(foundation_runtime_env_test PRIVATE -Werror)
            target_compile_options(foundation_runtime_system_test PRIVATE -Werror)
            target_compile_options(foundation_runtime_fs_test PRIVATE -Werror)
            target_compile_options(foundation_runtime_time_test PRIVATE -Werror)
            target_compile_options(foundation_runtime_uuid_test PRIVATE -Werror)
            target_compile_options(foundation_runtime_task_test PRIVATE -Werror)
            target_compile_options(foundation_runtime_cancellation_test PRIVATE -Werror)
            target_compile_options(foundation_runtime_channel_test PRIVATE -Werror)
            target_compile_options(foundation_runtime_blocking_test PRIVATE -Werror)
            target_compile_options(foundation_runtime_pool_test PRIVATE -Werror)
            target_compile_options(foundation_runtime_reactor_test PRIVATE -Werror)
            target_compile_options(foundation_runtime_resiliency_test PRIVATE -Werror)
            target_compile_options(foundation_runtime_net_test PRIVATE -Werror)
        endif()
    endif()

    if(FOUNDATION_STAGE0_SOURCE)
        foundation_stage0_tests()
    endif()
    add_test(
        NAME tooling.lsp.protocol
        COMMAND ${CMAKE_COMMAND}
            -DSERVER=$<TARGET_FILE:foundation-ls>
            -DWORK=${CMAKE_CURRENT_BINARY_DIR}/lsp-protocol
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-lsp.cmake
    )
    add_test(
        NAME tooling.test.cli
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSUCCESS=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/test-declarations.fn
            -DISOLATION=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/test-isolation.fn
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-tests.cmake
    )
    add_test(
        NAME tooling.test.cli.llvm
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSUCCESS=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/test-declarations.fn
            -DISOLATION=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/test-isolation.fn
            -DBACKEND=llvm
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-tests.cmake
    )
    add_test(
        NAME compiler.check.test-empty-name
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/reject/test-empty-name.fn
            -DCODE=FDN2211
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-reject.cmake
    )
    add_test(
        NAME compiler.check.test-duplicate-name
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/reject/test-duplicate-name.fn
            -DCODE=FDN2211
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-reject.cmake
    )
    add_test(
        NAME tooling.formatter.cli
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/formatter/messy.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/formatter/expected.fn
            -DINVALID=${CMAKE_CURRENT_SOURCE_DIR}/tests/formatter/invalid.fn
            -DWORK=${CMAKE_CURRENT_BINARY_DIR}/formatter-project
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-format.cmake
    )
    add_test(
        NAME tooling.formatter.layout
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/formatter/layout.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/formatter/layout-expected.fn
            -DINVALID=${CMAKE_CURRENT_SOURCE_DIR}/tests/formatter/invalid.fn
            -DWORK=${CMAKE_CURRENT_BINARY_DIR}/formatter-layout
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-format.cmake
    )
    add_test(
        NAME tooling.formatter.vectors
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/formatter/vectors-messy.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/formatter/vectors-expected.fn
            -DINVALID=${CMAKE_CURRENT_SOURCE_DIR}/tests/formatter/invalid.fn
            -DWORK=${CMAKE_CURRENT_BINARY_DIR}/formatter-vectors-project
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-format.cmake
    )
    add_test(
        NAME tooling.formatter.selfhost-syntax
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/selfhost
            -DWORK=${CMAKE_CURRENT_BINARY_DIR}/formatter-selfhost
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-format-selfhost.cmake
    )
    add_test(
        NAME tooling.imports.cli
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/imports/messy.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/imports/expected.fn
            -DWORK=${CMAKE_CURRENT_BINARY_DIR}/imports-project
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-imports.cmake
    )
    add_test(
        NAME tooling.imports.vectors
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/imports/vectors-messy.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/imports/vectors-expected.fn
            -DWORK=${CMAKE_CURRENT_BINARY_DIR}/imports-vectors-project
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-imports.cmake
    )
    add_test(
        NAME tooling.documentation.cli
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/projects/documentation-api
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/projects/documentation-api/expected.md
            -DWORK=${CMAKE_CURRENT_BINARY_DIR}/documentation-test
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-documentation.cmake
    )
    add_test(
        NAME tooling.documentation.constants
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/documentation-constants
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/documentation-constants/expected.md
            -DWORK=${CMAKE_CURRENT_BINARY_DIR}/documentation-constants-test
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-documentation.cmake
    )
    add_test(
        NAME tooling.lint.cli
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/projects/lint-profile
            -DRULE_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/projects/fcs-rules
            -DVIOLATION_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/projects/fcs-violations
            -DINVALID=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/reject/unknown-associated-function.fn
            -DWORK=${CMAKE_CURRENT_BINARY_DIR}/lint-project
            -DTARGET=${CMAKE_SYSTEM_NAME}
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-lint.cmake
    )
    add_test(
        NAME packages.workflow
        COMMAND ${CMAKE_COMMAND}
            -DPROGRAM=$<TARGET_FILE:foundationc>
            -DFIXTURE=${CMAKE_CURRENT_SOURCE_DIR}/tests/package-workflow
            -DWORK=${CMAKE_CURRENT_BINARY_DIR}/package-workflow-test
            -DHOST_TARGET=${FOUNDATION_SELFHOST_TARGET}
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-package-workflow.cmake
    )
    add_test(
        NAME packages.targets
        COMMAND ${CMAKE_COMMAND}
            -DPROGRAM=$<TARGET_FILE:foundationc>
            -DFIXTURE=${CMAKE_CURRENT_SOURCE_DIR}/tests/package-targets
            -DWORK=${CMAKE_CURRENT_BINARY_DIR}/package-targets-test
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-package-targets.cmake
    )
    add_test(
        NAME packages.store
        COMMAND ${CMAKE_COMMAND}
            -DPROGRAM=$<TARGET_FILE:foundationc>
            -DFIXTURE=${CMAKE_CURRENT_SOURCE_DIR}/tests/package-workflow
            -DWORK=${CMAKE_CURRENT_BINARY_DIR}/package-store-test
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-package-store.cmake
    )
    add_test(
        NAME compiler.target-selection.cli
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DPROJECT=${CMAKE_CURRENT_SOURCE_DIR}/tests/projects/target-selection
            -DWORK=${CMAKE_CURRENT_BINARY_DIR}/target-selection-test
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-target-selection.cmake
    )
    add_test(NAME runtime.string COMMAND foundation_runtime_string_test)
    add_test(NAME runtime.guard COMMAND foundation_runtime_guard_test)
    add_test(NAME runtime.u64 COMMAND foundation_runtime_u64_test)
    add_test(NAME runtime.parse COMMAND foundation_runtime_parse_test)
    add_test(NAME runtime.crypto COMMAND foundation_runtime_crypto_test)
    add_test(NAME runtime.env COMMAND foundation_runtime_env_test)
    add_test(NAME runtime.system COMMAND foundation_runtime_system_test)
    add_test(NAME runtime.time COMMAND foundation_runtime_time_test)
    add_test(NAME runtime.uuid COMMAND foundation_runtime_uuid_test)
    add_test(NAME runtime.task COMMAND foundation_runtime_task_test)
    add_test(NAME runtime.cancellation COMMAND foundation_runtime_cancellation_test)
    add_test(NAME runtime.channel COMMAND foundation_runtime_channel_test)
    add_test(NAME runtime.blocking COMMAND foundation_runtime_blocking_test)
    add_test(NAME runtime.stack COMMAND foundation_runtime_stack_test)
    add_test(NAME runtime.panic-output COMMAND foundation_runtime_panic_output_test)
    add_test(NAME runtime.pool COMMAND foundation_runtime_pool_test)
    add_test(NAME runtime.reactor COMMAND foundation_runtime_reactor_test)
    add_test(NAME runtime.resiliency COMMAND foundation_runtime_resiliency_test)
    add_test(NAME runtime.net COMMAND foundation_runtime_net_test)
    add_test(
        NAME runtime.plugin
        COMMAND foundation_runtime_plugin_test
            $<TARGET_FILE:foundation_plugin_fixture>
            $<TARGET_FILE:foundation_plugin_missing_query>
            $<TARGET_FILE:foundation_plugin_abi_mismatch>
            $<TARGET_FILE:foundation_plugin_start_fail>
            $<TARGET_FILE:foundation_plugin_query_failure>
            $<TARGET_FILE:foundation_plugin_sdk_compat>
            $<TARGET_FILE:foundation_plugin_target_failure>
            $<TARGET_FILE:foundation_plugin_contract_failure>
            $<TARGET_FILE:foundation_plugin_descriptor_failure>
            $<TARGET_FILE:foundation_plugin_create_failure>
    )
    add_test(NAME runtime.plugin-sandbox COMMAND foundation_runtime_plugin_sandbox_test)
    add_test(NAME runtime.wasm-plugin-abi COMMAND foundation_wasm_plugin_abi_test)
    add_test(
        NAME compiler.run.plugin-wamr-provider-fake
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/plugin-wamr-provider.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/plugin-wamr-provider.out
            "-DPROGRAM_ARGS=$<TARGET_FILE:foundation_wamr_provider_fake>;fixture.wasm"
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    set_tests_properties(
        compiler.run.plugin-wamr-provider-fake
        PROPERTIES TIMEOUT ${FOUNDATION_COMPILE_RUN_TIMEOUT}
    )
    find_program(FOUNDATION_WASM_CLANG
        NAMES clang clang-21
        HINTS ${LLVM_TOOLS_BINARY_DIR}
    )
    find_program(FOUNDATION_WASM_LINKER
        NAMES wasm-ld wasm-ld-21
        HINTS ${LLVM_TOOLS_BINARY_DIR}
    )
    # Apple clang has no wasm32 target, so the compiler that was found must prove it can emit one.
    if(FOUNDATION_WASM_CLANG AND FOUNDATION_WASM_LINKER)
        file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/wasm-target-probe.c" "int probe;\n")
        execute_process(
            COMMAND "${FOUNDATION_WASM_CLANG}" --target=wasm32-unknown-unknown -c
                "${CMAKE_CURRENT_BINARY_DIR}/wasm-target-probe.c"
                -o "${CMAKE_CURRENT_BINARY_DIR}/wasm-target-probe.o"
            RESULT_VARIABLE FOUNDATION_WASM_TARGET_RESULT
            OUTPUT_QUIET
            ERROR_QUIET
        )
    endif()
    if(FOUNDATION_WASM_CLANG AND FOUNDATION_WASM_LINKER AND FOUNDATION_WASM_TARGET_RESULT EQUAL 0)
        add_test(
            NAME abi.wasm-plugin-guest
            COMMAND ${CMAKE_COMMAND}
                -DCLANG=${FOUNDATION_WASM_CLANG}
                -DLINKER=${FOUNDATION_WASM_LINKER}
                -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/wasm_plugin_fixture.c
                -DINCLUDE_DIR=${CMAKE_CURRENT_SOURCE_DIR}/runtime/include
                -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/wasm-plugin-fixture.wasm
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-wasm-guest.cmake
        )
        add_test(
            NAME abi.wasm-plugin-guest-bad-signature
            COMMAND ${CMAKE_COMMAND}
                -DCLANG=${FOUNDATION_WASM_CLANG}
                -DLINKER=${FOUNDATION_WASM_LINKER}
                -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/wasm_plugin_fixture.c
                -DINCLUDE_DIR=${CMAKE_CURRENT_SOURCE_DIR}/runtime/include
                -DDEFINITIONS=-DFDN_WASM_FIXTURE_BAD_SIGNATURE=1
                -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/wasm-plugin-bad-signature.wasm
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-wasm-guest.cmake
        )
        add_test(
            NAME abi.wasm-plugin-guest-invalid-metadata
            COMMAND ${CMAKE_COMMAND}
                -DCLANG=${FOUNDATION_WASM_CLANG}
                -DLINKER=${FOUNDATION_WASM_LINKER}
                -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/wasm_plugin_fixture.c
                -DINCLUDE_DIR=${CMAKE_CURRENT_SOURCE_DIR}/runtime/include
                -DDEFINITIONS=-DFDN_WASM_FIXTURE_INVALID_METADATA=1
                -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/wasm-plugin-invalid-metadata.wasm
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-wasm-guest.cmake
        )
        add_test(
            NAME abi.wasm-plugin-guest-missing-memory-export
            COMMAND ${CMAKE_COMMAND}
                -DCLANG=${FOUNDATION_WASM_CLANG}
                -DLINKER=${FOUNDATION_WASM_LINKER}
                -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/wasm_plugin_fixture.c
                -DINCLUDE_DIR=${CMAKE_CURRENT_SOURCE_DIR}/runtime/include
                -DEXPORT_MEMORY=OFF
                -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/wasm-plugin-missing-memory.wasm
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-wasm-guest.cmake
        )
        set_tests_properties(
            abi.wasm-plugin-guest
            abi.wasm-plugin-guest-bad-signature
            abi.wasm-plugin-guest-invalid-metadata
            abi.wasm-plugin-guest-missing-memory-export
            PROPERTIES FIXTURES_SETUP foundation_wamr_guests
        )
        if(TARGET foundation_wamr_provider)
            add_test(
                NAME providers.wamr.native
                COMMAND foundation_wamr_provider_test
                    ${CMAKE_CURRENT_BINARY_DIR}/wasm-plugin-fixture.wasm
            )
            add_test(
                NAME compiler.run.plugin-wamr-provider-real
                COMMAND ${CMAKE_COMMAND}
                    -DCOMPILER=$<TARGET_FILE:foundationc>
                    -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/plugin-wamr-provider.fn
                    -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/plugin-wamr-provider.out
                    "-DPROGRAM_ARGS=$<TARGET_FILE:foundation_wamr_provider>;${CMAKE_CURRENT_BINARY_DIR}/wasm-plugin-fixture.wasm;${CMAKE_CURRENT_BINARY_DIR}/wasm-plugin-bad-signature.wasm;${CMAKE_CURRENT_BINARY_DIR}/wasm-plugin-invalid-metadata.wasm;${CMAKE_CURRENT_BINARY_DIR}/wasm-plugin-missing-memory.wasm"
                    -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
            )
            set_tests_properties(
                providers.wamr.native
                PROPERTIES
                    FIXTURES_REQUIRED foundation_wamr_guests
                    TIMEOUT 30
            )
            set_tests_properties(
                compiler.run.plugin-wamr-provider-real
                PROPERTIES
                    FIXTURES_REQUIRED foundation_wamr_guests
                    TIMEOUT ${FOUNDATION_WAMR_COMPILE_RUN_TIMEOUT}
            )
        endif()
    endif()
    add_test(
        NAME compiler.check.plugins
        COMMAND foundationc check
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/plugins.fn
    )
    add_test(
        NAME compiler.check.plugin-wasm-policy
        COMMAND foundationc check
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/plugin-wasm-policy.fn
    )
    add_test(
        NAME compiler.run.plugin-wasm-policy
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/plugin-wasm-policy.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/plugin-wasm-policy.out
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    add_test(
        NAME compiler.run.plugin-wasm-policy-allocations
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DC_COMPILER=${CMAKE_C_COMPILER}
            -DC_COMPILER_ID=${CMAKE_C_COMPILER_ID}
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/plugin-wasm-policy.fn
            -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/plugin-wasm-policy.c
            -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/plugin-wasm-policy-allocations
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/plugin-wasm-policy.out
            -DRUNTIME_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/runtime.c
            -DRUNTIME_CRYPTO_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/crypto.c
            -DRUNTIME_INCLUDE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/include
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-allocations.cmake
    )
    add_test(
        NAME compiler.check.plugin-wasm-discovery
        COMMAND foundationc check
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/plugin-wasm-discovery.fn
    )
    add_test(
        NAME compiler.run.plugin-wasm-discovery
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/plugin-wasm-discovery.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/plugin-wasm-discovery.out
            "-DPROGRAM_ARGS=${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/wasm-discovery"
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    add_test(
        NAME compiler.run.plugin-wasm-discovery-allocations
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DC_COMPILER=${CMAKE_C_COMPILER}
            -DC_COMPILER_ID=${CMAKE_C_COMPILER_ID}
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/plugin-wasm-discovery.fn
            -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/plugin-wasm-discovery.c
            -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/plugin-wasm-discovery-allocations
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/plugin-wasm-discovery.out
            -DRUNTIME_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/runtime.c
            -DRUNTIME_INCLUDE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/include
            "-DPROGRAM_ARGS=${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/wasm-discovery"
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-allocations.cmake
    )
    add_test(
        NAME compiler.run.plugins
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/plugins.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/plugins.out
            "-DPROGRAM_ARGS=$<TARGET_FILE:foundation_plugin_fixture>;$<TARGET_FILE:foundation_plugin_start_fail>"
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    add_test(
        NAME compiler.run.plugins-allocations
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DC_COMPILER=${CMAKE_C_COMPILER}
            -DC_COMPILER_ID=${CMAKE_C_COMPILER_ID}
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/plugins.fn
            -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/plugins.c
            -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/plugins-allocations
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/plugins.out
            -DRUNTIME_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/runtime.c
            -DRUNTIME_CRYPTO_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/crypto.c
            -DRUNTIME_TASK_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/task.c
            -DRUNTIME_PLUGIN_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/plugin.c
            -DRUNTIME_INCLUDE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/include
            "-DPROGRAM_ARGS=$<TARGET_FILE:foundation_plugin_fixture>;$<TARGET_FILE:foundation_plugin_start_fail>"
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-allocations.cmake
    )
    add_test(
        NAME compiler.run.native-plugin-example
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/examples/native-plugin
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/examples/native-plugin/expected.out
            "-DPROGRAM_ARGS=$<TARGET_FILE:foundation_example_native_plugin>"
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    add_test(
        NAME compiler.run.process-plugin-example
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/examples/process-plugin
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/examples/process-plugin/expected.out
            "-DPROGRAM_ARGS=$<TARGET_FILE:foundation_example_process_plugin>"
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    add_test(
        NAME compiler.run.plugin-duplicate
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/plugin-duplicate.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/plugin-duplicate.out
            "-DPROGRAM_ARGS=$<TARGET_FILE:foundation_plugin_fixture>"
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    add_test(
        NAME compiler.run.plugin-duplicate-allocations
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DC_COMPILER=${CMAKE_C_COMPILER}
            -DC_COMPILER_ID=${CMAKE_C_COMPILER_ID}
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/plugin-duplicate.fn
            -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/plugin-duplicate.c
            -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/plugin-duplicate-allocations
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/plugin-duplicate.out
            -DRUNTIME_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/runtime.c
            -DRUNTIME_CRYPTO_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/crypto.c
            -DRUNTIME_TASK_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/task.c
            -DRUNTIME_PLUGIN_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/plugin.c
            -DRUNTIME_INCLUDE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/include
            "-DPROGRAM_ARGS=$<TARGET_FILE:foundation_plugin_fixture>"
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-allocations.cmake
    )
    add_test(
        NAME compiler.check.plugin-factories
        COMMAND foundationc check
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/plugin-factories.fn
    )
    add_test(
        NAME compiler.run.plugin-factories
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/plugin-factories.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/plugin-factories.out
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    add_test(
        NAME compiler.run.plugin-factories-allocations
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DC_COMPILER=${CMAKE_C_COMPILER}
            -DC_COMPILER_ID=${CMAKE_C_COMPILER_ID}
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/plugin-factories.fn
            -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/plugin-factories.c
            -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/plugin-factories-allocations
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/plugin-factories.out
            -DRUNTIME_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/runtime.c
            -DRUNTIME_INCLUDE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/include
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-allocations.cmake
    )
    add_test(
        NAME compiler.check.plugin-sandbox
        COMMAND foundationc check
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/plugin-sandbox.fn
    )
    add_test(
        NAME compiler.run.plugin-sandbox
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/plugin-sandbox.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/plugin-sandbox.out
            "-DPROGRAM_ARGS=$<TARGET_FILE:foundation_plugin_sandbox_helper>"
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    add_test(
        NAME compiler.run.plugin-sandbox-allocations
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DC_COMPILER=${CMAKE_C_COMPILER}
            -DC_COMPILER_ID=${CMAKE_C_COMPILER_ID}
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/plugin-sandbox.fn
            -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/plugin-sandbox.c
            -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/plugin-sandbox-allocations
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/plugin-sandbox.out
            -DRUNTIME_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/runtime.c
            -DRUNTIME_TASK_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/task.c
            -DRUNTIME_BLOCKING_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/blocking.c
            -DRUNTIME_PLUGIN_SANDBOX_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/plugin_sandbox.c
            -DRUNTIME_INCLUDE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/include
            "-DPROGRAM_ARGS=$<TARGET_FILE:foundation_plugin_sandbox_helper>"
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-allocations.cmake
    )
    add_test(
        NAME compiler.check.plugin-sandbox-reject
        COMMAND foundationc check
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/plugin-sandbox-reject.fn
    )
    add_test(
        NAME compiler.run.plugin-sandbox-reject
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/plugin-sandbox-reject.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/plugin-sandbox-reject.out
            "-DPROGRAM_ARGS=$<TARGET_FILE:foundation_plugin_sandbox_helper>"
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    add_test(
        NAME compiler.run.plugin-sandbox-reject-allocations
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DC_COMPILER=${CMAKE_C_COMPILER}
            -DC_COMPILER_ID=${CMAKE_C_COMPILER_ID}
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/plugin-sandbox-reject.fn
            -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/plugin-sandbox-reject.c
            -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/plugin-sandbox-reject-allocations
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/plugin-sandbox-reject.out
            -DRUNTIME_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/runtime.c
            -DRUNTIME_TASK_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/task.c
            -DRUNTIME_BLOCKING_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/blocking.c
            -DRUNTIME_PLUGIN_SANDBOX_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/plugin_sandbox.c
            -DRUNTIME_INCLUDE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/include
            "-DPROGRAM_ARGS=$<TARGET_FILE:foundation_plugin_sandbox_helper>"
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-allocations.cmake
    )
    set_tests_properties(runtime.env PROPERTIES
        ENVIRONMENT "FOUNDATION_ENV_TEST=foundation env value"
    )
    add_test(
        NAME runtime.fs
        COMMAND foundation_runtime_fs_test
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/fs/lines.jsonl
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/fs
            ${CMAKE_CURRENT_BINARY_DIR}/fs-growing.jsonl
    )
    add_test(
        NAME runtime.fs-host
        COMMAND foundation_runtime_fs_host_test ${CMAKE_CURRENT_BINARY_DIR}
    )
    add_test(
        NAME runtime.fs-package
        COMMAND foundation_runtime_fs_package_test ${CMAKE_CURRENT_BINARY_DIR}
    )
    add_test(
        NAME runtime.process
        COMMAND foundation_runtime_process_test ${CMAKE_CURRENT_BINARY_DIR}
    )
    add_test(NAME runtime.io COMMAND foundation_runtime_io_test)
    add_test(NAME runtime.terminal COMMAND foundation_runtime_terminal_test)
    add_test(NAME runtime.desktop COMMAND foundation_runtime_desktop_test)
    add_test(
        NAME compiler.run.host-services.llvm
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/host-services.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/host-services.out
            -DBACKEND=llvm
            "-DPROGRAM_ARGS=$<TARGET_FILE:foundation_runtime_process_test>;${CMAKE_CURRENT_BINARY_DIR}"
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    add_test(
        NAME compiler.run.host-services.c
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/host-services.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/host-services.out
            -DBACKEND=c
            "-DPROGRAM_ARGS=$<TARGET_FILE:foundation_runtime_process_test>;${CMAKE_CURRENT_BINARY_DIR}"
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    add_test(
        NAME compiler.run.process-pty.llvm
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/process-pty.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/process-pty.out
            -DBACKEND=llvm
            "-DPROGRAM_ARGS=$<TARGET_FILE:foundation_runtime_process_test>"
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    add_test(
        NAME compiler.run.process-pty.c
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/process-pty.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/process-pty.out
            -DBACKEND=c
            "-DPROGRAM_ARGS=$<TARGET_FILE:foundation_runtime_process_test>"
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    foreach(backend IN ITEMS llvm c)
        foreach(drop_case IN ITEMS owned-channel owned-value-kinds index-temporary-order)
            add_test(
                NAME compiler.run.${drop_case}.${backend}
                COMMAND ${CMAKE_COMMAND}
                    -DCOMPILER=$<TARGET_FILE:foundationc>
                    -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/${drop_case}.fn
                    -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/${drop_case}.out
                    -DBACKEND=${backend}
                    -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
            )
        endforeach()
        add_test(
            NAME compiler.run.process-command-line.${backend}
            COMMAND ${CMAKE_COMMAND}
                -DCOMPILER=$<TARGET_FILE:foundationc>
                -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/process-command-line.fn
                -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/process-command-line.out
                -DBACKEND=${backend}
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
        )
        add_test(
            NAME compiler.run.process-output.${backend}
            COMMAND ${CMAKE_COMMAND}
                -DCOMPILER=$<TARGET_FILE:foundationc>
                -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/process-output.fn
                -DBACKEND=${backend}
                -DWORK=${CMAKE_CURRENT_BINARY_DIR}/process-output-${backend}
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-process-output.cmake
        )
        add_test(
            NAME compiler.run.process-name.${backend}
            COMMAND ${CMAKE_COMMAND}
                -DCOMPILER=$<TARGET_FILE:foundationc>
                -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/process-name.fn
                -DBACKEND=${backend}
                -DWORK=${CMAKE_CURRENT_BINARY_DIR}/process-name-${backend}
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-process-name.cmake
        )
    endforeach()
    if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
        math(EXPR pipeline_timeout "${FOUNDATION_COMPILE_RUN_TIMEOUT} + 20")
        foreach(backend IN ITEMS llvm c)
            add_test(
                NAME compiler.run.process-pipeline.${backend}
                COMMAND ${CMAKE_COMMAND}
                    -DCOMPILER=$<TARGET_FILE:foundationc>
                    -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/process-pipeline.fn
                    -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/process-pipeline.out
                    -DBACKEND=${backend}
                    "-DEXECUTABLE=${CMAKE_CURRENT_BINARY_DIR}/process-pipeline-${backend}"
                    -DEXECUTION_TIMEOUT=20
                    -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
            )
            set_tests_properties(compiler.run.process-pipeline.${backend}
                PROPERTIES TIMEOUT ${pipeline_timeout})
        endforeach()
    endif()
    add_test(
        NAME compiler.run.process-stream.llvm
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/process-stream.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/process-stream.out
            -DBACKEND=llvm
            "-DPROGRAM_ARGS=$<TARGET_FILE:foundation_runtime_process_test>"
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    add_test(
        NAME compiler.run.process-stream.c
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/process-stream.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/process-stream.out
            -DBACKEND=c
            "-DPROGRAM_ARGS=$<TARGET_FILE:foundation_runtime_process_test>"
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    add_test(
        NAME compiler.run.terminal.llvm
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/terminal.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/terminal.out
            -DBACKEND=llvm
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    add_test(
        NAME compiler.run.terminal.c
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/terminal.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/terminal.out
            -DBACKEND=c
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    add_test(
        NAME compiler.run.desktop.llvm
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/desktop.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/desktop.out
            -DBACKEND=llvm
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    add_test(
        NAME compiler.run.desktop.c
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/desktop.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/desktop.out
            -DBACKEND=c
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    add_test(
        NAME compiler.run.package-primitives.llvm
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/package-primitives.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/package-primitives.out
            -DEXPECTED_ERROR=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/package-primitives.err
            -DBACKEND=llvm
            "-DPROGRAM_ARGS=${CMAKE_CURRENT_BINARY_DIR}"
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    add_test(
        NAME compiler.run.package-primitives.c
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/package-primitives.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/package-primitives.out
            -DEXPECTED_ERROR=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/package-primitives.err
            -DBACKEND=c
            "-DPROGRAM_ARGS=${CMAKE_CURRENT_BINARY_DIR}"
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    set_tests_properties(
        runtime.fs-host
        runtime.fs-package
        runtime.process
        runtime.io
        runtime.terminal
        runtime.desktop
        compiler.run.host-services.llvm
        compiler.run.host-services.c
        compiler.run.package-primitives.llvm
        compiler.run.package-primitives.c
        PROPERTIES TIMEOUT ${FOUNDATION_COMPILE_RUN_TIMEOUT}
    )
    add_test(
        NAME runtime.panic-native-boundary
        COMMAND ${CMAKE_COMMAND}
            -DPROGRAM=$<TARGET_FILE:foundation_runtime_panic_test>
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-native-panic.cmake
    )
    add_test(
        NAME runtime.allocation-panic
        COMMAND ${CMAKE_COMMAND}
            -DPROGRAM=$<TARGET_FILE:foundation_runtime_allocation_test>
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-allocation-panic.cmake
    )
    set_tests_properties(runtime.allocation-panic PROPERTIES
        ENVIRONMENT "ASAN_OPTIONS=allocator_may_return_null=1"
    )
    add_test(NAME runtime.allocation-counters COMMAND foundation_runtime_counter_test)
    add_test(NAME runtime.memory COMMAND foundation_runtime_memory_test)
    add_test(NAME runtime.memory-released-twice COMMAND foundation_runtime_memory_test twice)
    set_tests_properties(runtime.memory-released-twice PROPERTIES
        PASS_REGULAR_EXPRESSION "memory released twice|allocation counter underflow")
    add_test(NAME runtime.memory-given-twice COMMAND foundation_runtime_memory_test given-twice)
    set_tests_properties(runtime.memory-given-twice PROPERTIES
        PASS_REGULAR_EXPRESSION "memory released twice|allocation counter underflow")
    set(FOUNDATION_SELFHOST_SHARDS "4" CACHE STRING "Number of CTest shards for the self-host tests of each backend")
    if(NOT FOUNDATION_SELFHOST_SHARDS MATCHES "^[1-9][0-9]*$" OR FOUNDATION_SELFHOST_SHARDS GREATER 16)
        message(FATAL_ERROR "FOUNDATION_SELFHOST_SHARDS must be between 1 and 16")
    endif()
    set(selfhost_tests)
    foreach(backend IN ITEMS llvm c)
        foreach(shard RANGE 1 ${FOUNDATION_SELFHOST_SHARDS})
            set(test_name compiler.selfhost.${backend})
            set(shard_options)
            if(FOUNDATION_SELFHOST_SHARDS GREATER 1)
                string(APPEND test_name ".${shard}")
                set(shard_options --shard "${shard}/${FOUNDATION_SELFHOST_SHARDS}")
            endif()
            add_test(
                NAME ${test_name}
                COMMAND $<TARGET_FILE:foundationc> test
                    ${CMAKE_CURRENT_SOURCE_DIR}/compiler/selfhost
                    --backend ${backend} ${shard_options}
            )
            # LLVM links with several threads. The C compiler uses one.
            if(FOUNDATION_SELFHOST_SHARDS GREATER 1 AND backend STREQUAL "llvm")
                set_tests_properties(${test_name} PROPERTIES PROCESSORS 2)
            endif()
            list(APPEND selfhost_tests "${test_name}")
        endforeach()
    endforeach()
    add_test(
        NAME compiler.test.shards
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/json-take-key-cleanup.fn
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-test-shards.cmake
    )
    set_tests_properties(
        ${selfhost_tests}
        PROPERTIES
            TIMEOUT ${FOUNDATION_SELFHOST_TEST_TIMEOUT}
            ENVIRONMENT "FOUNDATION_SDK_ROOT=${CMAKE_CURRENT_SOURCE_DIR}"
    )
    foreach(backend IN ITEMS llvm c)
        add_test(
            NAME compiler.test.json-take-key-cleanup.${backend}
            COMMAND $<TARGET_FILE:foundationc> test
                ${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/json-take-key-cleanup.fn
                --backend ${backend}
        )
        add_test(
            NAME compiler.test.temporary-field-cleanup.${backend}
            COMMAND $<TARGET_FILE:foundationc> test
                ${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/temporary-field-cleanup.fn
                --backend ${backend}
        )
        add_test(
            NAME compiler.test.match-exit-cleanup.${backend}
            COMMAND $<TARGET_FILE:foundationc> test
                ${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/match-exit-cleanup.fn
                --backend ${backend}
        )
    endforeach()
    add_test(
        NAME compiler.check.accept
        COMMAND foundationc check ${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/hello.fn
    )
    add_test(
        NAME compiler.check.comments
        COMMAND foundationc check ${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/comments.fn
    )
    add_test(
        NAME compiler.check.ownership-markers
        COMMAND foundationc check
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/ownership-markers.fn
    )
    add_test(
        NAME compiler.check.constructors
        COMMAND foundationc check
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/constructors.fn
    )
    foreach(constructor_case IN ITEMS
            "constructor-top-level;FDN1242"
            "constructor-enum;FDN1243"
            "constructor-contract;FDN1244"
            "constructor-explicit-return;FDN1241")
        list(GET constructor_case 0 constructor_name)
        list(GET constructor_case 1 constructor_code)
        add_test(
            NAME compiler.check.${constructor_name}
            COMMAND ${CMAKE_COMMAND}
                -DCOMPILER=$<TARGET_FILE:foundationc>
                -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/reject/${constructor_name}.fn
                -DCODE=${constructor_code}
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-reject.cmake
        )
    endforeach()
    add_test(
        NAME compiler.run.ownership-markers
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/ownership-markers.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/ownership-markers.out
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    add_test(
        NAME compiler.emit.accept
        COMMAND foundationc emit-c
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/hello.fn
            -o ${CMAKE_CURRENT_BINARY_DIR}/hello.c
    )
    add_test(
        NAME compiler.emit.pii
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/projects/native-interface
            -DWORK=${CMAKE_CURRENT_BINARY_DIR}/native-interface-test
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-pii.cmake
    )
    add_test(
        NAME compiler.build.library-artifacts
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/projects/native-interface
            -DWORK=${CMAKE_CURRENT_BINARY_DIR}/native-library-artifact-test
            -DC_COMPILER=${CMAKE_C_COMPILER}
            -DCXX_COMPILER=${CMAKE_CXX_COMPILER}
            -DC_COMPILER_ID=${CMAKE_C_COMPILER_ID}
            -DSYSTEM_NAME=${CMAKE_SYSTEM_NAME}
            -DNM=${CMAKE_NM}
            -DREADELF=${CMAKE_READELF}
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-library-artifacts.cmake
    )
    if(forge_programs)
        add_test(
            NAME compiler.build.library-artifacts-forge
            COMMAND ${CMAKE_COMMAND}
                -DCOMPILER=$<TARGET_FILE:foundationc>
                -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/projects/native-interface
                -DWORK=${CMAKE_CURRENT_BINARY_DIR}/native-library-forge-test
                -DSHARED_BACKEND=forge
                -DSTATIC_BACKEND=forge
                -DC_COMPILER=${CMAKE_C_COMPILER}
                -DCXX_COMPILER=${CMAKE_CXX_COMPILER}
                -DC_COMPILER_ID=${CMAKE_C_COMPILER_ID}
                -DSYSTEM_NAME=${CMAKE_SYSTEM_NAME}
                -DNM=${CMAKE_NM}
                -DREADELF=${CMAKE_READELF}
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-library-artifacts.cmake
        )
    endif()
    if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
        add_test(
            NAME compiler.build.library-dependency-link
            COMMAND ${CMAKE_COMMAND}
                -DCOMPILER=$<TARGET_FILE:foundationc>
                -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/projects/library-dependency-link
                -DWORK=${CMAKE_CURRENT_BINARY_DIR}/library-dependency-link-test
                -DREADELF=${CMAKE_READELF}
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-library-dependency-link.cmake
        )
    endif()
    if(NOT MSVC)
        add_test(
            NAME compiler.build.library-runtime-model
            COMMAND ${CMAKE_COMMAND}
                -DCOMPILER=$<TARGET_FILE:foundationc>
                -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/projects/native-interface
                -DWORK=${CMAKE_CURRENT_BINARY_DIR}/library-runtime-model-test
                -DC_COMPILER=${CMAKE_C_COMPILER}
                -DRUNTIME_INCLUDE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/include
                -DRUNTIME_CORE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/core.c
                -DSYSTEM_NAME=${CMAKE_SYSTEM_NAME}
                -DSYSTEM_PROCESSOR=${CMAKE_SYSTEM_PROCESSOR}
                -DNM=${CMAKE_NM}
                -DAR=${CMAKE_AR}
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-library-runtime-model.cmake
        )
    endif()
    add_test(
        NAME compiler.run.native-package-consumer
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DCONSUMER=${CMAKE_CURRENT_SOURCE_DIR}/tests/projects/native-consumer
            -DDEPENDENCY=${CMAKE_CURRENT_SOURCE_DIR}/tests/projects/native-interface
            -DWORK=${CMAKE_CURRENT_BINARY_DIR}/native-package-consumer-test
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-native-package-consumer.cmake
    )
    if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
        add_test(
            NAME compiler.package.export-generators
            COMMAND ${CMAKE_COMMAND}
                -DCOMPILER=$<TARGET_FILE:foundationc>
                -DNATIVE_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/projects/native-interface
                -DLAYOUT_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/projects/c-layout-interface
                -DVALA_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/projects/vala-interface
                -DPROBE_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/projects/generator-probe
                -DGOLDEN=${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/package-export/golden
                -DWORK=${CMAKE_CURRENT_BINARY_DIR}/package-generators-test
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-package-generators.cmake
        )
        if(FOUNDATION_BUILD_FUZZERS)
            # The sandbox helper pivots to a root without procfs before exiting.
            set_tests_properties(compiler.package.export-generators PROPERTIES
                ENVIRONMENT "LSAN_OPTIONS=detect_leaks=0"
            )
        endif()
    endif()
    find_program(FOUNDATION_VALAC_EXECUTABLE NAMES valac)
    if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND FOUNDATION_VALAC_EXECUTABLE AND
       CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
        add_test(
            NAME compiler.package.export-vala
            COMMAND ${CMAKE_COMMAND}
                -DCOMPILER=$<TARGET_FILE:foundationc>
                -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/projects/vala-interface
                -DPROGRAM=${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/package-export/vala/main.vala
                -DWORK=${CMAKE_CURRENT_BINARY_DIR}/package-vala-test
                -DVALAC=${FOUNDATION_VALAC_EXECUTABLE}
                -DC_COMPILER=${CMAKE_C_COMPILER}
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-package-vala.cmake
        )
    endif()
    find_program(FOUNDATION_ZIG_EXECUTABLE NAMES zig
                 HINTS "$ENV{HOME}/.local/zig-0.16.0")
    find_program(FOUNDATION_CARGO_EXECUTABLE NAMES cargo)
    find_program(FOUNDATION_GO_EXPORT_EXECUTABLE NAMES go go.exe)
    if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND FOUNDATION_ZIG_EXECUTABLE AND
       FOUNDATION_CARGO_EXECUTABLE AND FOUNDATION_GO_EXPORT_EXECUTABLE)
        add_test(
            NAME compiler.package.export-native
            COMMAND ${CMAKE_COMMAND}
                -DCOMPILER=$<TARGET_FILE:foundationc>
                -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/projects/native-interface
                -DWORK=${CMAKE_CURRENT_BINARY_DIR}/package-export-test
                -DZIG_EXECUTABLE=${FOUNDATION_ZIG_EXECUTABLE}
                -DCARGO_EXECUTABLE=${FOUNDATION_CARGO_EXECUTABLE}
                -DGO_EXECUTABLE=${FOUNDATION_GO_EXPORT_EXECUTABLE}
                -DSYSTEM_NAME=${CMAKE_SYSTEM_NAME}
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-package-export.cmake
        )
    endif()
    if(FOUNDATION_GO_EXPORT_EXECUTABLE)
        add_test(
            NAME compiler.package.export-go-source
            COMMAND ${CMAKE_COMMAND}
                -DCOMPILER=$<TARGET_FILE:foundationc>
                -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/projects/go-source-interface
                -DUNSUPPORTED_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/projects/native-interface
                -DRUNTIME_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/projects/go-source-unsupported-task
                -DESCAPE_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/projects/go-source-unsupported-conditional-escape
                -DOWNER_CYCLE_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/projects/go-source-unsupported-owner-cycle
                -DOPEN_GENERIC_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/projects/go-source-unsupported-open-generic
                -DGENERIC_STRUCT_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/projects/go-source-unsupported-generic-struct
                -DMULTIPLE_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/projects/go-source-unsupported-multiple
                -DOWNED_CONTRACT_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/projects/go-source-unsupported-owned-contract
                -DCONTRACT_CONFLICT_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/projects/go-source-unsupported-contract-conflict
                -DUNSAFE_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/projects/go-source-unsupported-unsafe
                -DNAME_COLLISION_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/projects/go-source-unsupported-name-collision
                -DFIXTURE=${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/package-export/go-source/source_test.go
                -DWORK=${CMAKE_CURRENT_BINARY_DIR}/go-source-export-test
                -DGO_EXECUTABLE=${FOUNDATION_GO_EXPORT_EXECUTABLE}
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-go-source-export.cmake
        )
    endif()
    add_test(
        NAME compiler.run.accept
        COMMAND foundationc run ${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/hello.fn
    )
    set_tests_properties(compiler.run.accept PROPERTIES
        PASS_REGULAR_EXPRESSION "hello from foundation"
    )
    add_test(
        NAME compiler.emit.llvm.accept
        COMMAND foundationc emit-llvm
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/hello.fn
            -o ${CMAKE_CURRENT_BINARY_DIR}/hello.ll
    )
    add_test(
        NAME compiler.emit.llvm.debug-info
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/llvm-aggregates.fn
            -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/llvm-debug-info.ll
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-llvm-debug-info.cmake
    )
    add_test(
        NAME compiler.emit.llvm.project-debug-info
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/examples/services
            -DEXPECTED_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/examples/services/src/main.fn
            -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/llvm-project-debug-info.ll
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-llvm-debug-info.cmake
    )
    add_test(
        NAME compiler.build.llvm.option-order
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/hello.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/hello.out
            -DWORK=${CMAKE_CURRENT_BINARY_DIR}/build-option-order
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-build-options.cmake
    )
    add_test(
        NAME compiler.run.llvm.accept
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/hello.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/hello.out
            -DBACKEND=llvm
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    if(NOT CMAKE_CROSSCOMPILING)
        add_test(
            NAME compiler.emit.native-windows
            COMMAND ${CMAKE_COMMAND}
                -DCOMPILER=$<TARGET_FILE:foundationc>
                -DWORK=${CMAKE_CURRENT_BINARY_DIR}/native-windows-test
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-native-windows.cmake
        )
    endif()
    if(NOT CMAKE_CROSSCOMPILING AND NOT WIN32)
        set(native_macos_runtime "")
        if(APPLE AND CMAKE_SYSTEM_PROCESSOR STREQUAL "arm64")
            set(native_macos_runtime "-DRUNTIME=$<TARGET_FILE:foundation_runtime>")
        endif()
        add_test(
            NAME compiler.emit.native-macos
            COMMAND ${CMAKE_COMMAND}
                -DCOMPILER=$<TARGET_FILE:foundationc>
                -DCC=${CMAKE_C_COMPILER}
                ${native_macos_runtime}
                -DWORK=${CMAKE_CURRENT_BINARY_DIR}/native-macos-test
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-native-macos.cmake
        )
    endif()
    if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND NOT CMAKE_CROSSCOMPILING
       AND CMAKE_SYSTEM_PROCESSOR MATCHES "^(x86_64|amd64|AMD64|aarch64|arm64)$")
        foreach(part RANGE 1 4)
            add_test(
                NAME compiler.emit.native-object.${part}
                COMMAND ${CMAKE_COMMAND}
                    -DPART=${part}
                    -DCOMPILER=$<TARGET_FILE:foundationc>
                    -DCC=${CMAKE_C_COMPILER}
                    -DRUNTIME=$<TARGET_FILE:foundation_runtime>
                    -DWITH_LLVM=ON
                    -DWORK=${CMAKE_CURRENT_BINARY_DIR}/native-object-test-${part}
                    -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-native-object.cmake
            )
        endforeach()
        add_test(
            NAME compiler.emit.native-helpers
            COMMAND ${CMAKE_COMMAND}
                -DCOMPILER=$<TARGET_FILE:foundationc>
                -DCC=${CMAKE_C_COMPILER}
                -DRUNTIME=$<TARGET_FILE:foundation_runtime>
                -DWORK=${CMAKE_CURRENT_BINARY_DIR}/native-helpers-test
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-native-helpers.cmake
        )
        # A build goes on from the one before only on x86-64.
        if(CMAKE_SYSTEM_PROCESSOR MATCHES "^(x86_64|AMD64)$")
            add_test(
                NAME compiler.emit.resume-bodies
                COMMAND ${CMAKE_COMMAND}
                    -DCOMPILER=$<TARGET_FILE:foundationc>
                    -DCC=${CMAKE_C_COMPILER}
                    -DRUNTIME=$<TARGET_FILE:foundation_runtime>
                    -DWORK=${CMAKE_CURRENT_BINARY_DIR}/resume-bodies-test
                    -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-resume-bodies.cmake
            )
        endif()
        if(CMAKE_C_COMPILER_ID STREQUAL "Clang")
            add_test(
                NAME compiler.emit.native-bitcode
                COMMAND ${CMAKE_COMMAND}
                    -DCOMPILER=$<TARGET_FILE:foundationc>
                    -DCC=${CMAKE_C_COMPILER}
                    -DWORK=${CMAKE_CURRENT_BINARY_DIR}/native-bitcode-test
                    -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-emit-bitcode.cmake
            )
        endif()
        if(TARGET foundation_native_runtime)
            set(native_runtime_direct OFF)
            if(CMAKE_SYSTEM_PROCESSOR STREQUAL "x86_64")
                set(native_runtime_direct ON)
            endif()
            add_test(
                NAME compiler.build.native-runtime
                COMMAND ${CMAKE_COMMAND}
                    -DCOMPILER=$<TARGET_FILE:foundationc>
                    -DCC=${CMAKE_C_COMPILER}
                    -DDIRECT=${native_runtime_direct}
                    -DREACHED=$<PLATFORM_ID:Linux>
                    -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/hello.fn
                    -DWORK=${CMAKE_CURRENT_BINARY_DIR}/native-runtime-test
                    -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-native-runtime.cmake
            )
        endif()
        add_test(
            NAME compiler.build.forge-library
            COMMAND ${CMAKE_COMMAND}
                -DCOMPILER=$<TARGET_FILE:foundationc>
                -DLLVM_COMPILER=$<TARGET_FILE:foundationc>
                -DCC=${CMAKE_C_COMPILER}
                -DREADELF=${CMAKE_READELF}
                -DWORK=${CMAKE_CURRENT_BINARY_DIR}/forge-library-test
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-forge-library.cmake
        )
        add_test(
            NAME compiler.build.returns-table
            COMMAND ${CMAKE_COMMAND}
                -DCOMPILER=$<TARGET_FILE:foundationc>
                -DCC=${CMAKE_C_COMPILER}
                -DREADELF=${CMAKE_READELF}
                -DRUNTIME=$<TARGET_FILE:foundation_runtime>
                -DDIRECTORY=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/panic/returns
                -DWORK=${CMAKE_CURRENT_BINARY_DIR}/returns-table-test
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-returns-table.cmake
        )
    endif()
    if(TARGET foundation_native_runtime AND NOT CMAKE_CROSSCOMPILING)
        set(shipped_backends c llvm)
        if(forge_programs)
            list(APPEND shipped_backends forge)
        endif()
        add_test(
            NAME compiler.build.shipped-runtime
            COMMAND ${CMAKE_COMMAND}
                -DCOMPILER=$<TARGET_FILE:foundationc>
                -DROOT=${CMAKE_CURRENT_SOURCE_DIR}
                -DARCHIVES=${CMAKE_CURRENT_BINARY_DIR}/runtime/native
                "-DBACKENDS=${shipped_backends}"
                -DOTHER_CLANG=${FOUNDATION_SELFHOST_CLANG}
                -DWORK=${CMAKE_CURRENT_BINARY_DIR}/shipped-runtime-test
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-shipped-runtime.cmake
        )
    endif()
    if(forge_programs AND NOT CMAKE_CROSSCOMPILING)
        foreach(temporary_case loop-return-temporaries loop-temporary-order
            expression-temporary-order task-temporary-order task-in-place-select
            task-in-place-aligned)
            foreach(temporary_backend forge llvm c)
                add_test(
                    NAME compiler.run.${temporary_case}.${temporary_backend}
                    COMMAND ${CMAKE_COMMAND}
                        -DCOMPILER=$<TARGET_FILE:foundationc>
                        -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/${temporary_case}.fn
                        -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/${temporary_case}.out
                        -DBACKEND=${temporary_backend}
                        -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
                )
            endforeach()
        endforeach()
        foreach(slice_backend forge llvm c)
            add_test(
                NAME compiler.run.slice-loan-view.${slice_backend}
                COMMAND ${CMAKE_COMMAND}
                    -DCOMPILER=$<TARGET_FILE:foundationc>
                    -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/slice-loan-view.fn
                    -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/slice-loan-view.out
                    -DBACKEND=${slice_backend}
                    -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
            )
        endforeach()
        add_test(
            NAME tooling.test.cli.forge
            COMMAND ${CMAKE_COMMAND}
                -DCOMPILER=$<TARGET_FILE:foundationc>
                -DSUCCESS=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/test-declarations.fn
                -DISOLATION=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/test-isolation.fn
                -DBACKEND=forge
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-tests.cmake
        )
        add_test(
            NAME compiler.run.loop-steps
            COMMAND ${CMAKE_COMMAND}
                -DCOMPILER=$<TARGET_FILE:foundationc>
                -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/panic/loop-steps.fn
                -DWORK=${CMAKE_CURRENT_BINARY_DIR}/loop-steps-test
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-loop-steps.cmake
        )
        add_test(
            NAME compiler.run.copied-loops
            COMMAND ${CMAKE_COMMAND}
                -DCOMPILER=$<TARGET_FILE:foundationc>
                -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/panic/copied-loops.fn
                -DBACKENDS=c,llvm,forge
                -DWORK=${CMAKE_CURRENT_BINARY_DIR}/copied-loops-test
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-copied-loops.cmake
        )
        add_test(
            NAME compiler.run.long-lives
            COMMAND ${CMAKE_COMMAND}
                -DCOMPILER=$<TARGET_FILE:foundationc>
                -DWORK=${CMAKE_CURRENT_BINARY_DIR}/long-lives-test
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-long-lives.cmake
        )
        add_test(
            NAME compiler.run.slow-calls
            COMMAND ${CMAKE_COMMAND}
                -DCOMPILER=$<TARGET_FILE:foundationc>
                -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/panic/slow-calls.fn
                -DWORK=${CMAKE_CURRENT_BINARY_DIR}/slow-calls-test
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-slow-calls.cmake
        )
        add_test(
            NAME compiler.run.bitfields
            COMMAND ${CMAKE_COMMAND}
                -DCOMPILER=$<TARGET_FILE:foundationc>
                -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/panic/bitfields.fn
                -DWITH_LLVM=ON
                -DWORK=${CMAKE_CURRENT_BINARY_DIR}/bitfields-test
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-bitfields.cmake
        )
    endif()
    add_test(
        NAME compiler.run.checked-arithmetic
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DACCEPT=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/checked-arithmetic.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/checked-arithmetic.out
            -DPANIC=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/panic/checked-arithmetic.fn
            -DWORK=${CMAKE_CURRENT_BINARY_DIR}/checked-arithmetic-test
            -DEXECUTABLE_SUFFIX=${CMAKE_EXECUTABLE_SUFFIX}
            -DFULL_TRACE=ON
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-checked-arithmetic.cmake
    )
    add_test(
        NAME compiler.build.llvm.toolchain
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/hello.fn
            -DCLANG=${FOUNDATION_SELFHOST_CLANG}
            -DWORK=${CMAKE_CURRENT_BINARY_DIR}/llvm-toolchain-test
            -DEXECUTABLE_SUFFIX=${CMAKE_EXECUTABLE_SUFFIX}
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-llvm-toolchain.cmake
    )
    set_tests_properties(compiler.build.llvm.toolchain PROPERTIES
        ENVIRONMENT "FOUNDATION_SDK_ROOT=${CMAKE_CURRENT_SOURCE_DIR}"
    )
    set(small_value_backends llvm c)
    if(forge_programs)
        list(APPEND small_value_backends forge)
    endif()
    foreach(small_value_backend IN LISTS small_value_backends)
        add_test(
            NAME compiler.run.small-values.${small_value_backend}
            COMMAND ${CMAKE_COMMAND}
                -DCOMPILER=$<TARGET_FILE:foundationc>
                -DCLANG=${FOUNDATION_SELFHOST_CLANG}
                -DBACKEND=${small_value_backend}
                -DWORK=${CMAKE_CURRENT_BINARY_DIR}/small-values-${small_value_backend}
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-small-values.cmake
        )
        set_tests_properties(compiler.run.small-values.${small_value_backend} PROPERTIES
            ENVIRONMENT "FOUNDATION_SDK_ROOT=${CMAKE_CURRENT_SOURCE_DIR};FOUNDATION_CLANG=${FOUNDATION_SELFHOST_CLANG}"
        )
    endforeach()
    add_test(
        NAME compiler.emit.llvm.ownership-attributes
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/ownership-attributes.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/ownership-attributes.out
            -DWORK=${CMAKE_CURRENT_BINARY_DIR}/ownership-attributes-test
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-llvm-ownership-attributes.cmake
    )
    add_test(
        NAME compiler.run.llvm.aggregates
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/llvm-aggregates.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/llvm-aggregates.out
            -DBACKEND=llvm
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    add_test(
        NAME compiler.run.llvm.runtime-boundaries
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/llvm-runtime-boundaries.fn
            -DNATIVE=${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/llvm_runtime_boundaries.c
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/llvm-runtime-boundaries.out
            -DBACKEND=llvm
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-native-single.cmake
    )
    add_test(
        NAME compiler.run.llvm.task-function-value
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/task-function-value.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/task-function-value.out
            -DBACKEND=llvm
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    add_test(
        NAME compiler.run.llvm.task-suspension
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/task-suspension.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/task-suspension.out
            -DBACKEND=llvm
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    add_test(
        NAME compiler.run.llvm.channel-operations
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/channel-operations.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/channel-operations.out
            -DBACKEND=llvm
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    add_test(
        NAME compiler.run.llvm.channel-else
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/channel-else.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/channel-else.out
            -DBACKEND=llvm
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    add_test(
        NAME compiler.run.llvm.channel-select
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/channel-select.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/channel-select.out
            -DBACKEND=llvm
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    add_test(
        NAME compiler.run.llvm.channel-close-cancel
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/channel-close-cancel.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/channel-close-cancel.out
            -DBACKEND=llvm
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    add_test(
        NAME compiler.run.llvm.cancellation
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/cancellation.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/cancellation.out
            -DBACKEND=llvm
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    add_test(
        NAME compiler.run.llvm.blocking-native
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/blocking-native.fn
            -DNATIVE=${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/blocking_native.c
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/blocking-native.out
            -DBACKEND=llvm
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-native-single.cmake
    )
    add_test(
        NAME compiler.run.llvm.callback-native
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/callback-native.fn
            -DNATIVE=${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/callback_native.c
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/callback-native.out
            -DBACKEND=llvm
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-native-single.cmake
    )
    add_test(
        NAME compiler.run.llvm.text-boundary
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/text-boundary.fn
            -DNATIVE=${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/text_boundary.c
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/text-boundary.out
            -DBACKEND=llvm
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-native-single.cmake
    )
    add_test(
        NAME compiler.run.llvm.c-abi
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/examples/c-abi
            -DNATIVE=${CMAKE_CURRENT_SOURCE_DIR}/examples/c-abi/native/native.c
            -DNATIVE_SECOND=${CMAKE_CURRENT_SOURCE_DIR}/examples/c-abi/native/support.c
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/examples/c-abi/expected.out
            -DBACKEND=llvm
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-native.cmake
    )
    add_test(
        NAME compiler.run.llvm.closures
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/closures.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/closures.out
            -DBACKEND=llvm
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    add_test(
        NAME compiler.run.llvm.closure-var-capture
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/closure-var-capture.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/closure-var-capture.out
            -DBACKEND=llvm
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    add_test(
        NAME compiler.run.llvm.errors
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/errors.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/errors.out
            -DBACKEND=llvm
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    add_test(
        NAME compiler.run.llvm.match-exits
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/match-exits.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/match-exits.out
            -DBACKEND=llvm
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    add_test(
        NAME compiler.run.llvm.for-sequences
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/for-sequences.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/for-sequences.out
            -DBACKEND=llvm
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    add_test(
        NAME compiler.run.llvm.adapters
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/adapters.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/adapters.out
            -DBACKEND=llvm
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    add_test(
        NAME compiler.run.llvm.machine-scalars
        COMMAND foundationc run
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/machine-scalars.fn
            --backend llvm
    )
    add_test(
        NAME compiler.run.llvm.lock
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/lock.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/lock.out
            -DBACKEND=llvm
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    add_test(
        NAME compiler.run.llvm.main-arguments
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/main-arguments.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/main-arguments.out
            "-DPROGRAM_ARGS=alpha;two words"
            -DBACKEND=llvm
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    add_test(
        NAME compiler.run.llvm.contract-inheritance
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/contract-inheritance.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/contract-inheritance.out
            -DBACKEND=llvm
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    add_test(
        NAME compiler.run.llvm.contract-owned-read-parameters
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/contract-owned-read-parameters.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/contract-owned-read-parameters.out
            -DBACKEND=llvm
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    add_test(
        NAME compiler.run.llvm.for-iterators
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/for-iterators.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/for-iterators.out
            -DBACKEND=llvm
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    add_test(
        NAME compiler.run.llvm.range
        COMMAND foundationc run
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/range.fn
            --backend llvm
    )
    add_test(
        NAME compiler.run.llvm.state-machine
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/state-machine.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/state-machine.out
            -DBACKEND=llvm
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    add_test(
        NAME compiler.run.llvm.state-machine-timeout
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/state-machine-timeout.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/state-machine-timeout.out
            -DBACKEND=llvm
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    add_test(
        NAME compiler.run.llvm.generic-state-machine
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/generic-state-machine.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/generic-state-machine.out
            -DBACKEND=llvm
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    add_test(
        NAME compiler.run.llvm.workflows
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/workflows.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/workflows.out
            -DBACKEND=llvm
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    add_test(
        NAME compiler.run.llvm.fsm-machine
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/fsm-machine.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/fsm-machine.out
            -DBACKEND=llvm
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    add_test(
        NAME compiler.check.state-machine
        COMMAND foundationc check
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/state-machine.fn
    )
    add_test(
        NAME compiler.run.state-machine
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/state-machine.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/state-machine.out
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    add_test(
        NAME compiler.run.state-machine-allocations
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DC_COMPILER=${CMAKE_C_COMPILER}
            -DC_COMPILER_ID=${CMAKE_C_COMPILER_ID}
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/state-machine.fn
            -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/state-machine.c
            -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/state-machine-allocations
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/state-machine.out
            -DRUNTIME_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/runtime.c
            -DRUNTIME_INCLUDE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/include
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-allocations.cmake
    )
    add_test(
        NAME compiler.check.state-machine-timeout
        COMMAND foundationc check
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/state-machine-timeout.fn
    )
    add_test(
        NAME compiler.run.state-machine-timeout
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/state-machine-timeout.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/state-machine-timeout.out
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    add_test(
        NAME compiler.run.state-machine-timeout-allocations
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DC_COMPILER=${CMAKE_C_COMPILER}
            -DC_COMPILER_ID=${CMAKE_C_COMPILER_ID}
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/state-machine-timeout.fn
            -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/state-machine-timeout.c
            -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/state-machine-timeout-allocations
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/state-machine-timeout.out
            -DRUNTIME_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/runtime.c
            -DRUNTIME_INCLUDE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/include
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-allocations.cmake
    )
    add_test(
        NAME compiler.check.generic-state-machine
        COMMAND foundationc check
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/generic-state-machine.fn
    )
    add_test(
        NAME compiler.run.c.generic-state-machine
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/generic-state-machine.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/generic-state-machine.out
            -DBACKEND=c
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    add_test(
        NAME compiler.run.generic-state-machine-allocations
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DC_COMPILER=${CMAKE_C_COMPILER}
            -DC_COMPILER_ID=${CMAKE_C_COMPILER_ID}
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/generic-state-machine.fn
            -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/generic-state-machine.c
            -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/generic-state-machine-allocations
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/generic-state-machine.out
            -DRUNTIME_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/runtime.c
            -DRUNTIME_INCLUDE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/include
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-allocations.cmake
    )
    add_test(
        NAME compiler.emit.state-machine-timeout-deterministic
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/state-machine-timeout.fn
            -DFIRST=${CMAKE_CURRENT_BINARY_DIR}/state-machine-timeout-first.c
            -DSECOND=${CMAKE_CURRENT_BINARY_DIR}/state-machine-timeout-second.c
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-deterministic.cmake
    )
    add_test(
        NAME tooling.fsm.cli
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/examples/state-machine
            -DEXPECTED_MERMAID=${CMAKE_CURRENT_SOURCE_DIR}/examples/state-machine/expected.mmd
            -DEXPECTED_GRAPHVIZ=${CMAKE_CURRENT_SOURCE_DIR}/examples/state-machine/expected.dot
            -DWORK=${CMAKE_CURRENT_BINARY_DIR}/fsm-test
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-fsm.cmake
    )
    add_test(
        NAME compiler.run.example-state-machine
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/examples/state-machine
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/examples/state-machine/expected.out
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    add_test(
        NAME compiler.run.example-state-machine-allocations
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DC_COMPILER=${CMAKE_C_COMPILER}
            -DC_COMPILER_ID=${CMAKE_C_COMPILER_ID}
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/examples/state-machine
            -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/example-state-machine.c
            -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/example-state-machine-allocations
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/examples/state-machine/expected.out
            -DRUNTIME_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/runtime.c
            -DRUNTIME_INCLUDE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/include
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-allocations.cmake
    )
    add_test(
        NAME compiler.run.fsm-machine
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/fsm-machine.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/fsm-machine.out
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    add_test(
        NAME compiler.run.fsm-machine-allocations
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DC_COMPILER=${CMAKE_C_COMPILER}
            -DC_COMPILER_ID=${CMAKE_C_COMPILER_ID}
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/fsm-machine.fn
            -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/fsm-machine.c
            -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/fsm-machine-allocations
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/fsm-machine.out
            -DRUNTIME_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/runtime.c
            -DRUNTIME_PARSE_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/parse.c
            -DRUNTIME_INCLUDE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/include
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-allocations.cmake
    )
    add_test(
        NAME compiler.emit.fsm-machine-deterministic
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/fsm-machine.fn
            -DFIRST=${CMAKE_CURRENT_BINARY_DIR}/fsm-machine-first.c
            -DSECOND=${CMAKE_CURRENT_BINARY_DIR}/fsm-machine-second.c
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-deterministic.cmake
    )
    add_test(
        NAME compiler.run.fsm-concurrent
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/fsm-concurrent.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/fsm-concurrent.out
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    add_test(
        NAME compiler.run.fsm-concurrent-allocations
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DC_COMPILER=${CMAKE_C_COMPILER}
            -DC_COMPILER_ID=${CMAKE_C_COMPILER_ID}
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/fsm-concurrent.fn
            -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/fsm-concurrent.c
            -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/fsm-concurrent-allocations
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/fsm-concurrent.out
            -DRUNTIME_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/runtime.c
            -DRUNTIME_TASK_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/task.c
            -DRUNTIME_CHANNEL_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/channel.c
            -DRUNTIME_POOL_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/pool.c
            -DRUNTIME_INCLUDE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/include
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-allocations.cmake
    )
    add_test(
        NAME compiler.emit.fsm-concurrent-deterministic
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/fsm-concurrent.fn
            -DFIRST=${CMAKE_CURRENT_BINARY_DIR}/fsm-concurrent-first.c
            -DSECOND=${CMAKE_CURRENT_BINARY_DIR}/fsm-concurrent-second.c
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-deterministic.cmake
    )
    add_test(
        NAME compiler.check.fsm-guard-error-type
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/reject/fsm-guard-error-type.fn
            -DCODE=FDN2011
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-reject.cmake
    )
    add_test(
        NAME compiler.check.state-machine-unknown-state
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/reject/state-machine-unknown-state.fn
            -DCODE=FDN1210
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-reject.cmake
    )
    add_test(
        NAME compiler.check.state-machine-borrowed-payload
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/reject/state-machine-borrowed-payload.fn
            -DCODE=FDN2011
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-reject.cmake
    )
    add_test(
        NAME compiler.check.workflows
        COMMAND foundationc check
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/workflows.fn
    )
    add_test(
        NAME compiler.run.workflows
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/workflows.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/workflows.out
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    add_test(
        NAME compiler.run.workflows-allocations
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DC_COMPILER=${CMAKE_C_COMPILER}
            -DC_COMPILER_ID=${CMAKE_C_COMPILER_ID}
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/workflows.fn
            -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/workflows.c
            -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/workflows-allocations
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/workflows.out
            -DRUNTIME_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/runtime.c
            -DRUNTIME_INCLUDE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/include
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-allocations.cmake
    )
    add_test(
        NAME compiler.emit.workflows-metadata
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/workflows.fn
            -DFIRST=${CMAKE_CURRENT_BINARY_DIR}/workflows.metadata.first.json
            -DSECOND=${CMAKE_CURRENT_BINARY_DIR}/workflows.metadata.second.json
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/workflows.metadata.json
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-metadata.cmake
    )
    add_test(
        NAME compiler.check.pipeline-middleware
        COMMAND foundationc check
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/pipeline-middleware.fn
    )
    add_test(
        NAME compiler.run.pipeline-middleware
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/pipeline-middleware.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/pipeline-middleware.out
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    add_test(
        NAME compiler.run.pipeline-middleware-allocations
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DC_COMPILER=${CMAKE_C_COMPILER}
            -DC_COMPILER_ID=${CMAKE_C_COMPILER_ID}
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/pipeline-middleware.fn
            -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/pipeline-middleware.c
            -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/pipeline-middleware-allocations
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/pipeline-middleware.out
            -DRUNTIME_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/runtime.c
            -DRUNTIME_INCLUDE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/include
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-allocations.cmake
    )
    add_test(
        NAME compiler.run.example-runtime-pipeline
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/examples/runtime-pipeline
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/examples/runtime-pipeline/expected.out
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    add_test(
        NAME compiler.run.example-runtime-pipeline-allocations
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DC_COMPILER=${CMAKE_C_COMPILER}
            -DC_COMPILER_ID=${CMAKE_C_COMPILER_ID}
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/examples/runtime-pipeline
            -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/example-runtime-pipeline.c
            -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/example-runtime-pipeline
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/examples/runtime-pipeline/expected.out
            -DRUNTIME_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/runtime.c
            -DRUNTIME_INCLUDE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/include
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-allocations.cmake
    )
    add_test(
        NAME compiler.check.package-keyword-import-alias
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/reject/package-keyword-import-alias.fn
            -DCODE=FDN1093
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-reject.cmake
    )
    add_test(
        NAME compiler.check.pipeline-builder-use-after-then
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/reject/pipeline-builder-use-after-then.fn
            -DCODE=FDN2065
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-reject.cmake
    )
    foreach(workflow_reject IN ITEMS
            workflow-unknown-step:FDN3009
            workflow-edit-step:FDN2224
            workflow-chain-mismatch:FDN2011
            saga-compensation-result:FDN2011
            saga-without-compensation:FDN1237
            workflow-malformed-header:FDN1215
            workflow-stray-token:FDN1221
            workflow-retry-range:FDN1230)
        string(REPLACE ":" ";" workflow_reject_parts ${workflow_reject})
        list(GET workflow_reject_parts 0 workflow_reject_name)
        list(GET workflow_reject_parts 1 workflow_reject_code)
        add_test(
            NAME compiler.check.${workflow_reject_name}
            COMMAND ${CMAKE_COMMAND}
                -DCOMPILER=$<TARGET_FILE:foundationc>
                -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/reject/${workflow_reject_name}.fn
                -DCODE=${workflow_reject_code}
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-reject.cmake
        )
    endforeach()
    add_test(
        NAME compiler.run.tasks
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/tasks.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/tasks.out
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    add_test(
        NAME compiler.run.tasks-allocations
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DC_COMPILER=${CMAKE_C_COMPILER}
            -DC_COMPILER_ID=${CMAKE_C_COMPILER_ID}
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/tasks.fn
            -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/tasks.c
            -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/tasks
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/tasks.out
            -DRUNTIME_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/runtime.c
            -DRUNTIME_TASK_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/task.c
            -DRUNTIME_CANCELLATION_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/cancellation.c
            -DRUNTIME_INCLUDE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/include
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-allocations.cmake
    )
    add_test(
        NAME compiler.run.cancellation
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/cancellation.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/cancellation.out
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    add_test(
        NAME compiler.run.cancellation-allocations
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DC_COMPILER=${CMAKE_C_COMPILER}
            -DC_COMPILER_ID=${CMAKE_C_COMPILER_ID}
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/cancellation.fn
            -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/cancellation.c
            -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/cancellation
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/cancellation.out
            -DRUNTIME_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/runtime.c
            -DRUNTIME_TASK_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/task.c
            -DRUNTIME_CANCELLATION_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/cancellation.c
            -DRUNTIME_INCLUDE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/include
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-allocations.cmake
    )
    add_test(
        NAME compiler.run.supervisor
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/supervisor.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/supervisor.out
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    add_test(
        NAME compiler.run.supervisor-allocations
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DC_COMPILER=${CMAKE_C_COMPILER}
            -DC_COMPILER_ID=${CMAKE_C_COMPILER_ID}
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/supervisor.fn
            -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/supervisor.c
            -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/supervisor
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/supervisor.out
            -DRUNTIME_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/runtime.c
            -DRUNTIME_TASK_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/task.c
            -DRUNTIME_CANCELLATION_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/cancellation.c
            -DRUNTIME_INCLUDE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/include
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-allocations.cmake
    )
    add_test(
        NAME compiler.check.supervisor-result-task
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/reject/supervisor-result-task.fn
            -DCODE=FDN2011
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-reject.cmake
    )
    add_test(
        NAME compiler.run.task-group
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/task-group.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/task-group.out
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    add_test(
        NAME compiler.run.task-group-allocations
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DC_COMPILER=${CMAKE_C_COMPILER}
            -DC_COMPILER_ID=${CMAKE_C_COMPILER_ID}
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/task-group.fn
            -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/task-group.c
            -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/task-group
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/task-group.out
            -DRUNTIME_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/runtime.c
            -DRUNTIME_TASK_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/task.c
            -DRUNTIME_CANCELLATION_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/cancellation.c
            -DRUNTIME_CHANNEL_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/channel.c
            -DRUNTIME_INCLUDE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/include
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-allocations.cmake
    )
    add_test(
        NAME compiler.run.worker-pool
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/worker-pool.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/worker-pool.out
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    add_test(
        NAME compiler.run.worker-pool-allocations
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DC_COMPILER=${CMAKE_C_COMPILER}
            -DC_COMPILER_ID=${CMAKE_C_COMPILER_ID}
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/worker-pool.fn
            -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/worker-pool.c
            -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/worker-pool
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/worker-pool.out
            -DRUNTIME_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/runtime.c
            -DRUNTIME_TASK_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/task.c
            -DRUNTIME_CANCELLATION_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/cancellation.c
            -DRUNTIME_CHANNEL_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/channel.c
            -DRUNTIME_POOL_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/pool.c
            -DRUNTIME_INCLUDE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/include
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-allocations.cmake
    )
    add_test(
        NAME compiler.run.worker-pool-channel
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/worker-pool-channel.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/worker-pool-channel.out
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    add_test(
        NAME compiler.run.guard-transfer
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/guard-transfer.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/guard-transfer.out
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    add_test(
        NAME compiler.run.guard-transfer-allocations
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DC_COMPILER=${CMAKE_C_COMPILER}
            -DC_COMPILER_ID=${CMAKE_C_COMPILER_ID}
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/guard-transfer.fn
            -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/guard-transfer.c
            -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/guard-transfer
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/guard-transfer.out
            -DRUNTIME_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/runtime.c
            -DRUNTIME_TASK_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/task.c
            -DRUNTIME_CANCELLATION_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/cancellation.c
            -DRUNTIME_POOL_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/pool.c
            -DRUNTIME_INCLUDE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/include
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-allocations.cmake
    )
    add_test(
        NAME compiler.run.worker-pool-function
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/worker-pool-function.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/worker-pool-function.out
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    add_test(
        NAME compiler.run.worker-pool-channel-allocations
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DC_COMPILER=${CMAKE_C_COMPILER}
            -DC_COMPILER_ID=${CMAKE_C_COMPILER_ID}
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/worker-pool-channel.fn
            -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/worker-pool-channel.c
            -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/worker-pool-channel
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/worker-pool-channel.out
            -DRUNTIME_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/runtime.c
            -DRUNTIME_TASK_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/task.c
            -DRUNTIME_CANCELLATION_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/cancellation.c
            -DRUNTIME_CHANNEL_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/channel.c
            -DRUNTIME_POOL_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/pool.c
            -DRUNTIME_INCLUDE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/include
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-allocations.cmake
    )
    foreach(worker_pool_case IN ITEMS
            worker-pool-stored-task
            worker-pool-custom-drop
            worker-pool-function-capture
            worker-pool-function-borrow
            worker-pool-function-unqualified
            worker-pool-function-generic
            worker-pool-function-unconstrained)
        add_test(
            NAME compiler.check.${worker_pool_case}
            COMMAND ${CMAKE_COMMAND}
                -DCOMPILER=$<TARGET_FILE:foundationc>
                -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/reject/${worker_pool_case}.fn
                -DCODE=FDN2185
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-reject.cmake
        )
    endforeach()
    add_test(
        NAME compiler.check.worker-pool-result-task
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/reject/worker-pool-result-task.fn
            -DCODE=FDN2011
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-reject.cmake
    )
    add_test(
        NAME compiler.check.worker-pool-after-shutdown
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/reject/worker-pool-after-shutdown.fn
            -DCODE=FDN2065
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-reject.cmake
    )
    add_test(
        NAME compiler.check.scheduler-after-shutdown
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/reject/scheduler-after-shutdown.fn
            -DCODE=FDN2065
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-reject.cmake
    )
    add_test(
        NAME compiler.run.scheduler
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/scheduler.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/scheduler.out
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    add_test(
        NAME compiler.run.scheduler-cron
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/scheduler-cron.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/scheduler-cron.out
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    add_test(
        NAME compiler.run.scheduler-store-drain-failure
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/scheduler-store-drain-failure.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/scheduler-store-drain-failure.out
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    add_test(
        NAME compiler.run.channels
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/channels.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/channels.out
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    add_test(
        NAME compiler.run.channels-allocations
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DC_COMPILER=${CMAKE_C_COMPILER}
            -DC_COMPILER_ID=${CMAKE_C_COMPILER_ID}
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/channels.fn
            -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/channels.c
            -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/channels
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/channels.out
            -DRUNTIME_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/runtime.c
            -DRUNTIME_TASK_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/task.c
            -DRUNTIME_CANCELLATION_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/cancellation.c
            -DRUNTIME_CHANNEL_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/channel.c
            -DRUNTIME_INCLUDE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/include
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-allocations.cmake
    )
    foreach(channel_case IN ITEMS
            channel-operations
            channel-else
            channel-close-cancel
            channel-select
            channel-sender-clone)
        add_test(
            NAME compiler.run.${channel_case}
            COMMAND ${CMAKE_COMMAND}
                -DCOMPILER=$<TARGET_FILE:foundationc>
                -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/${channel_case}.fn
                -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/${channel_case}.out
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
        )
        add_test(
            NAME compiler.run.${channel_case}-allocations
            COMMAND ${CMAKE_COMMAND}
                -DCOMPILER=$<TARGET_FILE:foundationc>
                -DC_COMPILER=${CMAKE_C_COMPILER}
                -DC_COMPILER_ID=${CMAKE_C_COMPILER_ID}
                -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/${channel_case}.fn
                -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/${channel_case}.c
                -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/${channel_case}
                -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/${channel_case}.out
                -DRUNTIME_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/runtime.c
                -DRUNTIME_TASK_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/task.c
                -DRUNTIME_CANCELLATION_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/cancellation.c
                -DRUNTIME_CHANNEL_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/channel.c
                -DRUNTIME_INCLUDE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/include
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-allocations.cmake
        )
    endforeach()
    foreach(channel_clone_reject IN ITEMS
            "channel-receiver-clone;FDN2100"
            "channel-sender-clone-argument;FDN2010")
        list(GET channel_clone_reject 0 channel_clone_name)
        list(GET channel_clone_reject 1 channel_clone_code)
        add_test(
            NAME compiler.check.${channel_clone_name}
            COMMAND ${CMAKE_COMMAND}
                -DCOMPILER=$<TARGET_FILE:foundationc>
                -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/reject/${channel_clone_name}.fn
                -DCODE=${channel_clone_code}
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-reject.cmake
        )
    endforeach()
    add_test(
        NAME compiler.run.blocking-native
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/blocking-native.fn
            -DNATIVE=${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/blocking_native.c
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/blocking-native.out
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-native-single.cmake
    )
    add_test(
        NAME compiler.run.resiliency-rate-limit
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/resiliency-rate-limit.fn
            -DNATIVE=${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/blocking_native.c
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/resiliency-rate-limit.out
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-native-single.cmake
    )
    add_test(
        NAME compiler.run.resiliency-policies
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/resiliency-policies.fn
            -DNATIVE=${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/resiliency_native.c
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/resiliency-policies.out
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-native-single.cmake
    )
    foreach(raw_pointer_backend IN ITEMS llvm c)
        add_test(
            NAME compiler.run.raw-pointers.${raw_pointer_backend}
            COMMAND ${CMAKE_COMMAND}
                -DCOMPILER=$<TARGET_FILE:foundationc>
                -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/raw-pointers.fn
                -DNATIVE=${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/raw_pointers.c
                -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/raw-pointers.out
                -DBACKEND=${raw_pointer_backend}
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-native-single.cmake
        )
    endforeach()
    if(NOT WIN32)
        foreach(foreign_thread_backend IN ITEMS llvm c)
            add_test(
                NAME compiler.run.foreign-thread.${foreign_thread_backend}
                COMMAND ${CMAKE_COMMAND}
                    -DCOMPILER=$<TARGET_FILE:foundationc>
                    -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/foreign-thread.fn
                    -DNATIVE=${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/foreign_thread.c
                    -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/foreign-thread.out
                    -DBACKEND=${foreign_thread_backend}
                    -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-native-single.cmake
            )
        endforeach()
    endif()
    foreach(c_variadic_backend IN ITEMS llvm c)
        add_test(
            NAME compiler.run.c-variadic.${c_variadic_backend}
            COMMAND ${CMAKE_COMMAND}
                -DCOMPILER=$<TARGET_FILE:foundationc>
                -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/c-variadic.fn
                -DNATIVE=${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/c_variadic.c
                -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/c-variadic.out
                -DBACKEND=${c_variadic_backend}
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-native-single.cmake
        )
        add_test(
            NAME compiler.run.c-variadic-pointer.${c_variadic_backend}
            COMMAND ${CMAKE_COMMAND}
                -DCOMPILER=$<TARGET_FILE:foundationc>
                -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/c-variadic-pointer.fn
                -DNATIVE=${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/c_variadic.c
                -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/c-variadic-pointer.out
                -DBACKEND=${c_variadic_backend}
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-native-single.cmake
        )
    endforeach()
    foreach(c_callback_backend IN ITEMS llvm c)
        add_test(
            NAME compiler.run.c-callback.${c_callback_backend}
            COMMAND ${CMAKE_COMMAND}
                -DCOMPILER=$<TARGET_FILE:foundationc>
                -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/c-callback.fn
                -DNATIVE=${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/c_callback.c
                -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/c-callback.out
                -DBACKEND=${c_callback_backend}
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-native-single.cmake
        )
    endforeach()
    if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
        find_program(FOUNDATION_CALLBACK_PKG_CONFIG pkg-config)
        if(FOUNDATION_CALLBACK_PKG_CONFIG)
            execute_process(COMMAND "${FOUNDATION_CALLBACK_PKG_CONFIG}" --exists gio-2.0
                RESULT_VARIABLE foundation_callback_gio_result)
            if(foundation_callback_gio_result EQUAL 0)
                foreach(c_callback_backend IN ITEMS llvm c)
                    add_test(
                        NAME compiler.run.c-callback-glib.${c_callback_backend}
                        COMMAND ${CMAKE_COMMAND}
                            -DCOMPILER=$<TARGET_FILE:foundationc>
                            -DCC=${CMAKE_C_COMPILER}
                            -DBACKEND=${c_callback_backend}
                            -DWORK=${CMAKE_CURRENT_BINARY_DIR}/c-callback-glib-${c_callback_backend}
                            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-c-callback-glib.cmake
                    )
                endforeach()
            endif()
        endif()
    endif()
    foreach(c_struct_backend IN ITEMS llvm c)
        add_test(
            NAME compiler.run.c-struct-result.${c_struct_backend}
            COMMAND ${CMAKE_COMMAND}
                -DCOMPILER=$<TARGET_FILE:foundationc>
                -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/c-struct-result.fn
                -DNATIVE=${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/c_struct_result.c
                -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/c-struct-result.out
                -DBACKEND=${c_struct_backend}
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-native-single.cmake
        )
    endforeach()
    foreach(c_import_backend IN ITEMS llvm c)
        add_test(
            NAME compiler.run.c-import-shared.${c_import_backend}
            COMMAND ${CMAKE_COMMAND}
                -DCOMPILER=$<TARGET_FILE:foundationc>
                -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/c-import-shared.fn
                -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/c-import-shared.out
                -DBACKEND=${c_import_backend}
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
        )
    endforeach()
    foreach(raw_pointer_backend IN ITEMS llvm c)
        add_test(
            NAME compiler.run.raw-pointer-field.${raw_pointer_backend}
            COMMAND ${CMAKE_COMMAND}
                -DCOMPILER=$<TARGET_FILE:foundationc>
                -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/raw-pointer-field.fn
                -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/raw-pointer-field.out
                -DBACKEND=${raw_pointer_backend}
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
        )
    endforeach()
    foreach(raw_memory_backend IN ITEMS llvm c)
        add_test(
            NAME compiler.run.raw-memory.${raw_memory_backend}
            COMMAND ${CMAKE_COMMAND}
                -DCOMPILER=$<TARGET_FILE:foundationc>
                -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/raw-memory.fn
                -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/raw-memory.out
                -DBACKEND=${raw_memory_backend}
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
        )
    endforeach()
    if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND FOUNDATION_GST_INSPECT)
        foreach(gstreamer_backend IN ITEMS llvm c)
            add_test(
                NAME compiler.library.gstreamer-plugin.${gstreamer_backend}
                COMMAND ${CMAKE_COMMAND}
                    -DCOMPILER=$<TARGET_FILE:foundationc>
                    -DPROJECT=${CMAKE_CURRENT_SOURCE_DIR}/tests/projects/gstreamer-plugin
                    -DWORK=${CMAKE_CURRENT_BINARY_DIR}/gstreamer-plugin-${gstreamer_backend}
                    -DINSPECT=${FOUNDATION_GST_INSPECT}
                    -DBACKEND=${gstreamer_backend}
                    -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-gstreamer-plugin.cmake
            )
        endforeach()
    endif()
    if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
        foreach(c_data_backend IN ITEMS llvm c)
            add_test(
                NAME compiler.run.c-data-symbols.${c_data_backend}
                COMMAND ${CMAKE_COMMAND}
                    -DCOMPILER=$<TARGET_FILE:foundationc>
                    -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/c-data-symbols.fn
                    -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/c-data-symbols.out
                    -DBACKEND=${c_data_backend}
                    -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
            )
        endforeach()
    endif()
    add_test(
        NAME compiler.emit-llvm.raw-memory-volatile
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DCOMMAND_NAME=emit-llvm
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/raw-memory.fn
            -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/raw-memory.ll
            "-DPATTERNS=store volatile i32 41;load volatile i32;store volatile i32 %"
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-emit-contains.cmake
    )
    add_test(
        NAME compiler.emit-c.raw-memory-volatile
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DCOMMAND_NAME=emit-c
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/raw-memory.fn
            -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/raw-memory.c
            "-DPATTERNS=\\*\\(volatile uint32_t \\*\\);fdn_memory_copy;fdn_memory_set;[(]memcpy[)]"
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-emit-contains.cmake
    )
    foreach(next_line_backend IN ITEMS llvm c)
        add_test(
            NAME compiler.run.call-next-line.${next_line_backend}
            COMMAND ${CMAKE_COMMAND}
                -DCOMPILER=$<TARGET_FILE:foundationc>
                -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/call-next-line.fn
                -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/call-next-line.out
                -DBACKEND=${next_line_backend}
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
        )
    endforeach()
    foreach(variadic_cast_backend IN ITEMS llvm c)
        add_test(
            NAME compiler.run.c-variadic-pointer-cast.${variadic_cast_backend}
            COMMAND ${CMAKE_COMMAND}
                -DCOMPILER=$<TARGET_FILE:foundationc>
                -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/c-variadic-pointer-cast.fn
                -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/c-variadic-pointer-cast.out
                -DBACKEND=${variadic_cast_backend}
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
        )
    endforeach()
    foreach(literal_backend IN ITEMS llvm c)
        add_test(
            NAME compiler.run.integer-literal-floating.${literal_backend}
            COMMAND ${CMAKE_COMMAND}
                -DCOMPILER=$<TARGET_FILE:foundationc>
                -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/integer-literal-floating.fn
                -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/integer-literal-floating.out
                -DBACKEND=${literal_backend}
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
        )
    endforeach()
    foreach(borrowed_values_backend IN ITEMS llvm c)
        add_test(
            NAME compiler.run.borrowed-values.${borrowed_values_backend}
            COMMAND ${CMAKE_COMMAND}
                -DCOMPILER=$<TARGET_FILE:foundationc>
                -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/borrowed-values.fn
                -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/borrowed-values.out
                -DBACKEND=${borrowed_values_backend}
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
        )
    endforeach()
    foreach(raw_record_backend IN ITEMS llvm c)
        add_test(
            NAME compiler.run.raw-pointer-c-record.${raw_record_backend}
            COMMAND ${CMAKE_COMMAND}
                -DCOMPILER=$<TARGET_FILE:foundationc>
                -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/raw-pointer-c-record.fn
                -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/raw-pointer-c-record.out
                -DBACKEND=${raw_record_backend}
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
        )
    endforeach()
    foreach(native_systems_backend IN ITEMS llvm c)
        add_test(
            NAME compiler.run.native-systems-${native_systems_backend}
            COMMAND ${CMAKE_COMMAND}
                -DCOMPILER=$<TARGET_FILE:foundationc>
                -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/native-systems.fn
                -DNATIVE=${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/native_systems.c
                -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/native-systems.out
                -DBACKEND=${native_systems_backend}
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-native-single.cmake
        )
    endforeach()
    # Forge does not write programs for macOS on x86-64.
    set(native_objects_backends llvm c)
    if(NOT (APPLE AND CMAKE_SYSTEM_PROCESSOR MATCHES "^(x86_64|AMD64)$"))
        list(APPEND native_objects_backends forge)
    endif()
    foreach(native_objects_backend IN LISTS native_objects_backends)
        add_test(
            NAME compiler.run.native-objects-${native_objects_backend}
            COMMAND ${CMAKE_COMMAND}
                -DCOMPILER=$<TARGET_FILE:foundationc>
                -DWORK=${CMAKE_CURRENT_BINARY_DIR}/tests
                -DBACKEND=${native_objects_backend}
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-native-objects.cmake
        )
    endforeach()
    foreach(native_source_path_backend IN ITEMS llvm c)
        add_test(
            NAME compiler.run.native-source-path-${native_source_path_backend}
            COMMAND ${CMAKE_COMMAND}
                -DCOMPILER=$<TARGET_FILE:foundationc>
                -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/native-source-path.fn
                -DNATIVE=${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/native_source_path.c
                -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/native-source-path.out
                -DBACKEND=${native_source_path_backend}
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-native-single.cmake
        )
    endforeach()
    add_test(
        NAME compiler.run.service-actions
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/service-actions.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/service-actions.out
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    add_test(
        NAME compiler.run.services-example
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/examples/services/src/main.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/examples/services/expected.out
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    add_test(
        NAME compiler.run.config-binding-example
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/examples/config-binding
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/examples/config-binding/expected.out
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    add_test(
        NAME compiler.run.web-app-example
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/examples/web-app
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/examples/web-app/expected.out
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    add_test(
        NAME compiler.run.web-app-example-allocations
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/examples/web-app
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/examples/web-app/expected.out
            -DASSERT_ALLOCATIONS=1
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    add_test(
        NAME compiler.run.auth-web-example
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/examples/auth-web
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/examples/auth-web/expected.out
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    add_test(
        NAME compiler.run.auth-web-example-allocations
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/examples/auth-web
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/examples/auth-web/expected.out
            -DASSERT_ALLOCATIONS=1
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    add_test(
        NAME compiler.run.resiliency-web-example
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/examples/resiliency-web
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/examples/resiliency-web/expected.out
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    add_test(
        NAME compiler.run.resiliency-web-example-allocations
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/examples/resiliency-web
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/examples/resiliency-web/expected.out
            -DASSERT_ALLOCATIONS=1
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )

    add_test(
        NAME compiler.run.resiliency-policies-example
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/examples/resiliency-policies
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/examples/resiliency-policies/expected.out
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    add_test(
        NAME compiler.run.resiliency-policies-example-allocations
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/examples/resiliency-policies
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/examples/resiliency-policies/expected.out
            -DASSERT_ALLOCATIONS=1
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    add_test(
        NAME compiler.run.hosting
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/hosting.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/hosting.out
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    add_test(
        NAME compiler.run.hosting-allocations
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/hosting.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/hosting.out
            -DASSERT_ALLOCATIONS=1
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    add_test(
        NAME compiler.run.health
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/health.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/health.out
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    add_test(
        NAME compiler.run.health-allocations
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/health.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/health.out
            -DASSERT_ALLOCATIONS=1
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    add_test(
        NAME compiler.run.saga-runtime
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/saga-runtime.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/saga-runtime.out
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    add_test(
        NAME compiler.run.saga-runtime-allocations
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/saga-runtime.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/saga-runtime.out
            -DASSERT_ALLOCATIONS=1
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    add_test(
        NAME compiler.run.errors
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/errors.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/errors.out
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    add_test(
        NAME compiler.run.errors-allocations
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/errors.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/errors.out
            -DASSERT_ALLOCATIONS=1
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    add_test(
        NAME compiler.emit.errors-deterministic
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/errors.fn
            -DFIRST=${CMAKE_CURRENT_BINARY_DIR}/errors-first.c
            -DSECOND=${CMAKE_CURRENT_BINARY_DIR}/errors-second.c
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-deterministic.cmake
    )
    add_test(
        NAME compiler.emit.service-actions-metadata
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/service-actions.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/service-actions.metadata.json
            -DFIRST=${CMAKE_CURRENT_BINARY_DIR}/service-actions-first.json
            -DSECOND=${CMAKE_CURRENT_BINARY_DIR}/service-actions-second.json
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-metadata.cmake
    )
    add_test(
        NAME compiler.emit.application-plan
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/application-plan.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/application-plan.json
            -DFIRST=${CMAKE_CURRENT_BINARY_DIR}/application-plan-first.json
            -DSECOND=${CMAKE_CURRENT_BINARY_DIR}/application-plan-second.json
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-application-plan.cmake
    )
    add_test(
        NAME compiler.emit.openapi
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/projects/openapi-document
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/projects/openapi-document/expected.openapi.json
            -DFIRST=${CMAKE_CURRENT_BINARY_DIR}/openapi-first.json
            -DSECOND=${CMAKE_CURRENT_BINARY_DIR}/openapi-second.json
            -DOVERRIDE=${CMAKE_CURRENT_BINARY_DIR}/openapi-override.json
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-openapi.cmake
    )
    add_test(
        NAME compiler.emit.application-host
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/examples/services
            -DPROJECT=${CMAKE_CURRENT_BINARY_DIR}/application-host-project
            -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/application-host-project-inspection.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/application-host.fn
            -DEXPECTED_OUTPUT=${CMAKE_CURRENT_SOURCE_DIR}/examples/services/expected.out
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-application-host.cmake
    )
    add_test(
        NAME compiler.emit.web-app-host
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/examples/web-app
            -DPROJECT=${CMAKE_CURRENT_BINARY_DIR}/web-app-host
            -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/web-app-host-inspection.fn
            -DEXPECTED_OUTPUT=${CMAKE_CURRENT_SOURCE_DIR}/examples/web-app/expected.out
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-application-host.cmake
    )
    add_test(
        NAME compiler.emit.application-host-packages
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/projects/application-host-packages
            -DPROJECT=${CMAKE_CURRENT_BINARY_DIR}/application-host-packages
            -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/application-host-packages-inspection.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/projects/application-host-packages/expected-host.fn
            -DEXPECTED_OUTPUT=${CMAKE_CURRENT_SOURCE_DIR}/tests/projects/application-host-packages/expected.out
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-application-host-packages.cmake
    )
    add_test(
        NAME compiler.emit.application-host-fallible-startup
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/projects/application-host-fallible
            -DPROJECT=${CMAKE_CURRENT_BINARY_DIR}/application-host-fallible
            -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/application-host-fallible-inspection.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/projects/application-host-fallible/expected-host.fn
            -DEXPECTED_OUTPUT=${CMAKE_CURRENT_SOURCE_DIR}/tests/projects/application-host-fallible/expected.out
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-application-host.cmake
    )
    add_test(
        NAME compiler.emit.application-host-transient
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/projects/application-host-transient
            -DPROJECT=${CMAKE_CURRENT_BINARY_DIR}/application-host-transient
            -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/application-host-transient-inspection.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/projects/application-host-transient/expected-host.fn
            -DEXPECTED_OUTPUT=${CMAKE_CURRENT_SOURCE_DIR}/tests/projects/application-host-transient/expected.out
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-application-host.cmake
    )
    add_test(
        NAME compiler.emit.application-host-scope
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/projects/application-host-scope
            -DPROJECT=${CMAKE_CURRENT_BINARY_DIR}/application-host-scope
            -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/application-host-scope-inspection.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/projects/application-host-scope/expected-host.fn
            -DEXPECTED_OUTPUT=${CMAKE_CURRENT_SOURCE_DIR}/tests/projects/application-host-scope/expected.out
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-application-host.cmake
    )
    add_test(
        NAME compiler.emit.application-host-di
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/projects/application-host-di
            -DPROJECT=${CMAKE_CURRENT_BINARY_DIR}/application-host-di
            -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/application-host-di-inspection.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/projects/application-host-di/expected-host.fn
            -DEXPECTED_OUTPUT=${CMAKE_CURRENT_SOURCE_DIR}/tests/projects/application-host-di/expected.out
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-application-host.cmake
    )
    add_test(
        NAME compiler.emit.application-host-web
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/projects/application-host-web
            -DPROJECT=${CMAKE_CURRENT_BINARY_DIR}/application-host-web
            -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/application-host-web-inspection.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/projects/application-host-web/expected-host.fn
            -DEXPECTED_OUTPUT=${CMAKE_CURRENT_SOURCE_DIR}/tests/projects/application-host-web/expected.out
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-application-host.cmake
    )
    add_test(
        NAME compiler.emit.application-host-web-regex
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/projects/application-host-web-regex
            -DPROJECT=${CMAKE_CURRENT_BINARY_DIR}/application-host-web-regex
            -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/application-host-web-regex-inspection.fn
            -DEXPECTED_OUTPUT=${CMAKE_CURRENT_SOURCE_DIR}/tests/projects/application-host-web-regex/expected.out
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-application-host.cmake
    )
    add_test(
        NAME compiler.emit.application-host-web-activation
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/projects/application-host-web-activation
            -DPROJECT=${CMAKE_CURRENT_BINARY_DIR}/application-host-web-activation
            -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/application-host-web-activation-inspection.fn
            -DEXPECTED_OUTPUT=${CMAKE_CURRENT_SOURCE_DIR}/tests/projects/application-host-web-activation/expected.out
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-application-host.cmake
    )
    add_test(
        NAME compiler.emit.application-host-web-middleware
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/projects/application-host-web-middleware
            -DPROJECT=${CMAKE_CURRENT_BINARY_DIR}/application-host-web-middleware
            -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/application-host-web-middleware-inspection.fn
            -DEXPECTED_OUTPUT=${CMAKE_CURRENT_SOURCE_DIR}/tests/projects/application-host-web-middleware/expected.out
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-application-host.cmake
    )
    add_test(
        NAME compiler.emit.application-host-web-middleware-plan
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/projects/application-host-web-middleware
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/projects/application-host-web-middleware/expected-plan.json
            -DFIRST=${CMAKE_CURRENT_BINARY_DIR}/application-host-web-middleware-plan-first.json
            -DSECOND=${CMAKE_CURRENT_BINARY_DIR}/application-host-web-middleware-plan-second.json
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-application-plan.cmake
    )
    add_test(
        NAME compiler.emit.application-host-bind
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/projects/application-host-bind
            -DPROJECT=${CMAKE_CURRENT_BINARY_DIR}/application-host-bind
            -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/application-host-bind-inspection.fn
            -DGENERATED_C=${CMAKE_CURRENT_BINARY_DIR}/application-host-bind.c
            -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/application-host-bind-allocations
            -DEXPECTED_OUTPUT=${CMAKE_CURRENT_SOURCE_DIR}/tests/projects/application-host-bind/expected.out
            -DC_COMPILER=${CMAKE_C_COMPILER}
            -DC_COMPILER_ID=${CMAKE_C_COMPILER_ID}
            -DRUNTIME_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/runtime.c
            -DRUNTIME_PARSE_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/parse.c
            -DRUNTIME_INCLUDE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/include
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-application-bind.cmake
    )
    add_test(
        NAME compiler.emit.configuration-migration
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/projects/configuration-migration
            -DPROJECT=${CMAKE_CURRENT_BINARY_DIR}/configuration-migration
            -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/configuration-migration-inspection.fn
            -DGENERATED_C=${CMAKE_CURRENT_BINARY_DIR}/configuration-migration.c
            -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/configuration-migration-allocations
            -DEXPECTED_OUTPUT=${CMAKE_CURRENT_SOURCE_DIR}/tests/projects/configuration-migration/expected.out
            -DC_COMPILER=${CMAKE_C_COMPILER}
            -DC_COMPILER_ID=${CMAKE_C_COMPILER_ID}
            -DRUNTIME_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/runtime.c
            -DRUNTIME_PARSE_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/parse.c
            -DRUNTIME_TASK_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/task.c
            -DRUNTIME_CANCELLATION_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/cancellation.c
            -DRUNTIME_BLOCKING_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/blocking.c
            -DRUNTIME_INCLUDE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/include
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-configuration-migration.cmake
    )
    set_tests_properties(
        compiler.emit.configuration-migration
        PROPERTIES ENVIRONMENT "FOUNDATION_CONFIGURATION_HOST=environment.example"
    )
    add_test(
        NAME compiler.derive.package-validation
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/projects/derived-validation
            -DPROJECT=${CMAKE_CURRENT_BINARY_DIR}/derived-validation
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-derived-validation.cmake
    )
    add_test(
        NAME compiler.derive.package-guard
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/projects/derived-guard
            -DPROJECT=${CMAKE_CURRENT_BINARY_DIR}/derived-guard
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-derived-guard.cmake
    )
    add_test(
        NAME compiler.emit.guard-deterministic
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/compatibility/guard/foundation
            -DFIRST=${CMAKE_CURRENT_BINARY_DIR}/guard-first.c
            -DSECOND=${CMAKE_CURRENT_BINARY_DIR}/guard-second.c
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-deterministic.cmake
    )
    add_test(
        NAME compiler.emit.application-host-web-stale
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/projects/application-host-web
            -DPROJECT=${CMAKE_CURRENT_BINARY_DIR}/application-host-web-stale
            -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/application-host-web-stale-inspection.fn
            -DEXPECTED_OUTPUT=${CMAKE_CURRENT_SOURCE_DIR}/tests/projects/application-host-web/expected.out
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-application-host-stale.cmake
    )
    add_test(
        NAME compiler.emit.application-host-transient-fallible
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/projects/application-host-transient-fallible
            -DPROJECT=${CMAKE_CURRENT_BINARY_DIR}/application-host-transient-fallible
            -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/application-host-transient-fallible-inspection.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/projects/application-host-transient-fallible/expected-host.fn
            -DEXPECTED_OUTPUT=${CMAKE_CURRENT_SOURCE_DIR}/tests/projects/application-host-transient-fallible/expected.out
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-application-host.cmake
    )
    add_test(
        NAME compiler.emit.application-host-dispatcher
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/projects/application-host-dispatcher
            -DPROJECT=${CMAKE_CURRENT_BINARY_DIR}/application-host-dispatcher
            -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/application-host-dispatcher-inspection.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/projects/application-host-dispatcher/expected-host.fn
            -DEXPECTED_OUTPUT=${CMAKE_CURRENT_SOURCE_DIR}/tests/projects/application-host-dispatcher/expected.out
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-application-host.cmake
    )
    add_test(
        NAME compiler.emit.application-host-task-dispatcher
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/projects/application-host-task-dispatcher
            -DPROJECT=${CMAKE_CURRENT_BINARY_DIR}/application-host-task-dispatcher
            -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/application-host-task-dispatcher-inspection.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/projects/application-host-task-dispatcher/expected-host.fn
            -DEXPECTED_OUTPUT=${CMAKE_CURRENT_SOURCE_DIR}/tests/projects/application-host-task-dispatcher/expected.out
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-application-host.cmake
    )
    add_test(
        NAME compiler.emit.application-host-events
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/projects/application-host-events
            -DPROJECT=${CMAKE_CURRENT_BINARY_DIR}/application-host-events
            -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/application-host-events-inspection.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/projects/application-host-events/expected-host.fn
            -DEXPECTED_OUTPUT=${CMAKE_CURRENT_SOURCE_DIR}/tests/projects/application-host-events/expected.out
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-application-host.cmake
    )
    foreach(application_host_case IN ITEMS
            "application-host-fallible;FDN2332"
            "application-host-singleton-scoped;FDN2338"
            "application-host-scope-fallible;FDN2339"
            "application-host-activation-fallible;FDN2340"
            "application-host-action-borrowed-parameter;FDN2341"
            "application-host-action-borrowed-result;FDN2342"
            "application-host-introspection-collision;FDN2334"
            "application-host-empty-policy;FDN2343"
            "application-host-duplicate-policy;FDN2344"
            "application-host-web-method-route;FDN2350"
            "application-host-web-generic-route;FDN2351"
            "application-host-web-empty-path;FDN2353"
            "application-host-web-duplicate-route;FDN2354"
            "application-host-web-multiple-binding;FDN2355"
            "application-host-web-edit-binding;FDN2356"
            "application-host-web-missing-provider;FDN2357"
            "application-host-web-ambiguous-provider;FDN2358"
            "application-host-web-unsupported-binding;FDN2359"
            "application-host-web-empty-binding;FDN2360"
            "application-host-web-return;FDN2362"
            "application-host-web-invalid-path;FDN2364"
            "application-host-web-invalid-regex;FDN2364"
            "application-host-web-duplicate-binding;FDN2365"
            "application-host-web-body-form;FDN2366"
            "application-host-web-path-binding;FDN2367"
            "application-host-web-body-type;FDN2368"
            "application-host-web-ambiguous-route;FDN2369"
            "application-host-bind-generic;FDN2370"
            "application-host-bind-orphan-field;FDN2371"
            "application-host-bind-conflicting-field;FDN2372"
            "application-host-bind-duplicate-key;FDN2373"
            "application-host-bind-unsupported-field;FDN2374"
            "application-host-bind-method-collision;FDN2375"
            "application-host-bind-empty-source;FDN2376"
            "application-host-bind-duplicate-source;FDN2377"
            "application-host-bind-json-conflict;FDN2378"
            "application-host-bind-json-body-type;FDN2379"
            "application-host-bind-json-empty-name;FDN2380"
            "application-host-bind-json-duplicate-name;FDN2381"
            "application-host-web-body-uninitialized;FDN2382"
            "application-host-validation-generic;FDN2384"
            "application-host-validation-orphan-field;FDN2385"
            "application-host-validation-method-collision;FDN2386"
            "application-host-validation-field-type;FDN2387"
            "application-host-validation-range;FDN2388"
            "application-host-validation-rule-signature;FDN2392"
            "application-host-validation-nested-cycle;FDN2390"
            "application-host-validation-pattern;FDN2391"
            "application-host-guard-orphan-field;FDN2430"
            "application-host-guard-generic;FDN2431"
            "application-host-guard-method-collision;FDN2432"
            "application-host-guard-get-roles-collision;FDN2432"
            "application-host-guard-empty-rule;FDN2433"
            "application-host-guard-dynamic-empty-rule;FDN2433"
            "application-host-guard-duplicate-rule;FDN2434"
            "application-host-guard-dynamic-duplicate-rule;FDN2434"
            "application-host-guard-field-type;FDN2435"
            "application-host-web-activation-input;FDN2393"
            "application-host-web-activation-errors;FDN2394"
            "application-host-web-task-singleton-transfer;FDN2395"
            "application-host-web-task-owned-duplicate;FDN2396"
            "application-host-web-middleware-signature;FDN2397"
            "application-host-web-middleware-prefix;FDN2398"
            "application-host-web-middleware-order;FDN2399"
            "application-host-web-middleware-route;FDN2400"
            "application-host-web-middleware-group;FDN2400"
            "application-host-openapi-non-route;FDN2401"
            "application-host-openapi-response;FDN2402"
            "application-host-openapi-parameter;FDN2403"
            "application-host-serializer-orphan-field;FDN2410"
            "application-host-serializer-generic;FDN2411"
            "application-host-serializer-empty-name;FDN2412"
            "application-host-serializer-duplicate-name;FDN2413"
            "application-host-serializer-ignored-name;FDN2414"
            "application-host-serializer-method-signature;FDN2415"
            "application-host-serializer-method-pair;FDN2416"
            "application-host-serializer-unsupported-field;FDN2417"
            "application-host-serializer-method-collision;FDN2418"
            "application-host-transfer;FDN2333")
        list(GET application_host_case 0 application_host_name)
        list(GET application_host_case 1 application_host_code)
        add_test(
            NAME compiler.emit.${application_host_name}
            COMMAND ${CMAKE_COMMAND}
                -DCOMPILER=$<TARGET_FILE:foundationc>
                -DAPPLICATION_COMMAND=emit-app-host
                -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/reject/${application_host_name}.fn
                -DCODE=${application_host_code}
                -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/${application_host_name}.fn
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-application-reject.cmake
        )
    endforeach()
    foreach(application_case IN ITEMS
            "application-missing-provider;FDN2307"
            "application-ambiguous-provider;FDN2308"
            "application-cycle;FDN2311"
            "application-lifetime-capture;FDN2310"
            "application-missing-constructor;FDN2301"
            "application-multiple-constructors;FDN2302"
            "application-orphan-from;FDN2319"
            "application-empty-provider-name;FDN2345"
            "application-empty-provider-selector;FDN2346"
            "application-duplicate-action;FDN2315"
            "application-duplicate-key;FDN2317"
            "application-consuming-singleton;FDN2320")
        list(GET application_case 0 application_name)
        list(GET application_case 1 application_code)
        add_test(
            NAME compiler.emit.${application_name}
            COMMAND ${CMAKE_COMMAND}
                -DCOMPILER=$<TARGET_FILE:foundationc>
                -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/reject/${application_name}.fn
                -DCODE=${application_code}
                -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/${application_name}.json
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-application-reject.cmake
        )
    endforeach()
    foreach(action_case IN ITEMS action-owner action-receiver c-function-pointer-plain)
        add_test(
            NAME compiler.check.${action_case}
            COMMAND ${CMAKE_COMMAND}
                -DCOMPILER=$<TARGET_FILE:foundationc>
                -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/reject/${action_case}.fn
                -DCODE=FDN2215
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-reject.cmake
        )
    endforeach()
    add_test(
        NAME compiler.run.blocking-native-allocations
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DC_COMPILER=${CMAKE_C_COMPILER}
            -DC_COMPILER_ID=${CMAKE_C_COMPILER_ID}
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/blocking-native.fn
            -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/blocking-native.c
            -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/blocking-native
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/blocking-native.out
            -DNATIVE=${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/blocking_native.c
            -DRUNTIME_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/runtime.c
            -DRUNTIME_TASK_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/task.c
            -DRUNTIME_CANCELLATION_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/cancellation.c
            -DRUNTIME_CHANNEL_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/channel.c
            -DRUNTIME_BLOCKING_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/blocking.c
            -DRUNTIME_INCLUDE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/include
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-allocations.cmake
    )
    add_test(
        NAME compiler.run.resiliency-rate-limit-allocations
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DC_COMPILER=${CMAKE_C_COMPILER}
            -DC_COMPILER_ID=${CMAKE_C_COMPILER_ID}
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/resiliency-rate-limit.fn
            -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/resiliency-rate-limit.c
            -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/resiliency-rate-limit
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/resiliency-rate-limit.out
            -DNATIVE=${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/blocking_native.c
            -DRUNTIME_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/runtime.c
            -DRUNTIME_CRYPTO_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/crypto.c
            -DRUNTIME_TASK_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/task.c
            -DRUNTIME_CANCELLATION_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/cancellation.c
            -DRUNTIME_CHANNEL_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/channel.c
            -DRUNTIME_BLOCKING_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/blocking.c
            -DRUNTIME_REACTOR_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/reactor.c
            -DRUNTIME_NET_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/net.c
            -DRUNTIME_INCLUDE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/include
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-allocations.cmake
    )
    add_test(
        NAME compiler.run.resiliency-policies-allocations
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DC_COMPILER=${CMAKE_C_COMPILER}
            -DC_COMPILER_ID=${CMAKE_C_COMPILER_ID}
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/resiliency-policies.fn
            -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/resiliency-policies.c
            -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/resiliency-policies
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/resiliency-policies.out
            -DNATIVE=${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/resiliency_native.c
            -DRUNTIME_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/runtime.c
            -DRUNTIME_TASK_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/task.c
            -DRUNTIME_CANCELLATION_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/cancellation.c
            -DRUNTIME_CHANNEL_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/channel.c
            -DRUNTIME_BLOCKING_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/blocking.c
            -DRUNTIME_REACTOR_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/reactor.c
            -DRUNTIME_RESILIENCY_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/resiliency.c
            -DRUNTIME_INCLUDE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/include
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-allocations.cmake
    )
    add_test(
        NAME compiler.run.callback-native
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/callback-native.fn
            -DNATIVE=${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/callback_native.c
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/callback-native.out
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-native-single.cmake
    )
    add_test(
        NAME compiler.run.text-boundary
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/text-boundary.fn
            -DNATIVE=${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/text_boundary.c
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/text-boundary.out
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-native-single.cmake
    )
    add_test(
        NAME compiler.run.callback-native-allocations
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DC_COMPILER=${CMAKE_C_COMPILER}
            -DC_COMPILER_ID=${CMAKE_C_COMPILER_ID}
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/callback-native.fn
            -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/callback-native.c
            -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/callback-native
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/callback-native.out
            -DNATIVE=${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/callback_native.c
            -DRUNTIME_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/runtime.c
            -DRUNTIME_TASK_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/task.c
            -DRUNTIME_CANCELLATION_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/cancellation.c
            -DRUNTIME_CHANNEL_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/channel.c
            -DRUNTIME_REACTOR_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/reactor.c
            -DRUNTIME_INCLUDE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/include
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-allocations.cmake
    )
    add_test(
        NAME compiler.run.fs-watch
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/fs-watch.fn
            -DNATIVE=${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/watch_native.c
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/fs-watch.out
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-native-single.cmake
    )
    add_test(
        NAME compiler.run.fs-watch-c
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/fs-watch.fn
            -DNATIVE=${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/watch_native.c
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/fs-watch.out
            -DBACKEND=c
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-native-single.cmake
    )
    add_test(
        NAME compiler.run.fs-watch-allocations
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DC_COMPILER=${CMAKE_C_COMPILER}
            -DC_COMPILER_ID=${CMAKE_C_COMPILER_ID}
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/fs-watch.fn
            -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/fs-watch.c
            -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/fs-watch-allocations
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/fs-watch.out
            -DNATIVE=${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/watch_native.c
            -DRUNTIME_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/runtime.c
            -DRUNTIME_TASK_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/task.c
            -DRUNTIME_CANCELLATION_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/cancellation.c
            -DRUNTIME_CHANNEL_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/channel.c
            -DRUNTIME_REACTOR_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/reactor.c
            -DRUNTIME_WATCH_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/watch.c
            -DRUNTIME_INCLUDE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/include
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-allocations.cmake
    )
    foreach(blocking_case IN ITEMS
            "blocking-outside-task;FDN2180"
            "blocking-nested;FDN2168"
            "blocking-body;FDN2178"
            "blocking-parentheses;FDN2179"
            "blocking-duplicate;FDN2179"
            "blocking-function-value;FDN2178"
            "blocking-wrong-target;FDN2178"
            "blocking-reserved-name;FDN2150")
        list(GET blocking_case 0 blocking_name)
        list(GET blocking_case 1 blocking_code)
        add_test(
            NAME compiler.check.${blocking_name}
            COMMAND ${CMAKE_COMMAND}
                -DCOMPILER=$<TARGET_FILE:foundationc>
                -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/reject/${blocking_name}.fn
                -DCODE=${blocking_code}
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-reject.cmake
        )
    endforeach()
    foreach(callback_case IN ITEMS
            "callback-outside-task;FDN2183"
            "callback-nested;FDN2168"
            "callback-body;FDN2178"
            "callback-return;FDN2182"
            "callback-parentheses;FDN2181"
            "callback-duplicate;FDN2181"
            "callback-blocking;FDN2181"
            "callback-function-value;FDN2178"
            "callback-wrong-target;FDN2178"
            "callback-reserved-name;FDN2150"
            "callback-cancel-invalid;FDN2181"
            "callback-cancel-conflict;FDN2181")
        list(GET callback_case 0 callback_name)
        list(GET callback_case 1 callback_code)
        add_test(
            NAME compiler.check.${callback_name}
            COMMAND ${CMAKE_COMMAND}
                -DCOMPILER=$<TARGET_FILE:foundationc>
                -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/reject/${callback_name}.fn
                -DCODE=${callback_code}
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-reject.cmake
        )
    endforeach()
    foreach(select_reject IN ITEMS
            select-outside-task
            select-missing-error
            select-receive-unbound
            select-timeout-type
            select-invalid-operation)
        if(select_reject STREQUAL "select-outside-task")
            set(select_code FDN2174)
        elseif(select_reject STREQUAL "select-missing-error")
            set(select_code FDN1156)
        elseif(select_reject STREQUAL "select-receive-unbound")
            set(select_code FDN2177)
        elseif(select_reject STREQUAL "select-timeout-type")
            set(select_code FDN2011)
        else()
            set(select_code FDN2175)
        endif()
        add_test(
            NAME compiler.check.${select_reject}
            COMMAND ${CMAKE_COMMAND}
                -DCOMPILER=$<TARGET_FILE:foundationc>
                -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/reject/${select_reject}.fn
                -DCODE=${select_code}
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-reject.cmake
        )
    endforeach()
    add_test(
        NAME compiler.run.task-suspension
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/task-suspension.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/task-suspension.out
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    add_test(
        NAME compiler.run.task-function-value
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/task-function-value.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/task-function-value.out
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    add_test(
        NAME compiler.run.task-suspension-allocations
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DC_COMPILER=${CMAKE_C_COMPILER}
            -DC_COMPILER_ID=${CMAKE_C_COMPILER_ID}
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/task-suspension.fn
            -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/task-suspension.c
            -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/task-suspension
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/task-suspension.out
            -DRUNTIME_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/runtime.c
            -DRUNTIME_TASK_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/task.c
            -DRUNTIME_CANCELLATION_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/cancellation.c
            -DRUNTIME_INCLUDE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/include
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-allocations.cmake
    )
    foreach(task_case IN ITEMS
            "task-direct-call;FDN2163"
            "task-wait-without-transfer;FDN2166"
            "task-double-wait;FDN2065"
            "spawn-function;FDN2163"
            "spawn-builtin;FDN2163"
            "spawn-closure;FDN2163"
            "qualified-task-direct-call;FDN2163"
            "qualified-spawn-function;FDN2163"
            "task-borrow-parameter;FDN2165"
            "cancellation-token-reuse;FDN2065"
            "task-wait-expression;FDN2168"
            "task-wait-ignored-result;FDN2168"
            "channel-borrow-payload;FDN2165"
            "channel-missing-endpoint;FDN2133"
            "channel-wrong-capacity;FDN2011"
            "channel-never-payload;FDN2047"
            "channel-operation-outside-task;FDN2168"
            "channel-operation-nested;FDN2168")
        list(GET task_case 0 task_name)
        list(GET task_case 1 task_code)
        add_test(
            NAME compiler.check.${task_name}
            COMMAND ${CMAKE_COMMAND}
                -DCOMPILER=$<TARGET_FILE:foundationc>
                -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/reject/${task_name}.fn
                -DCODE=${task_code}
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-reject.cmake
        )
    endforeach()
    add_test(
        NAME compiler.check.reject
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/reject/legacy-semicolon.fn
            -DCODE=FDN0001
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-reject.cmake
    )
    add_test(
        NAME compiler.check.legacy-let
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/reject/legacy-let.fn
            -DCODE=FDN1184
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-reject.cmake
    )
    foreach(legacy_mode_case IN ITEMS
            "legacy-receiver-mode;FDN1185"
            "legacy-parameter-mode;FDN1186"
            "legacy-edit-expression;FDN1187"
            "legacy-capture-mode;FDN1188"
            "legacy-capture-clause;FDN1189")
        list(GET legacy_mode_case 0 legacy_mode_name)
        list(GET legacy_mode_case 1 legacy_mode_code)
        add_test(
            NAME compiler.check.${legacy_mode_name}
            COMMAND ${CMAKE_COMMAND}
                -DCOMPILER=$<TARGET_FILE:foundationc>
                -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/reject/${legacy_mode_name}.fn
                -DCODE=${legacy_mode_code}
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-reject.cmake
        )
    endforeach()
    add_test(
        NAME compiler.check.unterminated-block-comment
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/reject/unterminated-block-comment.fn
            -DCODE=FDN0006
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-reject.cmake
    )
    add_test(
        NAME compiler.check.missing
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/reject/does-not-exist.fn
            -DCODE=FDN3001
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-reject.cmake
    )
    add_test(
        NAME compiler.check.type-mismatch
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/reject/type-mismatch.fn
            -DCODE=FDN2011
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-reject.cmake
    )
    add_test(
        NAME compiler.run.typed-attributes
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/typed-attributes.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/typed-attributes.out
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    add_test(
        NAME compiler.emit.typed-attributes-metadata
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/typed-attributes.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/typed-attributes.metadata.json
            -DFIRST=${CMAKE_CURRENT_BINARY_DIR}/typed-attributes-first.json
            -DSECOND=${CMAKE_CURRENT_BINARY_DIR}/typed-attributes-second.json
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-metadata.cmake
    )
    foreach(attribute_case IN ITEMS
            "attribute-unknown;FDN2152"
            "attribute-wrong-target;FDN2153"
            "attribute-duplicate;FDN2154"
            "attribute-positional-after-named;FDN2155"
            "attribute-unknown-argument;FDN2156"
            "attribute-extra-argument;FDN2156"
            "attribute-duplicate-argument;FDN2157"
            "attribute-missing-argument;FDN2158"
            "attribute-nonconstant;FDN2160"
            "attribute-unsafe-type;FDN2161"
            "attribute-metadata-cycle;FDN2162"
            "attribute-expanding-cycle;FDN2162"
            "attribute-reserved-target;FDN2150"
            "attribute-duplicate-schema;FDN2151"
            "attribute-target-member;FDN1146"
            "attribute-type-mismatch;FDN2011"
            "attribute-operation;FDN2553")
        list(GET attribute_case 0 attribute_name)
        list(GET attribute_case 1 attribute_code)
        add_test(
            NAME compiler.check.${attribute_name}
            COMMAND ${CMAKE_COMMAND}
                -DCOMPILER=$<TARGET_FILE:foundationc>
                -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/reject/${attribute_name}.fn
                -DCODE=${attribute_code}
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-reject.cmake
        )
    endforeach()
    add_test(
        NAME compiler.run.typed-control
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/typed-control.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/typed-control.out
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    add_test(
        NAME compiler.run.main-arguments
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/main-arguments.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/main-arguments.out
            "-DPROGRAM_ARGS=alpha;two words"
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    add_test(
        NAME compiler.run.main-arguments-allocations
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DC_COMPILER=${CMAKE_C_COMPILER}
            -DC_COMPILER_ID=${CMAKE_C_COMPILER_ID}
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/main-arguments.fn
            -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/main-arguments.c
            -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/main-arguments
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/main-arguments.out
            -DRUNTIME_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/runtime.c
            -DRUNTIME_INCLUDE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/include
            "-DPROGRAM_ARGS=alpha;two words"
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-allocations.cmake
    )
    add_test(
        NAME compiler.run.platform-current
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/platform-current.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/platform-current.out
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    add_test(
        NAME compiler.run.platform-current-allocations
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DC_COMPILER=${CMAKE_C_COMPILER}
            -DC_COMPILER_ID=${CMAKE_C_COMPILER_ID}
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/platform-current.fn
            -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/platform-current.c
            -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/platform-current
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/platform-current.out
            -DRUNTIME_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/runtime.c
            -DRUNTIME_INCLUDE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/include
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-allocations.cmake
    )
    add_test(
        NAME compiler.check.target-unknown
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/reject/target-unknown.fn
            -DCODE=FDN1142
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-reject.cmake
    )
    add_test(
        NAME compiler.check.target-duplicate
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/reject/target-duplicate.fn
            -DCODE=FDN1144
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-reject.cmake
    )
    set(FOUNDATION_FREESTANDING_REJECTS ${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/freestanding-reject)
    foreach(freestanding_case IN ITEMS
            "task-declaration;FDN2186"
            "spawn;FDN2186"
            "channel-construction;FDN2187"
            "channel-send;FDN2187"
            "select;FDN2187"
            "blocking-import;FDN2188"
            "callback-import;FDN2188"
            "retry;FDN2189"
            "import-fs;FDN3011"
            "import-concurrent;FDN3011"
            "import-collections;FDN3011"
            "main;FDN3012"
            "usize-literal;FDN2005"
            "uuid-new-v4;FDN2190")
        list(GET freestanding_case 0 freestanding_name)
        list(GET freestanding_case 1 freestanding_code)
        add_test(
            NAME compiler.check.freestanding-reject.${freestanding_name}
            COMMAND ${CMAKE_COMMAND}
                -DCOMPILER=$<TARGET_FILE:foundationc>
                -DSOURCE=${FOUNDATION_FREESTANDING_REJECTS}/${freestanding_name}.fn
                -DCODE=${freestanding_code}
                -DTARGET=freestanding
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-reject.cmake
        )
    endforeach()
    add_test(
        NAME compiler.check.freestanding-selection
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DPROJECT=${CMAKE_CURRENT_SOURCE_DIR}/tests/projects/freestanding-selection
            -DWORK=${CMAKE_CURRENT_BINARY_DIR}/freestanding-selection-test
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-freestanding-selection.cmake
    )
    # Freestanding libraries are compiled by Clang: the configured compiler when it is Clang,
    # otherwise the Clang used by the WebAssembly guest tests through --cc.
    set(FOUNDATION_FREESTANDING_CC "")
    set(FOUNDATION_FREESTANDING_CLANG_AVAILABLE OFF)
    if(CMAKE_C_COMPILER_ID STREQUAL "Clang" OR CMAKE_C_COMPILER_ID STREQUAL "AppleClang")
        set(FOUNDATION_FREESTANDING_CLANG_AVAILABLE ON)
    elseif(FOUNDATION_WASM_CLANG)
        set(FOUNDATION_FREESTANDING_CC "${FOUNDATION_WASM_CLANG}")
        set(FOUNDATION_FREESTANDING_CLANG_AVAILABLE ON)
    endif()
    find_program(FOUNDATION_LLVM_NM NAMES llvm-nm llvm-nm-21 HINTS ${LLVM_TOOLS_BINARY_DIR})
    find_program(FOUNDATION_LLVM_READELF
        NAMES llvm-readelf llvm-readelf-21
        HINTS ${LLVM_TOOLS_BINARY_DIR}
    )
    if(FOUNDATION_FREESTANDING_CLANG_AVAILABLE AND FOUNDATION_LLVM_NM)
        set(FOUNDATION_FREESTANDING_ARGUMENTS
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DCC=${FOUNDATION_FREESTANDING_CC}
            -DNM=${FOUNDATION_LLVM_NM}
            -DREADELF=${FOUNDATION_LLVM_READELF}
            -DC_COMPILER=${CMAKE_C_COMPILER}
            -DTRIPLE=${LLVM_HOST_TRIPLE}
            -DHARNESS_DIRECTORY=${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures
            -DEXECUTABLE_SUFFIX=${CMAKE_EXECUTABLE_SUFFIX}
        )
        set(FOUNDATION_FREESTANDING_LIBRARY
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/projects/freestanding-library)
        set(FOUNDATION_FREESTANDING_SILENT
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/projects/freestanding-silent)
        set(FOUNDATION_FREESTANDING_TESTS)
        foreach(backend IN ITEMS llvm c)
            add_test(
                NAME compiler.build.freestanding-symbols-${backend}
                COMMAND ${CMAKE_COMMAND} ${FOUNDATION_FREESTANDING_ARGUMENTS}
                    -DMODE=symbols -DBACKEND=${backend}
                    -DPROJECT=${FOUNDATION_FREESTANDING_LIBRARY}
                    -DWORK=${CMAKE_CURRENT_BINARY_DIR}/freestanding-symbols-${backend}
                    -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-freestanding-library.cmake
            )
            list(APPEND FOUNDATION_FREESTANDING_TESTS
                compiler.build.freestanding-symbols-${backend})
            if(NOT WIN32)
                foreach(run IN ITEMS hooks contexts panic-index)
                    add_test(
                        NAME compiler.run.freestanding-${run}-${backend}
                        COMMAND ${CMAKE_COMMAND} ${FOUNDATION_FREESTANDING_ARGUMENTS}
                            -DMODE=run -DRUN=${run} -DBACKEND=${backend}
                            -DPROJECT=${FOUNDATION_FREESTANDING_LIBRARY}
                            -DSILENT_PROJECT=${FOUNDATION_FREESTANDING_SILENT}
                            -DWORK=${CMAKE_CURRENT_BINARY_DIR}/freestanding-${run}-${backend}
                            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-freestanding-library.cmake
                    )
                    list(APPEND FOUNDATION_FREESTANDING_TESTS
                        compiler.run.freestanding-${run}-${backend})
                endforeach()
            endif()
            # The compiler emits the wasm32 object itself, so its LLVM needs the WebAssembly target.
            if(FOUNDATION_WASM_CLANG AND FOUNDATION_WASM_LINKER AND
               "WebAssembly" IN_LIST LLVM_TARGETS_TO_BUILD)
                add_test(
                    NAME compiler.build.freestanding-wasm32-${backend}
                    COMMAND ${CMAKE_COMMAND} ${FOUNDATION_FREESTANDING_ARGUMENTS}
                        -DMODE=wasm -DBACKEND=${backend}
                        -DCLANG=${FOUNDATION_WASM_CLANG}
                        -DLINKER=${FOUNDATION_WASM_LINKER}
                        -DPROJECT=${FOUNDATION_FREESTANDING_SILENT}
                        -DWORK=${CMAKE_CURRENT_BINARY_DIR}/freestanding-wasm32-${backend}
                        -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-freestanding-library.cmake
                )
                list(APPEND FOUNDATION_FREESTANDING_TESTS
                    compiler.build.freestanding-wasm32-${backend})
            endif()
        endforeach()
        find_program(FOUNDATION_NODE_EXECUTABLE NAMES node node.exe)
        if(NOT WIN32 AND FOUNDATION_NODE_EXECUTABLE AND FOUNDATION_WASM_CLANG AND
           FOUNDATION_WASM_LINKER AND "WebAssembly" IN_LIST LLVM_TARGETS_TO_BUILD)
            find_program(FOUNDATION_CHROMIUM
                NAMES google-chrome google-chrome-stable chromium chromium-browser "Google Chrome"
                PATHS "/Applications/Google Chrome.app/Contents/MacOS"
            )
            foreach(project IN ITEMS ui-window ui-letters ui-access ui-big ui-motion ui-tools
                    ui-number)
                if(project STREQUAL "ui-window")
                    set(test providers.window.page)
                    set(name window-page)
                    set(more "-DPICTURES=expected\\;used")
                elseif(project STREQUAL "ui-access")
                    set(test providers.window.page-access)
                    set(name access-page)
                    set(use window-access.mjs)
                elseif(project STREQUAL "ui-big")
                    set(test providers.window.page-big)
                    set(name big-page)
                    set(use window-big.mjs)
                elseif(project STREQUAL "ui-motion")
                    set(test providers.window.page-motion)
                    set(name motion-page)
                    set(use window-motion.mjs)
                elseif(project STREQUAL "ui-tools")
                    set(test providers.window.page-tools)
                    set(name tools-page)
                    set(use window-tools.mjs)
                elseif(project STREQUAL "ui-number")
                    set(test providers.window.page-number)
                    set(name number-page)
                    set(use window-number.mjs)
                else()
                    set(test providers.window.page-letters)
                    set(name letters-page)
                    # The browser rounds the edges of its letters in its own way.
                    set(more -DPICTURES=expected -DBLOCK=6)
                endif()
                add_test(
                    NAME ${test}
                    COMMAND ${CMAKE_COMMAND}
                        -DCOMPILER=$<TARGET_FILE:foundationc>
                        -DROOT=${CMAKE_CURRENT_SOURCE_DIR}
                        -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/projects/${project}
                        -DCLANG=${FOUNDATION_WASM_CLANG}
                        -DLINKER=${FOUNDATION_WASM_LINKER}
                        -DNODE=${FOUNDATION_NODE_EXECUTABLE}
                        -DWORK=${CMAKE_CURRENT_BINARY_DIR}/tests/${name}
                        -DPAGE_TEST=$<STREQUAL:${project},ui-window>
                        -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-window-page.cmake
                )
                set_tests_properties(${test} PROPERTIES
                    TIMEOUT 180
                    FIXTURES_SETUP foundation_${name}
                )
                if(FOUNDATION_CHROMIUM AND project MATCHES "^ui-(access|big|motion|tools|number)$")
                    add_test(
                        NAME ${test}-use
                        COMMAND ${FOUNDATION_NODE_EXECUTABLE}
                            ${CMAKE_CURRENT_SOURCE_DIR}/tests/javascript/${use}
                            ${FOUNDATION_CHROMIUM}
                            ${CMAKE_CURRENT_BINARY_DIR}/tests/${name}/page
                            $<TARGET_FILE:foundationc>
                    )
                    set_tests_properties(${test}-use PROPERTIES
                        TIMEOUT 180
                        ENVIRONMENT "FOUNDATION_SDK_ROOT=${CMAKE_CURRENT_SOURCE_DIR}"
                        FIXTURES_REQUIRED foundation_${name}
                        SKIP_RETURN_CODE 77
                    )
                elseif(FOUNDATION_CHROMIUM AND TARGET foundation_window_picture_test)
                    add_test(
                        NAME ${test}-picture
                        COMMAND ${CMAKE_COMMAND}
                            -DROOT=${CMAKE_CURRENT_SOURCE_DIR}
                            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/projects/${project}
                            -DNODE=${FOUNDATION_NODE_EXECUTABLE}
                            "-DBROWSER=${FOUNDATION_CHROMIUM}"
                            -DCOMPARE=$<TARGET_FILE:foundation_window_picture_test>
                            -DPAGE=${CMAKE_CURRENT_BINARY_DIR}/tests/${name}/page
                            -DWORK=${CMAKE_CURRENT_BINARY_DIR}/tests/${name}-picture
                            ${more}
                            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-window-page-picture.cmake
                    )
                    set_tests_properties(${test}-picture PROPERTIES
                        TIMEOUT 180
                        FIXTURES_REQUIRED foundation_${name}
                        SKIP_REGULAR_EXPRESSION "SKIPPED:"
                    )
                endif()
            endforeach()
        endif()
        set(FOUNDATION_FREESTANDING_MODES deterministic cli-reject cpu-reject)
        # The Arm and RISC-V builds need a Clang with those targets, not just the configured one.
        if(FOUNDATION_LLVM_READELF AND FOUNDATION_WASM_CLANG AND
           FOUNDATION_WASM_TARGET_RESULT EQUAL 0)
            list(APPEND FOUNDATION_FREESTANDING_MODES cpu triple-only)
        endif()
        if(NOT WIN32)
            list(APPEND FOUNDATION_FREESTANDING_MODES cc)
            foreach(run IN ITEMS panic-allocation panic-return)
                add_test(
                    NAME compiler.run.freestanding-${run}
                    COMMAND ${CMAKE_COMMAND} ${FOUNDATION_FREESTANDING_ARGUMENTS}
                        -DMODE=run -DRUN=${run}
                        -DPROJECT=${FOUNDATION_FREESTANDING_LIBRARY}
                        -DWORK=${CMAKE_CURRENT_BINARY_DIR}/freestanding-${run}
                        -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-freestanding-library.cmake
                )
                list(APPEND FOUNDATION_FREESTANDING_TESTS compiler.run.freestanding-${run})
            endforeach()
        endif()
        foreach(mode IN LISTS FOUNDATION_FREESTANDING_MODES)
            add_test(
                NAME compiler.build.freestanding-${mode}
                COMMAND ${CMAKE_COMMAND} ${FOUNDATION_FREESTANDING_ARGUMENTS}
                    -DMODE=${mode}
                    -DCLANG=${FOUNDATION_WASM_CLANG}
                    -DPROJECT=${FOUNDATION_FREESTANDING_LIBRARY}
                    -DWORK=${CMAKE_CURRENT_BINARY_DIR}/freestanding-${mode}
                    -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-freestanding-library.cmake
            )
            list(APPEND FOUNDATION_FREESTANDING_TESTS compiler.build.freestanding-${mode})
        endforeach()
        set_tests_properties(${FOUNDATION_FREESTANDING_TESTS}
            PROPERTIES TIMEOUT ${FOUNDATION_COMPILE_RUN_TIMEOUT})
    endif()
    if(FOUNDATION_CROSS_TESTS)
        foreach(backend IN ITEMS llvm c)
            add_test(
                NAME compiler.build.cross-aarch64-${backend}
                COMMAND ${CMAKE_COMMAND} -E env "FOUNDATION_CLANG=${FOUNDATION_SELFHOST_CLANG}"
                    ${CMAKE_COMMAND}
                    -DCOMPILER=$<TARGET_FILE:foundationc>
                    -DPROJECT=${CMAKE_CURRENT_SOURCE_DIR}/tests/projects/cross-target
                    -DWORK=${CMAKE_CURRENT_BINARY_DIR}/cross-aarch64-${backend}
                    -DBACKEND=${backend}
                    -DHOST_TRIPLE=${LLVM_HOST_TRIPLE}
                    -DCROSS_TRIPLE=aarch64-unknown-linux-gnu
                    -DCROSS_MACHINE=b700
                    -DSYSROOT=${FOUNDATION_CROSS_TEST_SYSROOT}
                    -DQEMU=${FOUNDATION_QEMU_AARCH64}
                    -DQEMU_PREFIX=${FOUNDATION_QEMU_AARCH64_PREFIX}
                    -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-cross-target.cmake
            )
            set_tests_properties(compiler.build.cross-aarch64-${backend}
                PROPERTIES TIMEOUT ${FOUNDATION_COMPILE_RUN_TIMEOUT})
        endforeach()
    endif()
    add_test(
        NAME compiler.run.environment
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/environment.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/environment.out
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    set_tests_properties(compiler.run.environment PROPERTIES
        ENVIRONMENT "FOUNDATION_ENV_TEST=foundation env value"
    )
    add_test(
        NAME compiler.run.environment-allocations
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DC_COMPILER=${CMAKE_C_COMPILER}
            -DC_COMPILER_ID=${CMAKE_C_COMPILER_ID}
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/environment.fn
            -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/environment.c
            -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/environment
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/environment.out
            -DRUNTIME_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/runtime.c
            -DRUNTIME_INCLUDE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/include
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-allocations.cmake
    )
    set_tests_properties(compiler.run.environment-allocations PROPERTIES
        ENVIRONMENT "FOUNDATION_ENV_TEST=foundation env value"
    )
    add_test(
        NAME compiler.run.system-info
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/system-info.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/system-info.out
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    add_test(
        NAME compiler.run.system-info-allocations
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DC_COMPILER=${CMAKE_C_COMPILER}
            -DC_COMPILER_ID=${CMAKE_C_COMPILER_ID}
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/system-info.fn
            -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/system-info.c
            -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/system-info
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/system-info.out
            -DRUNTIME_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/runtime.c
            -DRUNTIME_INCLUDE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/include
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-allocations.cmake
    )
    add_test(
        NAME compiler.run.text-path
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/text-path.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/text-path.out
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    add_test(
        NAME compiler.run.bytes-crypto
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/bytes-crypto.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/bytes-crypto.out
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    add_test(
        NAME compiler.run.bytes-crypto-allocations
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DC_COMPILER=${CMAKE_C_COMPILER}
            -DC_COMPILER_ID=${CMAKE_C_COMPILER_ID}
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/bytes-crypto.fn
            -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/bytes-crypto.c
            -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/bytes-crypto
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/bytes-crypto.out
            -DRUNTIME_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/runtime.c
            -DRUNTIME_CRYPTO_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/crypto.c
            -DRUNTIME_INCLUDE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/include
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-allocations.cmake
    )
    set(cpio_security_program_args "")
    if(NOT WIN32)
        set(cpio_security_root "${CMAKE_CURRENT_BINARY_DIR}/cpio-security")
        set(cpio_symlink_source "${cpio_security_root}/source")
        set(cpio_symlink_destination "${cpio_security_root}/destination")
        set(cpio_symlink_outside "${cpio_security_root}/outside")
        file(REMOVE_RECURSE "${cpio_security_root}")
        file(MAKE_DIRECTORY
            "${cpio_symlink_source}"
            "${cpio_symlink_destination}"
            "${cpio_symlink_outside}"
        )
        file(CREATE_LINK "${cpio_symlink_outside}"
            "${cpio_symlink_source}/link" SYMBOLIC
            RESULT cpio_source_link_result
        )
        file(CREATE_LINK "${cpio_symlink_outside}"
            "${cpio_symlink_destination}/link" SYMBOLIC
            RESULT cpio_destination_link_result
        )
        if(NOT cpio_source_link_result EQUAL 0 OR
           NOT cpio_destination_link_result EQUAL 0)
            message(FATAL_ERROR "cannot create CPIO security fixtures")
        endif()
        set(cpio_security_program_args
            ";${cpio_symlink_source};${cpio_symlink_destination}"
        )
    endif()
    add_test(
        NAME compiler.run.cpio
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/cpio.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/cpio.out
            "-DPROGRAM_ARGS=${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/fs;${CMAKE_CURRENT_BINARY_DIR}/cpio-output${cpio_security_program_args}"
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    add_test(
        NAME compiler.run.cpio-allocations
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DC_COMPILER=${CMAKE_C_COMPILER}
            -DC_COMPILER_ID=${CMAKE_C_COMPILER_ID}
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/cpio.fn
            -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/cpio.c
            -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/cpio
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/cpio.out
            -DRUNTIME_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/runtime.c
            -DRUNTIME_CRYPTO_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/crypto.c
            -DRUNTIME_INCLUDE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/include
            "-DPROGRAM_ARGS=${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/fs;${CMAKE_CURRENT_BINARY_DIR}/cpio-output-allocations${cpio_security_program_args}"
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-allocations.cmake
    )
    add_test(
        NAME compiler.run.fs-tree
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/fs-tree.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/fs-tree.out
            "-DPROGRAM_ARGS=${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/fs;${CMAKE_CURRENT_BINARY_DIR}/fs-tree-output"
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    add_test(
        NAME compiler.run.fs-tree-allocations
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DC_COMPILER=${CMAKE_C_COMPILER}
            -DC_COMPILER_ID=${CMAKE_C_COMPILER_ID}
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/fs-tree.fn
            -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/fs-tree.c
            -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/fs-tree
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/fs-tree.out
            -DRUNTIME_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/runtime.c
            -DRUNTIME_CRYPTO_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/crypto.c
            -DRUNTIME_INCLUDE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/include
            "-DPROGRAM_ARGS=${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/fs;${CMAKE_CURRENT_BINARY_DIR}/fs-tree-output-allocations"
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-allocations.cmake
    )
    file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/secrets-store")
    add_test(
        NAME compiler.run.secrets
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/secrets.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/secrets.out
            -DPROGRAM_ARGS=${CMAKE_CURRENT_BINARY_DIR}/secrets-store
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    set_tests_properties(compiler.run.secrets PROPERTIES
        ENVIRONMENT "FOUNDATION_SECRET_TEST=environment-value")
    add_test(
        NAME compiler.run.secrets-allocations
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DC_COMPILER=${CMAKE_C_COMPILER}
            -DC_COMPILER_ID=${CMAKE_C_COMPILER_ID}
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/secrets.fn
            -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/secrets.c
            -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/secrets
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/secrets.out
            -DPROGRAM_ARGS=${CMAKE_CURRENT_BINARY_DIR}/secrets-store
            -DRUNTIME_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/runtime.c
            -DRUNTIME_CRYPTO_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/crypto.c
            -DRUNTIME_TASK_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/task.c
            -DRUNTIME_CANCELLATION_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/cancellation.c
            -DRUNTIME_CHANNEL_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/channel.c
            -DRUNTIME_BLOCKING_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/blocking.c
            -DRUNTIME_INCLUDE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/include
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-allocations.cmake
    )
    set_tests_properties(compiler.run.secrets-allocations PROPERTIES
        ENVIRONMENT "FOUNDATION_SECRET_TEST=environment-value")
    add_test(
        NAME compiler.run.secrets-concurrent
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/secrets-concurrent.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/secrets-concurrent.out
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    add_test(
        NAME compiler.run.secrets-concurrent-allocations
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DC_COMPILER=${CMAKE_C_COMPILER}
            -DC_COMPILER_ID=${CMAKE_C_COMPILER_ID}
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/secrets-concurrent.fn
            -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/secrets-concurrent.c
            -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/secrets-concurrent
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/secrets-concurrent.out
            -DRUNTIME_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/runtime.c
            -DRUNTIME_CRYPTO_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/crypto.c
            -DRUNTIME_TASK_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/task.c
            -DRUNTIME_CANCELLATION_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/cancellation.c
            -DRUNTIME_CHANNEL_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/channel.c
            -DRUNTIME_POOL_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/pool.c
            -DRUNTIME_BLOCKING_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/blocking.c
            -DRUNTIME_INCLUDE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/include
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-allocations.cmake
    )
    add_test(
        NAME compiler.run.auth-hs256
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/auth-hs256.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/auth-hs256.out
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    add_test(
        NAME compiler.run.auth-hs256-allocations
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DC_COMPILER=${CMAKE_C_COMPILER}
            -DC_COMPILER_ID=${CMAKE_C_COMPILER_ID}
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/auth-hs256.fn
            -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/auth-hs256.c
            -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/auth-hs256
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/auth-hs256.out
            -DRUNTIME_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/runtime.c
            -DRUNTIME_CRYPTO_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/crypto.c
            -DRUNTIME_INCLUDE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/include
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-allocations.cmake
    )
    add_test(
        NAME compiler.run.auth-web
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/auth-web.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/auth-web.out
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    add_test(
        NAME compiler.run.auth-web-allocations
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DC_COMPILER=${CMAKE_C_COMPILER}
            -DC_COMPILER_ID=${CMAKE_C_COMPILER_ID}
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/auth-web.fn
            -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/auth-web.c
            -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/auth-web
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/auth-web.out
            -DRUNTIME_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/runtime.c
            -DRUNTIME_CRYPTO_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/crypto.c
            -DRUNTIME_INCLUDE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/include
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-allocations.cmake
    )
    add_test(
        NAME compiler.run.text-path-allocations
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DC_COMPILER=${CMAKE_C_COMPILER}
            -DC_COMPILER_ID=${CMAKE_C_COMPILER_ID}
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/text-path.fn
            -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/text-path.c
            -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/text-path
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/text-path.out
            -DRUNTIME_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/runtime.c
            -DRUNTIME_INCLUDE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/include
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-allocations.cmake
    )
    add_test(
        NAME compiler.run.text-builder-format
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/text-builder-format.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/text-builder-format.out
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    add_test(
        NAME compiler.run.text-builder-format-allocations
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DC_COMPILER=${CMAKE_C_COMPILER}
            -DC_COMPILER_ID=${CMAKE_C_COMPILER_ID}
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/text-builder-format.fn
            -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/text-builder-format.c
            -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/text-builder-format
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/text-builder-format.out
            -DRUNTIME_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/runtime.c
            -DRUNTIME_INCLUDE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/include
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-allocations.cmake
    )
    add_test(
        NAME compiler.run.pattern
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/pattern.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/pattern.out
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    add_test(
        NAME compiler.run.pattern-allocations
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DC_COMPILER=${CMAKE_C_COMPILER}
            -DC_COMPILER_ID=${CMAKE_C_COMPILER_ID}
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/pattern.fn
            -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/pattern.c
            -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/pattern
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/pattern.out
            -DRUNTIME_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/runtime.c
            -DRUNTIME_INCLUDE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/include
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-allocations.cmake
    )
    add_test(
        NAME compiler.run.json-values
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/json-values.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/json-values.out
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    add_test(
        NAME compiler.run.json-values-allocations
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DC_COMPILER=${CMAKE_C_COMPILER}
            -DC_COMPILER_ID=${CMAKE_C_COMPILER_ID}
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/json-values.fn
            -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/json-values.c
            -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/json-values
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/json-values.out
            -DRUNTIME_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/runtime.c
            -DRUNTIME_INCLUDE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/include
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-allocations.cmake
    )
    add_test(
        NAME compiler.run.loop-stack-slots
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/loop-stack-slots.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/loop-stack-slots.out
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    add_test(
        NAME compiler.run.json-limits
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/json-limits.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/json-limits.out
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    add_test(
        NAME compiler.run.json-limits-allocations
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DC_COMPILER=${CMAKE_C_COMPILER}
            -DC_COMPILER_ID=${CMAKE_C_COMPILER_ID}
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/json-limits.fn
            -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/json-limits.c
            -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/json-limits
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/json-limits.out
            -DRUNTIME_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/runtime.c
            -DRUNTIME_INCLUDE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/include
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-allocations.cmake
    )
    add_test(
        NAME compiler.run.json-stringify
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/json-stringify.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/json-stringify.out
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    add_test(
        NAME compiler.run.json-stringify-allocations
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DC_COMPILER=${CMAKE_C_COMPILER}
            -DC_COMPILER_ID=${CMAKE_C_COMPILER_ID}
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/json-stringify.fn
            -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/json-stringify.c
            -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/json-stringify
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/json-stringify.out
            -DRUNTIME_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/runtime.c
            -DRUNTIME_INCLUDE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/include
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-allocations.cmake
    )
    add_test(
        NAME compiler.run.serializer
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/serializer.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/serializer.out
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    add_test(
        NAME compiler.run.serializer-allocations
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DC_COMPILER=${CMAKE_C_COMPILER}
            -DC_COMPILER_ID=${CMAKE_C_COMPILER_ID}
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/serializer.fn
            -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/serializer.c
            -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/serializer
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/serializer.out
            -DRUNTIME_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/runtime.c
            -DRUNTIME_PARSE_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/parse.c
            -DRUNTIME_INCLUDE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/include
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-allocations.cmake
    )
    add_test(
        NAME compiler.run.example-serializer
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/examples/serializer
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/examples/serializer/expected.out
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    add_test(
        NAME compiler.run.example-serializer-allocations
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DC_COMPILER=${CMAKE_C_COMPILER}
            -DC_COMPILER_ID=${CMAKE_C_COMPILER_ID}
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/examples/serializer
            -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/example-serializer.c
            -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/example-serializer
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/examples/serializer/expected.out
            -DRUNTIME_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/runtime.c
            -DRUNTIME_PARSE_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/parse.c
            -DRUNTIME_INCLUDE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/include
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-allocations.cmake
    )
    add_test(
        NAME compiler.run.parse-values
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/parse-values.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/parse-values.out
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    add_test(
        NAME compiler.run.uuid-values
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/uuid-values.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/uuid-values.out
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    add_test(
        NAME compiler.run.uuid-values-allocations
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DC_COMPILER=${CMAKE_C_COMPILER}
            -DC_COMPILER_ID=${CMAKE_C_COMPILER_ID}
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/uuid-values.fn
            -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/uuid-values.c
            -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/uuid-values
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/uuid-values.out
            -DRUNTIME_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/runtime.c
            -DRUNTIME_INCLUDE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/include
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-allocations.cmake
    )
    add_test(
        NAME compiler.run.parse-values-allocations
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DC_COMPILER=${CMAKE_C_COMPILER}
            -DC_COMPILER_ID=${CMAKE_C_COMPILER_ID}
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/parse-values.fn
            -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/parse-values.c
            -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/parse-values
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/parse-values.out
            -DRUNTIME_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/runtime.c
            -DRUNTIME_PARSE_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/parse.c
            -DRUNTIME_INCLUDE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/include
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-allocations.cmake
    )
    add_test(
        NAME compiler.run.field-borrows
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/field-borrows.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/field-borrows.out
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    add_test(
        NAME compiler.run.field-borrows-allocations
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DC_COMPILER=${CMAKE_C_COMPILER}
            -DC_COMPILER_ID=${CMAKE_C_COMPILER_ID}
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/field-borrows.fn
            -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/field-borrows.c
            -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/field-borrows
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/field-borrows.out
            -DRUNTIME_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/runtime.c
            -DRUNTIME_INCLUDE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/include
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-allocations.cmake
    )
    add_test(
        NAME compiler.check.conflicting-field-borrow
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/reject/conflicting-field-borrow.fn
            -DCODE=FDN2073
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-reject.cmake
    )
    add_test(
        NAME compiler.run.filesystem-lines
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/filesystem-lines.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/filesystem-lines.out
            "-DPROGRAM_ARGS=${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/fs/lines.jsonl"
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    add_test(
        NAME compiler.run.filesystem-lines-allocations
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DC_COMPILER=${CMAKE_C_COMPILER}
            -DC_COMPILER_ID=${CMAKE_C_COMPILER_ID}
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/filesystem-lines.fn
            -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/filesystem-lines.c
            -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/filesystem-lines
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/filesystem-lines.out
            -DRUNTIME_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/runtime.c
            -DRUNTIME_INCLUDE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/include
            "-DPROGRAM_ARGS=${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/fs/lines.jsonl"
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-allocations.cmake
    )
    add_test(
        NAME compiler.run.filesystem-read-text
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/filesystem-read-text.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/filesystem-read-text.out
            "-DPROGRAM_ARGS=${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/fs/lines.jsonl"
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    add_test(
        NAME compiler.run.filesystem-read-text-allocations
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DC_COMPILER=${CMAKE_C_COMPILER}
            -DC_COMPILER_ID=${CMAKE_C_COMPILER_ID}
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/filesystem-read-text.fn
            -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/filesystem-read-text.c
            -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/filesystem-read-text
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/filesystem-read-text.out
            -DRUNTIME_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/runtime.c
            -DRUNTIME_TASK_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/task.c
            -DRUNTIME_CANCELLATION_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/cancellation.c
            -DRUNTIME_BLOCKING_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/blocking.c
            -DRUNTIME_INCLUDE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/include
            "-DPROGRAM_ARGS=${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/fs/lines.jsonl"
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-allocations.cmake
    )
    add_test(
        NAME compiler.run.network-abort
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/network-abort.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/network-abort.out
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    add_test(
        NAME compiler.run.network-tcp
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/network-tcp.fn
            -DNATIVE=${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/net_server.c
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/network-tcp.out
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-native-single.cmake
    )
    add_test(
        NAME compiler.run.network-tcp-allocations
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DC_COMPILER=${CMAKE_C_COMPILER}
            -DC_COMPILER_ID=${CMAKE_C_COMPILER_ID}
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/network-tcp.fn
            -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/network-tcp.c
            -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/network-tcp
            -DNATIVE=${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/net_server.c
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/network-tcp.out
            -DRUNTIME_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/runtime.c
            -DRUNTIME_CRYPTO_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/crypto.c
            -DRUNTIME_FS_HOST_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/fs_host.c
            -DRUNTIME_TASK_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/task.c
            -DRUNTIME_CANCELLATION_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/cancellation.c
            -DRUNTIME_BLOCKING_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/blocking.c
            -DRUNTIME_REACTOR_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/reactor.c
            -DRUNTIME_NET_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/net.c
            -DRUNTIME_INCLUDE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/include
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-allocations.cmake
    )
    add_test(
        NAME compiler.run.network-datagram.llvm
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/network-datagram.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/network-datagram.out
            -DBACKEND=llvm
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    add_test(
        NAME compiler.run.network-datagram.c
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/network-datagram.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/network-datagram.out
            -DBACKEND=c
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    add_test(
        NAME compiler.run.datagram-halves.llvm
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/datagram-halves.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/datagram-halves.out
            -DBACKEND=llvm
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    add_test(
        NAME compiler.run.datagram-halves.c
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/datagram-halves.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/datagram-halves.out
            -DBACKEND=c
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    add_test(
        NAME compiler.run.web-server
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/web-server.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/web-server.out
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    add_test(
        NAME compiler.run.web-server-allocations
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DC_COMPILER=${CMAKE_C_COMPILER}
            -DC_COMPILER_ID=${CMAKE_C_COMPILER_ID}
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/web-server.fn
            -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/web-server.c
            -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/web-server
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/web-server.out
            -DRUNTIME_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/runtime.c
            -DRUNTIME_CRYPTO_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/crypto.c
            -DRUNTIME_TASK_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/task.c
            -DRUNTIME_CANCELLATION_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/cancellation.c
            -DRUNTIME_CHANNEL_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/channel.c
            -DRUNTIME_BLOCKING_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/blocking.c
            -DRUNTIME_REACTOR_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/reactor.c
            -DRUNTIME_NET_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/net.c
            -DRUNTIME_INCLUDE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/include
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-allocations.cmake
    )
    add_test(
        NAME compiler.run.web-cors
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/web-cors.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/web-cors.out
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    add_test(
        NAME compiler.run.web-cors-allocations
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DC_COMPILER=${CMAKE_C_COMPILER}
            -DC_COMPILER_ID=${CMAKE_C_COMPILER_ID}
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/web-cors.fn
            -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/web-cors.c
            -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/web-cors
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/web-cors.out
            -DRUNTIME_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/runtime.c
            -DRUNTIME_CRYPTO_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/crypto.c
            -DRUNTIME_TASK_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/task.c
            -DRUNTIME_CANCELLATION_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/cancellation.c
            -DRUNTIME_BLOCKING_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/blocking.c
            -DRUNTIME_REACTOR_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/reactor.c
            -DRUNTIME_NET_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/net.c
            -DRUNTIME_INCLUDE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/include
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-allocations.cmake
    )
    add_test(
        NAME compiler.run.web-routing
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/web-routing.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/web-routing.out
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    add_test(
        NAME compiler.run.web-routing-allocations
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DC_COMPILER=${CMAKE_C_COMPILER}
            -DC_COMPILER_ID=${CMAKE_C_COMPILER_ID}
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/web-routing.fn
            -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/web-routing.c
            -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/web-routing
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/web-routing.out
            -DRUNTIME_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/runtime.c
            -DRUNTIME_CRYPTO_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/crypto.c
            -DRUNTIME_TASK_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/task.c
            -DRUNTIME_CANCELLATION_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/cancellation.c
            -DRUNTIME_BLOCKING_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/blocking.c
            -DRUNTIME_REACTOR_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/reactor.c
            -DRUNTIME_NET_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/net.c
            -DRUNTIME_INCLUDE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/include
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-allocations.cmake
    )
    add_test(
        NAME compiler.run.web-middleware
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/web-middleware.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/web-middleware.out
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    add_test(
        NAME compiler.run.web-compression
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/web-compression.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/web-compression.out
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    add_test(
        NAME compiler.run.web-middleware-allocations
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DC_COMPILER=${CMAKE_C_COMPILER}
            -DC_COMPILER_ID=${CMAKE_C_COMPILER_ID}
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/web-middleware.fn
            -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/web-middleware.c
            -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/web-middleware
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/web-middleware.out
            -DRUNTIME_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/runtime.c
            -DRUNTIME_CRYPTO_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/crypto.c
            -DRUNTIME_TASK_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/task.c
            -DRUNTIME_CANCELLATION_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/cancellation.c
            -DRUNTIME_BLOCKING_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/blocking.c
            -DRUNTIME_REACTOR_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/reactor.c
            -DRUNTIME_NET_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/net.c
            -DRUNTIME_INCLUDE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/include
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-allocations.cmake
    )
    add_test(
        NAME compiler.run.application-host-web-activation-allocations
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DC_COMPILER=${CMAKE_C_COMPILER}
            -DC_COMPILER_ID=${CMAKE_C_COMPILER_ID}
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/projects/application-host-web-activation
            -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/application-host-web-activation.c
            -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/application-host-web-activation-allocations
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/projects/application-host-web-activation/expected.out
            -DRUNTIME_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/runtime.c
            -DRUNTIME_CRYPTO_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/crypto.c
            -DRUNTIME_TASK_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/task.c
            -DRUNTIME_CANCELLATION_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/cancellation.c
            -DRUNTIME_BLOCKING_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/blocking.c
            -DRUNTIME_REACTOR_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/reactor.c
            -DRUNTIME_NET_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/net.c
            -DRUNTIME_INCLUDE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/include
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-allocations.cmake
    )
    add_test(
        NAME compiler.run.web-protocol-errors
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/web-protocol-errors.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/web-protocol-errors.out
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    add_test(
        NAME compiler.run.web-protocol-errors-allocations
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DC_COMPILER=${CMAKE_C_COMPILER}
            -DC_COMPILER_ID=${CMAKE_C_COMPILER_ID}
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/web-protocol-errors.fn
            -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/web-protocol-errors.c
            -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/web-protocol-errors
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/web-protocol-errors.out
            -DRUNTIME_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/runtime.c
            -DRUNTIME_CRYPTO_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/crypto.c
            -DRUNTIME_TASK_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/task.c
            -DRUNTIME_CANCELLATION_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/cancellation.c
            -DRUNTIME_BLOCKING_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/blocking.c
            -DRUNTIME_REACTOR_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/reactor.c
            -DRUNTIME_NET_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/net.c
            -DRUNTIME_INCLUDE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/include
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-allocations.cmake
    )
    add_test(
        NAME compiler.run.filesystem-directory
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/filesystem-directory.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/filesystem-directory.out
            "-DPROGRAM_ARGS=${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/fs"
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    add_test(
        NAME compiler.run.filesystem-directory-allocations
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DC_COMPILER=${CMAKE_C_COMPILER}
            -DC_COMPILER_ID=${CMAKE_C_COMPILER_ID}
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/filesystem-directory.fn
            -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/filesystem-directory.c
            -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/filesystem-directory
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/filesystem-directory.out
            -DRUNTIME_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/runtime.c
            -DRUNTIME_INCLUDE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/include
            "-DPROGRAM_ARGS=${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/fs"
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-allocations.cmake
    )
    add_test(
        NAME compiler.run.time-filesystem
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/time-filesystem.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/time-filesystem.out
            "-DPROGRAM_ARGS=${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/fs/lines.jsonl"
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    add_test(
        NAME compiler.run.time-filesystem-allocations
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DC_COMPILER=${CMAKE_C_COMPILER}
            -DC_COMPILER_ID=${CMAKE_C_COMPILER_ID}
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/time-filesystem.fn
            -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/time-filesystem.c
            -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/time-filesystem
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/time-filesystem.out
            -DRUNTIME_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/runtime.c
            -DRUNTIME_INCLUDE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/include
            "-DPROGRAM_ARGS=${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/fs/lines.jsonl"
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-allocations.cmake
    )
    add_test(
        NAME compiler.check.main-arguments
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/reject/main-arguments.fn
            -DCODE=FDN2007
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-reject.cmake
    )
    add_test(
        NAME compiler.check.len-invalid
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/reject/len-invalid.fn
            -DCODE=FDN2011
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-reject.cmake
    )
    add_test(
        NAME compiler.run.language-tour
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/examples/language-tour/src/main.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/examples/language-tour/expected.out
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    add_test(
        NAME compiler.run.packages
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/examples/packages
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/examples/packages/expected.out
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    add_test(
        NAME compiler.run.typed-attributes-project
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/projects/typed-attributes
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/projects/typed-attributes/expected.out
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    add_test(
        NAME compiler.emit.typed-attributes-project-metadata
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/projects/typed-attributes
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/projects/typed-attributes/expected.metadata.json
            -DFIRST=${CMAKE_CURRENT_BINARY_DIR}/typed-attributes-project-first.json
            -DSECOND=${CMAKE_CURRENT_BINARY_DIR}/typed-attributes-project-second.json
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-metadata.cmake
    )
    add_test(
        NAME compiler.check.typed-attributes-private
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/projects/typed-attributes-private
            -DCODE=FDN3008
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-reject.cmake
    )
    add_test(
        NAME compiler.emit.packages-deterministic
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/examples/packages
            -DFIRST=${CMAKE_CURRENT_BINARY_DIR}/packages-first.c
            -DSECOND=${CMAKE_CURRENT_BINARY_DIR}/packages-second.c
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-deterministic.cmake
    )
    add_test(
        NAME compiler.emit.package-source-order
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/projects/order
            -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/package-order.c
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-project-order.cmake
    )
    add_test(
        NAME compiler.run.package-panic-trace
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/projects/panic
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-project-panic.cmake
    )
    add_test(
        NAME compiler.run.contract-panic-trace
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/projects/contract-panic
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-contract-panic.cmake
    )
    add_test(
        NAME compiler.run.contract-default-panic-trace
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/projects/contract-default-panic
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-contract-default-panic.cmake
    )
    add_test(
        NAME compiler.reject.package-hint
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DWORK=${CMAKE_CURRENT_BINARY_DIR}/package-hint-test
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-package-hint.cmake
    )
    set_tests_properties(compiler.reject.package-hint PROPERTIES
        ENVIRONMENT "FOUNDATION_SDK_ROOT=${CMAKE_CURRENT_SOURCE_DIR}")
    foreach(project_case IN ITEMS
            "empty;FDN3002"
            "missing-package;FDN3003"
            "malformed-package;FDN1090"
            "malformed-import;FDN1091"
            "missing-import;FDN3005"
            "duplicate-import;FDN3004"
            "duplicate-alias;FDN3004"
            "cycle;FDN3006"
            "private;FDN3008"
            "private-function-value;FDN3008"
            "private-members;FDN3008"
            "private-method;FDN3008"
            "private-associated-function;FDN3008"
            "private-contract-method;FDN3008"
            "unknown-declaration;FDN3009"
            "alias-shadow;FDN3004"
            "alias-match-shadow;FDN3004"
            "multiple-main;FDN3010"
            "duplicate-symbol;FDN2001"
            "duplicate-type;FDN2020")
        list(GET project_case 0 project_name)
        list(GET project_case 1 project_code)
        add_test(
            NAME compiler.check.project-${project_name}
            COMMAND ${CMAKE_COMMAND}
                -DCOMPILER=$<TARGET_FILE:foundationc>
                -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/projects/${project_name}
                -DCODE=${project_code}
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-reject.cmake
        )
    endforeach()
    add_test(
        NAME compiler.run.struct-values
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/struct-values.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/struct-values.out
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    add_test(
        NAME compiler.run.field-defaults
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/field-defaults.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/field-defaults.out
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    add_test(
        NAME compiler.run.field-defaults-allocations
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DC_COMPILER=${CMAKE_C_COMPILER}
            -DC_COMPILER_ID=${CMAKE_C_COMPILER_ID}
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/field-defaults.fn
            -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/field-defaults.c
            -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/field-defaults
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/field-defaults.out
            -DRUNTIME_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/runtime.c
            -DRUNTIME_INCLUDE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/include
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-allocations.cmake
    )
    add_test(
        NAME compiler.run.options-migration
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/options-migration.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/options-migration.out
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    add_test(
        NAME compiler.run.options-migration-allocations
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DC_COMPILER=${CMAKE_C_COMPILER}
            -DC_COMPILER_ID=${CMAKE_C_COMPILER_ID}
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/options-migration.fn
            -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/options-migration.c
            -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/options-migration
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/options-migration.out
            -DRUNTIME_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/runtime.c
            -DRUNTIME_INCLUDE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/include
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-allocations.cmake
    )
    add_test(
        NAME compiler.check.field-default-type
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/reject/field-default-type.fn
            -DCODE=FDN2011
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-reject.cmake
    )
    add_test(
        NAME compiler.check.attribute-field-default
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/reject/attribute-field-default.fn
            -DCODE=FDN2160
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-reject.cmake
    )
    add_test(
        NAME compiler.check.struct-missing-field
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/reject/struct-missing-field.fn
            -DCODE=FDN2027
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-reject.cmake
    )
    add_test(
        NAME compiler.run.enum-match
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/enum-match.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/enum-match.out
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    add_test(
        NAME compiler.run.enum-cases-not-made
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/enum-cases-not-made.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/enum-cases-not-made.out
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    add_test(
        NAME compiler.emit-llvm.enum-cases-not-made
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DCOMMAND_NAME=emit-llvm
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/enum-cases-not-made.fn
            -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/enum-cases-not-made.ll
            "-DPATTERNS=br i1 false, label %match.arm.body;br i1 false, label %if.then"
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-emit-contains.cmake
    )
    add_test(
        NAME compiler.run.large-values-copied
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/large-values-copied.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/large-values-copied.out
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    add_test(
        NAME compiler.emit-llvm.large-values-copied
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DCOMMAND_NAME=emit-llvm
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/large-values-copied.fn
            -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/large-values-copied.ll
            "-DPATTERNS=call void @llvm.memcpy.p0.p0."
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-emit-contains.cmake
    )
    add_test(
        NAME compiler.run.match-read-parameter
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/match-read-parameter.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/match-read-parameter.out
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    add_test(
        NAME compiler.run.match-read-parameter-c
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/match-read-parameter.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/match-read-parameter.out
            -DBACKEND=c
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    add_test(
        NAME compiler.run.match-blocks
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/match-blocks.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/match-blocks.out
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    add_test(
        NAME compiler.run.match-blocks-allocations
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DC_COMPILER=${CMAKE_C_COMPILER}
            -DC_COMPILER_ID=${CMAKE_C_COMPILER_ID}
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/match-blocks.fn
            -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/match-blocks.c
            -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/match-blocks
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/match-blocks.out
            -DRUNTIME_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/runtime.c
            -DRUNTIME_INCLUDE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/include
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-allocations.cmake
    )
    add_test(
        NAME compiler.check.match-block-tail
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/reject/match-block-tail.fn
            -DCODE=FDN2011
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-reject.cmake
    )
    add_test(
        NAME compiler.run.named-enum-payloads
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/named-enum-payloads.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/named-enum-payloads.out
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    add_test(
        NAME compiler.run.named-enum-payloads-allocations
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DC_COMPILER=${CMAKE_C_COMPILER}
            -DC_COMPILER_ID=${CMAKE_C_COMPILER_ID}
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/named-enum-payloads.fn
            -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/named-enum-payloads.c
            -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/named-enum-payloads
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/named-enum-payloads.out
            -DRUNTIME_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/runtime.c
            -DRUNTIME_INCLUDE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/include
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-allocations.cmake
    )
    add_test(
        NAME compiler.run.match-guards
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/match-guards.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/match-guards.out
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    add_test(
        NAME compiler.run.match-guards-allocations
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DC_COMPILER=${CMAKE_C_COMPILER}
            -DC_COMPILER_ID=${CMAKE_C_COMPILER_ID}
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/match-guards.fn
            -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/match-guards.c
            -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/match-guards
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/match-guards.out
            -DRUNTIME_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/runtime.c
            -DRUNTIME_INCLUDE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/include
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-allocations.cmake
    )
    foreach(match_guard_reject IN ITEMS
            "match-guard-type;FDN2011"
            "match-guard-nonexhaustive;FDN2040"
            "match-guard-move;FDN2228"
            "match-wildcard-unreachable;FDN2039"
            "match-wildcard-payload;FDN2041")
        list(GET match_guard_reject 0 match_guard_name)
        list(GET match_guard_reject 1 match_guard_code)
        add_test(
            NAME compiler.check.${match_guard_name}
            COMMAND ${CMAKE_COMMAND}
                -DCOMPILER=$<TARGET_FILE:foundationc>
                -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/reject/${match_guard_name}.fn
                -DCODE=${match_guard_code}
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-reject.cmake
        )
    endforeach()
    add_test(
        NAME compiler.check.named-enum-payload-unknown
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/reject/named-enum-payload-unknown.fn
            -DCODE=FDN2206
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-reject.cmake
    )
    add_test(
        NAME compiler.check.unnamed-enum-payload-label
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/reject/unnamed-enum-payload-label.fn
            -DCODE=FDN2209
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-reject.cmake
    )
    add_test(
        NAME compiler.check.match-literal-nonexhaustive
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/reject/match-literal-nonexhaustive.fn
            -DCODE=FDN2040
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-reject.cmake
    )
    add_test(
        NAME compiler.check.match-literal-duplicate
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/reject/match-literal-duplicate.fn
            -DCODE=FDN2039
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-reject.cmake
    )
    add_test(
        NAME compiler.check.match-literal-after-binding
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/reject/match-literal-after-binding.fn
            -DCODE=FDN2039
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-reject.cmake
    )
    add_test(
        NAME compiler.check.match-literal-unsupported
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/reject/match-literal-unsupported.fn
            -DCODE=FDN2210
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-reject.cmake
    )
    add_test(
        NAME compiler.run.conditionals
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/conditionals.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/conditionals.out
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    add_test(
        NAME compiler.run.empty-tests
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/empty-tests.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/empty-tests.out
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    add_test(
        NAME compiler.check.empty-test-number
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/reject/empty-test-number.fn
            -DCODE=FDN2220
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-reject.cmake
    )
    add_test(
        NAME compiler.check.empty-test-edit-method
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/reject/empty-test-edit-method.fn
            -DCODE=FDN2220
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-reject.cmake
    )
    add_test(
        NAME compiler.check.conditional-branch-mismatch
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/reject/conditional-branch-mismatch.fn
            -DCODE=FDN2011
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-reject.cmake
    )
    add_test(
        NAME compiler.check.conditional-missing-value
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/reject/conditional-missing-value.fn
            -DCODE=FDN1178
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-reject.cmake
    )
    add_test(
        NAME compiler.check.conditional-maybe-transferred
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/reject/conditional-maybe-transferred.fn
            -DCODE=FDN2066
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-reject.cmake
    )
    add_test(
        NAME compiler.check.short-guard-multiline
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/reject/short-guard-multiline.fn
            -DCODE=FDN1173
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-reject.cmake
    )
    add_test(
        NAME compiler.run.loop-jumps
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/loop-jumps.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/loop-jumps.out
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    add_test(
        NAME compiler.check.break-outside-loop
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/reject/break-outside-loop.fn
            -DCODE=FDN2200
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-reject.cmake
    )
    add_test(
        NAME compiler.check.continue-outside-loop
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/reject/continue-outside-loop.fn
            -DCODE=FDN2200
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-reject.cmake
    )
    add_test(
        NAME compiler.check.break-value
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/reject/break-value.fn
            -DCODE=FDN1179
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-reject.cmake
    )
    add_test(
        NAME compiler.run.for-sequences
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/for-sequences.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/for-sequences.out
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    add_test(
        NAME compiler.run.for-sequences-allocations
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DC_COMPILER=${CMAKE_C_COMPILER}
            -DC_COMPILER_ID=${CMAKE_C_COMPILER_ID}
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/for-sequences.fn
            -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/for-sequences.c
            -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/for-sequences
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/for-sequences.out
            -DRUNTIME_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/runtime.c
            -DRUNTIME_TASK_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/task.c
            -DRUNTIME_CANCELLATION_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/cancellation.c
            -DRUNTIME_INCLUDE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/include
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-allocations.cmake
    )
    add_test(
        NAME compiler.run.for-iterators
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/for-iterators.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/for-iterators.out
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    add_test(
        NAME compiler.run.for-iterators-allocations
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DC_COMPILER=${CMAKE_C_COMPILER}
            -DC_COMPILER_ID=${CMAKE_C_COMPILER_ID}
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/for-iterators.fn
            -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/for-iterators.c
            -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/for-iterators
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/for-iterators.out
            -DRUNTIME_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/runtime.c
            -DRUNTIME_TASK_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/task.c
            -DRUNTIME_CANCELLATION_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/cancellation.c
            -DRUNTIME_INCLUDE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/include
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-allocations.cmake
    )
    add_test(
        NAME compiler.check.for-iterator-next
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/reject/for-iterator-next.fn
            -DCODE=FDN2204
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-reject.cmake
    )
    add_test(
        NAME compiler.check.for-iterator-edit
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/reject/for-iterator-edit.fn
            -DCODE=FDN2205
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-reject.cmake
    )
    add_test(
        NAME compiler.check.for-non-sequence
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/reject/for-non-sequence.fn
            -DCODE=FDN2201
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-reject.cmake
    )
    add_test(
        NAME compiler.check.for-edit-immutable
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/reject/for-edit-immutable.fn
            -DCODE=FDN2202
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-reject.cmake
    )
    add_test(
        NAME compiler.check.for-task-rvalue
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/reject/for-task-rvalue.fn
            -DCODE=FDN2203
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-reject.cmake
    )
    add_test(
        NAME compiler.check.for-transfer-sequence
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/reject/for-transfer-sequence.fn
            -DCODE=FDN2067
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-reject.cmake
    )
    add_test(
        NAME compiler.check.match-exhaustive
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/reject/match-non-exhaustive.fn
            -DCODE=FDN2040
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-reject.cmake
    )
    add_test(
        NAME compiler.run.generic-values
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/generic-values.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/generic-values.out
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    add_test(
        NAME compiler.run.generic-copy-callback-option
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/generic-copy-callback-option.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/generic-copy-callback-option.out
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    add_test(
        NAME compiler.run.generic-lookahead
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/generic-lookahead.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/generic-lookahead.out
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    add_test(
        NAME compiler.run.contract-constraints
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/contract-constraints.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/contract-constraints.out
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    add_test(
        NAME compiler.run.contract-constraints-c
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/contract-constraints.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/contract-constraints.out
            -DBACKEND=c
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    add_test(
        NAME compiler.run.contract-constraints-allocations
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DC_COMPILER=${CMAKE_C_COMPILER}
            -DC_COMPILER_ID=${CMAKE_C_COMPILER_ID}
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/contract-constraints.fn
            -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/contract-constraints.c
            -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/contract-constraints-allocations
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/contract-constraints.out
            -DRUNTIME_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/runtime.c
            -DRUNTIME_INCLUDE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/include
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-allocations.cmake
    )
    add_test(
        NAME compiler.emit.contract-constraints-static
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/contract-constraints.fn
            -DC_OUTPUT=${CMAKE_CURRENT_BINARY_DIR}/contract-constraints-static.c
            -DLLVM_OUTPUT=${CMAKE_CURRENT_BINARY_DIR}/contract-constraints-static.ll
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-contract-constraints.cmake
    )
    add_test(
        NAME compiler.run.contract-constraint-package
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DFIXTURE=${CMAKE_CURRENT_SOURCE_DIR}/tests/projects/contract-constraint-package
            -DWORK=${CMAKE_CURRENT_BINARY_DIR}/contract-constraint-package
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-contract-constraint-project.cmake
    )
    add_test(
        NAME compiler.check.contract-constraint-missing
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/reject/contract-constraint-missing.fn
            -DCODE=FDN2251
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-reject.cmake
    )
    add_test(
        NAME compiler.check.contract-constraint-non-contract
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/reject/contract-constraint-non-contract.fn
            -DCODE=FDN2250
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-reject.cmake
    )
    add_test(
        NAME compiler.check.contract-constraint-existential
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/reject/contract-constraint-existential.fn
            -DCODE=FDN2251
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-reject.cmake
    )
    add_test(
        NAME compiler.check.contract-constraint-own-bare
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/reject/contract-constraint-own-bare.fn
            -DCODE=FDN2103
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-reject.cmake
    )
    add_test(
        NAME compiler.check.contract-constraint-own-use-after-transfer
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/reject/contract-constraint-own-use-after-transfer.fn
            -DCODE=FDN2065
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-reject.cmake
    )
    add_test(
        NAME compiler.run.compound-assignment
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/compound-assignment.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/compound-assignment.out
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    add_test(
        NAME compiler.run.compound-assignment-c
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/compound-assignment.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/compound-assignment.out
            -DBACKEND=c
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    add_test(
        NAME compiler.run.compound-assignment-allocations
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DC_COMPILER=${CMAKE_C_COMPILER}
            -DC_COMPILER_ID=${CMAKE_C_COMPILER_ID}
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/compound-assignment.fn
            -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/compound-assignment.c
            -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/compound-assignment-allocations
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/compound-assignment.out
            -DRUNTIME_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/runtime.c
            -DRUNTIME_INCLUDE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/include
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-allocations.cmake
    )
    add_test(
        NAME compiler.check.compound-immutable
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/reject/compound-immutable.fn
            -DCODE=FDN2077
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-reject.cmake
    )
    add_test(
        NAME compiler.check.compound-string-subtract
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/reject/compound-string-subtract.fn
            -DCODE=FDN2011
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-reject.cmake
    )
    add_test(
        NAME compiler.check.compound-conflicting-access
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/reject/compound-conflicting-access.fn
            -DCODE=FDN2073
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-reject.cmake
    )
    add_test(
        NAME compiler.check.compound-string-self
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/reject/compound-string-self.fn
            -DCODE=FDN2073
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-reject.cmake
    )
    add_test(
        NAME compiler.check.compound-edit-receiver
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/reject/compound-edit-receiver.fn
            -DCODE=FDN2073
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-reject.cmake
    )
    add_test(
        NAME compiler.check.compound-transfer
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/reject/compound-transfer.fn
            -DCODE=FDN2067
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-reject.cmake
    )
    foreach(compound_failure IN ITEMS compound-overflow:overflow compound-divide-zero:division.by.zero)
        string(REPLACE ":" ";" compound_failure_parts ${compound_failure})
        list(GET compound_failure_parts 0 compound_failure_name)
        list(GET compound_failure_parts 1 compound_failure_pattern)
        add_test(
            NAME compiler.run.${compound_failure_name}
            COMMAND ${CMAKE_COMMAND}
                -DCOMPILER=$<TARGET_FILE:foundationc>
                -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/reject/${compound_failure_name}.fn
                -DPATTERN=${compound_failure_pattern}
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-fail.cmake
        )
        add_test(
            NAME compiler.run.${compound_failure_name}-c
            COMMAND ${CMAKE_COMMAND}
                -DCOMPILER=$<TARGET_FILE:foundationc>
                -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/reject/${compound_failure_name}.fn
                -DPATTERN=${compound_failure_pattern}
                -DBACKEND=c
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-fail.cmake
        )
    endforeach()
    add_test(
        NAME compiler.check.shift-operators
        COMMAND foundationc check
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/shift-operators.fn
    )
    add_test(
        NAME compiler.run.shift-operators
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/shift-operators.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/shift-operators.out
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    add_test(
        NAME compiler.run.shift-operators-c
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/shift-operators.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/shift-operators.out
            -DBACKEND=c
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    add_test(
        NAME compiler.run.shift-operators-allocations
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DC_COMPILER=${CMAKE_C_COMPILER}
            -DC_COMPILER_ID=${CMAKE_C_COMPILER_ID}
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/shift-operators.fn
            -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/shift-operators.c
            -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/shift-operators-allocations
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/shift-operators.out
            -DRUNTIME_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/runtime.c
            -DRUNTIME_INCLUDE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/include
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-allocations.cmake
    )
    add_test(
        NAME compiler.check.shift-noninteger
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/reject/shift-noninteger.fn
            -DCODE=FDN2011
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-reject.cmake
    )
    foreach(shift_failure IN ITEMS
            shift-negative-count:shift.count.out.of.range
            shift-wide-count:shift.count.out.of.range
            shift-overflow:i32.overflow)
        string(REPLACE ":" ";" shift_failure_parts ${shift_failure})
        list(GET shift_failure_parts 0 shift_failure_name)
        list(GET shift_failure_parts 1 shift_failure_pattern)
        add_test(
            NAME compiler.run.${shift_failure_name}
            COMMAND ${CMAKE_COMMAND}
                -DCOMPILER=$<TARGET_FILE:foundationc>
                -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/reject/${shift_failure_name}.fn
                -DPATTERN=${shift_failure_pattern}
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-fail.cmake
        )
        add_test(
            NAME compiler.run.${shift_failure_name}-c
            COMMAND ${CMAKE_COMMAND}
                -DCOMPILER=$<TARGET_FILE:foundationc>
                -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/reject/${shift_failure_name}.fn
                -DPATTERN=${shift_failure_pattern}
                -DBACKEND=c
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-fail.cmake
        )
    endforeach()
    add_test(
        NAME compiler.run.primitive-values
        COMMAND foundationc run
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/primitive-values.fn
    )
    add_test(
        NAME compiler.run.u64-values
        COMMAND foundationc run
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/u64-values.fn
    )
    add_test(
        NAME compiler.run.usize-values
        COMMAND foundationc run
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/usize-values.fn
    )
    add_test(
        NAME compiler.run.machine-scalars
        COMMAND foundationc run
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/machine-scalars.fn
    )
    add_test(
        NAME compiler.run.named-arguments
        COMMAND foundationc run
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/named-arguments.fn
    )
    add_test(
        NAME compiler.run.range
        COMMAND foundationc run
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/range.fn
    )
    add_test(
        NAME compiler.check.u64-negative
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/reject/u64-negative.fn
            -DCODE=FDN2005
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-reject.cmake
    )
    add_test(
        NAME compiler.check.usize-negative
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/reject/usize-negative.fn
            -DCODE=FDN2005
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-reject.cmake
    )
    add_test(
        NAME compiler.check.scalar-literal-overflow
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/reject/scalar-literal-overflow.fn
            -DCODE=FDN2005
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-reject.cmake
    )
    add_test(
        NAME compiler.check.float-remainder
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/reject/float-remainder.fn
            -DCODE=FDN2011
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-reject.cmake
    )
    add_test(
        NAME compiler.check.named-argument-unknown
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/reject/named-argument-unknown.fn
            -DCODE=FDN2206
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-reject.cmake
    )
    add_test(
        NAME compiler.check.named-argument-duplicate
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/reject/named-argument-duplicate.fn
            -DCODE=FDN2208
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-reject.cmake
    )
    add_test(
        NAME compiler.check.named-argument-positional
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/reject/named-argument-positional.fn
            -DCODE=FDN2207
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-reject.cmake
    )
    add_test(
        NAME compiler.run.ownership
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/ownership.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/ownership.out
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    foreach(edit_scalar_backend IN ITEMS llvm c)
        set(edit_scalar_backend_argument)
        if(edit_scalar_backend STREQUAL "c")
            set(edit_scalar_backend_argument -DBACKEND=c)
        endif()
        add_test(
            NAME compiler.run.edit-scalar-parameter-${edit_scalar_backend}
            COMMAND ${CMAKE_COMMAND}
                -DCOMPILER=$<TARGET_FILE:foundationc>
                -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/edit-scalar-parameter.fn
                -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/edit-scalar-parameter.out
                ${edit_scalar_backend_argument}
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
        )
    endforeach()
    add_test(
        NAME compiler.run.owned-places
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/owned-places.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/owned-places.out
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    foreach(owned_temporary_backend IN ITEMS llvm c)
        set(owned_temporary_backend_argument)
        if(owned_temporary_backend STREQUAL "c")
            set(owned_temporary_backend_argument -DBACKEND=c)
        endif()
        add_test(
            NAME compiler.run.owned-temporary-borrows-${owned_temporary_backend}
            COMMAND ${CMAKE_COMMAND}
                -DCOMPILER=$<TARGET_FILE:foundationc>
                -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/owned-temporary-borrows.fn
                -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/owned-temporary-borrows.out
                ${owned_temporary_backend_argument}
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
        )
    endforeach()
    add_test(
        NAME compiler.run.owned-temporary-borrows-allocations
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DC_COMPILER=${CMAKE_C_COMPILER}
            -DC_COMPILER_ID=${CMAKE_C_COMPILER_ID}
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/owned-temporary-borrows.fn
            -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/owned-temporary-borrows.c
            -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/owned-temporary-borrows
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/owned-temporary-borrows.out
            -DRUNTIME_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/runtime.c
            -DRUNTIME_INCLUDE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/include
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-allocations.cmake
    )
    add_test(
        NAME compiler.run.collections
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/examples/collections
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/examples/collections/expected.out
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    add_test(
        NAME compiler.run.queue-values
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/queue-values.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/queue-values.out
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    add_test(
        NAME compiler.run.queue-values-allocations
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DC_COMPILER=${CMAKE_C_COMPILER}
            -DC_COMPILER_ID=${CMAKE_C_COMPILER_ID}
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/queue-values.fn
            -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/queue-values.c
            -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/queue-values
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/queue-values.out
            -DRUNTIME_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/runtime.c
            -DRUNTIME_INCLUDE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/include
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-allocations.cmake
    )
    add_test(
        NAME compiler.check.queue-transfer
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/reject/queue-transfer.fn
            -DCODE=FDN2065
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-reject.cmake
    )
    add_test(
        NAME compiler.run.match-exits
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/match-exits.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/match-exits.out
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    add_test(
        NAME compiler.run.partial-return-panic
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/partial-return-panic.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/partial-return-panic.out
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    add_test(
        NAME compiler.run.adapters
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/adapters.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/adapters.out
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    add_test(
        NAME compiler.run.adapters-allocations
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DC_COMPILER=${CMAKE_C_COMPILER}
            -DC_COMPILER_ID=${CMAKE_C_COMPILER_ID}
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/adapters.fn
            -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/adapters.c
            -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/adapters
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/adapters.out
            -DRUNTIME_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/runtime.c
            -DRUNTIME_TASK_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/task.c
            -DRUNTIME_CANCELLATION_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/cancellation.c
            -DRUNTIME_CHANNEL_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/channel.c
            -DRUNTIME_POOL_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/pool.c
            -DRUNTIME_INCLUDE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/include
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-allocations.cmake
    )
    add_test(
        NAME compiler.emit.adapters-deterministic
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/adapters.fn
            -DFIRST=${CMAKE_CURRENT_BINARY_DIR}/adapters-first.c
            -DSECOND=${CMAKE_CURRENT_BINARY_DIR}/adapters-second.c
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-deterministic.cmake
    )
    add_test(
        NAME compiler.run.adapters-example
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/examples/adapters
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/examples/adapters/expected.out
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    add_test(
        NAME compiler.run.adapters-example-allocations
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DC_COMPILER=${CMAKE_C_COMPILER}
            -DC_COMPILER_ID=${CMAKE_C_COMPILER_ID}
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/examples/adapters
            -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/adapters-example.c
            -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/adapters-example
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/examples/adapters/expected.out
            -DRUNTIME_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/runtime.c
            -DRUNTIME_TASK_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/task.c
            -DRUNTIME_CHANNEL_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/channel.c
            -DRUNTIME_POOL_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/pool.c
            -DRUNTIME_INCLUDE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/include
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-allocations.cmake
    )
    add_test(
        NAME compiler.run.adapters-must-get
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/reject/adapters-must-get.fn
            -DPATTERN=adapters:.not.found:.missing
            -DTRACE_PATTERN=foundation.adapters.requireNamed
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-fail.cmake
    )
    add_test(
        NAME compiler.run.adapters-default
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/reject/adapters-default.fn
            -DPATTERN=adapters:.no.default.set
            -DTRACE_PATTERN=foundation.adapters.requireDefault
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-fail.cmake
    )
    add_test(
        NAME compiler.run.align
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/align.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/align.out
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    foreach(builtin_names_backend IN ITEMS llvm c)
        add_test(
            NAME compiler.run.builtin-names-declared-${builtin_names_backend}
            COMMAND ${CMAKE_COMMAND}
                -DCOMPILER=$<TARGET_FILE:foundationc>
                -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/builtin-names-declared.fn
                -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/builtin-names-declared.out
                -DBACKEND=${builtin_names_backend}
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
        )
    endforeach()
    add_test(
        NAME compiler.run.align-allocations
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DC_COMPILER=${CMAKE_C_COMPILER}
            -DC_COMPILER_ID=${CMAKE_C_COMPILER_ID}
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/align.fn
            -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/align.c
            -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/align
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/align.out
            -DRUNTIME_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/runtime.c
            -DRUNTIME_INCLUDE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/include
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-allocations.cmake
    )
    add_test(
        NAME compiler.emit.align-deterministic
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/align.fn
            -DFIRST=${CMAKE_CURRENT_BINARY_DIR}/align-first.c
            -DSECOND=${CMAKE_CURRENT_BINARY_DIR}/align-second.c
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-deterministic.cmake
    )
    add_test(
        NAME compiler.run.align-example
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/examples/alignment
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/examples/alignment/expected.out
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    add_test(
        NAME compiler.run.align-example-allocations
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DC_COMPILER=${CMAKE_C_COMPILER}
            -DC_COMPILER_ID=${CMAKE_C_COMPILER_ID}
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/examples/alignment
            -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/align-example.c
            -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/align-example
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/examples/alignment/expected.out
            -DRUNTIME_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/runtime.c
            -DRUNTIME_INCLUDE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/include
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-allocations.cmake
    )
    add_test(
        NAME compiler.run.align-invalid
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/reject/align-invalid.fn
            -DPATTERN=align:.alignment.must.be.a.power.of.two
            -DTRACE_PATTERN=std.align.UpU64
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-fail.cmake
    )
    add_test(
        NAME compiler.run.align-zero
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/reject/align-zero.fn
            -DPATTERN=align:.alignment.must.be.a.power.of.two
            -DTRACE_PATTERN=std.align.DownU64
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-fail.cmake
    )
    add_test(
        NAME compiler.run.align-overflow
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/reject/align-overflow.fn
            -DPATTERN=u8.overflow
            -DTRACE_PATTERN=std.align.UpU8
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-fail.cmake
    )
    add_test(
        NAME compiler.run.ring-values
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/ring-values.fn
            -DNATIVE=${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/ring_native.c
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/ring-values.out
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-native-single.cmake
    )
    add_test(
        NAME compiler.run.ring-values-allocations
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DC_COMPILER=${CMAKE_C_COMPILER}
            -DC_COMPILER_ID=${CMAKE_C_COMPILER_ID}
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/ring-values.fn
            -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/ring-values.c
            -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/ring-values
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/ring-values.out
            -DNATIVE=${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/ring_native.c
            -DRUNTIME_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/runtime.c
            -DRUNTIME_INCLUDE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/include
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-allocations.cmake
    )
    add_test(
        NAME compiler.check.ring-push-result
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/reject/ring-push-result.fn
            -DCODE=FDN2051
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-reject.cmake
    )
    add_test(
        NAME compiler.emit.ring-values-deterministic
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/ring-values.fn
            -DFIRST=${CMAKE_CURRENT_BINARY_DIR}/ring-values-first.c
            -DSECOND=${CMAKE_CURRENT_BINARY_DIR}/ring-values-second.c
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-deterministic.cmake
    )
    add_test(
        NAME compiler.run.caching
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/caching.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/caching.out
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    add_test(
        NAME compiler.run.caching-allocations
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DC_COMPILER=${CMAKE_C_COMPILER}
            -DC_COMPILER_ID=${CMAKE_C_COMPILER_ID}
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/caching.fn
            -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/caching.c
            -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/caching
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/caching.out
            -DRUNTIME_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/runtime.c
            -DRUNTIME_CRYPTO_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/crypto.c
            -DRUNTIME_PARSE_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/parse.c
            -DRUNTIME_TASK_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/task.c
            -DRUNTIME_CHANNEL_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/channel.c
            -DRUNTIME_POOL_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/pool.c
            -DRUNTIME_INCLUDE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/include
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-allocations.cmake
    )
    add_test(
        NAME compiler.emit.caching-deterministic
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/caching.fn
            -DFIRST=${CMAKE_CURRENT_BINARY_DIR}/caching-first.c
            -DSECOND=${CMAKE_CURRENT_BINARY_DIR}/caching-second.c
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-deterministic.cmake
    )
    add_test(
        NAME compiler.run.pooling
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/pooling.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/pooling.out
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    add_test(
        NAME compiler.run.pooling-allocations
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DC_COMPILER=${CMAKE_C_COMPILER}
            -DC_COMPILER_ID=${CMAKE_C_COMPILER_ID}
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/pooling.fn
            -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/pooling.c
            -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/pooling
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/pooling.out
            -DRUNTIME_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/runtime.c
            -DRUNTIME_TASK_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/task.c
            -DRUNTIME_CHANNEL_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/channel.c
            -DRUNTIME_POOL_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/pool.c
            -DRUNTIME_INCLUDE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/include
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-allocations.cmake
    )
    add_test(
        NAME compiler.emit.pooling-deterministic
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/pooling.fn
            -DFIRST=${CMAKE_CURRENT_BINARY_DIR}/pooling-first.c
            -DSECOND=${CMAKE_CURRENT_BINARY_DIR}/pooling-second.c
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-deterministic.cmake
    )
    add_test(
        NAME compiler.run.caching-example
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/examples/caching
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/examples/caching/expected.out
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    add_test(
        NAME compiler.run.caching-example-allocations
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DC_COMPILER=${CMAKE_C_COMPILER}
            -DC_COMPILER_ID=${CMAKE_C_COMPILER_ID}
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/examples/caching
            -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/caching-example.c
            -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/caching-example
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/examples/caching/expected.out
            -DRUNTIME_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/runtime.c
            -DRUNTIME_CRYPTO_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/crypto.c
            -DRUNTIME_PARSE_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/parse.c
            -DRUNTIME_TASK_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/task.c
            -DRUNTIME_CHANNEL_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/channel.c
            -DRUNTIME_POOL_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/pool.c
            -DRUNTIME_INCLUDE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/include
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-allocations.cmake
    )
    add_test(
        NAME compiler.run.array
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/array.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/array.out
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    add_test(
        NAME compiler.run.array-allocations
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DC_COMPILER=${CMAKE_C_COMPILER}
            -DC_COMPILER_ID=${CMAKE_C_COMPILER_ID}
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/array.fn
            -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/array.c
            -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/array
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/array.out
            -DRUNTIME_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/runtime.c
            -DRUNTIME_TASK_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/task.c
            -DRUNTIME_CHANNEL_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/channel.c
            -DRUNTIME_POOL_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/pool.c
            -DRUNTIME_INCLUDE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/include
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-allocations.cmake
    )
    add_test(
        NAME foundation.ui.session
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/ui-session.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/ui-session.out
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    add_test(
        NAME foundation.ui.frame
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/ui-frame.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/ui-frame.out
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    add_test(
        NAME foundation.ui.motion
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/ui-motion.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/ui-motion.out
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    add_test(
        NAME foundation.ui.writing
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/ui-writing.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/ui-writing.out
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    add_test(
        NAME foundation.ui.keys
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/ui-keys.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/ui-keys.out
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    foreach(part IN ITEMS long drag code spring tools number own again)
        add_test(
            NAME foundation.ui.${part}
            COMMAND ${CMAKE_COMMAND}
                -DCOMPILER=$<TARGET_FILE:foundationc>
                -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/ui-${part}.fn
                -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/ui-${part}.out
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
        )
    endforeach()
    add_test(
        NAME compiler.run.map
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/map.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/map.out
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    add_test(
        NAME compiler.run.map-allocations
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DC_COMPILER=${CMAKE_C_COMPILER}
            -DC_COMPILER_ID=${CMAKE_C_COMPILER_ID}
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/map.fn
            -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/map.c
            -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/map
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/map.out
            -DRUNTIME_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/runtime.c
            -DRUNTIME_TASK_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/task.c
            -DRUNTIME_CHANNEL_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/channel.c
            -DRUNTIME_POOL_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/pool.c
            -DRUNTIME_INCLUDE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/include
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-allocations.cmake
    )
    add_test(
        NAME compiler.run.safemap
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/safemap.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/safemap.out
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    add_test(
        NAME compiler.run.safemap-allocations
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DC_COMPILER=${CMAKE_C_COMPILER}
            -DC_COMPILER_ID=${CMAKE_C_COMPILER_ID}
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/safemap.fn
            -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/safemap.c
            -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/safemap
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/safemap.out
            -DRUNTIME_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/runtime.c
            -DRUNTIME_TASK_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/task.c
            -DRUNTIME_CHANNEL_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/channel.c
            -DRUNTIME_POOL_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/pool.c
            -DRUNTIME_INCLUDE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/include
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-allocations.cmake
    )
    add_test(
        NAME compiler.emit.safemap-deterministic
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/safemap.fn
            -DFIRST=${CMAKE_CURRENT_BINARY_DIR}/safemap-first.c
            -DSECOND=${CMAKE_CURRENT_BINARY_DIR}/safemap-second.c
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-deterministic.cmake
    )
    add_test(
        NAME compiler.run.safemap-example
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/examples/safemap
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/examples/safemap/expected.out
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    add_test(
        NAME compiler.run.safemap-example-allocations
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DC_COMPILER=${CMAKE_C_COMPILER}
            -DC_COMPILER_ID=${CMAKE_C_COMPILER_ID}
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/examples/safemap
            -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/safemap-example.c
            -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/safemap-example
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/examples/safemap/expected.out
            -DRUNTIME_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/runtime.c
            -DRUNTIME_TASK_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/task.c
            -DRUNTIME_CHANNEL_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/channel.c
            -DRUNTIME_POOL_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/pool.c
            -DRUNTIME_INCLUDE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/include
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-allocations.cmake
    )
    add_test(
        NAME compiler.run.lock
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/lock.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/lock.out
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    add_test(
        NAME compiler.run.lock-allocations
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DC_COMPILER=${CMAKE_C_COMPILER}
            -DC_COMPILER_ID=${CMAKE_C_COMPILER_ID}
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/lock.fn
            -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/lock.c
            -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/lock
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/lock.out
            -DRUNTIME_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/runtime.c
            -DRUNTIME_TASK_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/task.c
            -DRUNTIME_CHANNEL_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/channel.c
            -DRUNTIME_POOL_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/pool.c
            -DRUNTIME_INCLUDE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/include
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-allocations.cmake
    )
    add_test(
        NAME compiler.emit.lock-deterministic
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/lock.fn
            -DFIRST=${CMAKE_CURRENT_BINARY_DIR}/lock-first.c
            -DSECOND=${CMAKE_CURRENT_BINARY_DIR}/lock-second.c
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-deterministic.cmake
    )
    add_test(
        NAME compiler.run.keyed-lock-example
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/examples/keyed-lock
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/examples/keyed-lock/expected.out
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    add_test(
        NAME compiler.run.keyed-lock-example-allocations
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DC_COMPILER=${CMAKE_C_COMPILER}
            -DC_COMPILER_ID=${CMAKE_C_COMPILER_ID}
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/examples/keyed-lock
            -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/keyed-lock-example.c
            -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/keyed-lock-example
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/examples/keyed-lock/expected.out
            -DRUNTIME_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/runtime.c
            -DRUNTIME_TASK_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/task.c
            -DRUNTIME_CHANNEL_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/channel.c
            -DRUNTIME_INCLUDE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/include
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-allocations.cmake
    )
    add_test(
        NAME compiler.run.ring-buffer-example
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/examples/ring-buffer
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/examples/ring-buffer/expected.out
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    add_test(
        NAME compiler.run.ring-buffer-example-allocations
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DC_COMPILER=${CMAKE_C_COMPILER}
            -DC_COMPILER_ID=${CMAKE_C_COMPILER_ID}
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/examples/ring-buffer
            -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/ring-buffer-example.c
            -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/ring-buffer-example
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/examples/ring-buffer/expected.out
            -DRUNTIME_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/runtime.c
            -DRUNTIME_INCLUDE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/include
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-allocations.cmake
    )
    add_test(
        NAME compiler.run.events
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/events.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/events.out
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    add_test(
        NAME compiler.run.hooks
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/hooks.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/hooks.out
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    add_test(
        NAME compiler.run.hooks-allocations
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DC_COMPILER=${CMAKE_C_COMPILER}
            -DC_COMPILER_ID=${CMAKE_C_COMPILER_ID}
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/hooks.fn
            -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/hooks.c
            -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/hooks
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/hooks.out
            -DRUNTIME_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/runtime.c
            -DRUNTIME_TASK_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/task.c
            -DRUNTIME_CANCELLATION_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/cancellation.c
            -DRUNTIME_CHANNEL_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/channel.c
            -DRUNTIME_POOL_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/pool.c
            -DRUNTIME_INCLUDE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/include
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-allocations.cmake
    )
    add_test(
        NAME compiler.emit.hooks-deterministic
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/hooks.fn
            -DFIRST=${CMAKE_CURRENT_BINARY_DIR}/hooks-first.c
            -DSECOND=${CMAKE_CURRENT_BINARY_DIR}/hooks-second.c
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-deterministic.cmake
    )
    add_test(
        NAME compiler.check.hooks-borrowed-callback
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/reject/hooks-borrowed-callback.fn
            -DCODE=FDN2185
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-reject.cmake
    )
    add_test(
        NAME compiler.check.hooks-use-after-parallel
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/reject/hooks-use-after-parallel.fn
            -DCODE=FDN2065
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-reject.cmake
    )
    add_test(
        NAME compiler.run.logger
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/logger.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/logger.out
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    add_test(
        NAME compiler.run.logger-allocations
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DC_COMPILER=${CMAKE_C_COMPILER}
            -DC_COMPILER_ID=${CMAKE_C_COMPILER_ID}
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/logger.fn
            -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/logger.c
            -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/logger
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/logger.out
            -DRUNTIME_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/runtime.c
            -DRUNTIME_TASK_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/task.c
            -DRUNTIME_CANCELLATION_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/cancellation.c
            -DRUNTIME_CHANNEL_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/channel.c
            -DRUNTIME_INCLUDE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/include
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-allocations.cmake
    )
    add_test(
        NAME compiler.emit.logger-deterministic
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/logger.fn
            -DFIRST=${CMAKE_CURRENT_BINARY_DIR}/logger-first.c
            -DSECOND=${CMAKE_CURRENT_BINARY_DIR}/logger-second.c
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-deterministic.cmake
    )
    add_test(
        NAME compiler.run.tracing
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/tracing.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/tracing.out
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    add_test(
        NAME compiler.run.tracing-allocations
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DC_COMPILER=${CMAKE_C_COMPILER}
            -DC_COMPILER_ID=${CMAKE_C_COMPILER_ID}
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/tracing.fn
            -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/tracing.c
            -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/tracing
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/tracing.out
            -DRUNTIME_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/runtime.c
            -DRUNTIME_INCLUDE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/include
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-allocations.cmake
    )
    add_test(
        NAME compiler.emit.tracing-deterministic
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/tracing.fn
            -DFIRST=${CMAKE_CURRENT_BINARY_DIR}/tracing-first.c
            -DSECOND=${CMAKE_CURRENT_BINARY_DIR}/tracing-second.c
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-deterministic.cmake
    )
    add_test(
        NAME compiler.run.telemetry-traceparent
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/telemetry-traceparent.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/telemetry-traceparent.out
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    add_test(
        NAME compiler.run.telemetry-traceparent-allocations
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DC_COMPILER=${CMAKE_C_COMPILER}
            -DC_COMPILER_ID=${CMAKE_C_COMPILER_ID}
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/telemetry-traceparent.fn
            -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/telemetry-traceparent.c
            -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/telemetry-traceparent
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/telemetry-traceparent.out
            -DRUNTIME_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/runtime.c
            -DRUNTIME_INCLUDE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/include
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-allocations.cmake
    )
    add_test(
        NAME compiler.emit.telemetry-traceparent-deterministic
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/telemetry-traceparent.fn
            -DFIRST=${CMAKE_CURRENT_BINARY_DIR}/telemetry-traceparent-first.c
            -DSECOND=${CMAKE_CURRENT_BINARY_DIR}/telemetry-traceparent-second.c
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-deterministic.cmake
    )
    add_test(
        NAME compiler.run.telemetry-prometheus
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/telemetry-prometheus.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/telemetry-prometheus.out
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    add_test(
        NAME compiler.run.telemetry-prometheus-allocations
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DC_COMPILER=${CMAKE_C_COMPILER}
            -DC_COMPILER_ID=${CMAKE_C_COMPILER_ID}
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/telemetry-prometheus.fn
            -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/telemetry-prometheus.c
            -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/telemetry-prometheus
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/telemetry-prometheus.out
            -DRUNTIME_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/runtime.c
            -DRUNTIME_TASK_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/task.c
            -DRUNTIME_CANCELLATION_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/cancellation.c
            -DRUNTIME_CHANNEL_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/channel.c
            -DRUNTIME_INCLUDE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/include
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-allocations.cmake
    )
    add_test(
        NAME compiler.emit.telemetry-prometheus-deterministic
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/telemetry-prometheus.fn
            -DFIRST=${CMAKE_CURRENT_BINARY_DIR}/telemetry-prometheus-first.c
            -DSECOND=${CMAKE_CURRENT_BINARY_DIR}/telemetry-prometheus-second.c
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-deterministic.cmake
    )
    add_test(
        NAME compiler.run.telemetry-provider
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/telemetry-provider.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/telemetry-provider.out
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    add_test(
        NAME compiler.run.telemetry-web
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/telemetry-web.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/telemetry-web.out
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    add_test(
        NAME compiler.run.metrics
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/metrics.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/metrics.out
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    add_test(
        NAME compiler.run.metrics-allocations
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DC_COMPILER=${CMAKE_C_COMPILER}
            -DC_COMPILER_ID=${CMAKE_C_COMPILER_ID}
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/metrics.fn
            -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/metrics.c
            -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/metrics
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/metrics.out
            -DRUNTIME_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/runtime.c
            -DRUNTIME_INCLUDE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/include
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-allocations.cmake
    )
    add_test(
        NAME compiler.emit.metrics-deterministic
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/metrics.fn
            -DFIRST=${CMAKE_CURRENT_BINARY_DIR}/metrics-first.c
            -DSECOND=${CMAKE_CURRENT_BINARY_DIR}/metrics-second.c
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-deterministic.cmake
    )
    add_test(
        NAME compiler.run.httpx-vhost
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/httpx-vhost.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/httpx-vhost.out
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    add_test(
        NAME compiler.run.httpx-vhost-allocations
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DC_COMPILER=${CMAKE_C_COMPILER}
            -DC_COMPILER_ID=${CMAKE_C_COMPILER_ID}
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/httpx-vhost.fn
            -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/httpx-vhost.c
            -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/httpx-vhost
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/httpx-vhost.out
            -DRUNTIME_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/runtime.c
            -DRUNTIME_CRYPTO_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/crypto.c
            -DRUNTIME_TASK_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/task.c
            -DRUNTIME_CANCELLATION_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/cancellation.c
            -DRUNTIME_CHANNEL_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/channel.c
            -DRUNTIME_POOL_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/pool.c
            -DRUNTIME_INCLUDE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/include
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-allocations.cmake
    )
    add_test(
        NAME compiler.emit.httpx-vhost-deterministic
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/httpx-vhost.fn
            -DFIRST=${CMAKE_CURRENT_BINARY_DIR}/httpx-vhost-first.c
            -DSECOND=${CMAKE_CURRENT_BINARY_DIR}/httpx-vhost-second.c
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-deterministic.cmake
    )
    add_test(
        NAME compiler.run.httpx-client
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/httpx-client.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/httpx-client.out
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    add_test(
        NAME compiler.run.httpx-client-allocations
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DC_COMPILER=${CMAKE_C_COMPILER}
            -DC_COMPILER_ID=${CMAKE_C_COMPILER_ID}
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/httpx-client.fn
            -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/httpx-client.c
            -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/httpx-client
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/httpx-client.out
            -DRUNTIME_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/runtime.c
            -DRUNTIME_CRYPTO_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/crypto.c
            -DRUNTIME_TASK_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/task.c
            -DRUNTIME_CANCELLATION_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/cancellation.c
            -DRUNTIME_CHANNEL_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/channel.c
            -DRUNTIME_POOL_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/pool.c
            -DRUNTIME_REACTOR_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/reactor.c
            -DRUNTIME_RESILIENCY_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/resiliency.c
            -DRUNTIME_INCLUDE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/include
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-allocations.cmake
    )
    add_test(
        NAME compiler.emit.httpx-client-deterministic
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/httpx-client.fn
            -DFIRST=${CMAKE_CURRENT_BINARY_DIR}/httpx-client-first.c
            -DSECOND=${CMAKE_CURRENT_BINARY_DIR}/httpx-client-second.c
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-deterministic.cmake
    )
    add_test(
        NAME compiler.run.httpx-network
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/httpx-network.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/httpx-network.out
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    add_test(
        NAME compiler.run.httpx-network-allocations
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DC_COMPILER=${CMAKE_C_COMPILER}
            -DC_COMPILER_ID=${CMAKE_C_COMPILER_ID}
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/httpx-network.fn
            -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/httpx-network.c
            -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/httpx-network
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/httpx-network.out
            -DRUNTIME_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/runtime.c
            -DRUNTIME_CRYPTO_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/crypto.c
            -DRUNTIME_TASK_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/task.c
            -DRUNTIME_CANCELLATION_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/cancellation.c
            -DRUNTIME_CHANNEL_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/channel.c
            -DRUNTIME_BLOCKING_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/blocking.c
            -DRUNTIME_POOL_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/pool.c
            -DRUNTIME_REACTOR_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/reactor.c
            -DRUNTIME_RESILIENCY_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/resiliency.c
            -DRUNTIME_NET_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/net.c
            -DRUNTIME_INCLUDE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/include
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-allocations.cmake
    )
    add_test(
        NAME compiler.emit.httpx-network-deterministic
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/httpx-network.fn
            -DFIRST=${CMAKE_CURRENT_BINARY_DIR}/httpx-network-first.c
            -DSECOND=${CMAKE_CURRENT_BINARY_DIR}/httpx-network-second.c
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-deterministic.cmake
    )
    foreach(httpx_policy_case IN ITEMS httpx-transport-policy httpx-upload httpx-tls-validation)
        add_test(
            NAME compiler.run.${httpx_policy_case}
            COMMAND ${CMAKE_COMMAND}
                -DCOMPILER=$<TARGET_FILE:foundationc>
                -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/${httpx_policy_case}.fn
                -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/${httpx_policy_case}.out
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
        )
        add_test(
            NAME compiler.run.${httpx_policy_case}-allocations
            COMMAND ${CMAKE_COMMAND}
                -DCOMPILER=$<TARGET_FILE:foundationc>
                -DC_COMPILER=${CMAKE_C_COMPILER}
                -DC_COMPILER_ID=${CMAKE_C_COMPILER_ID}
                -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/${httpx_policy_case}.fn
                -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/${httpx_policy_case}.c
                -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/${httpx_policy_case}
                -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/${httpx_policy_case}.out
                -DRUNTIME_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/runtime.c
                -DRUNTIME_CRYPTO_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/crypto.c
                -DRUNTIME_TASK_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/task.c
                -DRUNTIME_CANCELLATION_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/cancellation.c
                -DRUNTIME_CHANNEL_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/channel.c
                -DRUNTIME_BLOCKING_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/blocking.c
                -DRUNTIME_POOL_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/pool.c
                -DRUNTIME_REACTOR_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/reactor.c
                -DRUNTIME_RESILIENCY_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/resiliency.c
                -DRUNTIME_NET_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/net.c
                -DRUNTIME_INCLUDE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/include
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-allocations.cmake
        )
        add_test(
            NAME compiler.emit.${httpx_policy_case}-deterministic
            COMMAND ${CMAKE_COMMAND}
                -DCOMPILER=$<TARGET_FILE:foundationc>
                -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/${httpx_policy_case}.fn
                -DFIRST=${CMAKE_CURRENT_BINARY_DIR}/${httpx_policy_case}-first.c
                -DSECOND=${CMAKE_CURRENT_BINARY_DIR}/${httpx_policy_case}-second.c
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-deterministic.cmake
        )
    endforeach()
    add_test(
        NAME compiler.check.httpx-use-after-do
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/reject/httpx-use-after-do.fn
            -DCODE=FDN2065
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-reject.cmake
    )
    add_test(
        NAME compiler.check.httpx-use-after-registration
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/reject/httpx-use-after-registration.fn
            -DCODE=FDN2065
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-reject.cmake
    )
    add_test(
        NAME compiler.run.events-concurrent
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/events-concurrent.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/events-concurrent.out
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    add_test(
        NAME compiler.run.events-concurrent-allocations
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DC_COMPILER=${CMAKE_C_COMPILER}
            -DC_COMPILER_ID=${CMAKE_C_COMPILER_ID}
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/events-concurrent.fn
            -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/events-concurrent.c
            -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/events-concurrent
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/events-concurrent.out
            -DRUNTIME_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/runtime.c
            -DRUNTIME_TASK_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/task.c
            -DRUNTIME_CANCELLATION_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/cancellation.c
            -DRUNTIME_CHANNEL_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/channel.c
            -DRUNTIME_INCLUDE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/include
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-allocations.cmake
    )
    add_test(
        NAME compiler.run.events-allocations
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DC_COMPILER=${CMAKE_C_COMPILER}
            -DC_COMPILER_ID=${CMAKE_C_COMPILER_ID}
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/events.fn
            -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/events.c
            -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/events
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/events.out
            -DRUNTIME_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/runtime.c
            -DRUNTIME_INCLUDE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/include
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-allocations.cmake
    )
    add_test(
        NAME compiler.emit.collections-deterministic
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/examples/collections
            -DFIRST=${CMAKE_CURRENT_BINARY_DIR}/collections-first.c
            -DSECOND=${CMAKE_CURRENT_BINARY_DIR}/collections-second.c
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-deterministic.cmake
    )
    add_test(
        NAME compiler.run.collections-stress
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DC_COMPILER=${CMAKE_C_COMPILER}
            -DC_COMPILER_ID=${CMAKE_C_COMPILER_ID}
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/projects/collections-stress
            -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/collections-stress.c
            -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/collections-stress
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/projects/collections-stress/expected.out
            -DRUNTIME_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/runtime.c
            -DRUNTIME_INCLUDE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/include
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-allocations.cmake
    )
    add_test(
        NAME compiler.run.replace-panic-order
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/panic/replace-order.fn
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-replace-panic.cmake
    )
    add_test(
        NAME compiler.run.sequences
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/sequences.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/sequences.out
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    add_test(
        NAME compiler.run.methods-contracts
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/methods-contracts.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/methods-contracts.out
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    add_test(
        NAME compiler.run.contract-inheritance
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/contract-inheritance.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/contract-inheritance.out
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    add_test(
        NAME compiler.run.contract-owned-read-parameters
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/contract-owned-read-parameters.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/contract-owned-read-parameters.out
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    add_test(
        NAME compiler.run.contract-inheritance-allocations
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DC_COMPILER=${CMAKE_C_COMPILER}
            -DC_COMPILER_ID=${CMAKE_C_COMPILER_ID}
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/contract-inheritance.fn
            -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/contract-inheritance.c
            -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/contract-inheritance
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/contract-inheritance.out
            -DRUNTIME_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/runtime.c
            -DRUNTIME_INCLUDE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/include
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-allocations.cmake
    )
    add_test(
        NAME compiler.emit.contract-inheritance-deterministic
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/contract-inheritance.fn
            -DFIRST=${CMAKE_CURRENT_BINARY_DIR}/contract-inheritance-first.c
            -DSECOND=${CMAKE_CURRENT_BINARY_DIR}/contract-inheritance-second.c
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-deterministic.cmake
    )
    add_test(
        NAME compiler.run.function-values
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/function-values.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/function-values.out
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    add_test(
        NAME compiler.run.closures
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/closures.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/closures.out
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    add_test(
        NAME compiler.run.closure-var-capture
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/closure-var-capture.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/closure-var-capture.out
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    add_test(
        NAME compiler.run.closure-inference
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/closure-inference.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/closure-inference.out
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    add_test(
        NAME compiler.run.closure-inference-allocations
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DC_COMPILER=${CMAKE_C_COMPILER}
            -DC_COMPILER_ID=${CMAKE_C_COMPILER_ID}
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/closure-inference.fn
            -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/closure-inference-allocations.c
            -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/closure-inference-allocations
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/closure-inference.out
            -DRUNTIME_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/runtime.c
            -DRUNTIME_INCLUDE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/include
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-allocations.cmake
    )
    add_test(
        NAME compiler.run.result-else-without-binding
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/result-else-without-binding.fn
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/result-else-without-binding.out
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    add_test(
        NAME compiler.run.result-else-without-binding-allocations
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DC_COMPILER=${CMAKE_C_COMPILER}
            -DC_COMPILER_ID=${CMAKE_C_COMPILER_ID}
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/result-else-without-binding.fn
            -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/result-else-without-binding-allocations.c
            -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/result-else-without-binding-allocations
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/result-else-without-binding.out
            -DRUNTIME_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/runtime.c
            -DRUNTIME_INCLUDE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/include
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-allocations.cmake
    )
    add_test(
        NAME compiler.emit.result-else-without-binding-deterministic
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/result-else-without-binding.fn
            -DFIRST=${CMAKE_CURRENT_BINARY_DIR}/result-else-without-binding-first.c
            -DSECOND=${CMAKE_CURRENT_BINARY_DIR}/result-else-without-binding-second.c
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-deterministic.cmake
    )
    add_test(
        NAME compiler.emit.closures-deterministic
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/closures.fn
            -DFIRST=${CMAKE_CURRENT_BINARY_DIR}/closures-first.c
            -DSECOND=${CMAKE_CURRENT_BINARY_DIR}/closures-second.c
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-deterministic.cmake
    )
    if(FOUNDATION_GDB AND CMAKE_SYSTEM_NAME STREQUAL "Linux")
        foreach(backend IN ITEMS llvm forge)
            if(backend STREQUAL "forge" AND
               NOT CMAKE_SYSTEM_PROCESSOR MATCHES "^(x86_64|AMD64|aarch64|arm64)$")
                continue()
            endif()
            add_test(
                NAME compiler.debug.values-${backend}
                COMMAND ${CMAKE_COMMAND}
                    -DBACKEND=${backend}
                    -DCOMPILER=$<TARGET_FILE:foundationc>
                    -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/debug/values.fn
                    -DWORK=${CMAKE_CURRENT_BINARY_DIR}/debug-values-${backend}-test
                    -DGDB=${FOUNDATION_GDB}
                    -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-debug-values.cmake
            )
            add_test(
                NAME compiler.debug.command-${backend}
                COMMAND ${CMAKE_COMMAND}
                    -DBACKEND=${backend}
                    -DCOMPILER=$<TARGET_FILE:foundationc>
                    -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/debug/values.fn
                    -DWORK=${CMAKE_CURRENT_BINARY_DIR}/debug-command-${backend}-test
                    -DGDB=${FOUNDATION_GDB}
                    -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-debug-command.cmake
            )
        endforeach()
        add_test(
            NAME compiler.debug.forwarders-llvm
            COMMAND ${CMAKE_COMMAND}
                -DBACKEND=llvm
                -DCOMPILER=$<TARGET_FILE:foundationc>
                -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/debug/forwarders.fn
                -DWORK=${CMAKE_CURRENT_BINARY_DIR}/debug-forwarders-llvm-test
                -DGDB=${FOUNDATION_GDB}
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-debug-forwarders.cmake
        )
        add_test(
            NAME compiler.debug.chain-build
            COMMAND ${CMAKE_COMMAND}
                -DCOMPILER=$<TARGET_FILE:foundationc>
                -DWORK=${CMAKE_CURRENT_BINARY_DIR}/debug-chain-build-test
                -DTIMEOUT=10
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-debug-chain-build.cmake
        )
        add_test(
            NAME compiler.debug.gdb
            COMMAND ${CMAKE_COMMAND}
                -DCOMPILER=$<TARGET_FILE:foundationc>
                -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/debug/debug.fn
                -DWORK=${CMAKE_CURRENT_BINARY_DIR}/debug-info-test
                -DGDB=${FOUNDATION_GDB}
                -DREADELF=${CMAKE_READELF}
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-debug-info.cmake
        )
        if(CMAKE_SYSTEM_PROCESSOR MATCHES "^(x86_64|AMD64|aarch64|arm64)$")
            add_test(
                NAME compiler.debug.gdb-forge
                COMMAND ${CMAKE_COMMAND}
                    -DBACKEND=forge
                    -DCOMPILER=$<TARGET_FILE:foundationc>
                    -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/debug/debug.fn
                    -DINLINE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/debug/inline.fn
                    -DPANIC=${CMAKE_CURRENT_SOURCE_DIR}/tests/native/badshift.fn
                    -DWORK=${CMAKE_CURRENT_BINARY_DIR}/debug-info-forge-test
                    -DGDB=${FOUNDATION_GDB}
                    -DREADELF=${CMAKE_READELF}
                    -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-debug-info.cmake
            )
        endif()
    endif()
    add_test(
        NAME compiler.emit.frame-elision
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/frames/elision.fn
            -DWORK=${CMAKE_CURRENT_BINARY_DIR}/frame-elision-test
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-frame-elision.cmake
    )
    add_test(
        NAME compiler.emit.deferred-frames
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/frames/deferred-calls.fn
            -DLATE=push,reserve,increment,check,both,scaled
            -DGUARDED=reserve
            -DMODES=after,overflow,callee,capacity,allocation,increment,check,first,second,between,scaled
            -DWORK=${CMAKE_CURRENT_BINARY_DIR}/deferred-frames-test
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-deferred-frames.cmake
    )
    add_test(
        NAME compiler.emit.early-returns
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/frames/early-returns.fn
            -DLATE=build,count,doubled,listed,emptied,shaped,passed,named
            -DEAGER=asked,held
            -DMODES=built,counted,doubled,listed,past,shaped,emptied,asked,held,passed,ended,named
            -DWORK=${CMAKE_CURRENT_BINARY_DIR}/early-returns-test
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-deferred-frames.cmake
    )
    set(agreement_backends c,llvm)
    if(forge_programs)
        string(APPEND agreement_backends ",forge")
    endif()
    foreach(program IN ITEMS accept/value-places accept/generic-void
            accept/record-values accept/float-conversions accept/float-rounding
            accept/float-order accept/loop-memory accept/operand-order
            accept/array-repeat accept/raw-values accept/sequence
            accept/raw-value-inference accept/sequence-read-only
            accept/function-fields accept/function-types accept/array accept/map
            accept/large-values accept/large-literals accept/last-steps
            accept/sequence-temporaries accept/text-parts
            accept/function-options accept/raw-nodes accept/unicode
            accept/contract-small-owners accept/contract-block-moves
            accept/loop-jumps accept/float-loops accept/index-checks
            accept/match-tables
            accept/large-divisors accept/call-words-floats accept/capture-large-enum accept/address-in-place accept/short-if-tail accept/wide-loops accept/bounded-sums accept/word-loops accept/kept-lists accept/taken-values accept/narrow-loops accept/short-rounds accept/shared-values accept/paired-rounds accept/known-choices accept/zero-factor accept/array-limits accept/counted-loops accept/text-lengths accept/falling-index accept/float-pairs accept/float-operands accept/own-options accept/frame-calls accept/compound-self accept/nested-indices accept/meeting-limits accept/marked-pages accept/serializer-direct accept/serializer-tree
            accept/unpacked-pairs accept/asked-ranges accept/values-in-place accept/multiplied-rows accept/number-chains accept/calls-back accept/counted-answers accept/large-values-moved accept/copied-values accept/chosen-assignments accept/list-copies accept/captured-payload accept/captured-names accept/select-without-delay accept/range selfhost/once-closure selfhost/temporary-places
            selfhost/transferable-once-closure
            selfhost/thread-local-variable selfhost/task-local-variable
            selfhost/vector-types selfhost/vector-declared selfhost/vector-function
            projects/vectors native/composedmask.fn)
        get_filename_component(program_name "${program}" NAME_WE)
        if(program MATCHES "^(accept|selfhost)/")
            set(program_source "${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/${program}.fn")
        else()
            set(program_source "${CMAKE_CURRENT_SOURCE_DIR}/tests/${program}")
        endif()
        set(program_unchecked OFF)
        if(program_name MATCHES "^(address-in-place|float-conversions|unicode)$")
            set(program_unchecked ON)
        endif()
        set(program_release OFF)
        if(program_name STREQUAL "contract-small-owners" OR program_name STREQUAL "contract-block-moves")
            set(program_release ON)
        endif()
        add_test(
            NAME compiler.run.backends-agree.${program_name}
            COMMAND ${CMAKE_COMMAND}
                -DCOMPILER=$<TARGET_FILE:foundationc>
                -DSOURCES=${program_source}
                -DUNCHECKED=${program_unchecked}
                -DRELEASE=${program_release}
                -DBACKENDS=${agreement_backends}
                -DWORK=${CMAKE_CURRENT_BINARY_DIR}/backends-agree-test/${program_name}
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-backends-agree.cmake
        )
    endforeach()
    add_test(
        NAME compiler.run.index-sum-traces
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCES=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/frames/index-sums.fn
            -DMODES=wrap,beyond,both,last,empty,emptywrap,below,diffok,diffbeyond,again,store,array,arraywrap
            -DBACKENDS=${agreement_backends}
            -DWORK=${CMAKE_CURRENT_BINARY_DIR}/index-sum-traces-test
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-backends-agree.cmake
    )
    add_test(
        NAME compiler.run.backends-agree.checked-helper
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCES=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/frames/checked-helper.fn
            -DBACKENDS=${agreement_backends}
            -DMODES=bad
            -DPANIC_FRAME=main.Table.put
            -DWORK=${CMAKE_CURRENT_BINARY_DIR}/backends-agree-test/checked-helper
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-backends-agree.cmake
    )
    add_test(
        NAME compiler.run.backends-agree.fixed-index-offset
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCES=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/frames/fixed-index-offset.fn
            -DBACKENDS=${agreement_backends}
            -DMODES=underflow,outside
            -DRELEASE=ON
            -DIGNORE_PANIC_POSITION=ON
            -DWORK=${CMAKE_CURRENT_BINARY_DIR}/backends-agree-test/fixed-index-offset
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-backends-agree.cmake
    )
    file(GLOB form_programs CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/tests/forms/*.fn")
    set(form_names reject panic)
    foreach(form_program IN LISTS form_programs)
        get_filename_component(form_name "${form_program}" NAME_WE)
        list(APPEND form_names "${form_name}")
    endforeach()
    foreach(form_name IN LISTS form_names)
        add_test(
            NAME compiler.forms.${form_name}
            COMMAND ${CMAKE_COMMAND}
                -DCOMPILER=$<TARGET_FILE:foundationc>
                -DFORMS=${CMAKE_CURRENT_SOURCE_DIR}/tests/forms
                -DNAME=${form_name}
                -DBACKENDS=${agreement_backends}
                -DWORK=${CMAKE_CURRENT_BINARY_DIR}/forms-test-${form_name}
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-forms.cmake
        )
    endforeach()
    string(REPLACE "," ";" library_backends "${agreement_backends}")
    file(GLOB library_tests CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/tests/std/*.fn")
    foreach(library_test IN LISTS library_tests)
        get_filename_component(library_module "${library_test}" NAME_WE)
        foreach(backend IN LISTS library_backends)
            add_test(
                NAME std.${library_module}.${backend}
                COMMAND $<TARGET_FILE:foundationc> test ${library_test} --backend ${backend}
                WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/std
            )
        endforeach()
    endforeach()
    add_test(
        NAME compiler.run.many-contract-types
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DBACKENDS=${agreement_backends}
            -DWORK=${CMAKE_CURRENT_BINARY_DIR}/many-contract-types-test
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-many-contract-types.cmake
    )
    add_test(
        NAME compiler.run.long-chain
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DBACKENDS=${agreement_backends}
            -DWORK=${CMAKE_CURRENT_BINARY_DIR}/long-chain-test
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-long-chain.cmake
    )
    add_test(
        NAME compiler.check.recursive-types
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DWORK=${CMAKE_CURRENT_BINARY_DIR}/recursive-types-test
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-recursive-types.cmake
    )
    add_test(
        NAME compiler.reject.readable-errors
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DWORK=${CMAKE_CURRENT_BINARY_DIR}/readable-errors-test
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-readable-errors.cmake
    )
    add_test(
        NAME compiler.run.deferred-frame-traces
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCES=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/frames/deferred.fn
            -DMODES=store,early,late,count,box
            -DBACKENDS=${agreement_backends}
            -DWORK=${CMAKE_CURRENT_BINARY_DIR}/deferred-frame-traces-test
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-backends-agree.cmake
    )
    add_test(
        NAME compiler.run.caller-traces
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCES=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/frames/callers.fn
            -DMODES=deep,turns,stack,wide,text,drop,closure,callback,local
            -DBACKENDS=${agreement_backends}
            -DWORK=${CMAKE_CURRENT_BINARY_DIR}/caller-traces-test
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-backends-agree.cmake
    )
    add_test(
        NAME compiler.run.listed-traces
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCES=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/frames/listed.fn
            -DMODES=left,right,down,sum,apply,closure,drop,fine,slice,sorted,twice,indirect,ordered,released
            -DBACKENDS=${agreement_backends}
            -DWORK=${CMAKE_CURRENT_BINARY_DIR}/listed-traces-test
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-backends-agree.cmake
    )
    add_test(
        NAME compiler.run.callback-traces
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCES=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/frames/listed.fn
            -DMODES=called
            -DBACKENDS=c,llvm
            -DWORK=${CMAKE_CURRENT_BINARY_DIR}/callback-traces-test
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-backends-agree.cmake
    )
    if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
        add_test(
            NAME compiler.run.memory-traces
            COMMAND ${CMAKE_COMMAND}
                -DCOMPILER=$<TARGET_FILE:foundationc>
                -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/frames/memory.fn
                -DWORK=${CMAKE_CURRENT_BINARY_DIR}/memory-traces-test
                -DLISTED=$<STREQUAL:${CMAKE_SYSTEM_PROCESSOR},x86_64>
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-memory-traces.cmake
        )
    endif()
    # The objects that the compiler writes itself list their calls, those of Clang link frames.
    if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND CMAKE_SYSTEM_PROCESSOR STREQUAL "x86_64")
        add_test(
            NAME compiler.run.listed-traces-direct
            COMMAND ${CMAKE_COMMAND}
                -DDIRECT=ON
                -DCOMPILER=$<TARGET_FILE:foundationc>
                -DSOURCES=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/frames/listed.fn
                -DMODES=left,right,down,sum,apply,closure,drop,fine,slice,sorted,twice,indirect,ordered,released
                -DBACKENDS=${agreement_backends}
                -DWORK=${CMAKE_CURRENT_BINARY_DIR}/listed-traces-direct-test
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-backends-agree.cmake
        )
        add_test(
            NAME compiler.run.callback-traces-direct
            COMMAND ${CMAKE_COMMAND}
                -DDIRECT=ON
                -DCOMPILER=$<TARGET_FILE:foundationc>
                -DSOURCES=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/frames/listed.fn
                -DMODES=called
                -DBACKENDS=c,llvm
                -DWORK=${CMAKE_CURRENT_BINARY_DIR}/callback-traces-direct-test
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-backends-agree.cmake
        )
        add_test(
            NAME compiler.run.caller-traces-direct
            COMMAND ${CMAKE_COMMAND}
                -DDIRECT=ON
                -DCOMPILER=$<TARGET_FILE:foundationc>
                -DSOURCES=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/frames/callers.fn
                -DMODES=deep,turns,stack,wide,text,drop,closure,callback,local
                -DBACKENDS=${agreement_backends}
                -DWORK=${CMAKE_CURRENT_BINARY_DIR}/caller-traces-direct-test
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-backends-agree.cmake
        )
    endif()
    add_test(
        NAME compiler.run.value-traces
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCES=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/frames/values.fn
            -DMODES=record,word,contract,nested
            -DBACKENDS=${agreement_backends}
            -DWORK=${CMAKE_CURRENT_BINARY_DIR}/value-traces-test
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-backends-agree.cmake
    )
    add_test(
        NAME compiler.run.release-traces
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCES=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/frames/releases.fn
            -DMODES=enum,owner,list,none
            -DBACKENDS=${agreement_backends}
            -DWORK=${CMAKE_CURRENT_BINARY_DIR}/release-traces-test
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-backends-agree.cmake
    )
    add_test(
        NAME compiler.run.stale-index-traces
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCES=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/frames/stale-index.fn
            -DMODES=ahead,other,stretched
            -DBACKENDS=${agreement_backends}
            -DWORK=${CMAKE_CURRENT_BINARY_DIR}/stale-index-traces-test
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-backends-agree.cmake
    )
    add_test(
        NAME compiler.run.equal-end-traces
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCES=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/frames/equal-ends.fn
            -DMODES=low,high
            -DBACKENDS=${agreement_backends}
            -DWORK=${CMAKE_CURRENT_BINARY_DIR}/equal-end-traces-test
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-backends-agree.cmake
    )
    add_test(
        NAME compiler.run.meeting-limit-traces
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCES=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/meeting-limits.fn
            -DMODES=past
            -DBACKENDS=${agreement_backends}
            -DWORK=${CMAKE_CURRENT_BINARY_DIR}/meeting-limit-traces-test
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-backends-agree.cmake
    )
    add_test(
        NAME compiler.run.nested-index-traces
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCES=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/nested-indices.fn
            -DMODES=past
            -DBACKENDS=${agreement_backends}
            -DWORK=${CMAKE_CURRENT_BINARY_DIR}/nested-index-traces-test
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-backends-agree.cmake
    )
    add_test(
        NAME compiler.run.inlined-frame-traces
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCES=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/frames/inlined.fn
            -DMODES=sum,wrap,divide,loop
            -DBACKENDS=${agreement_backends}
            -DWORK=${CMAKE_CURRENT_BINARY_DIR}/inlined-frame-traces-test
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-backends-agree.cmake
    )
    add_test(
        NAME compiler.run.turned-numbers
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCES=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/frames/turned.fn
            -DMODES=lost
            -DBACKENDS=${agreement_backends}
            -DWORK=${CMAKE_CURRENT_BINARY_DIR}/turned-numbers-test
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-backends-agree.cmake
    )
    if(CMAKE_SYSTEM_NAME MATCHES "^(Linux|Windows)$")
        add_test(
            NAME compiler.build.library-frames
            COMMAND ${CMAKE_COMMAND}
                -DCOMPILER=$<TARGET_FILE:foundationc>
                -DCC=${CMAKE_C_COMPILER}
                -DCC_ID=${CMAKE_C_COMPILER_ID}
                -DPROJECT=${CMAKE_CURRENT_SOURCE_DIR}/tests/projects/library-frames
                -DBACKENDS=${agreement_backends}
                -DWORK=${CMAKE_CURRENT_BINARY_DIR}/library-frames-test
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-library-frames.cmake
        )
    endif()
    add_test(
        NAME compiler.emit.guarded-inline
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/frames/deferred-calls.fn
            -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/guarded-inline.ll
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-guarded-inline.cmake
    )
    foreach(backend IN ITEMS c llvm forge)
        # Forge has no Intel macOS.
        if(backend STREQUAL "forge" AND
           (NOT CMAKE_SYSTEM_PROCESSOR MATCHES "^(x86_64|AMD64|aarch64|arm64)$" OR
            (APPLE AND CMAKE_SYSTEM_PROCESSOR STREQUAL "x86_64")))
            continue()
        endif()
        set(release_readelf "")
        if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
            set(release_readelf "${CMAKE_READELF}")
        endif()
        add_test(
            NAME compiler.build.release-${backend}
            COMMAND ${CMAKE_COMMAND}
                -DCOMPILER=$<TARGET_FILE:foundationc>
                -DDIRECTORY=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/panic/locations
                -DBACKEND=${backend}
                -DWORK=${CMAKE_CURRENT_BINARY_DIR}/release-build-${backend}-test
                -DREADELF=${release_readelf}
                -DSUFFIX=${CMAKE_EXECUTABLE_SUFFIX}
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-release-build.cmake
        )
        if(CMAKE_SYSTEM_NAME MATCHES "^(Linux|Darwin)$")
            set(stack_text OFF)
            if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
                set(stack_text ON)
            endif()
            add_test(
                NAME compiler.run.stack-used-up-${backend}
                COMMAND ${CMAKE_COMMAND}
                    -DCOMPILER=$<TARGET_FILE:foundationc>
                    -DDIRECTORY=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/stack
                    -DWORK=${CMAKE_CURRENT_BINARY_DIR}/stack-used-up-${backend}-test
                    -DBACKEND=${backend}
                    -DKEEPS_TEXT=${stack_text}
                    -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-stack-used-up.cmake
            )
            if(stack_text)
                add_test(
                    NAME compiler.run.panic-keeps-output-${backend}
                    COMMAND ${CMAKE_COMMAND}
                        -DCOMPILER=$<TARGET_FILE:foundationc>
                        -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/panic/output/printed-lines.fn
                        -DWORK=${CMAKE_CURRENT_BINARY_DIR}/panic-keeps-output-${backend}-test
                        -DBACKEND=${backend}
                        -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-panic-keeps-output.cmake
                )
            endif()
        endif()
    endforeach()
    foreach(backend IN ITEMS c llvm)
        add_test(
            NAME compiler.run.panic-locations-${backend}
            COMMAND ${CMAKE_COMMAND}
                -DCOMPILER=$<TARGET_FILE:foundationc>
                -DDIRECTORY=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/panic/locations
                -DBACKEND=${backend}
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-panic-locations.cmake
        )
    endforeach()
    add_test(
        NAME compiler.run.closure-panic-trace
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DC_COMPILER=${CMAKE_C_COMPILER}
            -DC_COMPILER_ID=${CMAKE_C_COMPILER_ID}
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/panic/closure-trace.fn
            -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/closure-panic.c
            -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/closure-panic
            -DRUNTIME_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/runtime.c
            -DRUNTIME_INCLUDE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/include
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-closure-panic.cmake
    )
    add_test(
        NAME compiler.run.contract-project
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/examples/contracts/app
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/examples/contracts/expected.out
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    add_test(
        NAME compiler.emit.contract-project-deterministic
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/examples/contracts/app
            -DFIRST=${CMAKE_CURRENT_BINARY_DIR}/contracts-first.c
            -DSECOND=${CMAKE_CURRENT_BINARY_DIR}/contracts-second.c
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-deterministic.cmake
    )
    add_test(
        NAME compiler.run.distributed-methods
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/examples/distributed-methods
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/examples/distributed-methods/expected.out
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
    )
    add_test(
        NAME compiler.emit.distributed-methods-deterministic
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/examples/distributed-methods
            -DFIRST=${CMAKE_CURRENT_BINARY_DIR}/distributed-methods-first.c
            -DSECOND=${CMAKE_CURRENT_BINARY_DIR}/distributed-methods-second.c
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-deterministic.cmake
    )
    add_test(
        NAME compiler.run.c-abi
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/examples/c-abi
            -DNATIVE=${CMAKE_CURRENT_SOURCE_DIR}/examples/c-abi/native/native.c
            -DNATIVE_SECOND=${CMAKE_CURRENT_SOURCE_DIR}/examples/c-abi/native/support.c
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/examples/c-abi/expected.out
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-native.cmake
    )
    add_test(
        NAME compiler.run.c-abi-native-object
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DC_COMPILER=${CMAKE_C_COMPILER}
            -DC_COMPILER_ID=${CMAKE_C_COMPILER_ID}
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/examples/c-abi
            -DNATIVE=${CMAKE_CURRENT_SOURCE_DIR}/examples/c-abi/native/native.c
            -DSUPPORT=${CMAKE_CURRENT_SOURCE_DIR}/examples/c-abi/native/support.c
            -DOBJECT=${CMAKE_CURRENT_BINARY_DIR}/c-abi-support${CMAKE_C_OUTPUT_EXTENSION}
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/examples/c-abi/expected.out
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-native-object.cmake
    )
    add_test(
        NAME compiler.run.desktop-notes
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/examples/desktop-notes
            -DNATIVE=${CMAKE_CURRENT_SOURCE_DIR}/examples/desktop-notes/native/desktop_host.c
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/examples/desktop-notes/expected.out
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-native-single.cmake
    )
    set_tests_properties(compiler.run.desktop-notes PROPERTIES
        ENVIRONMENT "FOUNDATION_DESKTOP_HEADLESS=1"
        TIMEOUT ${FOUNDATION_COMPILE_RUN_TIMEOUT}
    )
    add_test(
        NAME compiler.emit.c-abi-header-cpp
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/examples/c-abi
            -DCXX_COMPILER=${CMAKE_CXX_COMPILER}
            -DCXX_COMPILER_ID=${CMAKE_CXX_COMPILER_ID}
            -DCPP_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/examples/c-abi/native/header_check.cpp
            -DHEADER=${CMAKE_CURRENT_BINARY_DIR}/foundation_abi.h
            -DOBJECT=${CMAKE_CURRENT_BINARY_DIR}/c-abi-header${CMAKE_CXX_OUTPUT_EXTENSION}
            -DRUNTIME_INCLUDE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/include
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-c-abi-cpp-header.cmake
    )
    add_test(
        NAME compiler.emit.c-abi-header-deterministic
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/examples/c-abi
            -DFIRST=${CMAKE_CURRENT_BINARY_DIR}/c-abi-first.h
            -DSECOND=${CMAKE_CURRENT_BINARY_DIR}/c-abi-second.h
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-header-deterministic.cmake
    )
    add_test(
        NAME compiler.run.c-abi-panic-trace
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/projects/c-abi-panic
            -DNATIVE=${CMAKE_CURRENT_SOURCE_DIR}/tests/projects/c-abi-panic/native/native.c
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-native-project-panic.cmake
    )
    add_test(
        NAME compiler.run.c-abi-export-panic-trace
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/projects/c-abi-export-panic
            -DNATIVE=${CMAKE_CURRENT_SOURCE_DIR}/tests/projects/c-abi-export-panic/native/native.c
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-export-native-panic.cmake
    )
    foreach(method_case IN ITEMS
            "missing-contract-method;FDN2096"
            "contract-receiver-mismatch;FDN2097"
            "contract-signature-mismatch;FDN2011"
            "duplicate-contract-method;FDN2091"
            "duplicate-struct-method;FDN2095"
            "duplicate-associated-function;FDN2001"
            "unknown-associated-function;FDN2190"
            "implements-non-contract;FDN2092"
            "edit-method-immutable;FDN2101"
            "own-method-non-owner;FDN2102"
            "own-contract-borrow;FDN2103"
            "contract-by-value;FDN2099"
            "non-conforming-contract-borrow;FDN2011"
            "duplicate-contract-implementation;FDN2093"
            "empty-contract;FDN2090"
            "use-after-own-method;FDN2065"
            "extends-non-contract;FDN2140"
            "duplicate-contract-parent;FDN2141"
            "contract-inheritance-cycle;FDN2142"
            "contract-inherited-conflict;FDN2143"
            "contract-default-ambiguity;FDN2144"
            "delegation-unknown-field;FDN2146"
            "delegation-non-conforming;FDN2147"
            "contract-own-default;FDN2148"
            "delegation-own-method;FDN2149"
            "own-contract-use-after-move;FDN2065")
        list(GET method_case 0 method_name)
        list(GET method_case 1 method_code)
        add_test(
            NAME compiler.check.${method_name}
            COMMAND ${CMAKE_COMMAND}
                -DCOMPILER=$<TARGET_FILE:foundationc>
                -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/reject/${method_name}.fn
                -DCODE=${method_code}
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-reject.cmake
        )
    endforeach()
    foreach(closure_case IN ITEMS
            "closure-implicit-capture;FDN2120"
            "closure-duplicate-capture;FDN2121"
            "closure-capture-parameter;FDN2122"
            "closure-own-existing-borrow;FDN2123"
            "closure-edit-immutable;FDN2124"
            "closure-conflicting-capture;FDN2125"
            "collection-changed-while-read;FDN2073"
            "closure-capture-consume;FDN2126"
            "closure-borrow-return;FDN2127"
            "closure-borrow-struct;FDN2127"
            "closure-borrow-enum;FDN2127"
            "closure-borrow-array;FDN2127"
            "closure-not-callable;FDN2128"
            "closure-signature-mismatch;FDN2011"
            "closure-inference-context;FDN2184"
            "closure-inference-parameter-context;FDN2184"
            "closure-inference-return-context;FDN2184"
            "closure-inference-arity;FDN2184"
            "closure-inference-mode;FDN2011"
            "closure-use-after-own-capture;FDN2065"
            "closure-edit-alias;FDN2073"
            "closure-view-move;FDN2067"
            "closure-var-capture-view;FDN2119"
            "closure-var-capture-edit;FDN1192"
            "closure-var-capture-transfer;FDN2185")
        list(GET closure_case 0 closure_name)
        list(GET closure_case 1 closure_code)
        add_test(
            NAME compiler.check.${closure_name}
            COMMAND ${CMAKE_COMMAND}
                -DCOMPILER=$<TARGET_FILE:foundationc>
                -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/reject/${closure_name}.fn
                -DCODE=${closure_code}
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-reject.cmake
        )
    endforeach()
    foreach(function_value_case IN ITEMS
            "array-equality;FDN2012"
            "function-value-equality;FDN2012"
            "function-value-unresolved-generic;FDN2045")
        list(GET function_value_case 0 function_value_name)
        list(GET function_value_case 1 function_value_code)
        add_test(
            NAME compiler.check.${function_value_name}
            COMMAND ${CMAKE_COMMAND}
                -DCOMPILER=$<TARGET_FILE:foundationc>
                -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/reject/${function_value_name}.fn
                -DCODE=${function_value_code}
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-reject.cmake
        )
    endforeach()
    foreach(c_abi_case IN ITEMS
            "c-abi-generic;FDN2112"
            "c-abi-return;FDN2113"
            "c-abi-owner;FDN2114"
            "c-abi-function;FDN2114"
            "c-abi-task;FDN2114"
            "c-abi-task-internal;FDN2114"
            "c-abi-edit-slice;FDN2114"
            "c-abi-duplicate-symbol;FDN2111"
            "c-abi-reserved-export;FDN2115"
            "c-abi-reserved-import;FDN2115"
            "c-abi-keyword-symbol;FDN2110"
            "c-abi-cpp-keyword-symbol;FDN2110"
            "c-abi-struct-parameter;FDN2114"
            "c-abi-method;FDN2117"
            "c-abi-main;FDN2116"
            "c-abi-unknown-abi;FDN1113"
            "c-callback-ambiguous;FDN2512"
            "c-callback-edit-capture;FDN2513"
            "borrowed-literal-transfer;FDN2127"
            "hex-integer-malformed;FDN1016"
            "reserved-parameter-name;FDN1018"
            "c-callback-readonly;FDN2077"
            "c-variadic-string;FDN2510"
            "c-variadic-unsafe;FDN2213"
            "c-variadic-body;FDN2511"
            "c-variadic-local;FDN2511"
            "c-variadic-pointer-unsafe;FDN2213"
            "c-variadic-pointer-fixed;FDN2511")
        list(GET c_abi_case 0 c_abi_name)
        list(GET c_abi_case 1 c_abi_code)
        add_test(
            NAME compiler.check.${c_abi_name}
            COMMAND ${CMAKE_COMMAND}
                -DCOMPILER=$<TARGET_FILE:foundationc>
                -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/reject/${c_abi_name}.fn
                -DCODE=${c_abi_code}
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-reject.cmake
        )
    endforeach()
    foreach(raw_pointer_case IN ITEMS
            "unsafe-missing-proof;FDN2212"
            "raw-call-safe;FDN2213"
            "raw-null-safe;FDN2213"
            "raw-dereference-safe;FDN2213"
            "raw-const-write;FDN2077"
            "raw-void-dereference;FDN2214"
            "raw-unsupported-pointee;FDN2214"
            "pointer-cast-values;FDN2010"
            "pointer-cast-type;FDN2043"
            "pointer-cast-source;FDN2214"
            "pointer-cast-result;FDN2214"
            "syscall-safe;FDN2530"
            "syscall-argument;FDN2530"
            "syscall-arity;FDN2530"
            "syscall-name;FDN2530"
            "address-of-temporary;FDN2506"
            "address-of-safe;FDN2213"
            "volatile-read-type;FDN2507"
            "volatile-write-const;FDN2507"
            "c-data-initializer;FDN2514"
            "c-data-unsafe;FDN2213"
            "c-data-threadlocal-const;FDN2516"
            "c-data-type;FDN2500"
            "c-data-const-write;FDN2077"
            "union-layout;FDN2500"
            "union-read-safe;FDN2504"
            "union-literal-fields;FDN2504"
            "union-drop;FDN2504"
            "bits-width;FDN2503"
            "bits-type;FDN2503"
            "bitfield-address;FDN2506"
            "offsetof-bitfield;FDN2505")
        list(GET raw_pointer_case 0 raw_pointer_name)
        list(GET raw_pointer_case 1 raw_pointer_code)
        add_test(
            NAME compiler.check.${raw_pointer_name}
            COMMAND ${CMAKE_COMMAND}
                -DCOMPILER=$<TARGET_FILE:foundationc>
                -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/reject/${raw_pointer_name}.fn
                -DCODE=${raw_pointer_code}
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-reject.cmake
        )
    endforeach()
    foreach(local_variable_case IN ITEMS
            "local-variable-untyped;FDN2570"
            "local-variable-both;FDN2570"
            "local-variable-plain;FDN2572"
            "local-variable-value;FDN2571"
            "local-variable-member;FDN2571"
            "local-variable-transfer;FDN2185"
            "local-variable-escape;FDN2127"
            "local-variable-return;FDN2011"
            "local-variable-attribute;FDN2516")
        list(GET local_variable_case 0 local_variable_name)
        list(GET local_variable_case 1 local_variable_code)
        add_test(
            NAME compiler.check.${local_variable_name}
            COMMAND ${CMAKE_COMMAND}
                -DCOMPILER=$<TARGET_FILE:foundationc>
                -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/reject/${local_variable_name}.fn
                -DCODE=${local_variable_code}
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-reject.cmake
        )
    endforeach()
    foreach(vector_case IN ITEMS
            "vector-element;FDN2541"
            "vector-width;FDN2541"
            "vector-type-parameter;FDN2541"
            "vector-shuffle-index;FDN2541"
            "vector-message;FDN2011"
            "vector-import;FDN3009"
            "vector-alias;FDN3009"
            "vector-private;FDN3009"
            "vector-declared-integer;FDN1063")
        list(GET vector_case 0 vector_name)
        list(GET vector_case 1 vector_code)
        add_test(
            NAME compiler.check.${vector_name}
            COMMAND ${CMAKE_COMMAND}
                -DCOMPILER=$<TARGET_FILE:foundationc>
                -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/reject/${vector_name}.fn
                -DCODE=${vector_code}
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-reject.cmake
        )
    endforeach()
    foreach(local_variable_panic IN ITEMS
            "local-variable-reentrant:Count.is.already.being.accessed"
            "local-list-reentrant:Names.is.already.being.accessed"
            "local-list-reentrant-task:Names.is.already.being.accessed"
            "local-variable-initializer:Count.was.accessed.during.its.own.initialization")
        string(REPLACE ":" ";" local_variable_parts ${local_variable_panic})
        list(GET local_variable_parts 0 local_variable_name)
        list(GET local_variable_parts 1 local_variable_pattern)
        foreach(backend IN ITEMS llvm c)
            add_test(
                NAME compiler.run.${local_variable_name}-${backend}
                COMMAND ${CMAKE_COMMAND}
                    -DCOMPILER=$<TARGET_FILE:foundationc>
                    -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/panic/${local_variable_name}.fn
                    -DPATTERN=${local_variable_pattern}
                    -DBACKEND=${backend}
                    -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-fail.cmake
            )
        endforeach()
    endforeach()
    add_test(
        NAME compiler.emit-c.c-layout-plain-fields
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/c-layout-plain-fields.fn
            -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/c-layout-plain-fields.c
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-c-layout-plain.cmake
    )
    if(NOT MSVC)
        string(REPEAT "abcd" 1024 long_literal)
        file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/long-literal.fn"
            "fn main() i32 {\n    print(\"${long_literal}\")\n    0\n}\n")
        add_test(
            NAME compiler.emit-c.long-literal
            COMMAND ${CMAKE_COMMAND}
                -DCOMPILER=$<TARGET_FILE:foundationc>
                -DC_COMPILER=${CMAKE_C_COMPILER}
                -DSOURCE=${CMAKE_CURRENT_BINARY_DIR}/long-literal.fn
                -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/long-literal.c
                -DRUNTIME_INCLUDE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/include
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-c-warnings.cmake
        )
        add_test(
            NAME compiler.emit-c.let-else-unused
            COMMAND ${CMAKE_COMMAND}
                -DCOMPILER=$<TARGET_FILE:foundationc>
                -DC_COMPILER=${CMAKE_C_COMPILER}
                -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/let-else-unused.fn
                -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/let-else-unused.c
                -DRUNTIME_INCLUDE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/include
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-c-warnings.cmake
        )
        add_test(
            NAME compiler.emit-c.tasks
            COMMAND ${CMAKE_COMMAND}
                -DCOMPILER=$<TARGET_FILE:foundationc>
                -DC_COMPILER=${CMAKE_C_COMPILER}
                -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/tasks.fn
                -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/tasks.c
                -DRUNTIME_INCLUDE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/include
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-c-warnings.cmake
        )
        add_test(
            NAME compiler.emit-c.slice-loan-view
            COMMAND ${CMAKE_COMMAND}
                -DCOMPILER=$<TARGET_FILE:foundationc>
                -DC_COMPILER=${CMAKE_C_COMPILER}
                -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/slice-loan-view.fn
                -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/slice-loan-view.c
                -DRUNTIME_INCLUDE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/include
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-c-warnings.cmake
        )
    endif()
    add_test(
        NAME compiler.check.syscall-target
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/reject/syscall-target.fn
            -DCODE=FDN2531
            -DTARGET=macos
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-reject.cmake
    )
    if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND
       CMAKE_SYSTEM_PROCESSOR MATCHES "^(x86_64|AMD64|aarch64|arm64)$")
        foreach(syscall_backend IN ITEMS c llvm)
            add_test(
                NAME compiler.run.linux-syscall-${syscall_backend}
                COMMAND ${CMAKE_COMMAND}
                    -DCOMPILER=$<TARGET_FILE:foundationc>
                    -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/linux-syscall.fn
                    -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/linux-syscall.out
                    -DBACKEND=${syscall_backend}
                    -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run.cmake
            )
        endforeach()
    endif()
    add_test(
        NAME compiler.check.variant-named-binding
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/reject/variant-named-binding.fn
            -DCODE=FDN2550
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-reject.cmake
    )
    add_test(
        NAME compiler.check.c-layout-field
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/reject/c-layout-field.fn
            -DCODE=FDN2500
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-reject.cmake
    )
    add_test(
        NAME compiler.check.c-layout-argument
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/reject/c-layout-argument.fn
            -DCODE=FDN2500
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-reject.cmake
    )
    add_test(
        NAME compiler.check.c-layout-empty-array
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/reject/c-layout-empty-array.fn
            -DCODE=FDN2500
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-reject.cmake
    )
    add_test(
        NAME compiler.check.c-layout-generic
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/reject/c-layout-generic.fn
            -DCODE=FDN2500
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-reject.cmake
    )
    add_test(
        NAME compiler.check.c-layout-target
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/reject/c-layout-target.fn
            -DCODE=FDN2500
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-reject.cmake
    )
    add_test(
        NAME compiler.check.offset-of-field
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/reject/offset-of-field.fn
            -DCODE=FDN2505
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-reject.cmake
    )
    add_test(
        NAME compiler.check.offset-of-plain
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/reject/offset-of-plain.fn
            -DCODE=FDN2505
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-reject.cmake
    )
    add_test(
        NAME compiler.check.c-array-plain-record
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/reject/c-array-plain-record.fn
            -DCODE=FDN2114
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-reject.cmake
    )
    add_test(
        NAME compiler.check.c-layout-packed-borrow
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/reject/c-layout-packed-borrow.fn
            -DCODE=FDN2508
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-reject.cmake
    )
    add_test(
        NAME compiler.check.c-layout-align-power
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/reject/c-layout-align-power.fn
            -DCODE=FDN2502
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-reject.cmake
    )
    add_test(
        NAME compiler.check.c-layout-align-natural
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/reject/c-layout-align-natural.fn
            -DCODE=FDN2502
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-reject.cmake
    )
    add_test(
        NAME compiler.check.c-layout-align-target
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/reject/c-layout-align-target.fn
            -DCODE=FDN2502
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-reject.cmake
    )
    add_test(
        NAME compiler.check.c-layout-flexible-last
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/reject/c-layout-flexible-last.fn
            -DCODE=FDN2501
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-reject.cmake
    )
    add_test(
        NAME compiler.check.c-layout-flexible-type
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/reject/c-layout-flexible-type.fn
            -DCODE=FDN2501
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-reject.cmake
    )
    add_test(
        NAME compiler.check.c-layout-flexible-access
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/reject/c-layout-flexible-access.fn
            -DCODE=FDN2501
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-reject.cmake
    )
    add_test(
        NAME compiler.check.c-layout-flexible-nested
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/reject/c-layout-flexible-nested.fn
            -DCODE=FDN2501
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-reject.cmake
    )
    add_test(
        NAME compiler.check.c-layout-packed-layout
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/reject/c-layout-packed-layout.fn
            -DCODE=FDN2500
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-reject.cmake
    )
    add_test(
        NAME compiler.check.c-layout-flexible-alone
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/reject/c-layout-flexible-alone.fn
            -DCODE=FDN2501
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-reject.cmake
    )
    set(bitfield_expected "${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/c-union-bitfield.out")
    if(WIN32)
        set(bitfield_expected "${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/c-union-bitfield.windows.out")
    endif()
    foreach(c_layout_backend IN ITEMS llvm c)
        add_test(
            NAME compiler.run.c-layout-${c_layout_backend}
            COMMAND ${CMAKE_COMMAND}
                -DCOMPILER=$<TARGET_FILE:foundationc>
                -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/c-layout.fn
                -DNATIVE=${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/c_layout.c
                -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/c-layout.out
                -DBACKEND=${c_layout_backend}
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-native-single.cmake
        )
        add_test(
            NAME compiler.run.c-union-bitfield-${c_layout_backend}
            COMMAND ${CMAKE_COMMAND}
                -DCOMPILER=$<TARGET_FILE:foundationc>
                -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/c-union-bitfield.fn
                -DNATIVE=${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/c_union_bitfield.c
                -DEXPECTED=${bitfield_expected}
                -DBACKEND=${c_layout_backend}
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-native-single.cmake
        )
        add_test(
            NAME compiler.run.bitfield-overflow-${c_layout_backend}
            COMMAND ${CMAKE_COMMAND}
                -DCOMPILER=$<TARGET_FILE:foundationc>
                -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/reject/bitfield-overflow.fn
                -DPATTERN=bitfield.overflow
                -DBACKEND=${c_layout_backend}
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-fail.cmake
        )
        add_test(
            NAME compiler.run.c-layout-packed-${c_layout_backend}
            COMMAND ${CMAKE_COMMAND}
                -DCOMPILER=$<TARGET_FILE:foundationc>
                -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/c-layout-packed.fn
                -DNATIVE=${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/c_layout_packed.c
                -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/c-layout-packed.out
                -DBACKEND=${c_layout_backend}
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-native-single.cmake
        )
    endforeach()
    if(NOT MSVC)
        add_test(
            NAME compiler.emit-c-header.c-layout
            COMMAND ${CMAKE_COMMAND}
                -DCOMPILER=$<TARGET_FILE:foundationc>
                -DC_COMPILER=${CMAKE_C_COMPILER}
                -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/c-layout-header.fn
                -DCHECK=${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/c_layout_header.c
                -DWORK=${CMAKE_CURRENT_BINARY_DIR}/c-layout-header
                -DRUNTIME_INCLUDE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/include
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-c-layout-header.cmake
        )
        add_test(
            NAME compiler.emit-c-header.c-layout-packed
            COMMAND ${CMAKE_COMMAND}
                -DCOMPILER=$<TARGET_FILE:foundationc>
                -DC_COMPILER=${CMAKE_C_COMPILER}
                -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/c-layout-packed-header.fn
                -DCHECK=${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/c_layout_packed_header.c
                -DWORK=${CMAKE_CURRENT_BINARY_DIR}/c-layout-packed-header
                -DRUNTIME_INCLUDE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/include
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-c-layout-header.cmake
        )
        add_test(
            NAME compiler.emit-c-header.c-layout-lead
            COMMAND ${CMAKE_COMMAND}
                -DCOMPILER=$<TARGET_FILE:foundationc>
                -DC_COMPILER=${CMAKE_C_COMPILER}
                -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/c-layout-lead-header.fn
                -DCHECK=${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/c_layout_lead_header.c
                -DWORK=${CMAKE_CURRENT_BINARY_DIR}/c-layout-lead-header
                -DRUNTIME_INCLUDE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/include
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-c-layout-header.cmake
        )
        add_test(
            NAME compiler.emit-c-header.c-data-header
            COMMAND ${CMAKE_COMMAND}
                -DCOMPILER=$<TARGET_FILE:foundationc>
                -DC_COMPILER=${CMAKE_C_COMPILER}
                -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/c-data-header.fn
                -DCHECK=${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/c_data_header.c
                -DWORK=${CMAKE_CURRENT_BINARY_DIR}/c-data-header
                -DRUNTIME_INCLUDE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/include
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-c-layout-header.cmake
        )
    endif()
    add_test(
        NAME compiler.test.variant-payload-nested
        COMMAND $<TARGET_FILE:foundationc> test
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/variant-payload-nested.fn
    )
    if(FOUNDATION_BUILD_FUZZERS)
        foreach(crypto_case IN ITEMS bytes-crypto auth-hs256 auth-web)
            add_test(
                NAME compiler.run.${crypto_case}-sanitized
                COMMAND ${CMAKE_COMMAND}
                    -DCOMPILER=$<TARGET_FILE:foundationc>
                    -DC_COMPILER=${CMAKE_C_COMPILER}
                    -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/${crypto_case}.fn
                    -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/${crypto_case}-sanitized.c
                    -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/${crypto_case}-sanitized
                    -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/${crypto_case}.out
                    -DRUNTIME_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/runtime.c
                    -DRUNTIME_CRYPTO_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/crypto.c
                    -DRUNTIME_INCLUDE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/include
                    -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-sanitized.cmake
            )
        endforeach()
        add_test(
            NAME compiler.run.options-migration-sanitized
            COMMAND ${CMAKE_COMMAND}
                -DCOMPILER=$<TARGET_FILE:foundationc>
                -DC_COMPILER=${CMAKE_C_COMPILER}
                -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/options-migration.fn
                -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/options-migration-sanitized.c
                -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/options-migration-sanitized
                -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/options-migration.out
                -DRUNTIME_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/runtime.c
                -DRUNTIME_INCLUDE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/include
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-sanitized.cmake
        )
        add_test(
            NAME compiler.run.parse-values-sanitized
            COMMAND ${CMAKE_COMMAND}
                -DCOMPILER=$<TARGET_FILE:foundationc>
                -DC_COMPILER=${CMAKE_C_COMPILER}
                -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/parse-values.fn
                -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/parse-values-sanitized.c
                -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/parse-values-sanitized
                -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/parse-values.out
                -DRUNTIME_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/runtime.c
                -DRUNTIME_PARSE_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/parse.c
                -DRUNTIME_INCLUDE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/include
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-sanitized.cmake
        )
        add_test(
            NAME compiler.run.json-stringify-sanitized
            COMMAND ${CMAKE_COMMAND}
                -DCOMPILER=$<TARGET_FILE:foundationc>
                -DC_COMPILER=${CMAKE_C_COMPILER}
                -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/json-stringify.fn
                -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/json-stringify-sanitized.c
                -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/json-stringify-sanitized
                -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/json-stringify.out
                -DRUNTIME_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/runtime.c
                -DRUNTIME_INCLUDE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/include
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-sanitized.cmake
        )
        add_test(
            NAME compiler.run.serializer-sanitized
            COMMAND ${CMAKE_COMMAND}
                -DCOMPILER=$<TARGET_FILE:foundationc>
                -DC_COMPILER=${CMAKE_C_COMPILER}
                -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/serializer.fn
                -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/serializer-sanitized.c
                -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/serializer-sanitized
                -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/serializer.out
                -DRUNTIME_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/runtime.c
                -DRUNTIME_PARSE_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/parse.c
                -DRUNTIME_INCLUDE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/include
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-sanitized.cmake
        )
        add_test(
            NAME compiler.run.example-serializer-sanitized
            COMMAND ${CMAKE_COMMAND}
                -DCOMPILER=$<TARGET_FILE:foundationc>
                -DC_COMPILER=${CMAKE_C_COMPILER}
                -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/examples/serializer
                -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/example-serializer-sanitized.c
                -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/example-serializer-sanitized
                -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/examples/serializer/expected.out
                -DRUNTIME_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/runtime.c
                -DRUNTIME_PARSE_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/parse.c
                -DRUNTIME_INCLUDE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/include
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-sanitized.cmake
        )
        add_test(
            NAME compiler.run.ownership-sanitized
            COMMAND ${CMAKE_COMMAND}
                -DCOMPILER=$<TARGET_FILE:foundationc>
                -DC_COMPILER=${CMAKE_C_COMPILER}
                -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/ownership.fn
                -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/ownership-sanitized.c
                -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/ownership-sanitized
                -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/ownership.out
                -DRUNTIME_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/runtime.c
                -DRUNTIME_INCLUDE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/include
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-sanitized.cmake
        )
        add_test(
            NAME compiler.run.sequences-sanitized
            COMMAND ${CMAKE_COMMAND}
                -DCOMPILER=$<TARGET_FILE:foundationc>
                -DC_COMPILER=${CMAKE_C_COMPILER}
                -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/sequences.fn
                -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/sequences-sanitized.c
                -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/sequences-sanitized
                -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/sequences.out
                -DRUNTIME_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/runtime.c
                -DRUNTIME_INCLUDE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/include
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-sanitized.cmake
        )
        add_test(
            NAME compiler.run.methods-contracts-sanitized
            COMMAND ${CMAKE_COMMAND}
                -DCOMPILER=$<TARGET_FILE:foundationc>
                -DC_COMPILER=${CMAKE_C_COMPILER}
                -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/methods-contracts.fn
                -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/methods-contracts-sanitized.c
                -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/methods-contracts-sanitized
                -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/methods-contracts.out
                -DRUNTIME_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/runtime.c
                -DRUNTIME_INCLUDE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/include
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-sanitized.cmake
        )
        add_test(
            NAME compiler.run.contract-inheritance-sanitized
            COMMAND ${CMAKE_COMMAND}
                -DCOMPILER=$<TARGET_FILE:foundationc>
                -DC_COMPILER=${CMAKE_C_COMPILER}
                -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/contract-inheritance.fn
                -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/contract-inheritance-sanitized.c
                -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/contract-inheritance-sanitized
                -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/contract-inheritance.out
                -DRUNTIME_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/runtime.c
                -DRUNTIME_INCLUDE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/include
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-sanitized.cmake
        )
        add_test(
            NAME compiler.run.closures-sanitized
            COMMAND ${CMAKE_COMMAND}
                -DCOMPILER=$<TARGET_FILE:foundationc>
                -DC_COMPILER=${CMAKE_C_COMPILER}
                -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/closures.fn
                -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/closures-sanitized.c
                -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/closures-sanitized
                -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/closures.out
                -DRUNTIME_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/runtime.c
                -DRUNTIME_INCLUDE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/include
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-sanitized.cmake
        )
        add_test(
            NAME compiler.run.closure-inference-sanitized
            COMMAND ${CMAKE_COMMAND}
                -DCOMPILER=$<TARGET_FILE:foundationc>
                -DC_COMPILER=${CMAKE_C_COMPILER}
                -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/closure-inference.fn
                -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/closure-inference-sanitized.c
                -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/closure-inference-sanitized
                -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/closure-inference.out
                -DRUNTIME_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/runtime.c
                -DRUNTIME_INCLUDE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/include
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-sanitized.cmake
        )
        add_test(
            NAME compiler.run.collections-sanitized
            COMMAND ${CMAKE_COMMAND}
                -DCOMPILER=$<TARGET_FILE:foundationc>
                -DC_COMPILER=${CMAKE_C_COMPILER}
                -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/projects/collections-stress
                -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/collections-sanitized.c
                -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/collections-sanitized
                -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/projects/collections-stress/expected.out
                -DRUNTIME_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/runtime.c
                -DRUNTIME_INCLUDE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/include
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-sanitized.cmake
        )
        add_test(
            NAME compiler.run.ring-values-sanitized
            COMMAND ${CMAKE_COMMAND}
                -DCOMPILER=$<TARGET_FILE:foundationc>
                -DC_COMPILER=${CMAKE_C_COMPILER}
                -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/ring-values.fn
                -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/ring-values-sanitized.c
                -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/ring-values-sanitized
                -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/ring-values.out
                -DNATIVE=${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/ring_native.c
                -DRUNTIME_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/runtime.c
                -DRUNTIME_INCLUDE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/include
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-sanitized.cmake
        )
        add_test(
            NAME compiler.run.align-sanitized
            COMMAND ${CMAKE_COMMAND}
                -DCOMPILER=$<TARGET_FILE:foundationc>
                -DC_COMPILER=${CMAKE_C_COMPILER}
                -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/align.fn
                -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/align-sanitized.c
                -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/align-sanitized
                -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/align.out
                -DRUNTIME_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/runtime.c
                -DRUNTIME_INCLUDE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/include
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-sanitized.cmake
        )
        add_test(
            NAME compiler.run.errors-sanitized
            COMMAND ${CMAKE_COMMAND}
                -DCOMPILER=$<TARGET_FILE:foundationc>
                -DC_COMPILER=${CMAKE_C_COMPILER}
                -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/errors.fn
                -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/errors-sanitized.c
                -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/errors-sanitized
                -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/errors.out
                -DRUNTIME_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/runtime.c
                -DRUNTIME_INCLUDE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/include
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-sanitized.cmake
        )
        add_test(
            NAME compiler.run.caching-sanitized
            COMMAND ${CMAKE_COMMAND}
                -DCOMPILER=$<TARGET_FILE:foundationc>
                -DC_COMPILER=${CMAKE_C_COMPILER}
                -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/caching.fn
                -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/caching-sanitized.c
                -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/caching-sanitized
                -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/caching.out
                -DRUNTIME_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/runtime.c
                -DRUNTIME_CRYPTO_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/crypto.c
                -DRUNTIME_PARSE_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/parse.c
                -DRUNTIME_TASK_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/task.c
                -DRUNTIME_CHANNEL_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/channel.c
                -DRUNTIME_POOL_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/pool.c
                -DRUNTIME_INCLUDE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/include
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-sanitized.cmake
        )
        add_test(
            NAME compiler.run.pooling-sanitized
            COMMAND ${CMAKE_COMMAND}
                -DCOMPILER=$<TARGET_FILE:foundationc>
                -DC_COMPILER=${CMAKE_C_COMPILER}
                -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/pooling.fn
                -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/pooling-sanitized.c
                -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/pooling-sanitized
                -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/pooling.out
                -DRUNTIME_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/runtime.c
                -DRUNTIME_TASK_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/task.c
                -DRUNTIME_CHANNEL_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/channel.c
                -DRUNTIME_POOL_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/pool.c
                -DRUNTIME_INCLUDE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/include
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-sanitized.cmake
        )
        add_test(
            NAME compiler.run.adapters-sanitized
            COMMAND ${CMAKE_COMMAND}
                -DCOMPILER=$<TARGET_FILE:foundationc>
                -DC_COMPILER=${CMAKE_C_COMPILER}
                -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/adapters.fn
                -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/adapters-sanitized.c
                -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/adapters-sanitized
                -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/adapters.out
                -DRUNTIME_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/runtime.c
                -DRUNTIME_TASK_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/task.c
                -DRUNTIME_CANCELLATION_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/cancellation.c
                -DRUNTIME_CHANNEL_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/channel.c
                -DRUNTIME_POOL_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/pool.c
                -DRUNTIME_INCLUDE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/include
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-sanitized.cmake
        )
        if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
            add_test(
                NAME compiler.run.caching-thread-sanitized
                COMMAND ${CMAKE_COMMAND}
                    -DCOMPILER=$<TARGET_FILE:foundationc>
                    -DC_COMPILER=${CMAKE_C_COMPILER}
                    -DTHREAD_SANITIZER=ON
                    -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/caching.fn
                    -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/caching-thread-sanitized.c
                    -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/caching-thread-sanitized
                    -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/caching.out
                    -DRUNTIME_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/runtime.c
                    -DRUNTIME_CRYPTO_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/crypto.c
                    -DRUNTIME_PARSE_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/parse.c
                    -DRUNTIME_TASK_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/task.c
                    -DRUNTIME_CHANNEL_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/channel.c
                    -DRUNTIME_POOL_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/pool.c
                    -DRUNTIME_INCLUDE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/include
                    -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-sanitized.cmake
            )
            add_test(
                NAME compiler.run.pooling-thread-sanitized
                COMMAND ${CMAKE_COMMAND}
                    -DCOMPILER=$<TARGET_FILE:foundationc>
                    -DC_COMPILER=${CMAKE_C_COMPILER}
                    -DTHREAD_SANITIZER=ON
                    -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/pooling.fn
                    -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/pooling-thread-sanitized.c
                    -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/pooling-thread-sanitized
                    -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/pooling.out
                    -DRUNTIME_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/runtime.c
                    -DRUNTIME_TASK_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/task.c
                    -DRUNTIME_CHANNEL_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/channel.c
                    -DRUNTIME_POOL_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/pool.c
                    -DRUNTIME_INCLUDE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/include
                    -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-sanitized.cmake
            )
            add_test(
                NAME compiler.run.adapters-thread-sanitized
                COMMAND ${CMAKE_COMMAND}
                    -DCOMPILER=$<TARGET_FILE:foundationc>
                    -DC_COMPILER=${CMAKE_C_COMPILER}
                    -DTHREAD_SANITIZER=ON
                    -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/adapters.fn
                    -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/adapters-thread-sanitized.c
                    -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/adapters-thread-sanitized
                    -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/adapters.out
                    -DRUNTIME_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/runtime.c
                    -DRUNTIME_TASK_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/task.c
                    -DRUNTIME_CANCELLATION_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/cancellation.c
                    -DRUNTIME_CHANNEL_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/channel.c
                    -DRUNTIME_POOL_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/pool.c
                    -DRUNTIME_INCLUDE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/include
                    -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-sanitized.cmake
            )
        endif()
        foreach(cross_executor_case IN ITEMS worker-pool-channel safemap lock fsm-concurrent)
            add_test(
                NAME compiler.run.${cross_executor_case}-sanitized
                COMMAND ${CMAKE_COMMAND}
                    -DCOMPILER=$<TARGET_FILE:foundationc>
                    -DC_COMPILER=${CMAKE_C_COMPILER}
                    -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/${cross_executor_case}.fn
                    -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/${cross_executor_case}-sanitized.c
                    -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/${cross_executor_case}-sanitized
                    -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/${cross_executor_case}.out
                    -DRUNTIME_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/runtime.c
                    -DRUNTIME_TASK_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/task.c
                    -DRUNTIME_CHANNEL_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/channel.c
                    -DRUNTIME_POOL_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/pool.c
                    -DRUNTIME_INCLUDE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/include
                    -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-sanitized.cmake
            )
            if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
                add_test(
                    NAME compiler.run.${cross_executor_case}-thread-sanitized
                    COMMAND ${CMAKE_COMMAND}
                        -DCOMPILER=$<TARGET_FILE:foundationc>
                        -DC_COMPILER=${CMAKE_C_COMPILER}
                        -DTHREAD_SANITIZER=ON
                        -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/${cross_executor_case}.fn
                        -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/${cross_executor_case}-thread-sanitized.c
                        -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/${cross_executor_case}-thread-sanitized
                        -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/${cross_executor_case}.out
                        -DRUNTIME_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/runtime.c
                        -DRUNTIME_TASK_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/task.c
                        -DRUNTIME_CHANNEL_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/channel.c
                        -DRUNTIME_POOL_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/pool.c
                        -DRUNTIME_INCLUDE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/include
                        -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-sanitized.cmake
                )
            endif()
        endforeach()
        add_test(
            NAME compiler.run.scheduler-sanitized
            COMMAND ${CMAKE_COMMAND}
                -DCOMPILER=$<TARGET_FILE:foundationc>
                -DC_COMPILER=${CMAKE_C_COMPILER}
                -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/scheduler.fn
                -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/scheduler-sanitized.c
                -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/scheduler-sanitized
                -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/scheduler.out
                -DRUNTIME_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/runtime.c
                -DRUNTIME_PARSE_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/parse.c
                -DRUNTIME_CRYPTO_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/crypto.c
                -DRUNTIME_TASK_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/task.c
                -DRUNTIME_CANCELLATION_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/cancellation.c
                -DRUNTIME_CHANNEL_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/channel.c
                -DRUNTIME_POOL_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/pool.c
                -DRUNTIME_BLOCKING_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/blocking.c
                -DRUNTIME_REACTOR_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/reactor.c
                -DRUNTIME_RESILIENCY_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/resiliency.c
                -DRUNTIME_NET_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/net.c
                -DRUNTIME_INCLUDE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/include
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-sanitized.cmake
        )
        if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
            add_test(
                NAME compiler.run.scheduler-thread-sanitized
                COMMAND ${CMAKE_COMMAND}
                    -DCOMPILER=$<TARGET_FILE:foundationc>
                    -DC_COMPILER=${CMAKE_C_COMPILER}
                    -DTHREAD_SANITIZER=ON
                    -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/scheduler.fn
                    -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/scheduler-thread-sanitized.c
                    -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/scheduler-thread-sanitized
                    -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/scheduler.out
                    -DRUNTIME_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/runtime.c
                    -DRUNTIME_PARSE_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/parse.c
                    -DRUNTIME_CRYPTO_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/crypto.c
                    -DRUNTIME_TASK_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/task.c
                    -DRUNTIME_CANCELLATION_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/cancellation.c
                    -DRUNTIME_CHANNEL_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/channel.c
                    -DRUNTIME_POOL_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/pool.c
                    -DRUNTIME_BLOCKING_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/blocking.c
                    -DRUNTIME_REACTOR_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/reactor.c
                    -DRUNTIME_RESILIENCY_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/resiliency.c
                    -DRUNTIME_NET_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/net.c
                    -DRUNTIME_INCLUDE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/include
                    -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-sanitized.cmake
            )
        endif()
        add_test(
            NAME compiler.run.secrets-concurrent-sanitized
            COMMAND ${CMAKE_COMMAND}
                -DCOMPILER=$<TARGET_FILE:foundationc>
                -DC_COMPILER=${CMAKE_C_COMPILER}
                -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/secrets-concurrent.fn
                -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/secrets-concurrent-sanitized.c
                -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/secrets-concurrent-sanitized
                -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/secrets-concurrent.out
                -DRUNTIME_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/runtime.c
                -DRUNTIME_CRYPTO_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/crypto.c
                -DRUNTIME_TASK_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/task.c
                -DRUNTIME_CANCELLATION_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/cancellation.c
                -DRUNTIME_CHANNEL_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/channel.c
                -DRUNTIME_POOL_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/pool.c
                -DRUNTIME_BLOCKING_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/blocking.c
                -DRUNTIME_INCLUDE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/include
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-sanitized.cmake
        )
        if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
            add_test(
                NAME compiler.run.secrets-concurrent-thread-sanitized
                COMMAND ${CMAKE_COMMAND}
                    -DCOMPILER=$<TARGET_FILE:foundationc>
                    -DC_COMPILER=${CMAKE_C_COMPILER}
                    -DTHREAD_SANITIZER=ON
                    -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/secrets-concurrent.fn
                    -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/secrets-concurrent-thread-sanitized.c
                    -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/secrets-concurrent-thread-sanitized
                    -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/secrets-concurrent.out
                    -DRUNTIME_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/runtime.c
                    -DRUNTIME_CRYPTO_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/crypto.c
                    -DRUNTIME_TASK_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/task.c
                    -DRUNTIME_CANCELLATION_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/cancellation.c
                    -DRUNTIME_CHANNEL_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/channel.c
                    -DRUNTIME_POOL_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/pool.c
                    -DRUNTIME_BLOCKING_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/blocking.c
                    -DRUNTIME_INCLUDE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/include
                    -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-sanitized.cmake
            )
        endif()
        add_test(
            NAME compiler.run.logger-sanitized
            COMMAND ${CMAKE_COMMAND}
                -DCOMPILER=$<TARGET_FILE:foundationc>
                -DC_COMPILER=${CMAKE_C_COMPILER}
                -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/logger.fn
                -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/logger-sanitized.c
                -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/logger-sanitized
                -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/logger.out
                -DRUNTIME_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/runtime.c
                -DRUNTIME_TASK_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/task.c
                -DRUNTIME_CANCELLATION_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/cancellation.c
                -DRUNTIME_CHANNEL_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/channel.c
                -DRUNTIME_INCLUDE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/include
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-sanitized.cmake
        )
        if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
            add_test(
                NAME compiler.run.logger-thread-sanitized
                COMMAND ${CMAKE_COMMAND}
                    -DCOMPILER=$<TARGET_FILE:foundationc>
                    -DC_COMPILER=${CMAKE_C_COMPILER}
                    -DTHREAD_SANITIZER=ON
                    -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/logger.fn
                    -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/logger-thread-sanitized.c
                    -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/logger-thread-sanitized
                    -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/logger.out
                    -DRUNTIME_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/runtime.c
                    -DRUNTIME_TASK_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/task.c
                    -DRUNTIME_CANCELLATION_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/cancellation.c
                    -DRUNTIME_CHANNEL_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/channel.c
                    -DRUNTIME_INCLUDE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/include
                    -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-sanitized.cmake
            )
        endif()
        add_test(
            NAME compiler.run.tracing-sanitized
            COMMAND ${CMAKE_COMMAND}
                -DCOMPILER=$<TARGET_FILE:foundationc>
                -DC_COMPILER=${CMAKE_C_COMPILER}
                -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/tracing.fn
                -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/tracing-sanitized.c
                -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/tracing-sanitized
                -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/tracing.out
                -DRUNTIME_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/runtime.c
                -DRUNTIME_INCLUDE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/include
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-sanitized.cmake
        )
        add_test(
            NAME compiler.run.telemetry-traceparent-sanitized
            COMMAND ${CMAKE_COMMAND}
                -DCOMPILER=$<TARGET_FILE:foundationc>
                -DC_COMPILER=${CMAKE_C_COMPILER}
                -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/telemetry-traceparent.fn
                -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/telemetry-traceparent-sanitized.c
                -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/telemetry-traceparent-sanitized
                -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/telemetry-traceparent.out
                -DRUNTIME_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/runtime.c
                -DRUNTIME_INCLUDE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/include
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-sanitized.cmake
        )
        add_test(
            NAME compiler.run.telemetry-prometheus-sanitized
            COMMAND ${CMAKE_COMMAND}
                -DCOMPILER=$<TARGET_FILE:foundationc>
                -DC_COMPILER=${CMAKE_C_COMPILER}
                -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/telemetry-prometheus.fn
                -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/telemetry-prometheus-sanitized.c
                -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/telemetry-prometheus-sanitized
                -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/telemetry-prometheus.out
                -DRUNTIME_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/runtime.c
                -DRUNTIME_TASK_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/task.c
                -DRUNTIME_CANCELLATION_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/cancellation.c
                -DRUNTIME_CHANNEL_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/channel.c
                -DRUNTIME_INCLUDE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/include
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-sanitized.cmake
        )
        add_test(
            NAME compiler.run.metrics-sanitized
            COMMAND ${CMAKE_COMMAND}
                -DCOMPILER=$<TARGET_FILE:foundationc>
                -DC_COMPILER=${CMAKE_C_COMPILER}
                -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/metrics.fn
                -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/metrics-sanitized.c
                -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/metrics-sanitized
                -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/metrics.out
                -DRUNTIME_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/runtime.c
                -DRUNTIME_INCLUDE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/include
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-sanitized.cmake
        )
        add_test(
            NAME compiler.run.events-sanitized
            COMMAND ${CMAKE_COMMAND}
                -DCOMPILER=$<TARGET_FILE:foundationc>
                -DC_COMPILER=${CMAKE_C_COMPILER}
                -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/events.fn
                -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/events-sanitized.c
                -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/events-sanitized
                -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/events.out
                -DRUNTIME_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/runtime.c
                -DRUNTIME_INCLUDE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/include
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-sanitized.cmake
        )
        add_test(
            NAME compiler.run.hooks-sanitized
            COMMAND ${CMAKE_COMMAND}
                -DCOMPILER=$<TARGET_FILE:foundationc>
                -DC_COMPILER=${CMAKE_C_COMPILER}
                -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/hooks.fn
                -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/hooks-sanitized.c
                -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/hooks-sanitized
                -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/hooks.out
                -DRUNTIME_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/runtime.c
                -DRUNTIME_TASK_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/task.c
                -DRUNTIME_CANCELLATION_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/cancellation.c
                -DRUNTIME_CHANNEL_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/channel.c
                -DRUNTIME_POOL_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/pool.c
                -DRUNTIME_INCLUDE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/include
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-sanitized.cmake
        )
        add_test(
            NAME compiler.run.httpx-vhost-sanitized
            COMMAND ${CMAKE_COMMAND}
                -DCOMPILER=$<TARGET_FILE:foundationc>
                -DC_COMPILER=${CMAKE_C_COMPILER}
                -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/httpx-vhost.fn
                -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/httpx-vhost-sanitized.c
                -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/httpx-vhost-sanitized
                -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/httpx-vhost.out
                -DRUNTIME_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/runtime.c
                -DRUNTIME_CRYPTO_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/crypto.c
                -DRUNTIME_TASK_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/task.c
                -DRUNTIME_CANCELLATION_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/cancellation.c
                -DRUNTIME_CHANNEL_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/channel.c
                -DRUNTIME_POOL_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/pool.c
                -DRUNTIME_INCLUDE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/include
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-sanitized.cmake
        )
        add_test(
            NAME compiler.run.httpx-client-sanitized
            COMMAND ${CMAKE_COMMAND}
                -DCOMPILER=$<TARGET_FILE:foundationc>
                -DC_COMPILER=${CMAKE_C_COMPILER}
                -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/httpx-client.fn
                -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/httpx-client-sanitized.c
                -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/httpx-client-sanitized
                -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/httpx-client.out
                -DRUNTIME_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/runtime.c
                -DRUNTIME_CRYPTO_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/crypto.c
                -DRUNTIME_TASK_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/task.c
                -DRUNTIME_CANCELLATION_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/cancellation.c
                -DRUNTIME_CHANNEL_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/channel.c
                -DRUNTIME_POOL_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/pool.c
                -DRUNTIME_REACTOR_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/reactor.c
                -DRUNTIME_RESILIENCY_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/resiliency.c
                -DRUNTIME_INCLUDE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/include
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-sanitized.cmake
        )
        add_test(
            NAME compiler.run.httpx-network-sanitized
            COMMAND ${CMAKE_COMMAND}
                -DCOMPILER=$<TARGET_FILE:foundationc>
                -DC_COMPILER=${CMAKE_C_COMPILER}
                -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/httpx-network.fn
                -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/httpx-network-sanitized.c
                -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/httpx-network-sanitized
                -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/httpx-network.out
                -DRUNTIME_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/runtime.c
                -DRUNTIME_CRYPTO_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/crypto.c
                -DRUNTIME_TASK_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/task.c
                -DRUNTIME_CANCELLATION_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/cancellation.c
                -DRUNTIME_CHANNEL_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/channel.c
                -DRUNTIME_BLOCKING_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/blocking.c
                -DRUNTIME_POOL_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/pool.c
                -DRUNTIME_REACTOR_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/reactor.c
                -DRUNTIME_RESILIENCY_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/resiliency.c
                -DRUNTIME_NET_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/net.c
                -DRUNTIME_INCLUDE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/include
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-sanitized.cmake
        )
        foreach(httpx_policy_case IN ITEMS httpx-transport-policy httpx-upload httpx-tls-validation)
            add_test(
                NAME compiler.run.${httpx_policy_case}-sanitized
                COMMAND ${CMAKE_COMMAND}
                    -DCOMPILER=$<TARGET_FILE:foundationc>
                    -DC_COMPILER=${CMAKE_C_COMPILER}
                    -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/${httpx_policy_case}.fn
                    -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/${httpx_policy_case}-sanitized.c
                    -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/${httpx_policy_case}-sanitized
                    -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/${httpx_policy_case}.out
                    -DRUNTIME_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/runtime.c
                    -DRUNTIME_CRYPTO_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/crypto.c
                    -DRUNTIME_TASK_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/task.c
                    -DRUNTIME_CANCELLATION_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/cancellation.c
                    -DRUNTIME_CHANNEL_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/channel.c
                    -DRUNTIME_BLOCKING_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/blocking.c
                    -DRUNTIME_POOL_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/pool.c
                    -DRUNTIME_REACTOR_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/reactor.c
                    -DRUNTIME_RESILIENCY_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/resiliency.c
                    -DRUNTIME_NET_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/net.c
                    -DRUNTIME_INCLUDE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/include
                    -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-sanitized.cmake
            )
        endforeach()
        if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
            foreach(httpx_policy_case IN ITEMS httpx-transport-policy httpx-upload httpx-tls-validation)
                add_test(
                    NAME compiler.run.${httpx_policy_case}-thread-sanitized
                    COMMAND ${CMAKE_COMMAND}
                        -DCOMPILER=$<TARGET_FILE:foundationc>
                        -DC_COMPILER=${CMAKE_C_COMPILER}
                        -DTHREAD_SANITIZER=ON
                        -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/${httpx_policy_case}.fn
                        -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/${httpx_policy_case}-thread-sanitized.c
                        -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/${httpx_policy_case}-thread-sanitized
                        -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/${httpx_policy_case}.out
                        -DRUNTIME_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/runtime.c
                        -DRUNTIME_CRYPTO_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/crypto.c
                        -DRUNTIME_TASK_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/task.c
                        -DRUNTIME_CANCELLATION_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/cancellation.c
                        -DRUNTIME_CHANNEL_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/channel.c
                        -DRUNTIME_BLOCKING_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/blocking.c
                        -DRUNTIME_POOL_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/pool.c
                        -DRUNTIME_REACTOR_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/reactor.c
                        -DRUNTIME_RESILIENCY_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/resiliency.c
                        -DRUNTIME_NET_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/net.c
                        -DRUNTIME_INCLUDE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/include
                        -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-sanitized.cmake
                )
            endforeach()
            add_test(
                NAME compiler.run.fs-watch-thread-sanitized
                COMMAND ${CMAKE_COMMAND}
                    -DCOMPILER=$<TARGET_FILE:foundationc>
                    -DC_COMPILER=${CMAKE_C_COMPILER}
                    -DTHREAD_SANITIZER=ON
                    -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/fs-watch.fn
                    -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/fs-watch-thread-sanitized.c
                    -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/fs-watch-thread-sanitized
                    -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/fs-watch.out
                    -DNATIVE=${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/watch_native.c
                    -DRUNTIME_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/runtime.c
                    -DRUNTIME_TASK_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/task.c
                    -DRUNTIME_CANCELLATION_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/cancellation.c
                    -DRUNTIME_CHANNEL_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/channel.c
                    -DRUNTIME_REACTOR_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/reactor.c
                    -DRUNTIME_WATCH_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/watch.c
                    -DRUNTIME_INCLUDE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/include
                    -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-sanitized.cmake
            )
            add_test(
                NAME compiler.run.hooks-thread-sanitized
                COMMAND ${CMAKE_COMMAND}
                    -DCOMPILER=$<TARGET_FILE:foundationc>
                    -DC_COMPILER=${CMAKE_C_COMPILER}
                    -DTHREAD_SANITIZER=ON
                    -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/hooks.fn
                    -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/hooks-thread-sanitized.c
                    -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/hooks-thread-sanitized
                    -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/hooks.out
                    -DRUNTIME_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/runtime.c
                    -DRUNTIME_TASK_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/task.c
                    -DRUNTIME_CANCELLATION_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/cancellation.c
                    -DRUNTIME_CHANNEL_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/channel.c
                    -DRUNTIME_POOL_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/pool.c
                    -DRUNTIME_INCLUDE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/include
                    -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-sanitized.cmake
            )
        endif()
        add_test(
            NAME compiler.run.events-concurrent-sanitized
            COMMAND ${CMAKE_COMMAND}
                -DCOMPILER=$<TARGET_FILE:foundationc>
                -DC_COMPILER=${CMAKE_C_COMPILER}
                -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/events-concurrent.fn
                -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/events-concurrent-sanitized.c
                -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/events-concurrent-sanitized
                -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/events-concurrent.out
                -DRUNTIME_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/runtime.c
                -DRUNTIME_TASK_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/task.c
                -DRUNTIME_CANCELLATION_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/cancellation.c
                -DRUNTIME_CHANNEL_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/channel.c
                -DRUNTIME_INCLUDE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/include
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-sanitized.cmake
        )
        add_test(
            NAME compiler.run.contract-project-sanitized
            COMMAND ${CMAKE_COMMAND}
                -DCOMPILER=$<TARGET_FILE:foundationc>
                -DC_COMPILER=${CMAKE_C_COMPILER}
                -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/examples/contracts/app
                -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/contract-project-sanitized.c
                -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/contract-project-sanitized
                -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/examples/contracts/expected.out
                -DRUNTIME_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/runtime.c
                -DRUNTIME_INCLUDE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/include
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-sanitized.cmake
        )
        add_test(
            NAME compiler.run.c-abi-sanitized
            COMMAND ${CMAKE_COMMAND}
                -DCOMPILER=$<TARGET_FILE:foundationc>
                -DC_COMPILER=${CMAKE_C_COMPILER}
                -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/examples/c-abi
                -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/c-abi-sanitized.c
                -DHEADER=${CMAKE_CURRENT_BINARY_DIR}/foundation_abi.h
                -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/c-abi-sanitized
                -DNATIVE=${CMAKE_CURRENT_SOURCE_DIR}/examples/c-abi/native/native.c
                -DNATIVE_SECOND=${CMAKE_CURRENT_SOURCE_DIR}/examples/c-abi/native/support.c
                -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/examples/c-abi/expected.out
                -DRUNTIME_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/runtime.c
                -DRUNTIME_INCLUDE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/include
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-native-sanitized.cmake
        )
        add_test(
            NAME compiler.run.task-suspension-sanitized
            COMMAND ${CMAKE_COMMAND}
                -DCOMPILER=$<TARGET_FILE:foundationc>
                -DC_COMPILER=${CMAKE_C_COMPILER}
                -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/task-suspension.fn
                -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/task-suspension-sanitized.c
                -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/task-suspension-sanitized
                -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/task-suspension.out
                -DRUNTIME_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/runtime.c
                -DRUNTIME_TASK_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/task.c
                -DRUNTIME_CANCELLATION_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/cancellation.c
                -DRUNTIME_INCLUDE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/include
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-sanitized.cmake
        )
        add_test(
            NAME compiler.run.supervisor-sanitized
            COMMAND ${CMAKE_COMMAND}
                -DCOMPILER=$<TARGET_FILE:foundationc>
                -DC_COMPILER=${CMAKE_C_COMPILER}
                -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/supervisor.fn
                -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/supervisor-sanitized.c
                -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/supervisor-sanitized
                -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/supervisor.out
                -DRUNTIME_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/runtime.c
                -DRUNTIME_TASK_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/task.c
                -DRUNTIME_CANCELLATION_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/cancellation.c
                -DRUNTIME_INCLUDE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/include
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-sanitized.cmake
        )
        add_test(
            NAME compiler.run.blocking-native-sanitized
            COMMAND ${CMAKE_COMMAND}
                -DCOMPILER=$<TARGET_FILE:foundationc>
                -DC_COMPILER=${CMAKE_C_COMPILER}
                -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/blocking-native.fn
                -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/blocking-native-sanitized.c
                -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/blocking-native-sanitized
                -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/blocking-native.out
                -DNATIVE=${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/blocking_native.c
                -DRUNTIME_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/runtime.c
                -DRUNTIME_TASK_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/task.c
                -DRUNTIME_CANCELLATION_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/cancellation.c
                -DRUNTIME_CHANNEL_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/channel.c
                -DRUNTIME_BLOCKING_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/blocking.c
                -DRUNTIME_INCLUDE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/include
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-sanitized.cmake
        )
        add_test(
            NAME compiler.run.resiliency-rate-limit-sanitized
            COMMAND ${CMAKE_COMMAND}
                -DCOMPILER=$<TARGET_FILE:foundationc>
                -DC_COMPILER=${CMAKE_C_COMPILER}
                -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/resiliency-rate-limit.fn
                -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/resiliency-rate-limit-sanitized.c
                -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/resiliency-rate-limit-sanitized
                -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/resiliency-rate-limit.out
                -DNATIVE=${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/blocking_native.c
                -DRUNTIME_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/runtime.c
                -DRUNTIME_CRYPTO_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/crypto.c
                -DRUNTIME_TASK_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/task.c
                -DRUNTIME_CANCELLATION_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/cancellation.c
                -DRUNTIME_CHANNEL_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/channel.c
                -DRUNTIME_BLOCKING_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/blocking.c
                -DRUNTIME_REACTOR_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/reactor.c
                -DRUNTIME_NET_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/net.c
                -DRUNTIME_INCLUDE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/include
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-sanitized.cmake
        )
        add_test(
            NAME compiler.run.resiliency-policies-sanitized
            COMMAND ${CMAKE_COMMAND}
                -DCOMPILER=$<TARGET_FILE:foundationc>
                -DC_COMPILER=${CMAKE_C_COMPILER}
                -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/resiliency-policies.fn
                -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/resiliency-policies-sanitized.c
                -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/resiliency-policies-sanitized
                -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/resiliency-policies.out
                -DNATIVE=${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/resiliency_native.c
                -DRUNTIME_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/runtime.c
                -DRUNTIME_TASK_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/task.c
                -DRUNTIME_CANCELLATION_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/cancellation.c
                -DRUNTIME_CHANNEL_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/channel.c
                -DRUNTIME_BLOCKING_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/blocking.c
                -DRUNTIME_REACTOR_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/reactor.c
                -DRUNTIME_RESILIENCY_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/resiliency.c
                -DRUNTIME_INCLUDE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/include
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-sanitized.cmake
        )
        add_test(
            NAME compiler.run.callback-native-sanitized
            COMMAND ${CMAKE_COMMAND}
                -DCOMPILER=$<TARGET_FILE:foundationc>
                -DC_COMPILER=${CMAKE_C_COMPILER}
                -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/callback-native.fn
                -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/callback-native-sanitized.c
                -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/callback-native-sanitized
                -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/callback-native.out
                -DNATIVE=${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/callback_native.c
                -DRUNTIME_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/runtime.c
                -DRUNTIME_TASK_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/task.c
                -DRUNTIME_CANCELLATION_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/cancellation.c
                -DRUNTIME_CHANNEL_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/channel.c
                -DRUNTIME_REACTOR_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/reactor.c
                -DRUNTIME_INCLUDE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/include
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-sanitized.cmake
        )
        add_test(
            NAME compiler.run.fs-watch-sanitized
            COMMAND ${CMAKE_COMMAND}
                -DCOMPILER=$<TARGET_FILE:foundationc>
                -DC_COMPILER=${CMAKE_C_COMPILER}
                -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/fs-watch.fn
                -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/fs-watch-sanitized.c
                -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/fs-watch-sanitized
                -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/fs-watch.out
                -DNATIVE=${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/watch_native.c
                -DRUNTIME_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/runtime.c
                -DRUNTIME_TASK_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/task.c
                -DRUNTIME_CANCELLATION_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/cancellation.c
                -DRUNTIME_CHANNEL_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/channel.c
                -DRUNTIME_REACTOR_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/reactor.c
                -DRUNTIME_WATCH_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/watch.c
                -DRUNTIME_INCLUDE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/include
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-sanitized.cmake
        )
        add_test(
            NAME compiler.run.filesystem-read-text-sanitized
            COMMAND ${CMAKE_COMMAND}
                -DCOMPILER=$<TARGET_FILE:foundationc>
                -DC_COMPILER=${CMAKE_C_COMPILER}
                -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/filesystem-read-text.fn
                -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/filesystem-read-text-sanitized.c
                -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/filesystem-read-text-sanitized
                -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/filesystem-read-text.out
                -DRUNTIME_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/runtime.c
                -DRUNTIME_TASK_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/task.c
                -DRUNTIME_CANCELLATION_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/cancellation.c
                -DRUNTIME_BLOCKING_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/blocking.c
                -DRUNTIME_INCLUDE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/include
                "-DPROGRAM_ARGS=${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/fs/lines.jsonl"
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-sanitized.cmake
        )
        add_test(
            NAME compiler.run.network-tcp-sanitized
            COMMAND ${CMAKE_COMMAND}
                -DCOMPILER=$<TARGET_FILE:foundationc>
                -DC_COMPILER=${CMAKE_C_COMPILER}
                -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/network-tcp.fn
                -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/network-tcp-sanitized.c
                -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/network-tcp-sanitized
                -DNATIVE=${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/net_server.c
                -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/network-tcp.out
                -DRUNTIME_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/runtime.c
                -DRUNTIME_CRYPTO_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/crypto.c
                -DRUNTIME_FS_HOST_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/fs_host.c
                -DRUNTIME_TASK_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/task.c
                -DRUNTIME_CANCELLATION_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/cancellation.c
                -DRUNTIME_BLOCKING_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/blocking.c
                -DRUNTIME_REACTOR_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/reactor.c
                -DRUNTIME_NET_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/net.c
                -DRUNTIME_INCLUDE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/include
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-sanitized.cmake
        )
        add_test(
            NAME compiler.run.web-server-sanitized
            COMMAND ${CMAKE_COMMAND}
                -DCOMPILER=$<TARGET_FILE:foundationc>
                -DC_COMPILER=${CMAKE_C_COMPILER}
                -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/web-server.fn
                -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/web-server-sanitized.c
                -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/web-server-sanitized
                -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/web-server.out
                -DRUNTIME_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/runtime.c
                -DRUNTIME_CRYPTO_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/crypto.c
                -DRUNTIME_TASK_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/task.c
                -DRUNTIME_CANCELLATION_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/cancellation.c
                -DRUNTIME_CHANNEL_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/channel.c
                -DRUNTIME_BLOCKING_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/blocking.c
                -DRUNTIME_REACTOR_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/reactor.c
                -DRUNTIME_NET_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/net.c
                -DRUNTIME_INCLUDE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/include
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-sanitized.cmake
        )
        add_test(
            NAME compiler.run.web-cors-sanitized
            COMMAND ${CMAKE_COMMAND}
                -DCOMPILER=$<TARGET_FILE:foundationc>
                -DC_COMPILER=${CMAKE_C_COMPILER}
                -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/web-cors.fn
                -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/web-cors-sanitized.c
                -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/web-cors-sanitized
                -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/web-cors.out
                -DRUNTIME_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/runtime.c
                -DRUNTIME_CRYPTO_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/crypto.c
                -DRUNTIME_TASK_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/task.c
                -DRUNTIME_CANCELLATION_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/cancellation.c
                -DRUNTIME_BLOCKING_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/blocking.c
                -DRUNTIME_REACTOR_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/reactor.c
                -DRUNTIME_NET_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/net.c
                -DRUNTIME_INCLUDE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/include
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-sanitized.cmake
        )
        add_test(
            NAME compiler.run.web-routing-sanitized
            COMMAND ${CMAKE_COMMAND}
                -DCOMPILER=$<TARGET_FILE:foundationc>
                -DC_COMPILER=${CMAKE_C_COMPILER}
                -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/web-routing.fn
                -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/web-routing-sanitized.c
                -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/web-routing-sanitized
                -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/web-routing.out
                -DRUNTIME_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/runtime.c
                -DRUNTIME_CRYPTO_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/crypto.c
                -DRUNTIME_TASK_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/task.c
                -DRUNTIME_CANCELLATION_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/cancellation.c
                -DRUNTIME_BLOCKING_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/blocking.c
                -DRUNTIME_REACTOR_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/reactor.c
                -DRUNTIME_NET_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/net.c
                -DRUNTIME_INCLUDE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/include
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-sanitized.cmake
        )
        add_test(
            NAME compiler.run.web-middleware-sanitized
            COMMAND ${CMAKE_COMMAND}
                -DCOMPILER=$<TARGET_FILE:foundationc>
                -DC_COMPILER=${CMAKE_C_COMPILER}
                -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/web-middleware.fn
                -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/web-middleware-sanitized.c
                -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/web-middleware-sanitized
                -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/web-middleware.out
                -DRUNTIME_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/runtime.c
                -DRUNTIME_CRYPTO_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/crypto.c
                -DRUNTIME_TASK_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/task.c
                -DRUNTIME_CANCELLATION_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/cancellation.c
                -DRUNTIME_BLOCKING_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/blocking.c
                -DRUNTIME_REACTOR_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/reactor.c
                -DRUNTIME_NET_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/net.c
                -DRUNTIME_INCLUDE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/include
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-sanitized.cmake
        )
        add_test(
            NAME compiler.run.application-host-web-activation-sanitized
            COMMAND ${CMAKE_COMMAND}
                -DCOMPILER=$<TARGET_FILE:foundationc>
                -DC_COMPILER=${CMAKE_C_COMPILER}
                -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/projects/application-host-web-activation
                -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/application-host-web-activation-sanitized.c
                -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/application-host-web-activation-sanitized
                -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/projects/application-host-web-activation/expected.out
                -DRUNTIME_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/runtime.c
                -DRUNTIME_CRYPTO_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/crypto.c
                -DRUNTIME_TASK_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/task.c
                -DRUNTIME_CANCELLATION_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/cancellation.c
                -DRUNTIME_BLOCKING_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/blocking.c
                -DRUNTIME_REACTOR_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/reactor.c
                -DRUNTIME_NET_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/net.c
                -DRUNTIME_INCLUDE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/include
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-sanitized.cmake
        )
        add_test(
            NAME compiler.run.application-host-web-middleware-sanitized
            COMMAND ${CMAKE_COMMAND}
                -DCOMPILER=$<TARGET_FILE:foundationc>
                -DC_COMPILER=${CMAKE_C_COMPILER}
                -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/projects/application-host-web-middleware
                -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/application-host-web-middleware-sanitized.c
                -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/application-host-web-middleware-sanitized
                -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/projects/application-host-web-middleware/expected.out
                -DRUNTIME_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/runtime.c
                -DRUNTIME_CRYPTO_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/crypto.c
                -DRUNTIME_TASK_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/task.c
                -DRUNTIME_CANCELLATION_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/cancellation.c
                -DRUNTIME_BLOCKING_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/blocking.c
                -DRUNTIME_REACTOR_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/reactor.c
                -DRUNTIME_NET_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/net.c
                -DRUNTIME_INCLUDE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/include
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-sanitized.cmake
        )
        add_test(
            NAME compiler.run.web-protocol-errors-sanitized
            COMMAND ${CMAKE_COMMAND}
                -DCOMPILER=$<TARGET_FILE:foundationc>
                -DC_COMPILER=${CMAKE_C_COMPILER}
                -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/web-protocol-errors.fn
                -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/web-protocol-errors-sanitized.c
                -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/web-protocol-errors-sanitized
                -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/accept/web-protocol-errors.out
                -DRUNTIME_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/runtime.c
                -DRUNTIME_CRYPTO_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/crypto.c
                -DRUNTIME_TASK_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/task.c
                -DRUNTIME_CANCELLATION_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/cancellation.c
                -DRUNTIME_BLOCKING_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/blocking.c
                -DRUNTIME_REACTOR_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/reactor.c
                -DRUNTIME_NET_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/net.c
                -DRUNTIME_INCLUDE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/include
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-sanitized.cmake
        )
    endif()
    add_test(
        NAME compiler.check.use-after-move
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/reject/use-after-move.fn
            -DCODE=FDN2065
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-reject.cmake
    )
    add_test(
        NAME compiler.check.new-nonconstruct
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/reject/new-nonconstruct.fn
            -DCODE=FDN2191
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-reject.cmake
    )
    add_test(
        NAME compiler.check.edit-marker-missing
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/reject/edit-marker-missing.fn
            -DCODE=FDN2192
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-reject.cmake
    )
    add_test(
        NAME compiler.check.transfer-marker-missing
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/reject/transfer-marker-missing.fn
            -DCODE=FDN2193
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-reject.cmake
    )
    add_test(
        NAME compiler.check.read-marker-invalid
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/reject/read-marker-invalid.fn
            -DCODE=FDN2194
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-reject.cmake
    )
    add_test(
        NAME compiler.check.use-after-transfer
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/reject/use-after-transfer.fn
            -DCODE=FDN2065
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-reject.cmake
    )
    add_test(
        NAME compiler.check.function-edit-marker-missing
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/reject/function-edit-marker-missing.fn
            -DCODE=FDN2192
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-reject.cmake
    )
    add_test(
        NAME compiler.check.function-transfer-marker-missing
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/reject/function-transfer-marker-missing.fn
            -DCODE=FDN2193
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-reject.cmake
    )
    add_test(
        NAME compiler.check.double-consumption
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/reject/double-consumption.fn
            -DCODE=FDN2065
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-reject.cmake
    )
    add_test(
        NAME compiler.check.move-while-borrowed
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/reject/move-while-borrowed.fn
            -DCODE=FDN2067
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-reject.cmake
    )
    add_test(
        NAME compiler.check.maybe-moved
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/reject/maybe-moved.fn
            -DCODE=FDN2066
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-reject.cmake
    )
    add_test(
        NAME compiler.check.conflicting-borrow
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/reject/conflicting-borrow.fn
            -DCODE=FDN2073
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-reject.cmake
    )
    add_test(
        NAME compiler.check.field-assignment-without-edit
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/reject/field-assignment-without-edit.fn
            -DCODE=FDN2077
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-reject.cmake
    )
    add_test(
        NAME compiler.check.owned-field-move
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/reject/owned-field-move.fn
            -DCODE=FDN2078
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-reject.cmake
    )
    add_test(
        NAME compiler.check.custom-drop-temporary-field
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/reject/custom-drop-temporary-field.fn
            -DCODE=FDN2078
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-reject.cmake
    )
    add_test(
        NAME compiler.check.edit-immutable
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/reject/edit-immutable.fn
            -DCODE=FDN2072
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-reject.cmake
    )
    add_test(
        NAME compiler.check.stored-borrow
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/reject/stored-borrow.fn
            -DCODE=FDN2074
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-reject.cmake
    )
    add_test(
        NAME compiler.check.borrow-return
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/reject/borrow-return.fn
            -DCODE=FDN2063
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-reject.cmake
    )
    add_test(
        NAME compiler.check.borrow-field
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/reject/borrow-field.fn
            -DCODE=FDN2062
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-reject.cmake
    )
    add_test(
        NAME compiler.check.loop-move
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/reject/loop-move.fn
            -DCODE=FDN2079
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-reject.cmake
    )
    add_test(
        NAME compiler.check.short-circuit-move
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/reject/short-circuit-move.fn
            -DCODE=FDN2066
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-reject.cmake
    )
    add_test(
        NAME compiler.run.index-out-of-bounds
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/reject/index-out-of-bounds.fn
            -DPATTERN=index.out.of.bounds
            -DTRACE_PATTERN=index-out-of-bounds.fn:3:11
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-fail.cmake
    )
    add_test(
        NAME compiler.check.empty-array
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/reject/empty-array.fn
            -DCODE=FDN2081
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-reject.cmake
    )
    add_test(
        NAME compiler.check.array-length-mismatch
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/reject/array-length-mismatch.fn
            -DCODE=FDN2082
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-reject.cmake
    )
    add_test(
        NAME compiler.check.array-repeat-owned
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/reject/array-repeat-owned.fn
            -DCODE=FDN2085
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-reject.cmake
    )
    add_test(
        NAME compiler.check.array-repeat-count
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/reject/array-repeat-count.fn
            -DCODE=FDN1086
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-reject.cmake
    )
    add_test(
        NAME compiler.check.array-repeat-length
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/reject/array-repeat-length.fn
            -DCODE=FDN2082
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-reject.cmake
    )
    add_test(
        NAME compiler.check.sequence-read-only-index
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/reject/sequence-read-only-index.fn
            -DCODE=FDN2077
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-reject.cmake
    )
    add_test(
        NAME compiler.check.sequence-read-only-loop
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/reject/sequence-read-only-loop.fn
            -DCODE=FDN2072
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-reject.cmake
    )
    add_test(
        NAME compiler.check.array-transfer
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/reject/array-transfer.fn
            -DCODE=FDN2185
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-reject.cmake
    )
    add_test(
        NAME compiler.check.sequence-index-edits
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/reject/sequence-index-edits.fn
            -DCODE=FDN2073
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-reject.cmake
    )
    add_test(
        NAME compiler.check.sequence-loop-edits
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/reject/sequence-loop-edits.fn
            -DCODE=FDN2073
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-reject.cmake
    )
    add_test(
        NAME compiler.check.sequence-two-loans
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/reject/sequence-two-loans.fn
            -DCODE=FDN2073
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-reject.cmake
    )
    add_test(
        NAME compiler.check.sequence-move-out
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/reject/sequence-move-out.fn
            -DCODE=FDN2083
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-reject.cmake
    )
    add_test(
        NAME compiler.check.sequence-temporary
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/reject/sequence-temporary.fn
            -DCODE=FDN2552
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-reject.cmake
    )
    add_test(
        NAME compiler.check.sequence-attr-type
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/reject/sequence-attr-type.fn
            -DCODE=FDN2551
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-reject.cmake
    )
    add_test(
        NAME compiler.check.sequence-attr-one
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/reject/sequence-attr-one.fn
            -DCODE=FDN2551
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-reject.cmake
    )
    add_test(
        NAME compiler.check.raw-value-move
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/reject/raw-value-move.fn
            -DCODE=FDN2078
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-reject.cmake
    )
    add_test(
        NAME compiler.check.raw-value-safe
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/reject/raw-value-safe.fn
            -DCODE=FDN2213
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-reject.cmake
    )
    foreach(claim_case bytes-claim-safe bytes-claim-value bytes-claim-step)
        add_test(
            NAME compiler.check.${claim_case}
            COMMAND ${CMAKE_COMMAND}
                -DCOMPILER=$<TARGET_FILE:foundationc>
                -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/reject/${claim_case}.fn
                -DCODE=FDN2213
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-reject.cmake
        )
    endforeach()
    add_test(
        NAME compiler.check.raw-value-c
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/reject/raw-value-c.fn
            -DCODE=FDN2214
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-reject.cmake
    )
    add_test(
        NAME compiler.check.raw-value-type
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/reject/raw-value-type.fn
            -DCODE=FDN2011
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-reject.cmake
    )
    add_test(
        NAME compiler.check.mixed-array
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/reject/mixed-array.fn
            -DCODE=FDN2011
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-reject.cmake
    )
    add_test(
        NAME compiler.check.immutable-index
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/reject/immutable-index.fn
            -DCODE=FDN2077
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-reject.cmake
    )
    add_test(
        NAME compiler.check.owned-array-element
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/reject/owned-array-element.fn
            -DCODE=FDN2083
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-reject.cmake
    )
    add_test(
        NAME compiler.check.nested-slice
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/reject/nested-slice.fn
            -DCODE=FDN2080
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-reject.cmake
    )
    add_test(
        NAME compiler.check.negative-array-length
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/reject/negative-array-length.fn
            -DCODE=FDN1080
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-reject.cmake
    )
    add_test(
        NAME compiler.check.large-array-length
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/reject/large-array-length.fn
            -DCODE=FDN2080
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-reject.cmake
    )
    add_test(
        NAME compiler.check.stored-slice
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/reject/stored-slice.fn
            -DCODE=FDN2074
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-reject.cmake
    )
    add_test(
        NAME compiler.check.returned-slice
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/reject/returned-slice.fn
            -DCODE=FDN2063
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-reject.cmake
    )
    add_test(
        NAME compiler.check.string-index
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/reject/string-index.fn
            -DCODE=FDN2084
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-reject.cmake
    )
    add_test(
        NAME compiler.check.negative-index
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/reject/negative-index.fn
            -DCODE=FDN2005
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-reject.cmake
    )
    add_test(
        NAME compiler.check.array-length-overflow
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/reject/array-length-overflow.fn
            -DCODE=FDN1080
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-reject.cmake
    )
    add_test(
        NAME compiler.check.recursive-array
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/reject/recursive-array.fn
            -DCODE=FDN2023
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-reject.cmake
    )
    add_test(
        NAME compiler.check.invalid-utf8
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/invalid-utf8.fn
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-invalid-utf8.cmake
    )
    add_test(
        NAME compiler.check.unhandled-result
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/reject/unhandled-result.fn
            -DCODE=FDN2052
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-reject.cmake
    )
    add_test(
        NAME compiler.check.discarded-result-expression
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/reject/discarded-result-expression.fn
            -DCODE=FDN2051
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-reject.cmake
    )
    add_test(
        NAME compiler.run.panic-trace
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DC_COMPILER=${CMAKE_C_COMPILER}
            -DC_COMPILER_ID=${CMAKE_C_COMPILER_ID}
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/reject/panic-trace.fn
            -DGENERATED=${CMAKE_CURRENT_BINARY_DIR}/panic-trace.c
            -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/panic-trace
            -DRUNTIME_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/runtime.c
            -DRUNTIME_INCLUDE=${CMAKE_CURRENT_SOURCE_DIR}/runtime/include
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-panic.cmake
    )
    add_test(
        NAME compiler.check.generic-inference
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/reject/generic-inference.fn
            -DCODE=FDN2045
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-reject.cmake
    )
    add_test(
        NAME compiler.run.divide-zero
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/reject/divide-zero.fn
            -DPATTERN=division.by.zero
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-fail.cmake
    )
    add_test(
        NAME compiler.run.overflow
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/reject/overflow.fn
            -DPATTERN=i32.overflow
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-fail.cmake
    )
    add_test(
        NAME compiler.run.u64-overflow
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/reject/u64-overflow.fn
            -DPATTERN=u64.overflow
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-fail.cmake
    )
    add_test(
        NAME compiler.run.u64-underflow
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/reject/u64-underflow.fn
            -DPATTERN=u64.overflow
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-fail.cmake
    )
    add_test(
        NAME compiler.run.remainder-zero
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/reject/remainder-zero.fn
            -DPATTERN=remainder.by.zero
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-fail.cmake
    )
    add_test(
        NAME compiler.run.subtract-overflow
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/reject/subtract-overflow.fn
            -DPATTERN=i32.overflow
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-fail.cmake
    )
    add_test(
        NAME compiler.run.multiply-overflow
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/reject/multiply-overflow.fn
            -DPATTERN=i32.overflow
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-fail.cmake
    )
    add_test(
        NAME compiler.run.negate-overflow
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/reject/negate-overflow.fn
            -DPATTERN=i32.overflow
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-fail.cmake
    )
    add_test(
        NAME compiler.run.i8-overflow
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/reject/i8-overflow.fn
            -DPATTERN=i8.overflow
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-fail.cmake
    )
    add_test(
        NAME compiler.run.i64-divide-overflow
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/reject/i64-divide-overflow.fn
            -DPATTERN=i64.overflow
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-run-fail.cmake
    )

    foreach(owned_place_case IN ITEMS
            "replace-non-place;FDN2134"
            "replace-immutable;FDN2135"
            "replace-type-mismatch;FDN2011"
            "replace-consumes-destination;FDN2136"
            "replace-borrowed;FDN2075"
            "replace-borrowed-closure;FDN2127"
            "replace-borrowed-closure-target;FDN2127"
            "destructure-non-struct;FDN2130"
            "destructure-wrong-type;FDN2131"
            "destructure-unknown-field;FDN2025"
            "destructure-duplicate-field;FDN2132"
            "destructure-missing-field;FDN2133"
            "destructure-malformed;FDN1133"
            "destructure-var;FDN1130"
            "destructure-use-after-move;FDN2065"
            "assign-moved-target;FDN2065"
            "assign-maybe-moved-target;FDN2066"
            "receiver-lent-argument;FDN2073"
            "receiver-edited-argument;FDN2073"
            "receiver-lent-loop;FDN2073"
            "receiver-lent-contract;FDN2073"
            "receiver-moved-argument;FDN2067"
            "drop-signature;FDN2137"
            "drop-explicit-call;FDN2138"
            "drop-contract;FDN2138"
            "destructure-custom-drop;FDN2139"
            "captured-place-read;FDN2073"
            "match-guard-edit;FDN2073"
            "text-operand-edited;FDN2073"
            "argument-owner-replaced;FDN2073"
            "select-part-moved;FDN2065"
            "array-loan-length;FDN2011")
        list(GET owned_place_case 0 owned_place_name)
        list(GET owned_place_case 1 owned_place_code)
        add_test(
            NAME compiler.check.${owned_place_name}
            COMMAND ${CMAKE_COMMAND}
                -DCOMPILER=$<TARGET_FILE:foundationc>
                -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cases/reject/${owned_place_name}.fn
                -DCODE=${owned_place_code}
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-reject.cmake
        )
    endforeach()
    add_test(
        NAME compiler.check.project-private-destructure
        COMMAND ${CMAKE_COMMAND}
            -DCOMPILER=$<TARGET_FILE:foundationc>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/projects/private-destructure
            -DCODE=FDN3008
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-reject.cmake
    )
    find_program(FOUNDATION_NODE_EXECUTABLE NAMES node node.exe)
    if(FOUNDATION_NODE_EXECUTABLE)
        add_test(
            NAME compiler.emit.js
            COMMAND ${FOUNDATION_NODE_EXECUTABLE}
                ${CMAKE_CURRENT_SOURCE_DIR}/tests/javascript/emit.test.mjs
                $<TARGET_FILE:foundationc>
        )
        set_tests_properties(compiler.emit.js PROPERTIES
            ENVIRONMENT "FOUNDATION_SDK_ROOT=${CMAKE_CURRENT_SOURCE_DIR}"
        )
        add_test(
            NAME foundation.ui.page
            COMMAND ${FOUNDATION_NODE_EXECUTABLE}
                ${CMAKE_CURRENT_SOURCE_DIR}/tests/javascript/ui.test.mjs
                $<TARGET_FILE:foundationc>
        )
        set_tests_properties(foundation.ui.page PROPERTIES
            ENVIRONMENT "FOUNDATION_SDK_ROOT=${CMAKE_CURRENT_SOURCE_DIR}"
        )
        add_test(
            NAME tools.vite.npm-package
            COMMAND ${FOUNDATION_NODE_EXECUTABLE}
                ${CMAKE_CURRENT_SOURCE_DIR}/tests/javascript/npm-package.test.mjs
                $<TARGET_FILE:foundationc>
        )
        set_tests_properties(tools.vite.npm-package PROPERTIES
            ENVIRONMENT "FOUNDATION_SDK_ROOT=${CMAKE_CURRENT_SOURCE_DIR}"
        )
        add_test(
            NAME tools.vscode
            COMMAND ${FOUNDATION_NODE_EXECUTABLE} --test test/extension.test.js
            WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tools/vscode
        )
    endif()
    if(FOUNDATION_BUILD_FUZZERS OR FOUNDATION_WAMR_SANITIZERS)
        set(foundation_test_sanitizer "address,undefined")
    elseif(FOUNDATION_WAMR_TSAN OR FOUNDATION_OPENSSL_TSAN)
        set(foundation_test_sanitizer "thread")
    endif()
    get_property(foundation_tests DIRECTORY PROPERTY TESTS)
    foreach(test IN LISTS foundation_tests)
        if(foundation_test_sanitizer AND
           test MATCHES "^(runtime[.]memory|compiler[.]emit[.]deferred-frames)$")
            # These ask for more memory than there is and look at how the runtime answers.
            set_property(TEST ${test} APPEND PROPERTY ENVIRONMENT
                "ASAN_OPTIONS=detect_leaks=1:halt_on_error=1:symbolize=0:allocator_may_return_null=1")
        endif()
        if(foundation_test_sanitizer)
            set_property(TEST ${test} APPEND PROPERTY ENVIRONMENT
                "FOUNDATION_TEST_SANITIZER=${foundation_test_sanitizer}")
            if(NOT test STREQUAL "tooling.sdk.relocated" AND
               CMAKE_SYSTEM_NAME STREQUAL "Linux" AND
               (FOUNDATION_BUILD_FUZZERS OR FOUNDATION_WAMR_SANITIZERS OR FOUNDATION_WAMR_TSAN))
                set_property(TEST ${test} APPEND PROPERTY ENVIRONMENT
                    "FOUNDATION_TEST_RUNTIME_SANITIZER=${foundation_test_sanitizer}"
                    "FOUNDATION_TEST_RUNTIME_ARCHIVE=$<TARGET_FILE:foundation_runtime>")
            endif()
        endif()
        if(test MATCHES "^(compiler|providers|packages|abi|tooling)[.]" AND
           NOT test STREQUAL "tooling.sdk.relocated")
            set(test_sdk "${CMAKE_CURRENT_SOURCE_DIR}")
            if(FOUNDATION_STAGE0_SOURCE AND test MATCHES "${FOUNDATION_STAGE0_TESTS}")
                set(test_sdk "${FOUNDATION_STAGE0_ROOT}")
            endif()
            set_property(TEST ${test} APPEND PROPERTY ENVIRONMENT
                "FOUNDATION_SDK_ROOT=${test_sdk}"
                "FOUNDATION_CLANG=${FOUNDATION_SELFHOST_CLANG}"
                "FOUNDATION_C_COMPILER=${FOUNDATION_SELFHOST_C_COMPILER}"
                "FOUNDATION_ARCHIVER=${CMAKE_AR}"
                "FOUNDATION_TEST_RUNTIME_BITCODE=${CMAKE_CURRENT_BINARY_DIR}/runtime/bitcode"
                "FOUNDATION_C_RUNTIME_ARCHIVE=$<$<OR:$<PLATFORM_ID:Linux>,$<PLATFORM_ID:Darwin>>:$<TARGET_FILE:foundation_runtime>>"
            )
        endif()
    endforeach()
endif()
