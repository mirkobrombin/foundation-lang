cmake_policy(SET CMP0054 NEW)
# A build with the C compiler of the system links the runtime that the SDK ships. The runtime sources
# of this SDK do not compile, so a build that reaches for them fails.
foreach(name IN ITEMS COMPILER ROOT ARCHIVES WORK BACKENDS)
    if(NOT DEFINED ${name})
        message(FATAL_ERROR "the shipped runtime requires ${name}")
    endif()
endforeach()

file(REMOVE_RECURSE "${WORK}")
file(MAKE_DIRECTORY "${WORK}/sdk/runtime/src")
file(COPY "${ROOT}/std" "${ROOT}/foundation" DESTINATION "${WORK}/sdk")
file(COPY "${ROOT}/runtime/include" "${ROOT}/runtime/local" "${ARCHIVES}"
    DESTINATION "${WORK}/sdk/runtime")
# LLVM links the runtime as bitcode, which an SDK has beside the archives.
get_filename_component(bitcode "${ARCHIVES}/../bitcode" ABSOLUTE)
if(EXISTS "${bitcode}")
    file(COPY "${bitcode}" DESTINATION "${WORK}/sdk/runtime")
endif()
file(GLOB sources RELATIVE "${ROOT}/runtime/src" "${ROOT}/runtime/src/*")
foreach(source IN LISTS sources)
    file(WRITE "${WORK}/sdk/runtime/src/${source}" "#error the runtime sources joined the build\n")
endforeach()

file(WRITE "${WORK}/hello.fn" [=[
import std.process
import std.text

task double(value i32) i32 { value * 2 }

fn main() i32 {
    const pending = spawn double(21)
    const directory = process.WorkingDirectory() else { return 1 }
    if text.IsEmpty(directory) return 2
    if $pending.wait() != 42 return 3
    print("hello")
    0
}
]=])
file(MAKE_DIRECTORY "${WORK}/library/src")
file(WRITE "${WORK}/library/foundation.package"
    "format foundation.package/v1\nname shipped.library\nversion 1.0.0\nlanguage 1\nsource src\n"
    "native_library c\nnative_name shipped_library\n")
file(WRITE "${WORK}/library/src/lib.fn"
    "package shipped.library\n\nextern c fn Answer() i32 as shipped_answer {\n    42\n}\n")

set(clean "${CMAKE_COMMAND}" -E env --unset=FOUNDATION_C_RUNTIME_ARCHIVE
    --unset=FOUNDATION_TEST_RUNTIME_BITCODE --unset=FOUNDATION_TEST_RUNTIME_ARCHIVE
    --unset=FOUNDATION_TEST_SANITIZER
    "FOUNDATION_SDK_ROOT=${WORK}/sdk")

function(build label expected)
    execute_process(COMMAND ${clean} ${ARGN}
        RESULT_VARIABLE status OUTPUT_VARIABLE output ERROR_VARIABLE errors TIMEOUT 300)
    set(found "${output}${errors}")
    if(expected STREQUAL "archive" AND NOT status EQUAL 0)
        message(FATAL_ERROR "${label}: exit ${status}\n${found}")
    endif()
    if(expected STREQUAL "sources" AND
       (status EQUAL 0 OR NOT found MATCHES "the runtime sources joined the build"))
        message(FATAL_ERROR "${label} left the runtime sources out: exit ${status}\n${found}")
    endif()
endfunction()

function(run program)
    execute_process(COMMAND "${program}"
        RESULT_VARIABLE status OUTPUT_VARIABLE output ERROR_VARIABLE errors TIMEOUT 30)
    string(REPLACE "\r\n" "\n" output "${output}")
    if(NOT status EQUAL 0 OR NOT output STREQUAL "hello\n")
        message(FATAL_ERROR "${program}: exit ${status}\n${output}${errors}")
    endif()
endfunction()

build("the lock file of the library" archive "${COMPILER}" package resolve "${WORK}/library")

foreach(backend IN LISTS BACKENDS)
    set(program "${WORK}/hello-${backend}")
    if(CMAKE_HOST_WIN32)
        set(program "${WORK}/hello-${backend}.exe")
    endif()
    build("a program with ${backend}" archive
        "${COMPILER}" build "${WORK}/hello.fn" --backend ${backend} -o "${program}")
    run("${program}")
    foreach(kind IN ITEMS static shared)
        build("a ${kind} library with ${backend}" archive
            "${COMPILER}" build-library "${WORK}/library" --backend ${backend} --kind ${kind}
            --abi c -o "${WORK}/${backend}-${kind}")
    endforeach()
    if(CMAKE_HOST_SYSTEM_NAME STREQUAL "Linux")
        build("a sanitizer with ${backend}" sources
            "${CMAKE_COMMAND}" -E env FOUNDATION_TEST_SANITIZER=address,undefined
            "${COMPILER}" build "${WORK}/hello.fn" --backend ${backend} -o "${program}")
    endif()
endforeach()

# LLVM cannot link its bitcode with a Clang of another version.
if(DEFINED OTHER_CLANG AND NOT CMAKE_HOST_WIN32)
    file(MAKE_DIRECTORY "${WORK}/bin")
    file(WRITE "${WORK}/bin/clang" "#!/bin/sh\ncase \"$1\" in -dumpversion) echo 99.0.0; exit;; esac\n"
        "exec \"${OTHER_CLANG}\" \"$@\"\n")
    file(CHMOD "${WORK}/bin/clang" PERMISSIONS OWNER_READ OWNER_WRITE OWNER_EXECUTE)
    build("LLVM with another Clang" archive
        "${CMAKE_COMMAND}" -E env --unset=FOUNDATION_CLANG "PATH=${WORK}/bin:$ENV{PATH}"
        "${COMPILER}" build "${WORK}/hello.fn" --backend llvm -o "${WORK}/hello-llvm")
    run("${WORK}/hello-llvm")
endif()
file(REMOVE_RECURSE "${WORK}")
message(STATUS "every build linked the shipped runtime")
