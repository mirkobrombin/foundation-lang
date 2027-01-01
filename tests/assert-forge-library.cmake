if(NOT COMPILER OR NOT CC OR NOT READELF OR NOT WORK)
    message(FATAL_ERROR "Forge library assertion requires COMPILER, CC, READELF and WORK")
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
execute_process(COMMAND "${READELF}" -sW "${bundle}/lib/libproducer.so"
    OUTPUT_VARIABLE symbols COMMAND_ERROR_IS_FATAL ANY)
if(NOT symbols MATCHES " FUNC +LOCAL +DEFAULT +[0-9]+ producer\\.")
    message(FATAL_ERROR "the library does not name its functions:\n${symbols}")
endif()
if(symbols MATCHES " 0 FUNC +LOCAL +DEFAULT +[0-9]+ [^\n]*callable")
    message(FATAL_ERROR "the library names an entry without code: ${CMAKE_MATCH_0}")
endif()
string(RANDOM LENGTH 12 ALPHABET 0123456789abcdef suffix)
# The same build again takes its finished program, and without that one the functions it kept.
set(reused_cold "misses [1-9][0-9]* writes [1-9]")
set(reused_kept "build result reused")
set(reused_warm "native cache hits [1-9][0-9]* misses 0 writes 0 skipped 0")
# A build for a sanitizer keeps no finished program, see buildResultPlace.
if(NOT "$ENV{FOUNDATION_TEST_SANITIZER}" STREQUAL "")
    set(reused_kept "${reused_warm}")
endif()
foreach(pass IN ITEMS cold kept warm)
    if(pass STREQUAL "warm")
        file(REMOVE_RECURSE "${shared}/cache-${suffix}/result-v1")
    endif()
    execute_process(COMMAND "${CMAKE_COMMAND}" -E env FOUNDATION_BUILD_TIMINGS=1
        "${COMPILER}" build "${shared}/consumer" --backend forge
        --library-path "${bundle}/lib" --incremental-cache "${shared}/cache-${suffix}"
        -o "${shared}/${pass}"
        RESULT_VARIABLE status ERROR_VARIABLE trace TIMEOUT 120)
    if(NOT status STREQUAL "0" OR NOT trace MATCHES "${reused_${pass}}")
        message(FATAL_ERROR "Shared consumer ${pass}: ${status}: ${trace}")
    endif()
    check_shared_run("${bundle}" "${pass}")
endforeach()
check_library_step("${CMAKE_COMMAND}" -E compare_files "${shared}/cold" "${shared}/kept")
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

# What crosses a library has one form, so either backend can stand on either side.
set(backends forge)
if(LLVM_COMPILER)
    list(APPEND backends llvm)
endif()

function(build_shared_pairs fixture)
    set(shared "${WORK}/${fixture}")
    file(COPY "${CMAKE_CURRENT_LIST_DIR}/projects/${fixture}/" DESTINATION "${shared}")
    foreach(member IN ITEMS producer consumer)
        check_library_step("${COMPILER}" package resolve "${shared}/${member}")
    endforeach()
    foreach(producer IN LISTS backends)
        check_library_step("${COMPILER}" build-library "${shared}/producer"
            --backend "${producer}" --kind shared --abi fn -o "${shared}/${producer}")
        foreach(consumer IN LISTS backends)
            check_library_step("${COMPILER}" build "${shared}/consumer"
                --backend "${consumer}" --library-path "${shared}/${producer}/lib"
                -o "${shared}/${producer}-${consumer}")
        endforeach()
    endforeach()
endfunction()

function(run_shared_pair fixture producer consumer status output errors)
    execute_process(COMMAND "${CMAKE_COMMAND}" -E env
        "LD_LIBRARY_PATH=${WORK}/${fixture}/${producer}/lib"
        "${WORK}/${fixture}/${producer}-${consumer}" ${ARGN}
        RESULT_VARIABLE result OUTPUT_VARIABLE printed ERROR_VARIABLE trace TIMEOUT 20)
    set(${status} "${result}" PARENT_SCOPE)
    set(${output} "${printed}" PARENT_SCOPE)
    set(${errors} "${trace}" PARENT_SCOPE)
endfunction()

build_shared_pairs(shared-values)
set(expected "edges
functions
producer drop ours
consumer drop ours
producer drop again
consumer drop ours
producer drop last
consumer drop ours
consumer drop ours
contracts
lists
layouts
work one!
one!3.
work two!
two!9
item0
item1
item2
33
77
pushed
85
right'left1
drop pushed
drop node3
drop node2
drop node1
drop end
none
node1
drop node1
drop end
negative-4
lock
fallback
owners
crowded
rounds
")
foreach(producer IN LISTS backends)
    foreach(consumer IN LISTS backends)
        run_shared_pair(shared-values ${producer} ${consumer} status output errors)
        if(NOT status STREQUAL "0" OR NOT output STREQUAL expected)
            message(FATAL_ERROR
                "Shared values ${producer}-${consumer}: ${status}: ${output}${errors}")
        endif()
    endforeach()
endforeach()

# The code of the library is out of sight, so what it is lent can still change later.
build_shared_pairs(shared-loans)
foreach(producer IN LISTS backends)
    foreach(consumer IN LISTS backends)
        run_shared_pair(shared-loans ${producer} ${consumer} status output errors)
        if(NOT status STREQUAL "0" OR errors OR NOT output STREQUAL
            "true true true true\n593 3592\n")
            message(FATAL_ERROR
                "Shared loans ${producer}-${consumer}: ${status}: ${output}${errors}")
        endif()
    endforeach()
endforeach()
foreach(backend IN LISTS backends ITEMS c)
    check_library_step("${COMPILER}" test "${CMAKE_CURRENT_LIST_DIR}/fixtures/shared-reads.fn" --backend "${backend}"
        --native "${WORK}/shared-loans/producer/native/keep/keep.c")
endforeach()

build_shared_pairs(shared-panics)
foreach(sample IN ITEMS
        "read-shared:division by zero:producer_Read"
        "twice-shared:division by zero:producer_Twice"
        "label-shared:card text:producer_Label"
        "read-own:mine title:producer_Read"
        "twice-own:division by zero:producer_Twice"
        "twice-local:mine title:main.Mine.Title"
        "twice-imported:division by zero:main.main"
        "label-own:mine text:producer_Label"
        "function-own:own function:producer_Call"
        "function-shared:library function:producer_Call"
        "divide:division by zero:producer_Count"
        "closure:library closure:main.main"
        "closure-inside:library closure:producer_Count")
    string(REPLACE ":" ";" sample "${sample}")
    list(GET sample 0 name)
    list(GET sample 1 message)
    list(GET sample 2 frame)
    unset(reference)
    foreach(producer IN LISTS backends)
        foreach(consumer IN LISTS backends)
            run_shared_pair(shared-panics ${producer} ${consumer} status output errors ${name})
            if(NOT status STREQUAL "1" OR NOT errors MATCHES "foundation panic: .*${message}"
                    OR NOT errors MATCHES "at .*${frame}")
                message(FATAL_ERROR
                    "Shared panic ${name} ${producer}-${consumer}: ${status}: ${errors}")
            endif()
            if(NOT DEFINED reference)
                set(reference "${errors}")
            endif()
            if(NOT errors STREQUAL reference)
                message(FATAL_ERROR "Shared panic ${name} ${producer}-${consumer} has another "
                    "trace: ${errors}expected ${reference}")
            endif()
        endforeach()
    endforeach()
endforeach()
