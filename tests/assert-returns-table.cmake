if(NOT COMPILER OR NOT CC OR NOT READELF OR NOT DIRECTORY OR NOT WORK)
    message(FATAL_ERROR
        "returns table assertion requires COMPILER, CC, READELF, DIRECTORY and WORK")
endif()

file(REMOVE_RECURSE "${WORK}")
file(MAKE_DIRECTORY "${WORK}")
file(READ "${DIRECTORY}/deep.stderr" expected)
set(link "${CC}")
if(NOT "$ENV{FOUNDATION_TEST_SANITIZER}" STREQUAL "")
    list(APPEND link "-fsanitize=$ENV{FOUNDATION_TEST_SANITIZER}")
endif()

function(check_returns_step)
    execute_process(COMMAND ${ARGN} WORKING_DIRECTORY "${DIRECTORY}"
        RESULT_VARIABLE status OUTPUT_VARIABLE output ERROR_VARIABLE errors TIMEOUT 120)
    if(NOT status STREQUAL "0")
        message(FATAL_ERROR "${ARGN}: ${status}: ${output}${errors}")
    endif()
    set(output "${output}" PARENT_SCOPE)
endfunction()

function(check_returns_trace program)
    execute_process(COMMAND "${program}" WORKING_DIRECTORY "${DIRECTORY}"
        RESULT_VARIABLE status OUTPUT_VARIABLE output ERROR_VARIABLE trace TIMEOUT 20)
    if(status STREQUAL "0" OR NOT trace STREQUAL expected)
        message(FATAL_ERROR
            "${program}: ${status}\nexpected:\n${expected}\nactual:\n${trace}")
    endif()
endfunction()

# The object of a program lists the calls that leave no frame beside its code, and
# no instruction behind a call holds a place. On ARM64 every call has a frame.
check_returns_step("${COMPILER}" emit-native deep.fn -o "${WORK}/deep.o")
cmake_host_system_information(RESULT host_processor QUERY OS_PLATFORM)
if(host_processor STREQUAL "x86_64")
    check_returns_step("${READELF}" -SW "${WORK}/deep.o")
    if(NOT output MATCHES "fdn_returns +PROGBITS [^\n]* AL ")
        message(FATAL_ERROR "the object has no table of returns:\n${output}")
    endif()
    file(READ "${WORK}/deep.o" code HEX)
    if(code MATCHES "e8........0f1f80(0[1-9a-f]|[1-9a-f].)")
        message(FATAL_ERROR "a call of the object still leaves its place behind it")
    endif()
endif()

# The trace is the same from the linker of the compiler and from the one of the
# system, also when unused sections go and when the names are stripped.
check_returns_step("${COMPILER}" build deep.fn --backend forge -o "${WORK}/built")
check_returns_trace("${WORK}/built")
get_filename_component(sdk "${COMPILER}" DIRECTORY)
get_filename_component(sdk "${sdk}" DIRECTORY)
file(GLOB_RECURSE runtime "${sdk}/runtime/native/*/libfoundation_runtime.a")
if(RUNTIME)
    set(runtime "${RUNTIME}")
endif()
if(runtime)
    list(GET runtime 0 runtime)
    foreach(mode IN ITEMS plain collected stripped)
        set(options "")
        if(mode STREQUAL "collected")
            set(options -Wl,--gc-sections)
        elseif(mode STREQUAL "stripped")
            set(options -Wl,--strip-all)
        endif()
        check_returns_step(${link} ${options} "${WORK}/deep.o" "${runtime}"
            -pthread -ldl -lm -o "${WORK}/${mode}")
        check_returns_trace("${WORK}/${mode}")
    endforeach()
endif()
