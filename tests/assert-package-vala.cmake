if(NOT DEFINED COMPILER OR NOT DEFINED SOURCE OR NOT DEFINED PROGRAM OR NOT DEFINED WORK OR
   NOT DEFINED VALAC OR NOT DEFINED C_COMPILER)
    message(FATAL_ERROR "Vala export test requires compiler, source, program, work, valac, and cc")
endif()

file(REMOVE_RECURSE "${WORK}")
file(MAKE_DIRECTORY "${WORK}")
file(COPY "${SOURCE}/" DESTINATION "${WORK}/project")

execute_process(
    COMMAND "${COMPILER}" package resolve "${WORK}/project"
    RESULT_VARIABLE status
    OUTPUT_VARIABLE output
    ERROR_VARIABLE error
)
if(NOT status EQUAL 0)
    message(FATAL_ERROR "cannot resolve the Vala export fixture:\n${output}${error}")
endif()
execute_process(
    COMMAND "${COMPILER}" package export "${WORK}/project" -o "${WORK}/binding" --format vala
    RESULT_VARIABLE status
    OUTPUT_VARIABLE output
    ERROR_VARIABLE error
)
if(NOT status EQUAL 0)
    message(FATAL_ERROR "cannot export the Vala binding:\n${output}${error}")
endif()
foreach(path IN ITEMS sample_bridge.vapi sample_bridge.deps sample_bridge.pc
        sample_bridge-vala.h foundation.pii.json native/include/sample_bridge.h
        native/lib/libsample_bridge.a)
    if(NOT EXISTS "${WORK}/binding/${path}")
        message(FATAL_ERROR "the Vala export did not produce ${path}")
    endif()
endforeach()

execute_process(
    COMMAND "${CMAKE_COMMAND}" -E env "PKG_CONFIG_PATH=${WORK}/binding" "CC=${C_COMPILER}"
        "${VALAC}" --vapidir "${WORK}/binding" --pkg sample_bridge -o "${WORK}/program"
        -X -fsanitize=address -X -fno-omit-frame-pointer -X -g
        -X -Werror=incompatible-pointer-types "${PROGRAM}"
    WORKING_DIRECTORY "${WORK}"
    RESULT_VARIABLE status
    OUTPUT_VARIABLE output
    ERROR_VARIABLE error
)
if(NOT status EQUAL 0)
    message(FATAL_ERROR "valac rejected the generated binding:\n${output}${error}")
endif()
execute_process(
    COMMAND "${CMAKE_COMMAND}" -E env "ASAN_OPTIONS=detect_leaks=1" "${WORK}/program"
    RESULT_VARIABLE status
    OUTPUT_VARIABLE output
    ERROR_VARIABLE error
)
if(NOT status EQUAL 0 OR NOT output STREQUAL "vala binding ok\n" OR NOT error STREQUAL "")
    message(FATAL_ERROR "the Vala program failed with ${status}:\n${output}${error}")
endif()
