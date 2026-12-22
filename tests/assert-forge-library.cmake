if(NOT COMPILER OR NOT CC OR NOT WORK)
    message(FATAL_ERROR "Forge library assertion requires COMPILER, CC and WORK")
endif()

set(project "${WORK}/project")
file(MAKE_DIRECTORY "${WORK}")
file(COPY "${CMAKE_CURRENT_LIST_DIR}/projects/native-interface/" DESTINATION "${project}")

function(check_library_step)
    execute_process(COMMAND ${ARGN} WORKING_DIRECTORY "${WORK}"
        RESULT_VARIABLE status OUTPUT_VARIABLE output ERROR_VARIABLE errors TIMEOUT 120)
    if(NOT status STREQUAL "0")
        message(FATAL_ERROR "${ARGN}: ${status}: ${output}${errors}")
    endif()
endfunction()

set(ENV{FOUNDATION_C_COMPILER} "${CC}")
check_library_step("${COMPILER}" package resolve "${project}")
foreach(kind IN ITEMS static shared)
    set(bundle "${WORK}/${kind}")
    check_library_step("${COMPILER}" build-library "${project}" --backend forge
        --kind "${kind}" --abi c -o "${bundle}")
    check_library_step("${CC}" -std=c11 -Wall -Wextra -Wpedantic -Werror
        "${project}/consumer.c" "-I${bundle}/include" "-L${bundle}/lib"
        -lsample_native "-Wl,-rpath,${bundle}/lib" -pthread -ldl -lm -o "${bundle}/consumer")
    check_library_step("${bundle}/consumer")
endforeach()

check_library_step("${COMPILER}" build-library "${project}" --backend native
    --kind static --pic -o "${WORK}/pic")
check_library_step("${CC}" -shared -Wl,-z,defs -Wl,--whole-archive
    "${WORK}/pic/lib/libsample_native.a" -Wl,--no-whole-archive
    -pthread -ldl -lm -o "${WORK}/embedded.so")
