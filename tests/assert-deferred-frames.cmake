if(NOT COMPILER OR NOT SOURCE OR NOT WORK OR NOT LATE OR NOT MODES)
    message(FATAL_ERROR
        "deferred frame assertion requires COMPILER, SOURCE, WORK, LATE and MODES")
endif()
string(REPLACE "," ";" late "${LATE}")
string(REPLACE "," ";" eager "${EAGER}")
string(REPLACE "," ";" modes "${MODES}")

file(REMOVE_RECURSE "${WORK}")
file(MAKE_DIRECTORY "${WORK}")

execute_process(
    COMMAND "${COMPILER}" emit-llvm "${SOURCE}" -o "${WORK}/deferred.ll"
    RESULT_VARIABLE status
    ERROR_VARIABLE error
)
if(NOT status EQUAL 0)
    message(FATAL_ERROR "LLVM emission exited with ${status}:\n${error}")
endif()
file(READ "${WORK}/deferred.ll" module)
foreach(name IN LISTS late eager)
    string(REGEX MATCH "define [^\n]*@fdn_fn_${name}_[0-9]+\\(" header "${module}")
    if(header STREQUAL "")
        message(FATAL_ERROR "generated LLVM has no definition of ${name}")
    endif()
    string(FIND "${module}" "${header}" start)
    string(SUBSTRING "${module}" ${start} -1 body)
    string(REGEX MATCH "\nentry:\n([^\n]+\n)*" entry "${body}")
    string(REGEX REPLACE "\n[A-Za-z][A-Za-z0-9_.]*[0-9]:\n.*" "" entry "${entry}")
    set(links FALSE)
    if(entry MATCHES "@fdn_frame_current_slot")
        set(links TRUE)
    endif()
    list(FIND eager "${name}" found)
    if(entry STREQUAL "" OR (links AND found EQUAL -1))
        message(FATAL_ERROR "generated LLVM links the frame of ${name} on entry:\n${entry}")
    elseif(NOT links AND NOT found EQUAL -1)
        message(FATAL_ERROR "generated LLVM links the frame of ${name} too late:\n${entry}")
    endif()
endforeach()

# A guarded call runs in a normal program, so nothing may look for the frame of the caller there.
string(REPLACE "," ";" guarded "${GUARDED}")
foreach(name IN LISTS guarded)
    string(REGEX MATCHALL "define [^\n]*@fdn_fn_${name}_[0-9]+([.]placed)?[(]" headers "${module}")
    if(NOT headers MATCHES "[.]placed")
        message(FATAL_ERROR "generated LLVM has no placed body of ${name}")
    endif()
    foreach(header IN LISTS headers)
        string(FIND "${module}" "${header}" start)
        string(SUBSTRING "${module}" ${start} -1 body)
        string(FIND "${body}" "\n}\n" end)
        string(SUBSTRING "${body}" 0 ${end} body)
        if(body MATCHES "@fdn[.]frame[.]link")
            message(FATAL_ERROR "generated LLVM links the caller of ${name}:\n${body}")
        endif()
    endforeach()
endforeach()

foreach(backend IN ITEMS c llvm)
    set(program "${WORK}/program-${backend}${CMAKE_EXECUTABLE_SUFFIX}")
    execute_process(
        COMMAND "${COMPILER}" build "${SOURCE}" --backend ${backend} -o "${program}"
        RESULT_VARIABLE status
        ERROR_VARIABLE error
    )
    if(NOT status EQUAL 0)
        message(FATAL_ERROR "${backend} build exited with ${status}:\n${error}")
    endif()
    execute_process(COMMAND "${program}" RESULT_VARIABLE status ERROR_VARIABLE error)
    if(NOT status EQUAL 0)
        message(FATAL_ERROR "${backend} deferred calls exited with ${status}:\n${error}")
    endif()
endforeach()

# Each trace must match the C backend, which links every frame on entry.
foreach(mode IN LISTS modes)
    foreach(backend IN ITEMS c llvm)
        execute_process(
            COMMAND "${WORK}/program-${backend}${CMAKE_EXECUTABLE_SUFFIX}" ${mode}
            RESULT_VARIABLE status
            ERROR_VARIABLE trace_${backend}
        )
        if(status STREQUAL "0" OR NOT trace_${backend} MATCHES "at main.main")
            message(FATAL_ERROR "${backend} lost the ${mode} trace (${status}):\n${trace_${backend}}")
        endif()
        # A sanitizer names the process in its own warning about the allocation.
        string(REGEX REPLACE "==[0-9]+==WARNING: [^\n]*\n" "" trace_${backend} "${trace_${backend}}")
    endforeach()
    if(NOT trace_llvm STREQUAL trace_c)
        message(FATAL_ERROR
            "${mode} trace differs:\nexpected:\n${trace_c}\nactual:\n${trace_llvm}")
    endif()
endforeach()
