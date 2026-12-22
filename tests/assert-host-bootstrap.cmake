if(NOT ROOT OR NOT WORK OR NOT COMPILER OR NOT CC OR NOT GENERATOR)
    message(FATAL_ERROR "host bootstrap test requires ROOT, WORK, COMPILER, CC and GENERATOR")
endif()

set(source "${WORK}/source")
set(build "${WORK}/build")
file(MAKE_DIRECTORY "${source}/compiler/host" "${source}/compiler/selfhost/src")
file(CREATE_LINK "${ROOT}/runtime" "${source}/runtime" SYMBOLIC)
file(CREATE_LINK "${ROOT}/std" "${source}/std" SYMBOLIC)
file(CREATE_LINK "${ROOT}/compiler/src" "${source}/compiler/src" SYMBOLIC)
foreach(path IN ITEMS CMakeLists.txt compiler/host/Build.cmake
        compiler/selfhost/foundation.package compiler/selfhost/foundation.lock)
    configure_file("${ROOT}/${path}" "${source}/${path}" COPYONLY)
endforeach()
set(input "${source}/compiler/selfhost/src/main.fn")
file(WRITE "${source}/compiler/host/driver_host_provider.fn" "package foundation.compiler\n")
function(use_case name)
    file(READ "${ROOT}/tests/native/${name}.fn" body)
    file(WRITE "${input}" "package foundation.compiler\n\n${body}")
endfunction()

use_case(strings)
set(configure "${CMAKE_COMMAND}" -G "${GENERATOR}" -S "${source}" -B "${build}"
    "-DCMAKE_C_COMPILER=${CC}" "-DFOUNDATION_BOOTSTRAP_COMPILER=${COMPILER}"
    -DFOUNDATION_WITH_LLVM=OFF -DBUILD_TESTING=OFF)
foreach(mode IN ITEMS c native)
    execute_process(COMMAND ${configure} "-DFOUNDATION_HOST_BOOTSTRAP_BACKEND=${mode}"
        COMMAND_ERROR_IS_FATAL ANY)
    set(compile "${CMAKE_COMMAND}" --build "${build}" --target foundationc --parallel 1)
    execute_process(COMMAND ${compile} COMMAND_ERROR_IS_FATAL ANY)
    execute_process(COMMAND "${build}/foundationc" OUTPUT_VARIABLE actual
        ERROR_VARIABLE trace RESULT_VARIABLE status TIMEOUT 10)
    if(NOT status STREQUAL "0" OR trace OR NOT actual STREQUAL "hello\nhello!\nhello\n")
        message(FATAL_ERROR "incorrect host bootstrap output for ${mode}: ${status} ${trace}")
    endif()
endforeach()

set(object "${build}/host-compiler.o")
file(TIMESTAMP "${object}" before "%s.%f")
execute_process(COMMAND ${compile} COMMAND_ERROR_IS_FATAL ANY)
file(TIMESTAMP "${object}" after "%s.%f")
if(NOT before OR NOT after STREQUAL before)
    message(FATAL_ERROR "unchanged native bootstrap regenerated its object")
endif()

use_case(rejectreturn)
execute_process(COMMAND ${compile} RESULT_VARIABLE status
    OUTPUT_VARIABLE output ERROR_VARIABLE trace)
if(status STREQUAL "0" OR NOT "${output}${trace}" MATCHES "unsupported native statement")
    message(FATAL_ERROR "expected native rejection without a C fallback: ${output}${trace}")
endif()
