# A build that finds everything as the kept one did copies its result. Any other
# state builds again, and both ways give the bytes of a build without a cache.
set(place "${WORK}/result-${suffix}")
set(sdk "${place}/sdk")
get_filename_component(repository "${CMAKE_CURRENT_LIST_DIR}" DIRECTORY)
file(MAKE_DIRECTORY "${place}/native" "${place}/bin")
file(COPY "${repository}/std" "${repository}/foundation" "${repository}/runtime" DESTINATION "${sdk}")
file(COPY_FILE "${RUNTIME}" "${place}/runtime.a")
set(settings)
# An instrumented build never keeps its result, but its bytes must still agree.
set(instrumented FALSE)
if(NOT "$ENV{FOUNDATION_TEST_SANITIZER}" STREQUAL "")
    set(instrumented TRUE)
endif()

function(build_program output)
    execute_process(COMMAND "${CMAKE_COMMAND}" -E env "FOUNDATION_SDK_ROOT=${sdk}"
        "FOUNDATION_C_RUNTIME_ARCHIVE=${place}/runtime.a" "FOUNDATION_C_COMPILER=${CC}"
        "FOUNDATION_BUILD_TIMINGS=1" ${settings} "${COMPILER}" build "${place}/program.fn"
        --backend forge --native "${place}/native/part.c" ${ARGN} -o "${output}"
        WORKING_DIRECTORY "${place}" RESULT_VARIABLE status ERROR_VARIABLE trace TIMEOUT 60)
    if(NOT status EQUAL 0)
        message(FATAL_ERROR "result build: ${status}: ${trace}")
    endif()
    set(trace "${trace}" PARENT_SCOPE)
endfunction()

function(check_result label reused expected)
    if(instrumented)
        set(reused FALSE)
    endif()
    build_program("${place}/bin/program" --incremental-cache "${place}/cache")
    if(trace MATCHES "build result reused")
        set(found TRUE)
    else()
        set(found FALSE)
    endif()
    if(NOT found STREQUAL reused)
        message(FATAL_ERROR "${label}: reused ${found}, expected ${reused}: ${trace}")
    endif()
    execute_process(COMMAND "${place}/bin/program" RESULT_VARIABLE status TIMEOUT 10)
    if(NOT status STREQUAL expected)
        message(FATAL_ERROR "${label}: program returned ${status}, expected ${expected}")
    endif()
    build_program("${place}/bin/direct")
    execute_process(COMMAND "${CMAKE_COMMAND}" -E compare_files "${place}/bin/program" "${place}/bin/direct"
        COMMAND_ERROR_IS_FATAL ANY)
endfunction()

# Every change must build once and then settle.
function(check_changed label expected)
    # A file changed while a build starts leaves that build without a kept result.
    execute_process(COMMAND sleep 0.05 COMMAND_ERROR_IS_FATAL ANY)
    check_result("${label}" FALSE ${expected})
    check_result("${label}, again" TRUE ${expected})
endfunction()

file(WRITE "${place}/program.fn" [=[
extern c fn part() i32 as part

fn main() i32 {
    part() + 1
}
]=])
file(WRITE "${place}/native/part.h" "#define PART 4\n")
file(WRITE "${place}/native/part.c" "#include \"part.h\"\nint part(void);\nint part(void) { return PART; }\n")
check_changed("first build" 5)

file(REMOVE "${place}/bin/program")
check_result("missing output" TRUE 5)
file(WRITE "${place}/bin/program" "other")
check_result("replaced output" TRUE 5)

file(READ "${place}/program.fn" source)
string(REPLACE "+ 1" "+ 2" edited "${source}")
file(WRITE "${place}/program.fn" "${edited}")
check_changed("edited source" 6)

# A new time alone builds again only when the record holds the old one.
file(TOUCH_NOCREATE "${place}/program.fn")
check_result("touched source" TRUE 6)
execute_process(COMMAND sleep 2.2 COMMAND_ERROR_IS_FATAL ANY)
string(APPEND source "\n")
string(APPEND edited "\n")
file(WRITE "${place}/program.fn" "${edited}")
check_changed("longer source" 6)
file(TOUCH_NOCREATE "${place}/native/part.h")
check_changed("touched header" 6)

# The size and the modification time stay the same.
execute_process(COMMAND touch -r "${place}/program.fn" "${place}/time" COMMAND_ERROR_IS_FATAL ANY)
file(WRITE "${place}/program.fn" "${source}")
execute_process(COMMAND touch -r "${place}/time" "${place}/program.fn" COMMAND_ERROR_IS_FATAL ANY)
check_changed("edit with the old time" 5)

file(WRITE "${place}/native/part.h" "#define PART 7\n")
check_changed("edited header" 8)
file(WRITE "${place}/native/part.c" "#include \"part.h\"\nint part(void);\nint part(void) { return PART + 1; }\n")
check_changed("edited C source" 9)
file(WRITE "${place}/native/stddef.h" "")
check_changed("header that could take the place of another" 9)

file(APPEND "${sdk}/std/prelude/iter.fn" "\n")
check_changed("edited prelude" 9)
file(WRITE "${sdk}/std/prelude/another.fn" "package std.prelude\n")
check_changed("added prelude source" 9)
file(TOUCH_NOCREATE "${place}/runtime.a")
check_changed("touched runtime" 9)

set(settings "CPATH=${place}/bin")
check_changed("changed environment" 9)
set(settings)
check_result("restored environment" TRUE 9)

# The linker of the system tells which objects it read, and a stamp stands for a file that is two
# seconds old. Another environment compiles the same object again, which has to keep its stamp.
execute_process(COMMAND sleep 2.1 COMMAND_ERROR_IS_FATAL ANY)
set(settings "LIBRARY_PATH=${place}/bin")
check_changed("system linker" 9)
set(settings "LIBRARY_PATH=${place}/bin" "C_INCLUDE_PATH=${place}/bin")
check_changed("system linker in a changed environment" 9)
set(settings "LIBRARY_PATH=${place}/bin")
check_result("system linker in the restored environment" TRUE 9)
set(settings)

file(GLOB kept "${place}/cache/result-v1/*.bin")
foreach(file IN LISTS kept)
    file(APPEND "${file}" "damage")
endforeach()
check_changed("damaged result" 9)
file(GLOB kept "${place}/cache/result-v1/*.record")
foreach(file IN LISTS kept)
    file(APPEND "${file}" "stamp")
endforeach()
check_changed("damaged record" 9)

# Contents can be lost when the system stops, so what an earlier start kept is built again.
file(GLOB kept "${place}/cache/result-v1/*.record")
foreach(file IN LISTS kept)
    file(READ "${file}" lines)
    string(SUBSTRING "${lines}" 65 -1 lines)
    string(REGEX REPLACE "\nkept [0-9a-f-]+/" "\nkept earlier/" earlier "${lines}")
    if(earlier STREQUAL lines)
        message(FATAL_ERROR "record without the start of the system: ${lines}")
    endif()
    string(SHA256 digest "${earlier}")
    file(WRITE "${file}" "${digest}\n${earlier}")
endforeach()
check_changed("system started again" 9)

# A relative output leaves nothing else beside it.
foreach(reused IN ITEMS FALSE TRUE TRUE)
    if(instrumented)
        set(reused FALSE)
    endif()
    build_program(program --incremental-cache "${place}/relative")
    if(trace MATCHES "build result reused")
        set(found TRUE)
    else()
        set(found FALSE)
    endif()
    file(GLOB left "${place}/.foundation*")
    if(NOT found STREQUAL reused OR left)
        message(FATAL_ERROR "relative output: reused ${found}, expected ${reused}, left ${left}: ${trace}")
    endif()
endforeach()
file(REMOVE "${place}/program")

# What a build writes beside its sources is no change to them.
function(check_beside label output reused)
    if(instrumented)
        set(reused FALSE)
    endif()
    build_program("${place}/native/${output}" --incremental-cache "${place}/native/kept")
    if(trace MATCHES "build result reused")
        set(found TRUE)
    else()
        set(found FALSE)
    endif()
    if(NOT found STREQUAL reused)
        message(FATAL_ERROR "${label}: reused ${found}, expected ${reused}: ${trace}")
    endif()
endfunction()
check_beside("output beside the source" program FALSE)
check_beside("output beside the source, again" program TRUE)
file(WRITE "${place}/native/stdint.h" "")
execute_process(COMMAND sleep 0.05 COMMAND_ERROR_IS_FATAL ANY)
check_beside("header beside the output" program FALSE)
check_beside("header beside the output, again" program TRUE)
check_beside("second output" other TRUE)
check_beside("first output beside the second" program FALSE)
file(COPY_FILE "${place}/native/part.h" "${place}/part.h")
set(settings "CPATH=${place}")
file(REMOVE "${place}/native/part.h")
execute_process(COMMAND sleep 0.05 COMMAND_ERROR_IS_FATAL ANY)
check_beside("output in the place of a header" part.h FALSE)
file(REMOVE "${place}/native/part.h")
check_beside("output in the place of a header, again" part.h FALSE)
file(REMOVE "${place}/native/part.h")
file(RENAME "${place}/part.h" "${place}/native/part.h")
set(settings)

file(WRITE "${place}/foundation.package" "")
execute_process(COMMAND "${CMAKE_COMMAND}" -E env "FOUNDATION_SDK_ROOT=${sdk}"
    "FOUNDATION_BUILD_TIMINGS=1" "${COMPILER}" build "${place}/program.fn" --backend forge
    --native "${place}/native/part.c" --incremental-cache "${place}/cache" -o "${place}/bin/program"
    WORKING_DIRECTORY "${place}" RESULT_VARIABLE status ERROR_VARIABLE trace TIMEOUT 60)
if(status EQUAL 0 OR trace MATCHES "reused")
    message(FATAL_ERROR "a new manifest was ignored: ${status}: ${trace}")
endif()
file(REMOVE_RECURSE "${place}")
