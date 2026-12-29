# The letters of every script for the windows of Foundation UI, in one archive that needs only the C
# library. HarfBuzz is not in the repository: the build takes its release and checks its hash.
option(FOUNDATION_BUILD_WINDOW_LETTERS "Build the letters of every script for windows"
    ${FOUNDATION_BUILD_SDL_PROVIDER})
if(FOUNDATION_BUILD_WINDOW_LETTERS)
    enable_language(CXX)
    set(harfbuzz_version 15.2.0)
    set(harfbuzz_name "harfbuzz-${harfbuzz_version}")
    set(harfbuzz_digest e2ec49090744383cdbe7df808c1cedaafba06a97be8dc4211fe546ba585f12cb)
    set(FOUNDATION_HARFBUZZ_ARCHIVE "" CACHE FILEPATH
        "A copy of ${harfbuzz_name}.tar.xz, for a build without a network")
    set(harfbuzz_root "${CMAKE_CURRENT_BINARY_DIR}/harfbuzz")
    if(NOT EXISTS "${harfbuzz_root}/${harfbuzz_name}/complete")
        file(REMOVE_RECURSE "${harfbuzz_root}")
        set(archive "${FOUNDATION_HARFBUZZ_ARCHIVE}")
        if(archive STREQUAL "")
            set(archive "${harfbuzz_root}/${harfbuzz_name}.tar.xz")
            set(address "https://github.com/harfbuzz/harfbuzz/releases/download")
            message(STATUS "Downloading HarfBuzz ${harfbuzz_version}")
            file(DOWNLOAD "${address}/${harfbuzz_version}/${harfbuzz_name}.tar.xz" "${archive}"
                STATUS download_status)
            list(GET download_status 0 download_code)
            if(NOT download_code EQUAL 0)
                list(GET download_status 1 download_message)
                message(FATAL_ERROR
                    "cannot download HarfBuzz: ${download_message}; set FOUNDATION_HARFBUZZ_ARCHIVE "
                    "or FOUNDATION_BUILD_WINDOW_LETTERS=OFF")
            endif()
        endif()
        file(SHA256 "${archive}" digest)
        if(NOT digest STREQUAL harfbuzz_digest)
            message(FATAL_ERROR "${archive} is not ${harfbuzz_name}.tar.xz: its SHA-256 is ${digest}")
        endif()
        file(ARCHIVE_EXTRACT INPUT "${archive}" DESTINATION "${harfbuzz_root}"
            PATTERNS "${harfbuzz_name}/src/*" "${harfbuzz_name}/COPYING")
        if(FOUNDATION_HARFBUZZ_ARCHIVE STREQUAL "")
            file(REMOVE "${archive}")
        endif()
        file(TOUCH "${harfbuzz_root}/${harfbuzz_name}/complete")
    endif()

    string(TOLOWER "${CMAKE_SYSTEM_PROCESSOR}" processor)
    if(CMAKE_GENERATOR_PLATFORM)
        string(TOLOWER "${CMAKE_GENERATOR_PLATFORM}" processor)
    elseif(APPLE AND CMAKE_OSX_ARCHITECTURES)
        set(processor "${CMAKE_OSX_ARCHITECTURES}")
    endif()
    if(processor MATCHES "^(x86_64|amd64|x64)$")
        set(processor x86_64)
    elseif(processor MATCHES "^(aarch64|arm64)$")
        set(processor aarch64)
    else()
        message(FATAL_ERROR "The compiler looks for no window letters on ${processor}")
    endif()
    if(WIN32)
        set(system windows)
    elseif(APPLE)
        set(system macos)
    else()
        set(system linux-gnu)
    endif()
    set(FOUNDATION_WINDOW_LETTERS_DIRECTORY "runtime/native/${processor}-${system}")
    get_property(several_configurations GLOBAL PROPERTY GENERATOR_IS_MULTI_CONFIG)
    # The compiler of a build tree looks for the archive next to itself.
    set(beside "${CMAKE_CURRENT_BINARY_DIR}")
    if(several_configurations)
        string(APPEND beside "/$<CONFIG>")
    endif()

    add_library(foundation_window_letters STATIC providers/window/letters/letters.cc)
    set_target_properties(foundation_window_letters PROPERTIES
        OUTPUT_NAME foundation_letters
        ARCHIVE_OUTPUT_DIRECTORY "${beside}/${FOUNDATION_WINDOW_LETTERS_DIRECTORY}"
        POSITION_INDEPENDENT_CODE ON
        CXX_STANDARD 17
        CXX_STANDARD_REQUIRED ON
        CXX_EXTENSIONS OFF
        CXX_VISIBILITY_PRESET hidden
        VISIBILITY_INLINES_HIDDEN ON
    )
    target_include_directories(foundation_window_letters PRIVATE providers/window/letters)
    target_include_directories(foundation_window_letters SYSTEM PRIVATE
        "${harfbuzz_root}/${harfbuzz_name}/src")
    if(MSVC)
        # A program links the C library that it chooses, and nothing here needs the one of C++.
        target_compile_definitions(foundation_window_letters PRIVATE _HAS_EXCEPTIONS=0
            _CRT_SECURE_NO_WARNINGS)
        target_compile_options(foundation_window_letters PRIVATE
            /O2 /GR- /Zl /Zc:threadSafeInit- /Gy /GS- /bigobj /utf-8 /W0)
    else()
        target_compile_options(foundation_window_letters PRIVATE
            -O2 -w -fno-exceptions -fno-rtti -fno-threadsafe-statics -ffunction-sections -fdata-sections
            "-ffile-prefix-map=${CMAKE_CURRENT_SOURCE_DIR}=foundation-sdk")
    endif()
    install(TARGETS foundation_window_letters
        ARCHIVE DESTINATION "${FOUNDATION_WINDOW_LETTERS_DIRECTORY}")
endif()
