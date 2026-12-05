if(NOT DEFINED COMPILER OR NOT DEFINED SOURCE OR NOT DEFINED WORK OR NOT DEFINED GDB)
    message(FATAL_ERROR "debug info assertion requires COMPILER, SOURCE, WORK, and GDB")
endif()

file(REMOVE_RECURSE "${WORK}")
file(MAKE_DIRECTORY "${WORK}")
set(executable "${WORK}/debug")
execute_process(
    COMMAND "${COMPILER}" build "${SOURCE}" -o "${executable}" --backend llvm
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
break debug.fn:14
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
        "#1  [^\n]*main.main \\(\\) at [^\n]*debug.fn:26"
        "scale = 21"
        "shifted = 9"
        "= {x = 4, y = 5}"
        "radius = 7"
        "type = struct String"
        "usize length;"
        "type = struct point {\n    i32 x;\n    i32 y;\n}"
        "= {1, 2, 3}"
        "= {tag = 1, Circle = 7}"
        "type = struct shape {\n    u32 tag;\n    i64 Circle;\n}")
    if(NOT gdb_output MATCHES "${expected}")
        message(FATAL_ERROR
            "the debugger does not show ${expected}:\n${gdb_output}${gdb_error}")
    endif()
endforeach()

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
endif()
