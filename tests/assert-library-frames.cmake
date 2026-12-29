if(NOT COMPILER OR NOT CC OR NOT PROJECT OR NOT WORK OR NOT BACKENDS)
    message(FATAL_ERROR "library frame test requires COMPILER, CC, PROJECT, WORK and BACKENDS")
endif()

string(REPLACE "," ";" backends "${BACKENDS}")
file(REMOVE_RECURSE "${WORK}")
file(MAKE_DIRECTORY "${WORK}")
file(COPY "${PROJECT}/" DESTINATION "${WORK}/project")

function(run_step name)
    execute_process(COMMAND ${ARGN} RESULT_VARIABLE status OUTPUT_VARIABLE output
        ERROR_VARIABLE errors TIMEOUT 240)
    if(NOT status STREQUAL "0")
        message(FATAL_ERROR "${name} failed: ${output}${errors}")
    endif()
endfunction()

run_step("package resolve" "${COMPILER}" package resolve "${WORK}/project")
foreach(backend IN LISTS backends)
    set(sdk "${WORK}/${backend}")
    run_step("${backend} library" "${COMPILER}" build-library "${WORK}/project" --kind shared
        --backend ${backend} -o "${sdk}")
    # The program lies beside the library, where Windows looks for it.
    if(CC_ID STREQUAL "MSVC")
        run_step("${backend} program" "${CC}" /nologo /std:c11 "/I${sdk}/include"
            "${PROJECT}/main.c" "${sdk}/lib/library_frames.lib" "/Fo:${WORK}/${backend}.obj"
            "/Fe:${sdk}/lib/program.exe")
    else()
        run_step("${backend} program" "${CC}" "-I${sdk}/include" "${PROJECT}/main.c"
            "-L${sdk}/lib" -llibrary_frames "-Wl,-rpath,${sdk}/lib" -o "${sdk}/lib/program")
    endif()
endforeach()
foreach(mode RANGE 0 5)
    set(expected "")
    foreach(backend IN LISTS backends)
        execute_process(COMMAND "${WORK}/${backend}/lib/program" ${mode}
            RESULT_VARIABLE status OUTPUT_VARIABLE output ERROR_VARIABLE errors TIMEOUT 30)
        set(actual "exit ${status}\n${output}\n${errors}")
        if(expected STREQUAL "")
            set(expected "${actual}")
        elseif(NOT actual STREQUAL expected)
            message(FATAL_ERROR
                "mode ${mode}: ${backend} differs\nexpected ${expected}\nactual ${actual}")
        endif()
    endforeach()
    if(mode EQUAL 0 AND NOT expected MATCHES "^exit 0\n")
        message(FATAL_ERROR "mode 0: ${expected}")
    endif()
    if(mode GREATER 0 AND NOT expected MATCHES "at \\[native\\] frames_")
        message(FATAL_ERROR "mode ${mode}: the native frame is missing: ${expected}")
    endif()
endforeach()
