# Forge for Windows. Every system can write the objects, and Windows also runs the programs.
if(NOT COMPILER OR NOT WORK)
    message(FATAL_ERROR "native Windows assertion requires COMPILER and WORK")
endif()
file(MAKE_DIRECTORY "${WORK}")
set(cases "${CMAKE_CURRENT_LIST_DIR}/native")

function(run expected)
    execute_process(COMMAND ${ARGN} WORKING_DIRECTORY "${WORK}"
        RESULT_VARIABLE status OUTPUT_VARIABLE output ERROR_VARIABLE errors TIMEOUT 300)
    if(NOT "${status}" STREQUAL "${expected}")
        message(FATAL_ERROR "${ARGN}: expected ${expected}, got ${status}: ${output}${errors}")
    endif()
    set(errors "${errors}" PARENT_SCOPE)
endfunction()

# The machine comes first in an object. Every function needs its unwind records, and the debug
# data has to be there.
function(check_object triple machine source)
    run(0 "${COMPILER}" emit-native "${source}" -o windows.obj --triple "${triple}" ${ARGN})
    file(READ "${WORK}/windows.obj" object HEX)
    if(NOT object MATCHES "^${machine}")
        message(FATAL_ERROR "${source}: wrong machine for ${triple}")
    endif()
    foreach(section IN ITEMS .text .pdata .xdata ".debug$S" ".debug$T")
        string(HEX "${section}" name)
        if(NOT object MATCHES "${name}")
            message(FATAL_ERROR "${source}: no ${section} for ${triple}")
        endif()
    endforeach()
    set(object "${object}" PARENT_SCOPE)
endfunction()

foreach(system IN ITEMS windows-msvc windows-gnu)
    foreach(source IN ITEMS native/answer native/realtests native/closurestore cases/frames/callers)
        check_object("x86_64-pc-${system}" 6486 "${CMAKE_CURRENT_LIST_DIR}/${source}.fn")
        check_object("aarch64-pc-${system}" 64aa "${CMAKE_CURRENT_LIST_DIR}/${source}.fn")
    endforeach()
endforeach()
# XMM6 belongs to the caller. AVX code saves it with VMOVAPS, whose spare operand has to be empty.
check_object(x86_64-pc-windows-msvc 6486 "${CMAKE_CURRENT_LIST_DIR}/projects/vectors"
    --cpu x86-64-v3)
if(NOT object MATCHES "c5f829b5" OR object MATCHES "c5c829b5")
    message(FATAL_ERROR "AVX code does not save XMM6")
endif()
# Debuggers see the parts of a function value and the name of its entry.
foreach(machine IN ITEMS x86_64:6486 aarch64:64aa)
    string(REPLACE ":" ";" machine "${machine}")
    list(GET machine 0 processor)
    list(GET machine 1 number)
    check_object("${processor}-pc-windows-msvc" "${number}"
        "${CMAKE_CURRENT_LIST_DIR}/cases/debug/values.fn")
    foreach(name IN ITEMS captures main.double.callable)
        string(HEX "${name}" name)
        if(NOT object MATCHES "${name}00")
            message(FATAL_ERROR "function values are not described for ${processor}")
        endif()
    endforeach()
endforeach()
# The system of the target and that of the triple have to agree.
foreach(system IN ITEMS linux freestanding)
    run(2 "${COMPILER}" emit-native "${cases}/answer.fn" -o windows.obj
        --target "${system}" --triple x86_64-pc-windows-msvc)
endforeach()
run(2 "${COMPILER}" emit-native "${cases}/answer.fn" -o windows.obj --triple i686-pc-windows-msvc)
if(NOT errors MATCHES "emit-native requires .*Windows")
    message(FATAL_ERROR "wrong refusal: ${errors}")
endif()
if(NOT CMAKE_HOST_SYSTEM_NAME STREQUAL "Windows")
    return()
endif()

run(42 "${COMPILER}" run "${cases}/answer.fn" --backend forge)
foreach(name alignedtasks bitops closurestore contractdispatch division dynamicfill
    edgecounter floatround literaldivisor loopbounds realtests recordstride resultflags selfcalls
    suspendlive tailcalls taskrecord turnedloops variantalign vectorroom widebits workflowtag)
    run(0 "${COMPILER}" build "${cases}/${name}.fn" --backend forge -o program.exe)
    run(0 "${WORK}/program.exe")
endforeach()
run(0 "${COMPILER}" build "${cases}/packedstack.fn" --backend forge
    --native "${cases}/packedstack.c" -o program.exe)
run(0 "${WORK}/program.exe")
run(0 "${COMPILER}" build "${cases}/rawbounds.fn" --backend forge -o program.exe)
run(1 "${WORK}/program.exe")
if(NOT errors MATCHES "index out of bounds.*rawbounds.fn:10:22")
    message(FATAL_ERROR "wrong trace: ${errors}")
endif()

# Every function finds its code again, also one that reaches a value of its thread.
file(REMOVE_RECURSE "${WORK}/cache")
foreach(misses "[1-9][0-9]*" 0)
    run(0 "${CMAKE_COMMAND}" -E env FOUNDATION_BUILD_TIMINGS=1 "${COMPILER}" build
        "${CMAKE_CURRENT_LIST_DIR}/cases/selfhost/thread-local-variable.fn" --backend forge
        --incremental-cache "${WORK}/cache" -o program.exe)
    if(NOT errors MATCHES "native cache hits [0-9]+ misses ${misses} writes [0-9]+ skipped 0")
        message(FATAL_ERROR "wrong reuse: ${errors}")
    endif()
    run(0 "${WORK}/program.exe")
    # The functions are the subject, so no build may reuse a whole result.
    file(REMOVE_RECURSE "${WORK}/cache/result-v1")
endforeach()

set(project "${WORK}/project")
file(COPY "${CMAKE_CURRENT_LIST_DIR}/projects/native-interface/" DESTINATION "${project}")
run(0 "${COMPILER}" package resolve "${project}")
run(2 "${COMPILER}" build-library "${project}" --backend forge --kind shared --abi fn
    -o "${WORK}/package")
if(NOT errors MATCHES "package shared libraries require an ELF target")
    message(FATAL_ERROR "wrong refusal of a package: ${errors}")
endif()
