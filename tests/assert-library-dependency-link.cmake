file(REMOVE_RECURSE "${WORK}")
file(MAKE_DIRECTORY "${WORK}")
file(COPY "${SOURCE}/" DESTINATION "${WORK}/projects")
set(project "${WORK}/projects/consumer")

execute_process(
    COMMAND "${COMPILER}" package resolve "${project}"
    RESULT_VARIABLE resolve_result
    OUTPUT_VARIABLE resolve_output
    ERROR_VARIABLE resolve_error
)
if(NOT resolve_result EQUAL 0)
    message(FATAL_ERROR "cannot resolve dependency link fixture:\n${resolve_output}${resolve_error}")
endif()

execute_process(
    COMMAND "${COMPILER}" build-library "${project}" -o "${WORK}/shared" --kind shared
    RESULT_VARIABLE build_result
    OUTPUT_VARIABLE build_output
    ERROR_VARIABLE build_error
)
if(NOT build_result EQUAL 0)
    message(FATAL_ERROR "shared library did not link its dependency's native library:\n${build_output}${build_error}")
endif()

file(GLOB libraries "${WORK}/shared/lib/libsample_trig_consumer.so*")
list(LENGTH libraries count)
if(count EQUAL 0)
    message(FATAL_ERROR "shared library was not published")
endif()
list(GET libraries 0 library)
execute_process(
    COMMAND "${READELF}" -d "${library}"
    RESULT_VARIABLE readelf_result
    OUTPUT_VARIABLE dynamic
)
if(NOT readelf_result EQUAL 0 OR NOT dynamic MATCHES "NEEDED[^\n]*libm\\.so")
    message(FATAL_ERROR "shared library does not need libm:\n${dynamic}")
endif()

# A library that names a function of libm itself links it too, and any other library does not.
function(check_math name body expected)
    set(package "${WORK}/${name}")
    file(WRITE "${package}/foundation.package" "format foundation.package/v1\nname ${name}\n"
        "version 0.1.0\nlanguage 2\nsource src\nnative_library c\nnative_name ${name}\n")
    file(WRITE "${package}/src/${name}.fn" "package ${name}\n\n${body}")
    execute_process(COMMAND "${COMPILER}" package resolve "${package}"
        COMMAND_ERROR_IS_FATAL ANY OUTPUT_QUIET)
    execute_process(COMMAND "${COMPILER}" build-library "${package}" -o "${package}/out" --kind shared
        RESULT_VARIABLE status ERROR_VARIABLE errors OUTPUT_QUIET)
    if(NOT status EQUAL 0)
        message(FATAL_ERROR "cannot build the shared library ${name}:\n${errors}")
    endif()
    execute_process(COMMAND "${READELF}" -d "${package}/out/lib/lib${name}.so"
        COMMAND_ERROR_IS_FATAL ANY OUTPUT_VARIABLE dynamic)
    string(FIND "${dynamic}" "[libm.so" found)
    if(expected AND found EQUAL -1 OR NOT expected AND NOT found EQUAL -1)
        message(FATAL_ERROR "${name} has the wrong libraries:\n${dynamic}")
    endif()
endfunction()

check_math(waves "extern c fn cosine(value f64) f64 as cos

extern c fn Wave(value f64) f64 as waves_wave {
    // SAFETY: cos only reads its argument.
    unsafe { return cosine(value) }
}
" TRUE)
check_math(sums "extern c fn Sum(left f64, right f64) f64 as sums_sum { left + right }
" FALSE)
