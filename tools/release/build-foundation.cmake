function(build_foundation_cli source sdk suffix)
    set(project "${sdk}/.foundation-build-source")
    file(COPY "${source}/foundation.package" "${source}/src" DESTINATION "${project}")
    if(IS_DIRECTORY "${source}/native")
        file(COPY "${source}/native" DESTINATION "${project}")
    endif()
    set(compiler "${sdk}/bin/foundationc${suffix}")
    set(cli "${sdk}/bin/foundation${suffix}")
    set(sdk_environment "${CMAKE_COMMAND}" -E env "FOUNDATION_SDK_ROOT=${sdk}")
    execute_process(
        COMMAND ${sdk_environment} "${compiler}" package resolve "${project}"
        COMMAND_ERROR_IS_FATAL ANY
    )
    execute_process(
        COMMAND ${sdk_environment} "${compiler}" build "${project}" --release -o "${cli}"
        COMMAND_ERROR_IS_FATAL ANY
    )
    execute_process(
        COMMAND ${sdk_environment} "${cli}" package locked "${project}"
        OUTPUT_QUIET
        COMMAND_ERROR_IS_FATAL ANY
    )
    file(REMOVE_RECURSE "${project}")
endfunction()
