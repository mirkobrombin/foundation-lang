# A release has no debug data and no symbol table, and it prints the same traces. With --symbols it
# keeps both. The builds of the first program also share a cache, which must not mix them up.
if(NOT DEFINED COMPILER OR NOT DEFINED DIRECTORY OR NOT DEFINED BACKEND OR NOT DEFINED WORK)
    message(FATAL_ERROR "release assertion requires COMPILER, DIRECTORY, BACKEND, and WORK")
endif()

file(REMOVE_RECURSE "${WORK}")
file(MAKE_DIRECTORY "${WORK}")
file(GLOB sources RELATIVE "${DIRECTORY}" "${DIRECTORY}/*.fn")
list(SORT sources)
if(sources STREQUAL "")
    message(FATAL_ERROR "no programs in ${DIRECTORY}")
endif()

function(build source output)
    execute_process(
        COMMAND "${COMPILER}" build "${source}" -o "${output}" --backend "${BACKEND}" ${ARGN}
        WORKING_DIRECTORY "${DIRECTORY}"
        RESULT_VARIABLE status
        OUTPUT_VARIABLE text
        ERROR_VARIABLE text
    )
    if(NOT status EQUAL 0)
        message(FATAL_ERROR "cannot build ${source} with ${BACKEND} ${ARGN}:\n${text}")
    endif()
endfunction()

function(require_sections file described)
    if(NOT READELF)
        return()
    endif()
    execute_process(COMMAND "${READELF}" -SW "${file}" OUTPUT_VARIABLE sections RESULT_VARIABLE status)
    if(NOT status EQUAL 0)
        message(FATAL_ERROR "cannot read the sections of ${file}")
    endif()
    set(wanted .symtab)
    if(NOT BACKEND STREQUAL "c")
        list(APPEND wanted .debug_info .debug_line)
    endif()
    foreach(section IN LISTS wanted)
        string(FIND "${sections}" " ${section} " found)
        if(described AND found EQUAL -1)
            message(FATAL_ERROR "${file} lacks ${section}")
        endif()
        if(NOT described AND NOT found EQUAL -1)
            message(FATAL_ERROR "${file} still has ${section}")
        endif()
    endforeach()
endfunction()

foreach(source IN LISTS sources)
    set(caches none)
    list(FIND sources "${source}" index)
    # LLVM keeps no cache on Windows.
    if(index EQUAL 0 AND NOT BACKEND STREQUAL "c" AND NOT (WIN32 AND BACKEND STREQUAL "llvm"))
        list(APPEND caches kept)
    endif()
    get_filename_component(name "${source}" NAME_WE)
    foreach(cache IN LISTS caches)
        set(options)
        if(cache STREQUAL "kept")
            set(options --incremental-cache "${WORK}/cache")
        endif()
        set(program "${WORK}/${name}-${cache}")
        build("${source}" "${program}-normal${SUFFIX}" ${options})
        build("${source}" "${program}-release${SUFFIX}" --release ${options})
        build("${source}" "${program}-symbols${SUFFIX}" --release --symbols ${options})
        require_sections("${program}-normal${SUFFIX}" TRUE)
        require_sections("${program}-release${SUFFIX}" FALSE)
        require_sections("${program}-symbols${SUFFIX}" TRUE)
        foreach(kind IN ITEMS normal release symbols)
            execute_process(
                COMMAND "${program}-${kind}${SUFFIX}"
                RESULT_VARIABLE status-${kind}
                OUTPUT_VARIABLE output-${kind}
                ERROR_VARIABLE error-${kind}
            )
        endforeach()
        if(error-normal STREQUAL "")
            message(FATAL_ERROR "${source} printed no trace")
        endif()
        foreach(kind IN ITEMS release symbols)
            foreach(part IN ITEMS status output error)
                if(NOT "${${part}-${kind}}" STREQUAL "${${part}-normal}")
                    message(FATAL_ERROR "${source}: ${part} of the ${kind} build differs:\n"
                        "${${part}-normal}\nactual:\n${${part}-${kind}}")
                endif()
            endforeach()
        endforeach()
    endforeach()
endforeach()

execute_process(
    COMMAND "${COMPILER}" build "${DIRECTORY}/${name}.fn" -o "${WORK}/twice" --release --release
    RESULT_VARIABLE status OUTPUT_QUIET ERROR_QUIET)
if(status EQUAL 0)
    message(FATAL_ERROR "a repeated --release was accepted")
endif()
