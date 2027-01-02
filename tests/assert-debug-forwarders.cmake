if(NOT DEFINED COMPILER OR NOT DEFINED SOURCE OR NOT DEFINED WORK OR NOT DEFINED GDB)
    message(FATAL_ERROR "forwarder debug assertion requires COMPILER, SOURCE, WORK, and GDB")
endif()
if(NOT DEFINED BACKEND)
    set(BACKEND llvm)
endif()
file(REMOVE_RECURSE "${WORK}")
file(MAKE_DIRECTORY "${WORK}")
set(executable "${WORK}/forwarders")
execute_process(
    COMMAND "${COMPILER}" build "${SOURCE}" -o "${executable}" --backend "${BACKEND}"
    RESULT_VARIABLE build_result
    OUTPUT_VARIABLE build_output
    ERROR_VARIABLE build_error
)
if(NOT build_result EQUAL 0)
    message(FATAL_ERROR "cannot build the forwarder program:\n${build_output}${build_error}")
endif()
file(WRITE "${WORK}/commands.gdb" [=[
set pagination off
set confirm off
break forwarders.fn:7
commands
silent
bt 1
info args
continue
end
break forwarders.fn:19
commands
silent
bt 1
info args
continue
end
break forwarders.fn:15
commands
silent
bt 1
info args
continue
end
break forwarders.fn:11
commands
silent
bt 1
info args
continue
end
run
quit
]=])
execute_process(
    COMMAND "${GDB}" -nx -batch -x "${WORK}/commands.gdb" "${executable}"
    RESULT_VARIABLE gdb_result
    OUTPUT_VARIABLE gdb_output
    ERROR_VARIABLE gdb_error
)
foreach(expected IN ITEMS
        "#0  main\\.single \\(value=4\\) at [^\n]*forwarders.fn:7"
        "#0  main\\.first \\(value=7\\) at [^\n]*forwarders.fn:19"
        "#0  main\\.second \\(value=7\\) at [^\n]*forwarders.fn:15"
        "#0  main\\.third \\(value=7\\) at [^\n]*forwarders.fn:11"
        "value = 4"
        "value = 7")
    if(NOT gdb_output MATCHES "${expected}")
        message(FATAL_ERROR "the debugger does not show ${expected}:\n${gdb_output}${gdb_error}")
    endif()
endforeach()
