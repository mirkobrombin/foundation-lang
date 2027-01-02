if(NOT CMAKE_SYSTEM_NAME STREQUAL "Linux" OR
   NOT CMAKE_SYSTEM_PROCESSOR MATCHES "^(x86_64|amd64|AMD64)$" OR CMAKE_CROSSCOMPILING)
    message(FATAL_ERROR "The host compiler currently requires Linux x86-64")
endif()

set(selfhost "${CMAKE_CURRENT_SOURCE_DIR}/compiler/selfhost")
set(host_sources "${CMAKE_CURRENT_BINARY_DIR}/host-compiler")
file(GLOB sources CONFIGURE_DEPENDS "${selfhost}/src/*.fn")
list(FILTER sources EXCLUDE REGEX "/(driver_llvm_provider|llvm_native|llvm_session|llvm_target|shell_session)\\.fn$")
list(APPEND sources "${CMAKE_CURRENT_LIST_DIR}/driver_host_provider.fn")
file(GLOB host_tests CONFIGURE_DEPENDS "${selfhost}/tests/*.fn")
file(MAKE_DIRECTORY "${host_sources}/tests")
foreach(source IN LISTS host_tests)
    get_filename_component(name "${source}" NAME)
    configure_file("${source}" "${host_sources}/tests/${name}" COPYONLY)
endforeach()
set(inputs)
set(manifest "${host_sources}/sources.txt")
set(stale)
if(EXISTS "${manifest}")
    file(STRINGS "${manifest}" stale)
endif()
set(names)
foreach(source IN LISTS sources)
    get_filename_component(name "${source}" NAME)
    configure_file("${source}" "${host_sources}/src/${name}" COPYONLY)
    list(APPEND inputs "${host_sources}/src/${name}")
    list(APPEND names "${name}")
    list(REMOVE_ITEM stale "${name}")
endforeach()
foreach(name IN LISTS stale)
    if(name MATCHES "^[a-zA-Z0-9_]+[.]fn$")
        file(REMOVE "${host_sources}/src/${name}")
    endif()
endforeach()
list(JOIN names "\n" contents)
file(CONFIGURE OUTPUT "${manifest}" CONTENT "@contents@\n" @ONLY)
list(APPEND inputs "${manifest}")
foreach(name IN ITEMS foundation.package foundation.lock)
    configure_file("${selfhost}/${name}" "${host_sources}/${name}" COPYONLY)
    list(APPEND inputs "${host_sources}/${name}")
endforeach()

if(FOUNDATION_BOOTSTRAP_SOURCE AND FOUNDATION_BOOTSTRAP_COMPILER)
    message(FATAL_ERROR "Select only one bootstrap input")
endif()
if(FOUNDATION_BOOTSTRAP_SOURCE)
    if(FOUNDATION_HOST_BOOTSTRAP_BACKEND STREQUAL "native")
        message(FATAL_ERROR "Native host bootstrap requires a compiler, not generated C")
    endif()
    set(generated "${FOUNDATION_BOOTSTRAP_SOURCE}")
elseif(FOUNDATION_BOOTSTRAP_COMPILER)
    if(FOUNDATION_HOST_BOOTSTRAP_BACKEND STREQUAL "native")
        set(generated "${CMAKE_CURRENT_BINARY_DIR}/host-compiler.o")
        set_source_files_properties("${generated}" PROPERTIES EXTERNAL_OBJECT TRUE)
        set(emit emit-native)
        set(options)
    else()
        set(generated "${CMAKE_CURRENT_BINARY_DIR}/host-compiler.c")
        set(emit emit-c)
        set(options --target linux)
    endif()
    add_custom_command(OUTPUT "${generated}"
        COMMAND "${CMAKE_COMMAND}" -E env "FOUNDATION_SDK_ROOT=${CMAKE_CURRENT_SOURCE_DIR}"
            "${FOUNDATION_BOOTSTRAP_COMPILER}" "${emit}" "${host_sources}" -o "${generated}" ${options}
        DEPENDS ${inputs} "${FOUNDATION_BOOTSTRAP_COMPILER}"
        VERBATIM)
else()
    message(FATAL_ERROR "Provide FOUNDATION_BOOTSTRAP_COMPILER or a host-profile FOUNDATION_BOOTSTRAP_SOURCE")
endif()

add_executable(foundationc "${generated}"
    compiler/src/build_helpers.c
    compiler/src/companion_process.c
    compiler/src/native_state.c
    compiler/src/object_file.c
    compiler/src/process_memory.c
    compiler/src/shell_cache.c
)
target_link_libraries(foundationc PRIVATE foundation_runtime m)
include(GNUInstallDirs)
include(cmake/NativeRuntime.cmake)
add_dependencies(foundationc foundation_native_runtime)
install(TARGETS foundationc RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
include(cmake/InstallLibrary.cmake)
include(CTest)
if(BUILD_TESTING)
    add_test(NAME compiler.host.native
        COMMAND "${CMAKE_COMMAND}" "-DCOMPILER=$<TARGET_FILE:foundationc>"
            "-DCC=${CMAKE_C_COMPILER}" "-DRUNTIME=$<TARGET_FILE:foundation_runtime>"
            "-DWORK=${CMAKE_CURRENT_BINARY_DIR}/native-test"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-native-object.cmake")
    add_test(NAME compiler.host.library
        COMMAND "${CMAKE_COMMAND}" "-DCOMPILER=$<TARGET_FILE:foundationc>"
            "-DCC=${CMAKE_C_COMPILER}" "-DWORK=${CMAKE_CURRENT_BINARY_DIR}/library-test"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-forge-library.cmake")
    add_test(NAME compiler.host.profile
        COMMAND "${CMAKE_COMMAND}" "-DCOMPILER=$<TARGET_FILE:foundationc>"
            "-DCC=${CMAKE_C_COMPILER}" "-DRUNTIME=$<TARGET_FILE:foundation_runtime>"
            "-DWORK=${CMAKE_CURRENT_BINARY_DIR}/profile-test"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-host-profile.cmake")
    add_test(NAME compiler.host.bootstrap
        COMMAND "${CMAKE_COMMAND}" "-DCOMPILER=$<TARGET_FILE:foundationc>"
            "-DCC=${CMAKE_C_COMPILER}" "-DROOT=${CMAKE_CURRENT_SOURCE_DIR}"
            "-DWORK=${CMAKE_CURRENT_BINARY_DIR}/bootstrap-test" "-DGENERATOR=${CMAKE_GENERATOR}"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/assert-host-bootstrap.cmake")
    set_tests_properties(compiler.host.native compiler.host.library compiler.host.profile
        compiler.host.bootstrap PROPERTIES
        ENVIRONMENT "FOUNDATION_SDK_ROOT=${CMAKE_CURRENT_SOURCE_DIR}")
endif()
