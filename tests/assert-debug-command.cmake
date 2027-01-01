if(NOT DEFINED COMPILER OR NOT DEFINED SOURCE OR NOT DEFINED WORK OR NOT DEFINED GDB)
    message(FATAL_ERROR "debug command assertion requires COMPILER, SOURCE, WORK, and GDB")
endif()

file(REMOVE_RECURSE "${WORK}")
file(MAKE_DIRECTORY "${WORK}/tmp")
# No settings of the person who runs the test, and a place of its own for what the command builds.
set(ENV{HOME} "${WORK}")
set(ENV{TMPDIR} "${WORK}/tmp")
set(ENV{FOUNDATION_DEBUGGER} "${GDB}")

function(debug expected input)
    file(WRITE "${WORK}/input" "${input}")
    execute_process(
        COMMAND "${COMPILER}" debug ${ARGN}
        INPUT_FILE "${WORK}/input"
        WORKING_DIRECTORY "${WORK}"
        RESULT_VARIABLE status
        OUTPUT_VARIABLE output
        ERROR_VARIABLE errors
        TIMEOUT 120
    )
    if(NOT status STREQUAL "${expected}")
        message(FATAL_ERROR
            "debug ${ARGN}: expected ${expected}, got ${status}: ${output}${errors}")
    endif()
    set(shown "${output}${errors}" PARENT_SCOPE)
endfunction()

function(expect)
    foreach(pattern IN LISTS ARGN)
        if(NOT shown MATCHES "${pattern}")
            message(FATAL_ERROR "the debugger does not show ${pattern}:\n${shown}")
        endif()
    endforeach()
endfunction()

debug(3 "set width 0
show args
break std.map.Place
run
info source
list
finish
delete 1
break main.seen
continue
up
print stock
kill
quit 3
" "${SOURCE}" --backend "${BACKEND}" -- "two words" plain)
expect("\"two\\\\ words plain\""
    "Located in [^\n]*/std/map/map.fn"
    "fn Place\\("
    [[= length 2 = {\["lamp"\] = 4, \["chair"\] = 7}]])
file(GLOB left "${WORK}/tmp/*")
if(NOT left STREQUAL "")
    message(FATAL_ERROR "the command leaves files behind: ${left}")
endif()

function(request name)
    set(body "{\"seq\": 1, \"type\": \"request\", \"command\": \"${name}\", \"arguments\": {}}")
    string(LENGTH "${body}" length)
    set(requests "${requests}Content-Length: ${length}\r\n\r\n${body}" PARENT_SCOPE)
endfunction()
request(initialize)
request(disconnect)
debug(0 "${requests}" --adapter)
expect("^Content-Length: [0-9]+" "\"command\": \"initialize\", [^\n]*\"success\": true")

debug(0 "" "${SOURCE}" -o "${WORK}/kept" --backend "${BACKEND}")
if(NOT EXISTS "${WORK}/kept")
    message(FATAL_ERROR "debug -o leaves no program")
endif()
debug(2 "" "${SOURCE}" -o "${WORK}/kept" --resident --backend "${BACKEND}")
expect("debug does not support --resident")
debug(0 "show args
quit 0
" "${SOURCE}" --backend "${BACKEND}" -- -o)
expect("\"-o\"")
debug(2 "" "${SOURCE}" --backend c)
expect("debug requires LLVM or Forge; C output has no debug info")
set(ENV{FOUNDATION_DEBUGGER} "${WORK}/missing")
debug(1 "" "${SOURCE}" --backend "${BACKEND}")
expect("cannot find the debugger [^\n]*/missing")
