# Forge and the C backend link these archives, so a build does not compile the runtime again.
# Programs link the first one, which Forge links by itself. Shared libraries take the second one,
# and libraries of Foundation packages the third one, which they load together.
if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND CMAKE_SYSTEM_PROCESSOR MATCHES "^(x86_64|aarch64)$" AND
   CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
    set(FOUNDATION_NATIVE_RUNTIME_DIRECTORY "runtime/native/${CMAKE_SYSTEM_PROCESSOR}-linux-gnu")
    get_target_property(native_runtime_sources foundation_runtime SOURCES)
    file(GLOB native_runtime_headers CONFIGURE_DEPENDS
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/include/foundation/*.h"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/*.h"
    )
    set(native_runtime_pic -fPIC -fsemantic-interposition)
    if(CMAKE_SYSTEM_PROCESSOR STREQUAL "x86_64")
        include(CheckCCompilerFlag)
        check_c_compiler_flag(-mtls-dialect=gnu2 FOUNDATION_HAVE_TLS_DESCRIPTORS)
        if(FOUNDATION_HAVE_TLS_DESCRIPTORS)
            list(APPEND native_runtime_pic -mtls-dialect=gnu2)
        endif()
    endif()
    function(foundation_add_native_runtime name output)
        set(archive "${CMAKE_CURRENT_BINARY_DIR}/${FOUNDATION_NATIVE_RUNTIME_DIRECTORY}/${name}")
        set(work "${CMAKE_CURRENT_BINARY_DIR}/runtime-native-objects/${name}")
        set(objects)
        foreach(source IN LISTS native_runtime_sources)
            get_filename_component(stem "${source}" NAME_WE)
            set(object "${work}/${stem}.o")
            add_custom_command(
                OUTPUT "${object}"
                COMMAND ${CMAKE_COMMAND} -E make_directory "${work}"
                COMMAND "${CMAKE_C_COMPILER}" -std=c11 -O2 ${ARGN} -fstack-clash-protection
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
            COMMAND "${CMAKE_AR}" rcsD "${archive}" ${objects}
            DEPENDS ${objects}
            VERBATIM
        )
        install(FILES "${archive}" DESTINATION "${FOUNDATION_NATIVE_RUNTIME_DIRECTORY}")
        set(${output} "${archive}" PARENT_SCOPE)
    endfunction()
    foundation_add_native_runtime(libfoundation_runtime.a FOUNDATION_NATIVE_RUNTIME -fPIE)
    foundation_add_native_runtime(libfoundation_runtime_pic.a FOUNDATION_NATIVE_RUNTIME_PIC
        ${native_runtime_pic})
    foundation_add_native_runtime(libfoundation_runtime_shared.a FOUNDATION_NATIVE_RUNTIME_SHARED
        ${native_runtime_pic} -DFOUNDATION_SHARED_RUNTIME=1)
    add_custom_target(foundation_native_runtime ALL
        DEPENDS "${FOUNDATION_NATIVE_RUNTIME}" "${FOUNDATION_NATIVE_RUNTIME_PIC}"
            "${FOUNDATION_NATIVE_RUNTIME_SHARED}")
endif()
