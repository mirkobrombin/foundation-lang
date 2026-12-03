file(REMOVE_RECURSE "${WORK}")
file(MAKE_DIRECTORY "${WORK}")
file(COPY "${FIXTURE}/" DESTINATION "${WORK}/fixture")

set(ROOT "${WORK}/fixture")
set(REGISTRY "default=${ROOT}/registry")

function(run_package label expected_status)
    execute_process(
        COMMAND "${PROGRAM}" ${ARGN}
        RESULT_VARIABLE status
        OUTPUT_VARIABLE output
        ERROR_VARIABLE error
    )
    if(NOT status EQUAL expected_status)
        message(FATAL_ERROR
            "${label} exited with ${status}, expected ${expected_status}:\n${output}${error}")
    endif()
    set(command_output "${output}${error}" PARENT_SCOPE)
endfunction()

function(require_unsupported label package targets)
    run_package("${label}" 1 ${ARGN})
    string(FIND "${command_output}" "FDN4056" code)
    string(FIND "${command_output}" "package ${package} does not support target windows; it supports ${targets}" message)
    if(code EQUAL -1 OR message EQUAL -1)
        message(FATAL_ERROR "${label} did not report the unsupported target:\n${command_output}")
    endif()
    set(command_output "${command_output}" PARENT_SCOPE)
endfunction()

run_package("linux-only inspect" 0 package inspect "${ROOT}/linux")
if(NOT command_output MATCHES "\nlanguage 1\ntarget linux\nsource src\n")
    message(FATAL_ERROR "inspect did not render the target directive canonically:\n${command_output}")
endif()
run_package("linux-only resolve" 0 package resolve "${ROOT}/linux" --target linux)
run_package("linux-only check" 0 package check "${ROOT}/linux" --target linux)
run_package("linux-only requirements" 0 package requirements "${ROOT}/linux" --target linux)
require_unsupported("linux-only resolve for windows" "example.linuxonly 1.0.0" linux
    package resolve "${ROOT}/linux" --target windows)
require_unsupported("linux-only check for windows" "example.linuxonly 1.0.0" linux
    package check "${ROOT}/linux" --target windows)
require_unsupported("linux-only requirements for windows" "example.linuxonly 1.0.0" linux
    package requirements "${ROOT}/linux" --target windows)
require_unsupported("linux-only fetch for windows" "example.linuxonly 1.0.0" linux
    package fetch "${ROOT}/linux" --target windows --cache "${WORK}/cache")

run_package("registry resolve for linux" 0
    package resolve "${ROOT}/app" --target linux --registry "${REGISTRY}")
file(READ "${ROOT}/app/foundation.lock" linux_lock)
if(NOT linux_lock MATCHES "package example.native 2.0.0 ")
    message(FATAL_ERROR "linux resolution did not select the linux-only release:\n${linux_lock}")
endif()
run_package("registry resolve for windows" 0
    package resolve "${ROOT}/app" --target windows --registry "${REGISTRY}")
file(READ "${ROOT}/app/foundation.lock" windows_lock)
if(NOT windows_lock MATCHES "target windows\n" OR
   NOT windows_lock MATCHES "package example.native 1.0.0 ")
    message(FATAL_ERROR "windows resolution did not fall back to a portable release:\n${windows_lock}")
endif()

require_unsupported("pinned registry dependency for windows" "example.native 2.0.0" linux
    package resolve "${ROOT}/pinned" --target windows --registry "${REGISTRY}")
if(NOT command_output MATCHES "required by example.pinned -> example.native")
    message(FATAL_ERROR "the unsupported dependency did not name its path:\n${command_output}")
endif()

run_package("path dependency resolve for linux" 0
    package resolve "${ROOT}/pathapp" --target linux)
run_package("path dependency check for linux" 0
    package check "${ROOT}/pathapp" --target linux)
require_unsupported("path dependency resolve for windows" "example.linuxonly 1.0.0" linux
    package resolve "${ROOT}/pathapp" --target windows)
if(NOT command_output MATCHES "required by example.pathapp -> example.linuxonly")
    message(FATAL_ERROR "the unsupported path dependency did not name its path:\n${command_output}")
endif()
file(READ "${ROOT}/pathapp/foundation.lock" path_lock)
string(REPLACE "target linux\n" "target windows\n" path_lock "${path_lock}")
file(WRITE "${ROOT}/pathapp/foundation.lock" "${path_lock}")
require_unsupported("locked path dependency check for windows" "example.linuxonly 1.0.0" linux
    package check "${ROOT}/pathapp" --target windows)
if(NOT command_output MATCHES "required by example.pathapp")
    message(FATAL_ERROR "the locked dependency did not name its consumer:\n${command_output}")
endif()

foreach(invalid IN ITEMS "target plan9" "target linux\ntarget linux" "target hosted\ntarget macos"
                         "target linux windows")
    string(REPLACE "\\n" "\n" invalid "${invalid}")
    file(MAKE_DIRECTORY "${WORK}/invalid/src")
    file(WRITE "${WORK}/invalid/foundation.package"
        "format foundation.package/v1\nname example.invalid\nversion 1.0.0\nlanguage 1\n"
        "${invalid}\nsource src\n")
    run_package("invalid target directive" 1 package inspect "${WORK}/invalid")
    if(NOT command_output MATCHES "FDN4016")
        message(FATAL_ERROR "invalid target directive was not rejected:\n${command_output}")
    endif()
endforeach()
