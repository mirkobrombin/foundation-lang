if(NOT DEFINED COMPILER OR NOT DEFINED SOURCE OR NOT DEFINED WORK OR NOT DEFINED GDB)
    message(FATAL_ERROR "debug value assertion requires COMPILER, SOURCE, WORK, and GDB")
endif()

file(REMOVE_RECURSE "${WORK}")
file(MAKE_DIRECTORY "${WORK}")
set(executable "${WORK}/values")
execute_process(
    COMMAND "${COMPILER}" build "${SOURCE}" -o "${executable}" --backend "${BACKEND}"
    COMMAND_ERROR_IS_FATAL ANY
)
set(script "${CMAKE_CURRENT_LIST_DIR}/../tools/debugger/foundation_gdb.py")
file(WRITE "${WORK}/commands.gdb" "set pagination off
set confirm off
set width 0
source ${script}
break main.seen
run
info args
up
info locals
print/r states.items[1]
whatis stock
whatis prices
print first
set print pretty on
print label
set print pretty off
set print elements 9
print line
set print elements unlimited
set var items.count = 1152921504606846976
print items
set var line.length = 1152921504606846976
print line
set var line.length = 72057594037927935
print line
set var states.items[0].tag = 77
print states.items[0]
kill
quit
")
execute_process(
    COMMAND "${GDB}" -nx -batch -x "${WORK}/commands.gdb" "${executable}"
    OUTPUT_VARIABLE output
    ERROR_VARIABLE errors
)
# LLVM puts the function into its only caller and drops the text.
if(BACKEND STREQUAL "forge")
    set(argument [[name = 0x[0-9a-f]+ "quoted \\"name\\""]])
endif()
set(prices [[prices = length 2 = {Some\(5\), None}]])
# The code generator of LLVM for ARM64 drops the pointer, which its optimized module still has.
cmake_host_system_information(RESULT host_processor QUERY OS_PLATFORM)
if(BACKEND STREQUAL "llvm" AND host_processor MATCHES "^(aarch64|arm64|ARM64)$")
    set(prices "prices = length 2(, items <optimized out>| = {Some\\(5\\), None})\n")
endif()
foreach(expected IN ITEMS
        ${argument}
        "items = length 2 = {{name = \"lamp\", price = 30}, \
{name = \"a chair with a name of many words\", price = 80}}"
        [[stock = length 2 = {\["lamp"\] = 4, \["chair"\] = 7}]]
        "states = length 4 = {Waiting, Sold\\(80\\), Missing\\(\"table\"\\), \
Found = {value = {name = \"bed\", price = 9}}}"
        "${prices}"
        "nothing = length 0\n"
        "last = End\n"
        "steps = length 2 = {main\\.[^ ]+, main\\.double}\n"
        "label = tag\\(12\\)\n"
        "= tag\\(12\\)\n"
        "= Next\\(0x[0-9a-f]+\\)\n"
        [[= "perch(é|\\xe9)\\u{9}0"\.\.\.]]
        "= <invalid>\n.*= <invalid>\n.*= <invalid>\n.*= <invalid>\n"
        "= {tag = Sold, Sold = 80, "
        "type = struct std.map.Map<String, i32>\n"
        "type = struct std.array.Array<Option<i64>>\n")
    if(NOT output MATCHES "${expected}")
        message(FATAL_ERROR "the debugger does not show ${expected}:\n${output}${errors}")
    endif()
endforeach()
