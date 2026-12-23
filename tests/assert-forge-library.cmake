if(NOT COMPILER OR NOT CC OR NOT WORK)
    message(FATAL_ERROR "Forge library assertion requires COMPILER, CC and WORK")
endif()

set(project "${WORK}/project")
file(MAKE_DIRECTORY "${WORK}")
file(COPY "${CMAKE_CURRENT_LIST_DIR}/projects/native-interface/" DESTINATION "${project}")

function(check_library_step)
    execute_process(COMMAND ${ARGN} WORKING_DIRECTORY "${WORK}"
        RESULT_VARIABLE status OUTPUT_VARIABLE output ERROR_VARIABLE errors TIMEOUT 120)
    if(NOT status STREQUAL "0")
        message(FATAL_ERROR "${ARGN}: ${status}: ${output}${errors}")
    endif()
endfunction()

function(check_shared_run directory program)
    execute_process(COMMAND "${CMAKE_COMMAND}" -E env "LD_LIBRARY_PATH=${directory}/lib"
        "${shared}/${program}" WORKING_DIRECTORY "${WORK}"
        RESULT_VARIABLE status OUTPUT_VARIABLE output ERROR_VARIABLE errors TIMEOUT 20)
    if(NOT status STREQUAL "0" OR NOT output STREQUAL "drop ticket-once
")
        message(FATAL_ERROR "${directory}/${program}: ${status}: ${output}${errors}")
    endif()
endfunction()

set(ENV{FOUNDATION_C_COMPILER} "${CC}")
check_library_step("${COMPILER}" package resolve "${project}")
foreach(kind IN ITEMS static shared)
    set(bundle "${WORK}/${kind}")
    check_library_step("${COMPILER}" build-library "${project}" --backend forge
        --kind "${kind}" --abi c -o "${bundle}")
    check_library_step("${CC}" -std=c11 -Wall -Wextra -Wpedantic -Werror
        "${project}/consumer.c" "-I${bundle}/include" "-L${bundle}/lib"
        -lsample_native "-Wl,-rpath,${bundle}/lib" -pthread -ldl -lm -o "${bundle}/consumer")
    check_library_step("${bundle}/consumer")
endforeach()

check_library_step("${COMPILER}" build-library "${project}" --backend native
    --kind static --pic -o "${WORK}/pic")
check_library_step("${CC}" -shared -Wl,-z,defs -Wl,--whole-archive
    "${WORK}/pic/lib/libsample_native.a" -Wl,--no-whole-archive
    -pthread -ldl -lm -o "${WORK}/embedded.so")

function(check_shared_consumer fixture name)
    set(source "${WORK}/${name}")
    set(bundle "${WORK}/${name}-dist")
    file(COPY "${CMAKE_CURRENT_LIST_DIR}/projects/${fixture}/" DESTINATION "${source}")
    check_library_step("${COMPILER}" package resolve "${source}")
    check_library_step("${COMPILER}" build-library "${source}" --backend forge
        --kind shared -o "${bundle}")
    check_library_step("${CC}" -std=c11 -Wall -Wextra -Wpedantic -Werror
        "${CMAKE_CURRENT_LIST_DIR}/native/${name}.c" "-I${bundle}/include"
        "-L${bundle}/lib" "-lsample_${name}" "-Wl,-rpath,${bundle}/lib"
        -o "${WORK}/${name}-consumer")
    check_library_step("${WORK}/${name}-consumer")
endfunction()

check_shared_consumer(vala-interface bridge)
check_shared_consumer(c-layout-interface layout)

set(shared "${WORK}/forge-shared")
file(COPY "${CMAKE_CURRENT_LIST_DIR}/projects/forge-shared/" DESTINATION "${shared}")
foreach(member IN ITEMS producer consumer)
    check_library_step("${COMPILER}" package resolve "${shared}/${member}")
endforeach()
set(bundle "${shared}/bundle")
check_library_step("${COMPILER}" build-library "${shared}/producer" --backend forge
    --kind shared --abi fn -o "${bundle}")
string(RANDOM LENGTH 12 ALPHABET 0123456789abcdef suffix)
foreach(pass IN ITEMS cold warm)
    execute_process(COMMAND "${CMAKE_COMMAND}" -E env FOUNDATION_BUILD_TIMINGS=1
        "${COMPILER}" build "${shared}/consumer" --backend forge
        --library-path "${bundle}/lib" --incremental-cache "${shared}/cache-${suffix}"
        -o "${shared}/${pass}"
        RESULT_VARIABLE status ERROR_VARIABLE trace TIMEOUT 120)
    if(NOT status STREQUAL "0" OR (pass STREQUAL "warm" AND NOT trace MATCHES
            "native cache hits [1-9][0-9]* misses 0 writes 0 skipped 0"))
        message(FATAL_ERROR "Shared consumer ${pass}: ${status}: ${trace}")
    endif()
    check_shared_run("${bundle}" "${pass}")
endforeach()
check_library_step("${CMAKE_COMMAND}" -E compare_files "${shared}/cold" "${shared}/warm")

if(LLVM_COMPILER)
    set(reference "${shared}/llvm")
    check_library_step("${LLVM_COMPILER}" build-library "${shared}/producer" --backend llvm
        --kind shared --abi fn -o "${reference}")
    check_library_step("${LLVM_COMPILER}" build "${shared}/consumer" --backend llvm
        --library-path "${bundle}/lib" -o "${shared}/llvm-consumer")
    foreach(directory IN ITEMS "${reference}" "${bundle}")
        foreach(program IN ITEMS llvm-consumer warm)
            check_shared_run("${directory}" "${program}")
        endforeach()
    endforeach()
endif()

set(aggregate "${shared}/aggregate")
file(COPY "${shared}/producer/foundation.package" DESTINATION "${aggregate}")
file(MAKE_DIRECTORY "${aggregate}/src")
function(reject_managed name source)
    file(WRITE "${aggregate}/src/lib.fn" "package producer

${source}
")
    check_library_step("${COMPILER}" package resolve "${aggregate}")
    execute_process(COMMAND "${COMPILER}" build-library "${aggregate}" --backend forge
        --kind shared --abi fn -o "${aggregate}/dist"
        RESULT_VARIABLE status ERROR_VARIABLE trace TIMEOUT 120)
    if(status STREQUAL "0" OR NOT trace MATCHES "unsupported Forge shared signature: producer[.]${name}")
        message(FATAL_ERROR "Unexpected ${name} export result: ${status}: ${trace}")
    endif()
endfunction()

reject_managed(Managed [=[
struct Item {
    label String
}

fn Managed() [1]Item {
    [Item { label = "one" }]
}
]=])
reject_managed(Count [=[
struct Item {
    label String
}

fn Count($names [2]Item) usize { len(names) }
]=])
reject_managed(Message [=[
struct Detail {
    label String
}

enum Reply {
    Code(Detail)
    Text(String)
}

fn Message() Reply { .Text("hello") }
]=])
