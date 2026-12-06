if(NOT DEFINED COMPILER OR NOT DEFINED PROJECT OR NOT DEFINED WORK)
    message(FATAL_ERROR "freestanding selection assertion is missing an input")
endif()

# The fixture declares each selected function and method twice. A check succeeds only when
# exactly one declaration of each pair is active for the resolved target.
file(REMOVE_RECURSE "${WORK}")
file(MAKE_DIRECTORY "${WORK}")
file(COPY "${PROJECT}/" DESTINATION "${WORK}/project")
set(project "${WORK}/project")

function(run_compiler label)
    execute_process(
        COMMAND "${COMPILER}" ${ARGN}
        RESULT_VARIABLE result
        OUTPUT_VARIABLE output
        ERROR_VARIABLE error
    )
    if(NOT result EQUAL 0)
        message(FATAL_ERROR "${label} failed:\n${output}${error}")
    endif()
endfunction()

run_compiler("freestanding resolution" package resolve "${project}" --target freestanding)
file(READ "${project}/foundation.lock" freestanding_lock)
if(NOT freestanding_lock MATCHES "\ntarget freestanding\n")
    message(FATAL_ERROR "freestanding resolution did not lock the target:\n${freestanding_lock}")
endif()
run_compiler("freestanding check" check "${project}" --target freestanding)

foreach(architecture IN ITEMS x86_64 aarch64)
    set(triple "${architecture}-unknown-freebsd15.1")
    set(output "${WORK}/six-${architecture}.ll")
    run_compiler("SIX ${architecture} LLVM emission" emit-llvm "${project}"
        -o "${output}" --target six --triple "${triple}")
    file(READ "${output}" six_module)
    if(NOT six_module MATCHES "target triple = \"${triple}\"")
        message(FATAL_ERROR "SIX LLVM emission did not record ${triple}")
    endif()
endforeach()

execute_process(
    COMMAND "${COMPILER}" emit-llvm "${project}" -o "${WORK}/six-invalid.ll"
        --target six --triple x86_64-unknown-linux-gnu
    RESULT_VARIABLE six_result
    ERROR_VARIABLE six_error
)
if(six_result EQUAL 0 OR NOT six_error MATCHES "FDN8009")
    message(FATAL_ERROR "SIX accepted an unsupported triple: ${six_error}")
endif()

execute_process(
    COMMAND "${COMPILER}" check "${project}"
    RESULT_VARIABLE mismatch_result
    OUTPUT_VARIABLE mismatch_output
    ERROR_VARIABLE mismatch_error
)
if(mismatch_result EQUAL 0 OR NOT mismatch_error MATCHES "FDN4111")
    message(FATAL_ERROR "a freestanding lock was accepted for the host target:\n"
        "${mismatch_output}${mismatch_error}")
endif()

execute_process(
    COMMAND "${COMPILER}" check "${project}" --target hosted
    RESULT_VARIABLE hosted_result
    OUTPUT_VARIABLE hosted_output
    ERROR_VARIABLE hosted_error
)
if(NOT hosted_result EQUAL 2 OR NOT hosted_error MATCHES "usage:")
    message(FATAL_ERROR "--target hosted was not a usage error:\n${hosted_output}${hosted_error}")
endif()

run_compiler("host resolution" package resolve "${project}")
run_compiler("host check" check "${project}")
run_compiler("host C emission" emit-c "${project}" -o "${WORK}/host.c")
file(READ "${WORK}/host.c" host_c)
if(NOT host_c MATCHES "hosted-only" OR NOT host_c MATCHES "hosted-methods" OR
   host_c MATCHES "freestanding-only" OR host_c MATCHES "freestanding-methods")
    message(FATAL_ERROR "host C emission did not select only the hosted declarations")
endif()

run_compiler("FreeBSD resolution" package resolve "${project}" --target freebsd)
run_compiler("FreeBSD check" check "${project}" --target freebsd)
foreach(architecture IN ITEMS x86_64 aarch64)
    set(triple "${architecture}-unknown-freebsd15.1")
    set(output "${WORK}/freebsd-${architecture}.ll")
    run_compiler("FreeBSD ${architecture} LLVM emission" emit-llvm "${project}"
        -o "${output}" --target freebsd --triple "${triple}")
    file(READ "${output}" freebsd_module)
    if(NOT freebsd_module MATCHES "target triple = \"${triple}\"")
        message(FATAL_ERROR "FreeBSD LLVM emission did not record ${triple}")
    endif()
endforeach()

file(APPEND "${project}/foundation.package" "target freebsd\ntarget freestanding\n")
run_compiler("mixed-platform snapshot" package snapshot "${project}" -o "${WORK}/snapshot")
file(READ "${WORK}/snapshot/foundation.package" snapshot)
if(NOT snapshot MATCHES "\ntarget freestanding\ntarget freebsd\n")
    message(FATAL_ERROR "snapshot changed the canonical target order:\n${snapshot}")
endif()

message(STATUS "freestanding and hosted selectors activated the expected declarations")
