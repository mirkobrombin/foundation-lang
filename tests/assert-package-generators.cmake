if(NOT DEFINED COMPILER OR NOT DEFINED NATIVE_SOURCE OR NOT DEFINED LAYOUT_SOURCE OR
   NOT DEFINED VALA_SOURCE OR NOT DEFINED PROBE_SOURCE OR NOT DEFINED GOLDEN OR
   NOT DEFINED WORK)
    message(FATAL_ERROR
        "package generator test requires compiler, native, layout, Vala, probe, golden, and work")
endif()

file(REMOVE_RECURSE "${WORK}")
file(MAKE_DIRECTORY "${WORK}")

function(resolve_project directory)
    execute_process(
        COMMAND "${COMPILER}" package resolve "${directory}"
        RESULT_VARIABLE status
        OUTPUT_VARIABLE output
        ERROR_VARIABLE error
    )
    if(NOT status EQUAL 0)
        message(FATAL_ERROR "cannot resolve ${directory}:\n${output}${error}")
    endif()
endfunction()

function(export_project project format output result_status result_text)
    set(arguments)
    if(project STREQUAL "native-interface")
        set(arguments --native "${WORK}/native-interface/native/libfuse/increment.c")
    endif()
    execute_process(
        COMMAND "${COMPILER}" package export "${WORK}/${project}"
            -o "${output}" --format "${format}" ${arguments} ${ARGN}
        RESULT_VARIABLE status
        OUTPUT_VARIABLE stdout
        ERROR_VARIABLE stderr
    )
    set(${result_status} "${status}" PARENT_SCOPE)
    set(${result_text} "${stdout}${stderr}" PARENT_SCOPE)
endfunction()

function(compare_tree expected actual)
    file(GLOB_RECURSE expected_files RELATIVE "${expected}" "${expected}/*")
    file(GLOB_RECURSE actual_files RELATIVE "${actual}" "${actual}/*")
    list(FILTER actual_files EXCLUDE REGEX "^native/")
    list(SORT expected_files)
    list(SORT actual_files)
    if(NOT expected_files STREQUAL actual_files)
        message(FATAL_ERROR
            "${actual} has files [${actual_files}], expected [${expected_files}]")
    endif()
    foreach(file IN LISTS expected_files)
        execute_process(
            COMMAND "${CMAKE_COMMAND}" -E compare_files "${expected}/${file}" "${actual}/${file}"
            RESULT_VARIABLE status
        )
        if(NOT status EQUAL 0)
            message(FATAL_ERROR "${actual}/${file} differs from ${expected}/${file}")
        endif()
    endforeach()
endfunction()

file(COPY "${NATIVE_SOURCE}/" DESTINATION "${WORK}/native-interface")
file(COPY "${LAYOUT_SOURCE}/" DESTINATION "${WORK}/c-layout-interface")
file(COPY "${VALA_SOURCE}/" DESTINATION "${WORK}/vala-interface")
foreach(project IN ITEMS native-interface c-layout-interface vala-interface)
    resolve_project("${WORK}/${project}")
endforeach()

foreach(case IN ITEMS
        "native-interface zig" "native-interface rust" "native-interface go-cgo"
        "native-interface go-dynamic" "c-layout-interface zig" "c-layout-interface rust"
        "c-layout-interface go-cgo" "native-interface vala" "c-layout-interface vala"
        "vala-interface vala")
    separate_arguments(case)
    list(GET case 0 project)
    list(GET case 1 format)
    export_project(${project} ${format} "${WORK}/out/${project}/${format}" status text)
    if(NOT status EQUAL 0)
        message(FATAL_ERROR "cannot export ${project} as ${format}:\n${text}")
    endif()
    compare_tree("${GOLDEN}/${project}/${format}" "${WORK}/out/${project}/${format}")
endforeach()

if(NOT EXISTS "${WORK}/out/native-interface/zig/native/lib/libsample_native.a" OR
   NOT EXISTS "${WORK}/out/native-interface/go-dynamic/native/lib/libsample_native.so")
    message(FATAL_ERROR "package export did not publish the library kind of its generator")
endif()

export_project(c-layout-interface go-dynamic "${WORK}/out/rejected" status text)
if(status EQUAL 0 OR NOT text MATCHES "FDN4141" OR
   NOT text MATCHES "go-dynamic cannot return a struct by value, use go-cgo")
    message(FATAL_ERROR "go-dynamic accepted a struct result:\n${text}")
endif()
if(EXISTS "${WORK}/out/rejected")
    message(FATAL_ERROR "a failed generator left package output")
endif()

export_project(c-layout-interface cobol "${WORK}/out/cobol" status text)
if(status EQUAL 0 OR NOT text MATCHES "error FDN4140: no generator is known for format cobol")
    message(FATAL_ERROR "an unknown format did not report FDN4140:\n${text}")
endif()

export_project(c-layout-interface Zig "${WORK}/out/invalid" status text)
if(NOT status EQUAL 2)
    message(FATAL_ERROR "an invalid generator name was accepted:\n${text}")
endif()

file(COPY "${PROBE_SOURCE}/" DESTINATION "${WORK}/generator-probe")
function(probe_project name)
    set(directory "${WORK}/probe-${name}")
    file(COPY "${LAYOUT_SOURCE}/" DESTINATION "${directory}")
    file(READ "${directory}/foundation.package" manifest)
    string(REPLACE "native_name sample_layout" "native_name probe_${name}" manifest "${manifest}")
    string(APPEND manifest
        "dependency sample.generator.probe 1.0.0 path ../generator-probe scope generator\n")
    file(WRITE "${directory}/foundation.package" "${manifest}")
    resolve_project("${directory}")
    file(READ "${directory}/foundation.lock" lock)
    if(lock MATCHES "sample.generator.probe")
        message(FATAL_ERROR "a generator dependency entered the package lock:\n${lock}")
    endif()
endfunction()

foreach(name IN ITEMS local outside network passwd version)
    probe_project(${name})
    export_project(probe-${name} zig "${WORK}/out/probe-${name}" status text --backend c)
    set(probe_status_${name} "${status}")
    set(probe_text_${name} "${text}")
endforeach()

if(NOT probe_status_local EQUAL 0)
    message(FATAL_ERROR "the project generator failed:\n${probe_text_local}")
endif()
file(READ "${WORK}/out/probe-local/probe/result.txt" probe_result)
if(NOT probe_result STREQUAL "probe probe_local\n" OR
   EXISTS "${WORK}/out/probe-local/src/root.zig")
    message(FATAL_ERROR "the SDK generator ran instead of the project generator")
endif()
if(probe_status_outside EQUAL 0 OR
   NOT probe_text_outside MATCHES "error FDN4142: generator zig wrote outside its output directory")
    message(FATAL_ERROR "a write outside the output was not reported:\n${probe_text_outside}")
endif()
if(probe_status_network EQUAL 0 OR
   NOT probe_text_network MATCHES "error FDN4142: generator zig touched the network")
    message(FATAL_ERROR "a network socket was not reported:\n${probe_text_network}")
endif()
if(probe_status_passwd EQUAL 0 OR NOT probe_text_passwd MATCHES "error FDN4141" OR
   NOT probe_text_passwd MATCHES "cannot read /etc/passwd")
    message(FATAL_ERROR "a generator read host files:\n${probe_text_passwd}")
endif()
if(probe_status_version EQUAL 0 OR NOT probe_text_version MATCHES "error FDN4143")
    message(FATAL_ERROR "an unsupported interface version was not reported:\n${probe_text_version}")
endif()
foreach(name IN ITEMS outside network passwd version)
    if(EXISTS "${WORK}/out/probe-${name}")
        message(FATAL_ERROR "a failed generator left package output for ${name}")
    endif()
endforeach()
