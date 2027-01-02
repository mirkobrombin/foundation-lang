# The program of the tests lies in memory when the temporary directory is on a disk. It goes back to
# the disk when it cannot stay there.
file(REMOVE_RECURSE "${WORK}")
file(MAKE_DIRECTORY "${WORK}/disk")
file(WRITE "${WORK}/memory.fn" [[
import std.fs
import std.process
import std.text

fn program() String {
    const file = process.Executable() else error {
        discard error
        panic("the program has no path")
    }
    file
}

test "first" {
    const file = program()
    print("first " + file)
    if text.StartsWith(file, "/dev/shm/") {
        fs.RemoveFile(file) else error {
            discard error
            panic("the program stays")
        }
    }
}

test "second" { print("second " + program()) }
]])

function(run_tests)
    execute_process(
        COMMAND ${ARGN} "${COMPILER}" test "${WORK}/memory.fn" --backend forge
        RESULT_VARIABLE status
        OUTPUT_VARIABLE output
        ERROR_VARIABLE error
    )
    if(NOT status EQUAL 0 OR NOT output MATCHES "2 passed; 0 failed")
        message(FATAL_ERROR "the tests exited with ${status}:\n${output}\n${error}")
    endif()
    set(output "${output}" PARENT_SCOPE)
endfunction()

run_tests("${CMAKE_COMMAND}" -E env "TMPDIR=${WORK}/disk")
if(NOT output MATCHES "first ${WORK}/disk/" OR NOT output MATCHES "second ${WORK}/disk/")
    message(FATAL_ERROR "the tests ignore TMPDIR:\n${output}")
endif()

# A directory that a stopped build left behind.
string(RANDOM LENGTH 12 name)
set(left "/dev/shm/foundationc-test-${name}")
if(IS_DIRECTORY /dev/shm)
    file(MAKE_DIRECTORY "${left}")
    file(WRITE "${left}/tests" "old")
    execute_process(COMMAND touch -d "1 hour ago" "${left}")
endif()
run_tests("${CMAKE_COMMAND}" -E env --unset=TMPDIR)
set(remains FALSE)
if(EXISTS "${left}")
    set(remains TRUE)
    file(REMOVE_RECURSE "${left}")
endif()
if(NOT output MATCHES "first /dev/shm/(foundationc-test-[^/]*)/")
    message(STATUS "the temporary directory is in memory already")
    return()
endif()
if(remains)
    message(FATAL_ERROR "the directory of a stopped build remains")
endif()
if(EXISTS "/dev/shm/${CMAKE_MATCH_1}")
    message(FATAL_ERROR "the directory of the tests remains")
endif()
if(output MATCHES "second /dev/shm/")
    message(FATAL_ERROR "the second test did not use the disk:\n${output}")
endif()
