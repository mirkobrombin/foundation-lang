if(NOT DEFINED COMPILER OR NOT DEFINED SOURCE OR NOT DEFINED WORK OR NOT DEFINED GDB)
    message(FATAL_ERROR "debug info assertion requires COMPILER, SOURCE, WORK, and GDB")
endif()

if(NOT DEFINED BACKEND)
    set(BACKEND llvm)
endif()

file(REMOVE_RECURSE "${WORK}")
file(MAKE_DIRECTORY "${WORK}")
set(executable "${WORK}/debug")
execute_process(
    COMMAND "${COMPILER}" build "${SOURCE}" -o "${executable}" --backend "${BACKEND}"
    RESULT_VARIABLE build_result
    OUTPUT_VARIABLE build_output
    ERROR_VARIABLE build_error
)
if(NOT build_result EQUAL 0)
    message(FATAL_ERROR "cannot build the debug program:\n${build_output}${build_error}")
endif()

file(WRITE "${WORK}/commands.gdb" [=[
set pagination off
set confirm off
break main.area
break debug.fn:15
run
backtrace
continue
info locals
print origin
printf "radius = %lld\n", radius
ptype *label
ptype origin
up
print values
print kind
ptype kind
kill
quit
]=])
execute_process(
    COMMAND "${GDB}" -nx -batch -x "${WORK}/commands.gdb" "${executable}"
    RESULT_VARIABLE gdb_result
    OUTPUT_VARIABLE gdb_output
    ERROR_VARIABLE gdb_error
)
foreach(expected IN ITEMS
        "#0  main.area \\(origin="
        "#1  [^\n]*main.main \\(\\) at [^\n]*debug.fn:27"
        "scale = 21"
        "shifted = 9"
        "= {x = 4, y = 5}"
        "radius = 7"
        "type = struct String"
        "usize length;"
        "type = struct point {\n    i32 x;\n    i32 y;\n}"
        "= {1, 2, 3}"
        "= {tag = Circle, Circle = 7}"
        "type = struct shape {\n    enum {Dot, Circle} tag;\n    i64 Circle;\n}")
    if(NOT gdb_output MATCHES "${expected}")
        message(FATAL_ERROR
            "the debugger does not show ${expected}:\n${gdb_output}${gdb_error}")
    endif()
endforeach()

if(DEFINED INLINE)
    # A function without a frame of its own still shows as one.
    set(inlined "${WORK}/inline")
    execute_process(
        COMMAND "${COMPILER}" build "${INLINE}" -o "${inlined}" --backend "${BACKEND}"
        RESULT_VARIABLE build_result
        OUTPUT_VARIABLE build_output
        ERROR_VARIABLE build_error
    )
    if(NOT build_result EQUAL 0)
        message(FATAL_ERROR "cannot build the inlined program:\n${build_output}${build_error}")
    endif()
    file(WRITE "${WORK}/inline.gdb" [=[
set pagination off
set confirm off
break inline.fn:8
run
backtrace
info locals
up
info locals
kill
quit
]=])
    execute_process(
        COMMAND "${GDB}" -nx -batch -x "${WORK}/inline.gdb" "${inlined}"
        OUTPUT_VARIABLE gdb_output
        ERROR_VARIABLE gdb_error
    )
    foreach(expected IN ITEMS
            "#0  main.joined \\(value=[^\n]*inline.fn:8"
            "#1  main.main \\(args=[^\n]*\\) at [^\n]*inline.fn:20"
            "scaled = 20"
            "\ni = 0"
            "count = 0"
            "total = 0")
        if(NOT gdb_output MATCHES "${expected}")
            message(FATAL_ERROR
                "the debugger does not show ${expected}:\n${gdb_output}${gdb_error}")
        endif()
    endforeach()
    set(executable "${inlined}")
endif()

if(DEFINED PANIC)
    # A failed check leaves the callers in place, even if its function has no frame.
    set(failing "${WORK}/panic")
    execute_process(
        COMMAND "${COMPILER}" build "${PANIC}" -o "${failing}" --backend "${BACKEND}"
        RESULT_VARIABLE build_result
        OUTPUT_VARIABLE build_output
        ERROR_VARIABLE build_error
    )
    if(NOT build_result EQUAL 0)
        message(FATAL_ERROR "cannot build the failing program:\n${build_output}${build_error}")
    endif()
    file(WRITE "${WORK}/panic.gdb" [=[
set pagination off
set confirm off
set backtrace past-main on
start
break fdn_abi_panic
run
backtrace
kill
quit
]=])
    execute_process(
        COMMAND "${GDB}" -nx -batch -x "${WORK}/panic.gdb" "${failing}"
        OUTPUT_VARIABLE gdb_output
        ERROR_VARIABLE gdb_error
    )
    foreach(expected IN ITEMS
            "Temporary breakpoint 1, [^\n]* at [^\n]*badshift.fn"
            "#1  [^\n]*main.shift \\(bits=-1\\) at [^\n]*badshift.fn:2"
            "#2  [^\n]*main.main \\(\\) at [^\n]*badshift.fn:6"
            "#3  [^\n]*main \\(")
        if(NOT gdb_output MATCHES "${expected}")
            message(FATAL_ERROR
                "the debugger does not show ${expected}:\n${gdb_output}${gdb_error}")
        endif()
    endforeach()
endif()

find_program(ADDR2LINE NAMES addr2line)
if(ADDR2LINE)
    execute_process(
        COMMAND "${ADDR2LINE}" -e "${executable}" 0
        OUTPUT_QUIET
        ERROR_VARIABLE address_error
    )
    if(address_error MATCHES "DWARF error")
        message(FATAL_ERROR "the line table is not readable:\n${address_error}")
    endif()
endif()

if(DEFINED READELF AND NOT READELF STREQUAL "")
    get_filename_component(readelf_name "${READELF}" NAME)
    if(readelf_name MATCHES "^llvm-readelf(-[0-9]+)?$")
        get_filename_component(llvm_tool_directory "${READELF}" DIRECTORY)
        find_program(dwarf_reader NAMES "llvm-dwarfdump${CMAKE_MATCH_1}" llvm-dwarfdump
            HINTS "${llvm_tool_directory}" REQUIRED)
        set(dwarf_option --debug-info)
    else()
        set(dwarf_reader "${READELF}")
        set(dwarf_option --debug-dump=info)
    endif()
    execute_process(
        COMMAND "${dwarf_reader}" "${dwarf_option}" "${executable}"
        RESULT_VARIABLE dwarf_result
        OUTPUT_VARIABLE dwarf
        ERROR_VARIABLE dwarf_error
    )
    if(NOT dwarf_result EQUAL 0)
        message(FATAL_ERROR "cannot read the debug info:\n${dwarf_error}")
    endif()
    if(NOT dwarf MATCHES "DW_TAG_inlined_subroutine")
        message(FATAL_ERROR "the debug info does not describe inlined calls")
    endif()
    if(BACKEND STREQUAL "forge")
        # lldb reads no call without the first one, and finds the function by its symbol.
        if(NOT dwarf MATCHES "DW_AT_call_all_calls")
            message(FATAL_ERROR "the debug info does not say that it describes calls")
        endif()
        execute_process(
            COMMAND "${READELF}" -sW "${executable}"
            OUTPUT_VARIABLE symbols
            COMMAND_ERROR_IS_FATAL ANY
        )
        if(NOT symbols MATCHES "FUNC +LOCAL +DEFAULT +[0-9]+ main\\.main\n")
            message(FATAL_ERROR "the program does not name its functions:\n${symbols}")
        endif()
    endif()
endif()
