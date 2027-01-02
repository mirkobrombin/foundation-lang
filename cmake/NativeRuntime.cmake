# The runtime as native code, for every backend that does not link its bitcode. Without these
# archives each build compiles the runtime again.
# Programs link the first one, which Forge links by itself on Linux. Shared libraries take the
# second one there, and libraries of Foundation packages the third one, which they load together.
# Code for Windows and macOS runs at any address, so one archive serves programs and libraries.
set(native_runtime_folder)
if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND CMAKE_SYSTEM_PROCESSOR MATCHES "^(x86_64|aarch64)$" AND
   CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
    set(native_runtime_folder "${CMAKE_SYSTEM_PROCESSOR}-linux-gnu")
    set(native_runtime_compiler "${CMAKE_C_COMPILER}")
    # A program takes only the functions and the data that it reaches.
    set(native_runtime_options -fstack-clash-protection -ffunction-sections -fdata-sections)
    set(native_runtime_archive "${CMAKE_AR}" rcsD)
elseif(APPLE AND CMAKE_SYSTEM_PROCESSOR MATCHES "^(x86_64|arm64)$" AND
       CMAKE_C_COMPILER_ID MATCHES "Clang")
    string(REPLACE arm64 aarch64 native_runtime_folder "${CMAKE_SYSTEM_PROCESSOR}-macos")
    set(native_runtime_compiler "${CMAKE_C_COMPILER}")
    # A program may ask for an older system than the one that built the SDK.
    set(native_runtime_options -fno-strict-aliasing -mmacosx-version-min=11.0)
    set(native_runtime_archive "${CMAKE_COMMAND}" -E env ZERO_AR_DATE=1 "${CMAKE_AR}" rcs)
elseif(WIN32 AND FOUNDATION_RUNTIME_BITCODE_TRIPLE MATCHES "^(x86_64|aarch64)-pc-windows-msvc")
    # The build links with Clang, so its objects name the same C library as these.
    set(native_runtime_folder "${CMAKE_MATCH_1}-windows-msvc")
    set(native_runtime_compiler "${FOUNDATION_SELFHOST_CLANG}")
    set(native_runtime_options -fno-strict-aliasing)
    set(native_runtime_archive "${CMAKE_AR}" /NOLOGO)
endif()
if(native_runtime_folder)
    set(FOUNDATION_NATIVE_RUNTIME_DIRECTORY "runtime/native/${native_runtime_folder}")
    get_target_property(native_runtime_sources foundation_runtime SOURCES)
    file(GLOB native_runtime_headers CONFIGURE_DEPENDS
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/include/foundation/*.h"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/*.h"
    )
    set(native_runtime_pic -fPIC -fsemantic-interposition)
    if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND CMAKE_SYSTEM_PROCESSOR STREQUAL "x86_64")
        include(CheckCCompilerFlag)
        check_c_compiler_flag(-mtls-dialect=gnu2 FOUNDATION_HAVE_TLS_DESCRIPTORS)
        if(FOUNDATION_HAVE_TLS_DESCRIPTORS)
            list(APPEND native_runtime_pic -mtls-dialect=gnu2)
        endif()
    endif()
    function(foundation_add_native_runtime name output)
        set(archive "${CMAKE_CURRENT_BINARY_DIR}/${FOUNDATION_NATIVE_RUNTIME_DIRECTORY}/${name}")
        set(work "${CMAKE_CURRENT_BINARY_DIR}/runtime-native-objects/${name}")
        set(target "${archive}")
        set(extension .o)
        if(WIN32)
            set(target "/OUT:${archive}")
            set(extension .obj)
        endif()
        set(objects)
        foreach(source IN LISTS native_runtime_sources)
            get_filename_component(stem "${source}" NAME_WE)
            set(object "${work}/${stem}${extension}")
            add_custom_command(
                OUTPUT "${object}"
                COMMAND ${CMAKE_COMMAND} -E make_directory "${work}"
                COMMAND "${native_runtime_compiler}" -std=c11 -O2 ${ARGN} ${native_runtime_options}
                    -Wall -Wextra -Wpedantic -Wno-psabi -Werror
                    -I "${CMAKE_CURRENT_SOURCE_DIR}/runtime/include"
                    "-ffile-prefix-map=${CMAKE_CURRENT_SOURCE_DIR}=foundation-sdk"
                    -c "${CMAKE_CURRENT_SOURCE_DIR}/${source}" -o "${object}"
                DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/${source}" ${native_runtime_headers}
                VERBATIM
            )
            list(APPEND objects "${object}")
        endforeach()
        add_custom_command(
            OUTPUT "${archive}"
            COMMAND ${CMAKE_COMMAND} -E make_directory
                "${CMAKE_CURRENT_BINARY_DIR}/${FOUNDATION_NATIVE_RUNTIME_DIRECTORY}"
            COMMAND ${CMAKE_COMMAND} -E rm -f "${archive}"
            COMMAND ${native_runtime_archive} ${target} ${objects}
            DEPENDS ${objects}
            VERBATIM
        )
        install(FILES "${archive}" DESTINATION "${FOUNDATION_NATIVE_RUNTIME_DIRECTORY}")
        set(${output} "${archive}" PARENT_SCOPE)
    endfunction()
    if(WIN32)
        foundation_add_native_runtime(foundation_runtime.lib FOUNDATION_NATIVE_RUNTIME)
    elseif(APPLE)
        foundation_add_native_runtime(libfoundation_runtime.a FOUNDATION_NATIVE_RUNTIME)
    else()
        foundation_add_native_runtime(libfoundation_runtime.a FOUNDATION_NATIVE_RUNTIME -fPIE)
        foundation_add_native_runtime(libfoundation_runtime_pic.a FOUNDATION_NATIVE_RUNTIME_PIC
            ${native_runtime_pic})
        foundation_add_native_runtime(libfoundation_runtime_shared.a FOUNDATION_NATIVE_RUNTIME_SHARED
            ${native_runtime_pic} -DFOUNDATION_SHARED_RUNTIME=1)
    endif()
    add_custom_target(foundation_native_runtime ALL
        DEPENDS "${FOUNDATION_NATIVE_RUNTIME}" ${FOUNDATION_NATIVE_RUNTIME_PIC}
            ${FOUNDATION_NATIVE_RUNTIME_SHARED})
endif()
