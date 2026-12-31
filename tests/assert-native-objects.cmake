# Objects of C files stay between builds, and any change that could reach one
# compiles it again. Every build gives the program that its sources describe.
string(RANDOM LENGTH 12 ALPHABET 0123456789abcdef suffix)
set(place "${WORK}/native-objects ${suffix}")
file(MAKE_DIRECTORY "${place}/native/below" "${place}/home" "${place}/include")
set(settings)
set(options)

function(build_objects)
    execute_process(COMMAND "${CMAKE_COMMAND}" -E env "FOUNDATION_HOME=${place}/home"
        "FOUNDATION_BUILD_TIMINGS=1" "CPATH=${place}/include" ${settings}
        "${COMPILER}" build "${place}/program.fn" --backend "${BACKEND}"
        --native "${place}/native/one.c" --native "${place}/native/two.c" ${options}
        -o "${place}/program${CMAKE_EXECUTABLE_SUFFIX}"
        RESULT_VARIABLE status ERROR_VARIABLE trace OUTPUT_VARIABLE output TIMEOUT 120)
    set(status "${status}" PARENT_SCOPE)
    set(trace "${output}${trace}" PARENT_SCOPE)
endfunction()

function(check_objects label kept expected)
    build_objects()
    if(NOT status EQUAL 0)
        message(FATAL_ERROR "${BACKEND} ${label}: ${status}: ${trace}")
    endif()
    math(EXPR compiled "2 - ${kept}")
    if(NOT trace MATCHES "C files kept ${kept} compiled ${compiled}\n")
        message(FATAL_ERROR "${BACKEND} ${label}: expected ${kept} kept: ${trace}")
    endif()
    execute_process(COMMAND "${place}/program${CMAKE_EXECUTABLE_SUFFIX}" RESULT_VARIABLE status TIMEOUT 20)
    if(NOT status STREQUAL expected)
        message(FATAL_ERROR "${BACKEND} ${label}: program returned ${status}, expected ${expected}")
    endif()
endfunction()

# A file changed while a build starts leaves that build without a kept object.
function(check_changed label kept expected)
    execute_process(COMMAND "${CMAKE_COMMAND}" -E sleep 0.1 COMMAND_ERROR_IS_FATAL ANY)
    check_objects("${label}" ${kept} ${expected})
    check_objects("${label}, again" 2 ${expected})
endfunction()

set(source [=[
extern c fn one(value i32) i32 as one

extern c fn two() i32 as two

fn main() i32 {
    one(1) + two()
}
]=])
file(WRITE "${place}/program.fn" "${source}")
file(WRITE "${place}/native/part.h" "#define PART 4\n")
file(WRITE "${place}/include/far.h" "#define FAR 10\n")
file(WRITE "${place}/native/one.c"
    "#include \"part.h\"\nint one(int value);\nint one(int value) { return PART + value; }\n")
file(WRITE "${place}/native/two.c"
    "#include \"far.h\"\n#include <stddef.h>\nint two(void);\nint two(void) { return FAR; }\n")
check_changed("first build" 0 15)

string(REPLACE "one(1)" "one(2)" edited "${source}")
file(WRITE "${place}/program.fn" "${edited}")
check_objects("edited program" 2 16)

file(WRITE "${place}/native/part.h" "#define PART 7\n")
check_changed("edited header" 1 19)
file(TOUCH_NOCREATE "${place}/native/part.h")
check_objects("touched header" 2 19)

# The size and the modification time stay the same.
execute_process(COMMAND "${CMAKE_COMMAND}" -E sleep 2.2 COMMAND_ERROR_IS_FATAL ANY)
check_objects("later build" 2 19)
if(NOT CMAKE_HOST_WIN32)
    execute_process(COMMAND touch -r "${place}/native/part.h" "${place}/time" COMMAND_ERROR_IS_FATAL ANY)
endif()
file(WRITE "${place}/native/part.h" "#define PART 8\n")
if(NOT CMAKE_HOST_WIN32)
    execute_process(COMMAND touch -r "${place}/time" "${place}/native/part.h" COMMAND_ERROR_IS_FATAL ANY)
endif()
check_changed("edit with the old time" 1 20)

# A header beside the source comes before the one found so far.
file(WRITE "${place}/native/far.h" "#define FAR 20\n")
check_changed("nearer header" 0 30)

file(WRITE "${place}/native/two.c" "int two(void);\nint two(void) { return 5; }\n")
check_changed("edited source" 1 15)

set(settings "C_INCLUDE_PATH=${place}/native/below")
check_changed("changed environment" 0 15)
set(settings)
check_objects("restored environment" 2 15)

file(GLOB objects "${place}/home/native-objects-v1/*.o")
foreach(file IN LISTS objects)
    file(APPEND "${file}" "damage")
endforeach()
check_changed("damaged objects" 0 15)
file(GLOB records "${place}/home/native-objects-v1/*.record")
foreach(file IN LISTS records)
    file(APPEND "${file}" "damage")
endforeach()
check_changed("damaged records" 0 15)

# The time of compilation must stay the one of this build.
file(WRITE "${place}/native/two.c"
    "int two(void);\nint two(void) { return __DATE__[0] == 0 ? 1 : 6; }\n")
execute_process(COMMAND "${CMAKE_COMMAND}" -E sleep 0.1 COMMAND_ERROR_IS_FATAL ANY)
check_objects("dated source" 1 16)
check_objects("dated source, again" 1 16)

# A source that reads the generated header follows the functions of the program.
string(CONCAT exporting "${edited}" [=[

extern c fn Exported(value i32) i32 as exported {
    value + 1
}
]=])
file(WRITE "${place}/program.fn" "${exporting}")
file(WRITE "${place}/native/two.c"
    "#include \"foundation_abi.h\"\nint two(void);\nint two(void) { return (int)sizeof(exported(5)) + exported(5); }\n")
check_changed("generated header" 1 20)
string(REPLACE "value + 1" "value + 2" exporting "${exporting}")
file(WRITE "${place}/program.fn" "${exporting}")
check_objects("same generated header" 2 21)
string(REPLACE "Exported(value i32) i32" "Exported(value i64) i64" exporting "${exporting}")
file(WRITE "${place}/program.fn" "${exporting}")
check_changed("other generated header" 1 25)
file(WRITE "${place}/program.fn" "${edited}")
file(WRITE "${place}/native/two.c" "int two(void);\nint two(void) { return 6; }\n")
check_changed("restored program" 1 16)

# A warning is an error, and a failed file is reported every time.
file(WRITE "${place}/native/two.c" "int two(void);\nint two(void) { int unused; return 6; }\n")
foreach(attempt IN ITEMS 1 2)
    build_objects()
    if(status EQUAL 0 OR NOT trace MATCHES "unused")
        message(FATAL_ERROR "${BACKEND} failed source ${attempt}: ${status}: ${trace}")
    endif()
endforeach()
file(WRITE "${place}/native/two.c" "int two(void);\nint two(void) { return 7; }\n")
check_changed("corrected source" 1 17)

set(settings "FOUNDATION_NO_NATIVE_CACHE=1")
check_objects("disabled" 0 17)
set(settings)
file(REMOVE_RECURSE "${place}/home")
file(WRITE "${place}/home" "not a directory")
check_objects("unusable home" 0 17)
file(REMOVE_RECURSE "${place}")
