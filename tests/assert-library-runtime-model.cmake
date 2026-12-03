file(REMOVE_RECURSE "${WORK}")
set(project "${WORK}/project")
file(MAKE_DIRECTORY "${WORK}")
file(COPY "${SOURCE}/" DESTINATION "${project}")

execute_process(
    COMMAND "${COMPILER}" package resolve "${project}"
    RESULT_VARIABLE resolve_result
    OUTPUT_VARIABLE resolve_output
    ERROR_VARIABLE resolve_error
)
if(NOT resolve_result EQUAL 0)
    message(FATAL_ERROR "cannot resolve native library fixture:\n${resolve_output}${resolve_error}")
endif()

function(build_library name kind backend)
    set(arguments build-library "${project}" -o "${WORK}/${name}" --kind ${kind} --backend ${backend})
    if(kind STREQUAL "static")
        list(APPEND arguments --pic)
    endif()
    execute_process(
        COMMAND "${COMPILER}" ${arguments}
        RESULT_VARIABLE result
        OUTPUT_VARIABLE output
        ERROR_VARIABLE error
    )
    if(NOT result EQUAL 0)
        message(FATAL_ERROR "cannot build the ${kind} ${backend} library:\n${output}${error}")
    endif()
endfunction()

set(arithmetic_types i8 i16 i32 i64 isize u8 u16 u32 u64 usize)
set(arithmetic_operations add subtract multiply divide remainder shift_left shift_right)
set(arithmetic_symbols "")
foreach(type IN LISTS arithmetic_types)
    foreach(operation IN LISTS arithmetic_operations)
        list(APPEND arithmetic_symbols "fdn_${type}_${operation}")
    endforeach()
    if(type MATCHES "^i")
        list(APPEND arithmetic_symbols "fdn_${type}_negate")
    endif()
endforeach()

# The runtime keeps every checked operation as an external definition, so code
# built by an earlier 1.0 compiler still links against it.
execute_process(
    COMMAND "${C_COMPILER}" -std=c11 -O2 -I "${RUNTIME_INCLUDE}" -c "${RUNTIME_CORE}"
            -o "${WORK}/core.o"
    RESULT_VARIABLE core_result
    OUTPUT_VARIABLE core_output
    ERROR_VARIABLE core_error
)
if(NOT core_result EQUAL 0)
    message(FATAL_ERROR "cannot compile the runtime core:\n${core_output}${core_error}")
endif()
execute_process(
    COMMAND "${NM}" --defined-only -g "${WORK}/core.o"
    RESULT_VARIABLE core_symbols_result
    OUTPUT_VARIABLE core_symbols
    ERROR_VARIABLE core_symbols_error
)
if(NOT core_symbols_result EQUAL 0)
    message(FATAL_ERROR "cannot list the runtime core symbols:\n${core_symbols_error}")
endif()
foreach(symbol IN LISTS arithmetic_symbols)
    if(NOT core_symbols MATCHES " T _?${symbol}\n")
        message(FATAL_ERROR "the runtime no longer exports ${symbol}")
    endif()
endforeach()

# Generated C checks arithmetic inline instead of calling the runtime.
build_library(static-c static c)
set(archive_work "${WORK}/static-c-members")
file(MAKE_DIRECTORY "${archive_work}")
execute_process(
    COMMAND "${AR}" x "${WORK}/static-c/lib/libsample_native.a" foundation.o
    WORKING_DIRECTORY "${archive_work}"
    RESULT_VARIABLE extract_result
    ERROR_VARIABLE extract_error
)
if(NOT extract_result EQUAL 0)
    message(FATAL_ERROR "cannot extract the generated object:\n${extract_error}")
endif()
execute_process(
    COMMAND "${NM}" --undefined-only "${archive_work}/foundation.o"
    RESULT_VARIABLE generated_symbols_result
    OUTPUT_VARIABLE generated_symbols
    ERROR_VARIABLE generated_symbols_error
)
if(NOT generated_symbols_result EQUAL 0)
    message(FATAL_ERROR "cannot list the generated object symbols:\n${generated_symbols_error}")
endif()
foreach(symbol IN LISTS arithmetic_symbols)
    if(generated_symbols MATCHES " U _?${symbol}\n")
        message(FATAL_ERROR "generated C still calls ${symbol}")
    endif()
endforeach()

# Generated code links frames through the thread-local slot instead of calling
# the runtime, with either backend.
build_library(static-llvm static llvm)
set(llvm_archive_work "${WORK}/static-llvm-members")
file(MAKE_DIRECTORY "${llvm_archive_work}")
execute_process(
    COMMAND "${AR}" x "${WORK}/static-llvm/lib/libsample_native.a" foundation.o
    WORKING_DIRECTORY "${llvm_archive_work}"
    RESULT_VARIABLE llvm_extract_result
    ERROR_VARIABLE llvm_extract_error
)
if(NOT llvm_extract_result EQUAL 0)
    message(FATAL_ERROR "cannot extract the LLVM generated object:\n${llvm_extract_error}")
endif()
execute_process(
    COMMAND "${NM}" --undefined-only "${llvm_archive_work}/foundation.o"
    RESULT_VARIABLE llvm_symbols_result
    OUTPUT_VARIABLE llvm_symbols
    ERROR_VARIABLE llvm_symbols_error
)
if(NOT llvm_symbols_result EQUAL 0)
    message(FATAL_ERROR "cannot list the LLVM generated object symbols:\n${llvm_symbols_error}")
endif()
foreach(symbol IN ITEMS fdn_frame_enter fdn_frame_enter_native fdn_frame_leave)
    if(generated_symbols MATCHES " U _?${symbol}\n")
        message(FATAL_ERROR "generated C still calls ${symbol}")
    endif()
    if(llvm_symbols MATCHES " U _?${symbol}\n")
        message(FATAL_ERROR "generated LLVM still calls ${symbol}")
    endif()
endforeach()
if(NOT generated_symbols MATCHES "fdn_frame_current_slot" OR
   NOT llvm_symbols MATCHES "fdn_frame_current_slot")
    message(FATAL_ERROR "generated code does not reach the thread-local frame slot")
endif()

# Position-independent x86-64 code reaches the frame chain through TLS
# descriptors, so no shared library calls __tls_get_addr.
if(SYSTEM_NAME STREQUAL "Linux" AND SYSTEM_PROCESSOR MATCHES "^(x86_64|AMD64|amd64)$")
    foreach(backend IN ITEMS c llvm)
        build_library(shared-${backend} shared ${backend})
        execute_process(
            COMMAND "${NM}" -D --undefined-only "${WORK}/shared-${backend}/lib/libsample_native.so.2"
            RESULT_VARIABLE shared_symbols_result
            OUTPUT_VARIABLE shared_symbols
            ERROR_VARIABLE shared_symbols_error
        )
        if(NOT shared_symbols_result EQUAL 0)
            message(FATAL_ERROR "cannot list the ${backend} shared library symbols:\n${shared_symbols_error}")
        endif()
        if(shared_symbols MATCHES "__tls_get_addr")
            message(FATAL_ERROR "the ${backend} shared library still calls __tls_get_addr")
        endif()
    endforeach()
endif()
