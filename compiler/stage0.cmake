add_library(foundation_compiler STATIC
    compiler/src/application.cpp
    compiler/src/backend.cpp
    compiler/src/code_standard.cpp
    compiler/src/codegen.cpp
    compiler/src/diagnostic.cpp
    compiler/src/documentation.cpp
    compiler/src/driver.cpp
    compiler/src/formatter.cpp
    compiler/src/fsm.cpp
    compiler/src/imports.cpp
    compiler/src/language_service.cpp
    compiler/src/lexer.cpp
    compiler/src/lint.cpp
    compiler/src/lsp.cpp
    compiler/src/lower.cpp
    compiler/src/llvm_codegen.cpp
    compiler/src/metadata.cpp
    compiler/src/numeric.cpp
    compiler/src/package.cpp
    compiler/src/package_cache.cpp
    compiler/src/package_catalog.cpp
    compiler/src/package_cli.cpp
    compiler/src/package_environment.cpp
    compiler/src/package_export.cpp
    compiler/src/package_interface.cpp
    compiler/src/package_lock.cpp
    compiler/src/package_project.cpp
    compiler/src/package_registry.cpp
    compiler/src/package_resolver.cpp
    compiler/src/package_source.cpp
    compiler/src/parser.cpp
    compiler/src/process.cpp
    compiler/src/project.cpp
    compiler/src/sema.cpp
    compiler/src/sha256.cpp
    compiler/src/sdk.cpp
    compiler/src/target.cpp
    compiler/src/type.cpp
)
target_include_directories(foundation_compiler PUBLIC compiler/include)
target_include_directories(foundation_compiler SYSTEM PRIVATE ${LLVM_INCLUDE_DIRS})
target_compile_options(foundation_compiler PRIVATE ${FOUNDATION_LLVM_DEFINITIONS})
target_link_libraries(foundation_compiler PRIVATE ${FOUNDATION_LLVM_LIBRARIES})
get_filename_component(FOUNDATION_C_COMPILER_NAME "${CMAKE_C_COMPILER}" NAME)
get_filename_component(FOUNDATION_ARCHIVER_NAME "${CMAKE_AR}" NAME)
set_property(SOURCE compiler/src/package.cpp APPEND PROPERTY
    COMPILE_DEFINITIONS FOUNDATION_SDK_VERSION="${PROJECT_VERSION}")
target_compile_definitions(foundation_compiler PRIVATE
    FOUNDATION_C_COMPILER="${FOUNDATION_C_COMPILER_NAME}"
    FOUNDATION_C_COMPILER_ID="${CMAKE_C_COMPILER_ID}"
    FOUNDATION_CLANG="${FOUNDATION_SELFHOST_CLANG}"
    FOUNDATION_ARCHIVER="${FOUNDATION_ARCHIVER_NAME}"
    FOUNDATION_RUNTIME_INCLUDE="${CMAKE_CURRENT_SOURCE_DIR}/runtime/include"
    FOUNDATION_RUNTIME_SOURCE="${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/runtime.c"
    FOUNDATION_RUNTIME_CORE_SOURCE="${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/core.c"
    FOUNDATION_RUNTIME_CORE_PRINT_SOURCE="${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/core_print.c"
    FOUNDATION_RUNTIME_FS_HOST_SOURCE="${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/fs_host.c"
    FOUNDATION_RUNTIME_PROCESS_SOURCE="${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/process.c"
    FOUNDATION_RUNTIME_PROCESS_STREAM_POSIX_SOURCE="${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/process_stream_posix.c"
    FOUNDATION_RUNTIME_PROCESS_STREAM_WINDOWS_SOURCE="${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/process_stream_windows.c"
    FOUNDATION_RUNTIME_PTY_POSIX_SOURCE="${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/pty_posix.c"
    FOUNDATION_RUNTIME_PTY_WINDOWS_SOURCE="${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/pty_windows.c"
    FOUNDATION_RUNTIME_TERMINAL_SOURCE="${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/terminal.c"
    FOUNDATION_RUNTIME_DESKTOP_SOURCE="${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/desktop.c"
    FOUNDATION_RUNTIME_CRYPTO_SOURCE="${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/crypto.c"
    FOUNDATION_RUNTIME_PARSE_SOURCE="${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/parse.c"
    FOUNDATION_RUNTIME_TASK_SOURCE="${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/task.c"
    FOUNDATION_RUNTIME_CANCELLATION_SOURCE="${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/cancellation.c"
    FOUNDATION_RUNTIME_CHANNEL_SOURCE="${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/channel.c"
    FOUNDATION_RUNTIME_BLOCKING_SOURCE="${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/blocking.c"
    FOUNDATION_RUNTIME_POOL_SOURCE="${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/pool.c"
    FOUNDATION_RUNTIME_REACTOR_SOURCE="${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/reactor.c"
    FOUNDATION_RUNTIME_WATCH_SOURCE="${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/watch.c"
    FOUNDATION_RUNTIME_RESILIENCY_SOURCE="${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/resiliency.c"
    FOUNDATION_RUNTIME_NET_SOURCE="${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/net.c"
    FOUNDATION_RUNTIME_PLUGIN_SOURCE="${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/plugin.c"
    FOUNDATION_RUNTIME_PLUGIN_SANDBOX_SOURCE="${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/plugin_sandbox.c"
    FOUNDATION_STANDARD_LIBRARY="${CMAKE_CURRENT_SOURCE_DIR}/std"
    FOUNDATION_FRAMEWORK_LIBRARY="${CMAKE_CURRENT_SOURCE_DIR}/foundation"
    FOUNDATION_SDK_SOURCE_ROOT="${CMAKE_CURRENT_SOURCE_DIR}"
)
if(FOUNDATION_WAMR_SANITIZERS)
    target_compile_definitions(foundation_compiler PRIVATE
        FOUNDATION_GENERATED_ADDRESS_UNDEFINED_SANITIZER=1
    )
elseif(FOUNDATION_WAMR_TSAN OR FOUNDATION_OPENSSL_TSAN)
    target_compile_definitions(foundation_compiler PRIVATE
        FOUNDATION_GENERATED_THREAD_SANITIZER=1
    )
endif()

add_executable(foundationc-stage0 compiler/src/main.cpp)
target_link_libraries(foundationc-stage0 PRIVATE foundation_compiler)

add_executable(foundation-ls-stage0 compiler/src/lsp_main.cpp)
target_link_libraries(foundation-ls-stage0 PRIVATE foundation_compiler)

if(MSVC)
    target_link_options(foundationc-stage0 PRIVATE /STACK:16777216)
    target_link_options(foundation-ls-stage0 PRIVATE /STACK:16777216)
    target_compile_options(foundation_compiler PRIVATE /W4 /permissive- /EHsc)
    target_compile_options(foundationc-stage0 PRIVATE /W4 /permissive- /EHsc)
    target_compile_options(foundation-ls-stage0 PRIVATE /W4 /permissive- /EHsc)
    set_source_files_properties(
        compiler/src/driver.cpp
        compiler/src/llvm_codegen.cpp
        PROPERTIES COMPILE_OPTIONS /wd4702
    )
    if(FOUNDATION_WARNINGS_AS_ERRORS)
        target_compile_options(foundation_compiler PRIVATE /WX)
        target_compile_options(foundationc-stage0 PRIVATE /WX)
        target_compile_options(foundation-ls-stage0 PRIVATE /WX)
    endif()
else()
    target_compile_options(foundation_compiler PRIVATE -Wall -Wextra -Wpedantic)
    target_compile_options(foundationc-stage0 PRIVATE -Wall -Wextra -Wpedantic)
    target_compile_options(foundation-ls-stage0 PRIVATE -Wall -Wextra -Wpedantic)
    if(FOUNDATION_WARNINGS_AS_ERRORS)
        target_compile_options(foundation_compiler PRIVATE -Werror)
        target_compile_options(foundationc-stage0 PRIVATE -Werror)
        target_compile_options(foundation-ls-stage0 PRIVATE -Werror)
    endif()
endif()

if(FOUNDATION_BUILD_FUZZERS)
    target_compile_options(foundation_compiler PRIVATE
        -fsanitize=fuzzer-no-link,address,undefined
    )
    target_compile_definitions(foundation_compiler PRIVATE
        FOUNDATION_GENERATED_ADDRESS_UNDEFINED_SANITIZER=1
    )
    target_link_options(foundationc-stage0 PRIVATE -fsanitize=address,undefined)
    target_link_options(foundation-ls-stage0 PRIVATE -fsanitize=address,undefined)
endif()

function(foundation_stage0_tests)
    add_executable(foundation_compiler_tests compiler/tests/compiler_test.cpp)
    target_link_libraries(foundation_compiler_tests PRIVATE foundation_compiler)
    target_compile_definitions(foundation_compiler_tests PRIVATE
        FOUNDATION_TEST_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}"
    )
    add_executable(foundation_lsp_tests compiler/tests/lsp_test.cpp)
    target_link_libraries(foundation_lsp_tests PRIVATE foundation_compiler)
    add_executable(foundation_formatter_tests compiler/tests/formatter_test.cpp)
    target_link_libraries(foundation_formatter_tests PRIVATE foundation_compiler)
    target_compile_definitions(foundation_formatter_tests PRIVATE
        FOUNDATION_TEST_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}"
    )
    if(FOUNDATION_BUILD_FUZZERS)
        target_link_options(foundation_compiler_tests PRIVATE -fsanitize=address,undefined)
        target_link_options(foundation_lsp_tests PRIVATE -fsanitize=address,undefined)
        target_link_options(foundation_formatter_tests PRIVATE -fsanitize=address,undefined)
    endif()
    if(MSVC)
        target_compile_options(foundation_compiler_tests PRIVATE /W4 /permissive- /EHsc)
        target_compile_options(foundation_lsp_tests PRIVATE /W4 /permissive- /EHsc)
        target_compile_options(foundation_formatter_tests PRIVATE /W4 /permissive- /EHsc)
        target_link_options(foundation_compiler_tests PRIVATE /STACK:16777216)
        target_link_options(foundation_lsp_tests PRIVATE /STACK:16777216)
        target_link_options(foundation_formatter_tests PRIVATE /STACK:16777216)
        if(FOUNDATION_WARNINGS_AS_ERRORS)
            target_compile_options(foundation_compiler_tests PRIVATE /WX)
            target_compile_options(foundation_lsp_tests PRIVATE /WX)
            target_compile_options(foundation_formatter_tests PRIVATE /WX)
        endif()
    else()
        target_compile_options(foundation_compiler_tests PRIVATE -Wall -Wextra -Wpedantic)
        target_compile_options(foundation_lsp_tests PRIVATE -Wall -Wextra -Wpedantic)
        target_compile_options(foundation_formatter_tests PRIVATE -Wall -Wextra -Wpedantic)
        if(FOUNDATION_WARNINGS_AS_ERRORS)
            target_compile_options(foundation_compiler_tests PRIVATE -Werror)
            target_compile_options(foundation_lsp_tests PRIVATE -Werror)
            target_compile_options(foundation_formatter_tests PRIVATE -Werror)
        endif()
    endif()

    add_test(NAME compiler.unit COMMAND foundation_compiler_tests)
    set(FOUNDATION_LSP_TEST_SHARDS "1" CACHE STRING "Number of CTest shards for the LSP suite")
    if(NOT FOUNDATION_LSP_TEST_SHARDS MATCHES "^[1-9][0-9]*$" OR
       FOUNDATION_LSP_TEST_SHARDS GREATER 16)
        message(FATAL_ERROR "FOUNDATION_LSP_TEST_SHARDS must be between 1 and 16")
    endif()
    math(EXPR last_lsp_shard "${FOUNDATION_LSP_TEST_SHARDS} - 1")
    foreach(shard RANGE "${last_lsp_shard}")
        set(suffix "")
        if(last_lsp_shard GREATER 0)
            set(suffix ".${shard}")
        endif()
        add_test(NAME tooling.lsp.unit${suffix}
            COMMAND foundation_lsp_tests --shard "${shard}" "${FOUNDATION_LSP_TEST_SHARDS}")
        add_test(NAME tooling.lsp.selfhost${suffix}
            COMMAND foundation_lsp_tests --shard "${shard}" "${FOUNDATION_LSP_TEST_SHARDS}")
        set_tests_properties(tooling.lsp.selfhost${suffix} PROPERTIES
            ENVIRONMENT
                "FOUNDATION_LS_SERVER=$<TARGET_FILE:foundation-ls>;FOUNDATION_SDK_ROOT=${CMAKE_CURRENT_SOURCE_DIR}"
            TIMEOUT 7200
        )
        if(FOUNDATION_BUILD_FUZZERS)
            set_tests_properties(tooling.lsp.unit${suffix} PROPERTIES TIMEOUT 3600)
        endif()
    endforeach()
    add_test(NAME tooling.formatter.unit COMMAND foundation_formatter_tests)
    add_executable(foundation_package_tests
        compiler/tests/package_test.cpp
        compiler/tests/package_cache_test.cpp
        compiler/tests/package_catalog_test.cpp
        compiler/tests/package_lock_test.cpp
        compiler/tests/package_project_test.cpp
        compiler/tests/package_registry_test.cpp
        compiler/tests/package_resolver_test.cpp
        compiler/tests/package_source_test.cpp
        compiler/tests/sha256_test.cpp
    )
    target_link_libraries(foundation_package_tests PRIVATE foundation_compiler)
    if(FOUNDATION_BUILD_FUZZERS)
        target_link_options(foundation_package_tests PRIVATE -fsanitize=address,undefined)
    endif()
    if(MSVC)
        target_compile_options(foundation_package_tests PRIVATE /W4 /permissive- /EHsc)
        target_link_options(foundation_package_tests PRIVATE /STACK:16777216)
        if(FOUNDATION_WARNINGS_AS_ERRORS)
            target_compile_options(foundation_package_tests PRIVATE /WX)
        endif()
    else()
        target_compile_options(foundation_package_tests PRIVATE -Wall -Wextra -Wpedantic)
        if(FOUNDATION_WARNINGS_AS_ERRORS)
            target_compile_options(foundation_package_tests PRIVATE -Werror)
        endif()
    endif()
    add_test(NAME packages.unit COMMAND foundation_package_tests)
    add_executable(foundation_package_target_tests compiler/tests/package_target_test.cpp)
    target_link_libraries(foundation_package_target_tests PRIVATE foundation_compiler)
    if(FOUNDATION_BUILD_FUZZERS)
        target_link_options(foundation_package_target_tests PRIVATE -fsanitize=address,undefined)
    endif()
    if(MSVC)
        target_compile_options(foundation_package_target_tests PRIVATE /W4 /permissive- /EHsc)
    else()
        target_compile_options(foundation_package_target_tests PRIVATE -Wall -Wextra -Wpedantic)
        if(FOUNDATION_WARNINGS_AS_ERRORS)
            target_compile_options(foundation_package_target_tests PRIVATE -Werror)
        endif()
    endif()
    add_test(NAME packages.target-freestanding COMMAND foundation_package_target_tests)
endfunction()
