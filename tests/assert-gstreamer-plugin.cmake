if(NOT DEFINED COMPILER OR NOT DEFINED PROJECT OR NOT DEFINED WORK OR NOT DEFINED INSPECT OR
   NOT DEFINED BACKEND)
    message(FATAL_ERROR
        "GStreamer plugin test requires COMPILER, PROJECT, WORK, INSPECT, and BACKEND")
endif()

file(REMOVE_RECURSE "${WORK}")
file(MAKE_DIRECTORY "${WORK}/home")
file(COPY "${PROJECT}/" DESTINATION "${WORK}/project")

function(run_checked label)
    execute_process(
        COMMAND ${ARGN}
        RESULT_VARIABLE status
        OUTPUT_VARIABLE output
        ERROR_VARIABLE error
    )
    if(NOT status EQUAL 0)
        message(FATAL_ERROR "${label} exited with ${status}:\n${output}${error}")
    endif()
    set(command_output "${output}" PARENT_SCOPE)
endfunction()

run_checked("package resolve" "${COMPILER}" package resolve "${WORK}/project")
run_checked("build-library" "${COMPILER}" build-library "${WORK}/project" -o "${WORK}/out"
    --kind shared --backend "${BACKEND}")
file(GLOB plugin "${WORK}/out/lib/libgstsampleaudio.so")
if(NOT plugin)
    message(FATAL_ERROR "the plugin library was not built")
endif()
run_checked("gst-inspect" "${CMAKE_COMMAND}" -E env "HOME=${WORK}/home"
    "GST_REGISTRY=${WORK}/registry.bin" "${INSPECT}" "${plugin}")
foreach(pattern IN ITEMS "Name +sampleaudio" "Description +Sample audio plugin written in Foundation"
        "License +LGPL")
    if(NOT command_output MATCHES "${pattern}")
        message(FATAL_ERROR "gst-inspect output does not match ${pattern}:\n${command_output}")
    endif()
endforeach()
