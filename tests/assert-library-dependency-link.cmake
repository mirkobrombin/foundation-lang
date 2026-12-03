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
