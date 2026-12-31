foreach(required IN ITEMS COMPILER PROJECT WORK BACKEND HOST_TRIPLE CROSS_TRIPLE CROSS_MACHINE
        SYSROOT)
    if(NOT DEFINED ${required})
        message(FATAL_ERROR "cross target assertion requires ${required}")
    endif()
endforeach()
if(NOT DEFINED EXECUTABLE_SUFFIX)
    set(EXECUTABLE_SUFFIX "")
endif()

file(REMOVE_RECURSE "${WORK}")
file(MAKE_DIRECTORY "${WORK}")
file(COPY "${PROJECT}/" DESTINATION "${WORK}/project")
set(project "${WORK}/project")

function(run_checked label)
    execute_process(
        COMMAND ${ARGN}
        RESULT_VARIABLE result
        OUTPUT_VARIABLE output_text
        ERROR_VARIABLE error_text
    )
    if(NOT result EQUAL 0)
        message(FATAL_ERROR "${label} failed (${result}):\n${output_text}${error_text}")
    endif()
    set(command_output "${output_text}" PARENT_SCOPE)
endfunction()

# Runs the compiler and requires the named diagnostic code.
function(expect_diagnostic label code)
    execute_process(
        COMMAND "${COMPILER}" ${ARGN}
        RESULT_VARIABLE result
        OUTPUT_VARIABLE output_text
        ERROR_VARIABLE error_text
    )
    if(result EQUAL 0 OR NOT error_text MATCHES "error\\[${code}\\]")
        message(FATAL_ERROR "${label} did not report ${code} (${result}):\n${output_text}${error_text}")
    endif()
endfunction()

# Requires an ELF executable for the machine number of the cross triple.
function(require_machine label file)
    file(READ "${file}" magic OFFSET 0 LIMIT 4 HEX)
    file(READ "${file}" machine OFFSET 18 LIMIT 2 HEX)
    if(NOT magic STREQUAL "7f454c46" OR NOT machine STREQUAL "${CROSS_MACHINE}")
        message(FATAL_ERROR "${label} is not an ELF file for machine ${CROSS_MACHINE}: "
                            "magic ${magic}, machine ${machine}")
    endif()
endfunction()

run_checked("package resolve" "${COMPILER}" package resolve "${project}")
set(backend_option --backend "${BACKEND}")
set(cross_options --triple "${CROSS_TRIPLE}" --sysroot "${SYSROOT}")
set(expected_output "triangle 45 width 64\nvalues 1,2,3 arguments 2\n")

run_checked("host build" "${COMPILER}" build "${project}" -o "${WORK}/host/plain${EXECUTABLE_SUFFIX}"
            ${backend_option})
run_checked("host build with the host triple" "${COMPILER}" build "${project}"
            -o "${WORK}/host/triple${EXECUTABLE_SUFFIX}" ${backend_option} --triple "${HOST_TRIPLE}")
file(SHA256 "${WORK}/host/plain${EXECUTABLE_SUFFIX}" plain_hash)
file(SHA256 "${WORK}/host/triple${EXECUTABLE_SUFFIX}" triple_hash)
if(NOT plain_hash STREQUAL triple_hash)
    message(FATAL_ERROR "--triple ${HOST_TRIPLE} changed the host executable")
endif()
run_checked("host run" "${WORK}/host/plain${EXECUTABLE_SUFFIX}" a b)
if(NOT command_output STREQUAL expected_output)
    message(FATAL_ERROR "host executable printed:\n${command_output}")
endif()

set(cross_executable "${WORK}/cross/program")
run_checked("cross build" "${COMPILER}" build "${project}" -o "${cross_executable}"
            ${backend_option} ${cross_options})
require_machine("cross executable" "${cross_executable}")
run_checked("cross test build" "${COMPILER}" test "${project}" ${backend_option} ${cross_options}
            --no-run -o "${WORK}/cross/tests")
string(REGEX MATCHALL "built [^\n]+\n" built_lines "${command_output}")
list(LENGTH built_lines built_count)
if(NOT built_count EQUAL 2 OR NOT command_output MATCHES "\n2 built\n$")
    message(FATAL_ERROR "cross test build did not report two tests:\n${command_output}")
endif()
foreach(index IN ITEMS 0 1)
    require_machine("cross test ${index}" "${WORK}/cross/tests/test-${index}")
endforeach()

if(DEFINED QEMU AND NOT QEMU STREQUAL "" AND EXISTS "${QEMU}")
    set(emulator "${QEMU}")
    if(DEFINED QEMU_PREFIX AND NOT QEMU_PREFIX STREQUAL "")
        list(APPEND emulator -L "${QEMU_PREFIX}")
    endif()
    run_checked("emulated cross run" ${emulator} "${cross_executable}" a b)
    if(NOT command_output STREQUAL expected_output)
        message(FATAL_ERROR "emulated cross executable printed:\n${command_output}")
    endif()
    foreach(index IN ITEMS 0 1)
        run_checked("emulated cross test ${index}" ${emulator} "${WORK}/cross/tests/test-${index}")
    endforeach()
    message(STATUS "cross executable and tests ran under ${QEMU}")
else()
    message(STATUS "no emulator for ${CROSS_TRIPLE}; cross outputs were checked but not run")
endif()

run_checked("cross emit-llvm" "${COMPILER}" emit-llvm "${project}" -o "${WORK}/cross/program.ll"
            --triple "${CROSS_TRIPLE}")
file(READ "${WORK}/cross/program.ll" module)
if(NOT module MATCHES "target triple = \"${CROSS_TRIPLE}\"")
    message(FATAL_ERROR "emit-llvm did not record ${CROSS_TRIPLE}")
endif()

expect_diagnostic("cross run" FDN8011 run "${project}" ${backend_option} ${cross_options})
if(NOT "${backend_option}" MATCHES "c$")
    expect_diagnostic("cross debug" FDN8011 debug "${project}" ${backend_option} ${cross_options})
endif()
expect_diagnostic("cross test without --no-run" FDN8011 test "${project}" ${backend_option}
                  ${cross_options})
expect_diagnostic("cross build without a sysroot" FDN8010 build "${project}"
                  -o "${WORK}/rejected" ${backend_option} --triple "${CROSS_TRIPLE}")
expect_diagnostic("missing sysroot" FDN8010 build "${project}" -o "${WORK}/rejected"
                  ${backend_option} --triple "${CROSS_TRIPLE}" --sysroot "${WORK}/missing")
file(MAKE_DIRECTORY "${WORK}/empty-sysroot")
expect_diagnostic("empty sysroot" FDN8010 build "${project}" -o "${WORK}/rejected"
                  ${backend_option} --triple "${CROSS_TRIPLE}" --sysroot "${WORK}/empty-sysroot")
if(HOST_TRIPLE MATCHES "-windows")
    set(other_triple x86_64-unknown-linux-gnu)
else()
    set(other_triple x86_64-pc-windows-msvc)
endif()
expect_diagnostic("lock of another platform" FDN8009 build "${project}" -o "${WORK}/rejected"
                  ${backend_option} --triple "${other_triple}" --sysroot "${SYSROOT}")
expect_diagnostic("platform of another triple" FDN8009 build "${project}" -o "${WORK}/rejected"
                  ${backend_option} --target freestanding --triple "${CROSS_TRIPLE}")
expect_diagnostic("operating system without a target" FDN8009 build "${project}"
                  -o "${WORK}/rejected" ${backend_option} --triple x86_64-unknown-plan9)
expect_diagnostic("unknown host CPU" FDN8006 build "${project}" -o "${WORK}/rejected"
                  ${backend_option} --cpu no-such-cpu)
expect_diagnostic("unknown host feature" FDN8007 build "${project}" -o "${WORK}/rejected"
                  ${backend_option} --features +no-such-feature)
if(NOT CMAKE_HOST_WIN32)
    set(gcc_stub "${WORK}/gcc-stub")
    file(WRITE "${gcc_stub}" "#!/bin/sh\necho 'gcc (stub) 1.0.0'\nexit 0\n")
    file(CHMOD "${gcc_stub}" PERMISSIONS OWNER_READ OWNER_WRITE OWNER_EXECUTE)
    expect_diagnostic("non-Clang cross compiler" FDN8008 build "${project}" -o "${WORK}/rejected"
                      ${backend_option} ${cross_options} --cc "${gcc_stub}")
endif()
message(STATUS "${BACKEND} cross build for ${CROSS_TRIPLE} passed")
