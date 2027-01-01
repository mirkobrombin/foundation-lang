if(NOT DEFINED COMPILER OR NOT DEFINED STAGE0 OR NOT DEFINED ROOT OR
   NOT DEFINED PROJECT OR NOT DEFINED OUTPUT_DIRECTORY)
    message(FATAL_ERROR
        "self-host assertion requires COMPILER, STAGE0, ROOT, PROJECT, and OUTPUT_DIRECTORY"
    )
endif()

# Comparisons with stage0 read the library in FOUNDATION_SDK_ROOT, which holds what stage0
# understands. Checks of the self-hosted compiler alone read the whole library.
set(WITH_WHOLE_LIBRARY "${CMAKE_COMMAND}" -E env "FOUNDATION_SDK_ROOT=${ROOT}")

function(run_checked label)
    execute_process(
        COMMAND ${ARGN}
        RESULT_VARIABLE status
        OUTPUT_VARIABLE output
        ERROR_VARIABLE error
    )
    if(NOT status EQUAL 0)
        message(FATAL_ERROR
            "${label} exited with ${status}:\n"
            "stdout:\n${output}"
            "stderr:\n${error}"
        )
    endif()
    set(command_output "${output}" PARENT_SCOPE)
    set(command_error "${error}" PARENT_SCOPE)
endfunction()

function(require_hello_output label output)
    if(NOT output STREQUAL "hello from foundation\n")
        message(FATAL_ERROR "${label} output mismatch:\n${output}")
    endif()
endfunction()

function(require_same_file label expected actual)
    execute_process(
        COMMAND "${CMAKE_COMMAND}" -E compare_files "${expected}" "${actual}"
        RESULT_VARIABLE different
    )
    if(NOT different EQUAL 0)
        message(FATAL_ERROR "${label} differs from stage0:\n${expected}\n${actual}")
    endif()
endfunction()

# Emits one artifact with stage0 and with the self-hosted compiler, then
# requires byte-identical files.
function(require_emit_parity label name command source)
    set(expected "${PARITY_DIRECTORY}/stage0/${name}")
    set(actual "${PARITY_DIRECTORY}/selfhost/${name}")
    run_checked("stage0 ${label}" "${STAGE0}" ${command} "${source}" -o "${expected}" ${ARGN})
    run_checked("${label}" "${COMPILER}" ${command} "${source}" -o "${actual}" ${ARGN})
    require_same_file("${label}" "${expected}" "${actual}")
endfunction()

# Requires stage0 and the self-hosted compiler to reject one invocation with
# the same status, no standard output, and a matching standard error fragment.
function(require_rejected_parity label status fragment)
    foreach(program IN ITEMS "${STAGE0}" "${COMPILER}")
        execute_process(
            COMMAND "${program}" ${ARGN}
            RESULT_VARIABLE result
            OUTPUT_VARIABLE output
            ERROR_VARIABLE error
        )
        if(NOT result EQUAL status OR NOT output STREQUAL "" OR NOT error MATCHES "${fragment}")
            message(FATAL_ERROR
                "${label} with ${program} exited with ${result}, expected ${status}:\n"
                "stdout:\n${output}"
                "stderr:\n${error}"
            )
        endif()
    endforeach()
endfunction()

# Runs one invocation with both compilers and requires the same status,
# standard output, and standard error. Line endings and the self-hosted
# program name in process messages are normalized before the comparison.
function(require_command_parity label)
    execute_process(
        COMMAND "${STAGE0}" ${ARGN}
        RESULT_VARIABLE expected_status
        OUTPUT_VARIABLE expected_output
        ERROR_VARIABLE expected_error
    )
    execute_process(
        COMMAND "${COMPILER}" ${ARGN}
        RESULT_VARIABLE actual_status
        OUTPUT_VARIABLE actual_output
        ERROR_VARIABLE actual_error
    )
    foreach(stream IN ITEMS expected_output expected_error actual_output actual_error)
        string(REPLACE "\r\n" "\n" ${stream} "${${stream}}")
    endforeach()
    string(REPLACE "foundationc-selfhost: " "foundationc: " actual_error "${actual_error}")
    if(NOT actual_status EQUAL expected_status OR
       NOT actual_output STREQUAL expected_output OR
       NOT actual_error STREQUAL expected_error)
        message(FATAL_ERROR
            "${label} differs from stage0:\n"
            "stage0 status ${expected_status}, self-hosted status ${actual_status}\n"
            "stage0 stdout:\n${expected_output}\nself-hosted stdout:\n${actual_output}\n"
            "stage0 stderr:\n${expected_error}\nself-hosted stderr:\n${actual_error}"
        )
    endif()
    set(command_status "${actual_status}" PARENT_SCOPE)
    set(command_output "${actual_output}" PARENT_SCOPE)
endfunction()

# Rewrites one copied source in place with each compiler and requires the
# same status and the same rewritten file.
function(require_write_parity label command source expected)
    foreach(side IN ITEMS stage0 selfhost)
        set(work "${PARITY_DIRECTORY}/${label}-${side}")
        file(REMOVE_RECURSE "${work}")
        file(MAKE_DIRECTORY "${work}")
        file(COPY_FILE "${source}" "${work}/main.fn")
    endforeach()
    run_checked("stage0 ${label}" "${STAGE0}" ${command} --write
        "${PARITY_DIRECTORY}/${label}-stage0")
    run_checked("${label}" "${COMPILER}" ${command} --write
        "${PARITY_DIRECTORY}/${label}-selfhost")
    require_same_file("${label}" "${PARITY_DIRECTORY}/${label}-stage0/main.fn"
        "${PARITY_DIRECTORY}/${label}-selfhost/main.fn")
    require_same_file("${label} fixture" "${expected}"
        "${PARITY_DIRECTORY}/${label}-selfhost/main.fn")
endfunction()

# Snapshots one package with both compilers and requires the same report and
# the same copied tree.
function(require_snapshot_parity label project)
    set(expected "${PARITY_DIRECTORY}/stage0/${label}")
    set(actual "${PARITY_DIRECTORY}/selfhost/${label}")
    run_checked("stage0 ${label}" "${STAGE0}" package snapshot "${project}" -o "${expected}")
    string(REPLACE "${expected}" "<snapshot>" expected_report "${command_output}")
    run_checked("${label}" "${COMPILER}" package snapshot "${project}" -o "${actual}")
    string(REPLACE "${actual}" "<snapshot>" actual_report "${command_output}")
    if(NOT actual_report STREQUAL expected_report OR NOT actual_report MATCHES "digest sha256:")
        message(FATAL_ERROR
            "${label} report differs from stage0:\n${expected_report}\n${actual_report}")
    endif()
    file(GLOB_RECURSE expected_files RELATIVE "${expected}" "${expected}/*")
    file(GLOB_RECURSE actual_files RELATIVE "${actual}" "${actual}/*")
    list(SORT expected_files)
    list(SORT actual_files)
    if(NOT actual_files STREQUAL expected_files)
        message(FATAL_ERROR
            "${label} copied ${actual_files}, stage0 copied ${expected_files}")
    endif()
    foreach(file IN LISTS expected_files)
        require_same_file("${label} ${file}" "${expected}/${file}" "${actual}/${file}")
    endforeach()
    require_rejected_parity("${label} existing output" 1 "FDN4114"
        package snapshot "${project}" -o "${expected}")
endfunction()

# Writes the lock a lint fixture needs for the host target.
function(write_lint_lock directory root)
    string(TOLOWER "${CMAKE_HOST_SYSTEM_NAME}" lock_target)
    if(lock_target STREQUAL "darwin")
        set(lock_target "macos")
    endif()
    file(WRITE "${directory}/foundation.lock"
        "format foundation.lock/v1\n"
        "root ${root} 1.0.0\n"
        "target ${lock_target}\n"
    )
endfunction()

# Runs one existing command test script with the self-hosted compiler.
function(run_selfhost_script label script)
    execute_process(
        COMMAND ${WITH_WHOLE_LIBRARY} "${CMAKE_COMMAND}" "-DCOMPILER=${COMPILER}" ${ARGN}
            -P "${ROOT}/tests/${script}"
        RESULT_VARIABLE script_status
        OUTPUT_VARIABLE script_output
        ERROR_VARIABLE script_error
    )
    if(NOT script_status EQUAL 0)
        message(FATAL_ERROR
            "${label} failed with the self-hosted compiler:\n${script_output}${script_error}")
    endif()
endfunction()

# Runs one command that writes under a side-specific directory with each
# compiler and requires the same report once that directory is normalized.
function(require_report_parity label work)
    foreach(side IN ITEMS stage0 selfhost)
        if(side STREQUAL "stage0")
            set(program "${STAGE0}")
        else()
            set(program "${COMPILER}")
        endif()
        string(REPLACE "<side>" "${side}" arguments "${ARGN}")
        run_checked("${side} ${label}" "${program}" ${arguments})
        string(REPLACE "\r\n" "\n" report "${command_output}")
        string(REPLACE "${work}/${side}-" "${work}/<side>-" ${side}_report "${report}")
    endforeach()
    if(NOT selfhost_report STREQUAL stage0_report)
        message(FATAL_ERROR
            "${label} report differs from stage0:\n${stage0_report}\n${selfhost_report}")
    endif()
endfunction()

# Lists the files one package export format writes beside native/.
function(package_export_files format library output)
    if(format STREQUAL "zig")
        set(files build.zig build.zig.zon src/root.zig foundation.pii.json)
    elseif(format STREQUAL "rust")
        set(files Cargo.toml build.rs src/lib.rs foundation.pii.json)
    elseif(format STREQUAL "go-dynamic")
        set(files go.mod go.sum ${library}.go foundation.pii.json)
    else()
        set(files go.mod ${library}.go foundation.pii.json)
    endif()
    set(${output} ${files} PARENT_SCOPE)
endfunction()

file(MAKE_DIRECTORY "${OUTPUT_DIRECTORY}")
set(PARITY_DIRECTORY "${OUTPUT_DIRECTORY}/parity")
file(REMOVE_RECURSE "${PARITY_DIRECTORY}")
set(hello "${ROOT}/tests/cases/accept/hello.fn")
set(tests "${ROOT}/tests/cases/accept/test-declarations.fn")
set(llvm_ir "${OUTPUT_DIRECTORY}/hello.ll")
set(llvm_binary "${OUTPUT_DIRECTORY}/hello-llvm${EXECUTABLE_SUFFIX}")
set(c_binary "${OUTPUT_DIRECTORY}/hello-c${EXECUTABLE_SUFFIX}")

run_checked("stage0 version" "${STAGE0}" version)
set(expected_version "${command_output}")
run_checked("version" "${COMPILER}" version)
if(NOT command_output STREQUAL expected_version)
    message(FATAL_ERROR "version output mismatch:\n${command_output}")
endif()

run_checked("check" "${COMPILER}" check "${hello}")
run_checked("emit-llvm" "${COMPILER}" emit-llvm "${hello}" -o "${llvm_ir}")
if(NOT EXISTS "${llvm_ir}")
    message(FATAL_ERROR "emit-llvm did not create ${llvm_ir}")
endif()
file(SIZE "${llvm_ir}" llvm_ir_size)
if(llvm_ir_size EQUAL 0)
    message(FATAL_ERROR "emit-llvm created an empty file")
endif()

run_checked("LLVM build" "${COMPILER}" build "${hello}" -o "${llvm_binary}")
run_checked("LLVM build output" "${llvm_binary}")
require_hello_output("LLVM build" "${command_output}")

run_checked("C build" "${COMPILER}" build "${hello}" -o "${c_binary}" --backend c)
run_checked("C build output" "${c_binary}")
require_hello_output("C build" "${command_output}")

run_checked("LLVM run" "${COMPILER}" run "${hello}")
require_hello_output("LLVM run" "${command_output}")
run_checked("C run" "${COMPILER}" run "${hello}" --backend c)
require_hello_output("C run" "${command_output}")

foreach(backend IN ITEMS llvm c)
    run_checked("${backend} transferable native handle" "${COMPILER}" run
        "${ROOT}/tests/cases/accept/transferable-native-handle.fn" --backend "${backend}")
    run_selfhost_script("${backend} collection index" assert-run.cmake
        "-DSOURCE=${ROOT}/tests/cases/accept/collection-at.fn"
        "-DEXPECTED=${ROOT}/tests/cases/accept/collection-at.out"
        "-DBACKEND=${backend}")
    run_selfhost_script("${backend} scalar edit read" assert-run.cmake
        "-DSOURCE=${ROOT}/tests/cases/accept/edit-scalar-read.fn"
        "-DEXPECTED=${ROOT}/tests/cases/accept/edit-scalar-read.out"
        "-DBACKEND=${backend}")
    run_selfhost_script("${backend} enum equality" assert-run.cmake
        "-DSOURCE=${ROOT}/tests/cases/accept/enum-equality.fn"
        "-DEXPECTED=${ROOT}/tests/cases/accept/enum-equality.out"
        "-DBACKEND=${backend}")
    run_checked("${backend} short-if continuation" "${COMPILER}" run
        "${ROOT}/tests/cases/selfhost/short-if-continuation.fn" --backend "${backend}")
    run_checked("${backend} leading method chain" "${COMPILER}" run
        "${ROOT}/tests/cases/accept/leading-method-chain.fn" --backend "${backend}")
    run_checked("${backend} match tail statement" "${COMPILER}" run
        "${ROOT}/tests/cases/selfhost/match-tail-statement.fn" --backend "${backend}")
    run_selfhost_script("${backend} nested call temporaries" assert-run.cmake
        "-DSOURCE=${ROOT}/tests/cases/accept/nested-call-temporary.fn"
        "-DEXPECTED=${ROOT}/tests/cases/accept/nested-call-temporary.out"
        "-DBACKEND=${backend}")
    run_checked("${backend} short-circuit temporary cleanup" "${COMPILER}" test
        "${ROOT}/tests/cases/accept/nested-call-temporary.fn" --backend "${backend}")
    foreach(fixture IN ITEMS
            aggregate-call-temporary else-fallback channel-else-fallback numeric-literal-context
            shared-owner)
        run_selfhost_script("${backend} ${fixture}" assert-run.cmake
            "-DSOURCE=${ROOT}/tests/cases/accept/${fixture}.fn"
            "-DEXPECTED=${ROOT}/tests/cases/accept/${fixture}.out"
            "-DBACKEND=${backend}")
    endforeach()
    foreach(fixture IN ITEMS once-closure transferable-once-closure
            local-counters thread-local-variable task-local-variable
            vector-types vector-declared vector-function)
        run_selfhost_script("${backend} ${fixture}" assert-run.cmake
            "-DSOURCE=${ROOT}/tests/cases/selfhost/${fixture}.fn"
            "-DEXPECTED=${ROOT}/tests/cases/selfhost/${fixture}.out"
            "-DBACKEND=${backend}")
    endforeach()
    run_selfhost_script("${backend} Option let-else" assert-run.cmake
        "-DSOURCE=${ROOT}/tests/cases/accept/option-let-else.fn"
        "-DEXPECTED=${ROOT}/tests/cases/accept/option-let-else.out"
        "-DBACKEND=${backend}")
    run_selfhost_script("${backend} channel select match" assert-run.cmake
        "-DSOURCE=${ROOT}/tests/cases/accept/channel-select-match.fn"
        "-DEXPECTED=${ROOT}/tests/cases/accept/channel-select-match.out"
        "-DBACKEND=${backend}")
    run_selfhost_script("${backend} task function value" assert-run.cmake
        "-DSOURCE=${ROOT}/tests/cases/accept/task-function-value.fn"
        "-DEXPECTED=${ROOT}/tests/cases/accept/task-function-value.out"
        "-DBACKEND=${backend}")
    run_checked("${backend} contract default callback" "${COMPILER}" run
        "${ROOT}/tests/cases/accept/contract-default-managed-closure.fn" --backend "${backend}")
    run_checked("${backend} recursive enum callback" "${COMPILER}" run
        "${ROOT}/tests/cases/accept/enum-recursive-closure.fn" --backend "${backend}")
    run_checked("${backend} read owned generic argument" "${COMPILER}" run
        "${ROOT}/tests/cases/accept/read-owned-generic.fn" --backend "${backend}")
    run_checked("${backend} test" "${COMPILER}" test "${tests}" --backend "${backend}")
    if(NOT command_output MATCHES "ok addition returns the sum" OR
       NOT command_output MATCHES "ok explicit pass" OR
       NOT command_output MATCHES "2 passed; 0 failed")
        message(FATAL_ERROR "${backend} test summary is incomplete:\n${command_output}")
    endif()
    run_checked("${backend} temporary cleanup test" "${COMPILER}" test
        "${ROOT}/tests/cases/accept/temporary-field-cleanup.fn" --backend "${backend}")
    run_selfhost_script("${backend} aggregate transfer" assert-run.cmake
        "-DSOURCE=${ROOT}/tests/cases/accept/aggregate-transfer.fn"
        "-DEXPECTED=${ROOT}/tests/cases/accept/aggregate-transfer.out"
        "-DBACKEND=${backend}")
    run_checked("${backend} conditional move cleanup test" "${COMPILER}" test
        "${ROOT}/tests/cases/accept/conditional-move-cleanup.fn" --backend "${backend}")
    run_checked("${backend} JSON key cleanup test" ${WITH_WHOLE_LIBRARY} "${COMPILER}" test
        "${ROOT}/tests/cases/accept/json-take-key-cleanup.fn" --backend "${backend}")
    run_checked("${backend} raw pointer cast test" "${COMPILER}" test
        "${ROOT}/tests/cases/accept/raw-pointer-cast.fn" --backend "${backend}")
endforeach()
foreach(case IN ITEMS
        "unannotated-native-handle;FDN2185"
        "retaining-temporary-handle;FDN2560"
        "match-arm-assignment;FDN1056"
        "short-if-statement;FDN1173"
        "enum-payload-equality;FDN2012"
        "once-closure-repeated;FDN2065"
        "once-closure-reusable;FDN2011"
        "once-closure-borrowed;FDN2127"
        "numeric-literal-context-range;FDN2005"
        "else-fallback-branch-move;FDN2066"
        "closure-view-after-move;FDN2065"
        "closure-edit-after-move;FDN2065"
        "borrowed-string-return;FDN2011")
    list(GET case 0 name)
    list(GET case 1 code)
    run_selfhost_script("${name}" assert-reject.cmake
        "-DSOURCE=${ROOT}/tests/cases/reject/${name}.fn" "-DCODE=${code}")
endforeach()
require_rejected_parity("raw pointee in a C interface" 1 "FDN2214"
    check "${ROOT}/tests/cases/reject/raw-value-c.fn")

require_rejected_parity("variant named binding" 1 "FDN2550"
    check "${ROOT}/tests/cases/reject/variant-named-binding.fn")
foreach(syscall_case IN ITEMS syscall-safe syscall-argument syscall-arity syscall-name)
    require_rejected_parity("${syscall_case}" 1 "FDN2530"
        check "${ROOT}/tests/cases/reject/${syscall_case}.fn")
endforeach()
require_rejected_parity("syscall target" 1 "FDN2531"
    check "${ROOT}/tests/cases/reject/syscall-target.fn" --target macos)
if(SYSTEM_NAME STREQUAL "Linux" AND SYSTEM_PROCESSOR MATCHES "^(x86_64|aarch64|arm64)$")
    foreach(backend IN ITEMS llvm c)
        run_selfhost_script("${backend} Linux syscall run" assert-run.cmake
            "-DSOURCE=${ROOT}/tests/cases/accept/linux-syscall.fn"
            "-DEXPECTED=${ROOT}/tests/cases/accept/linux-syscall.out"
            "-DBACKEND=${backend}")
    endforeach()
endif()
foreach(raw_memory_case IN ITEMS "address-of-temporary;FDN2506" "address-of-safe;FDN2213"
        "volatile-read-type;FDN2507" "volatile-write-const;FDN2507"
        "c-data-initializer;FDN2514" "c-data-unsafe;FDN2213"
        "c-data-threadlocal-const;FDN2516" "c-data-type;FDN2500" "c-data-const-write;FDN2077"
        "union-layout;FDN2500" "union-read-safe;FDN2504" "union-literal-fields;FDN2504"
        "union-drop;FDN2504" "bits-width;FDN2503" "bits-type;FDN2503"
        "bitfield-address;FDN2506" "offsetof-bitfield;FDN2505")
    list(GET raw_memory_case 0 raw_memory_name)
    list(GET raw_memory_case 1 raw_memory_code)
    require_rejected_parity("${raw_memory_name}" 1 "${raw_memory_code}"
        check "${ROOT}/tests/cases/reject/${raw_memory_name}.fn")
endforeach()
foreach(backend IN ITEMS llvm c)
    run_selfhost_script("${backend} raw memory run" assert-run.cmake
        "-DSOURCE=${ROOT}/tests/cases/accept/raw-memory.fn"
        "-DEXPECTED=${ROOT}/tests/cases/accept/raw-memory.out"
        "-DBACKEND=${backend}")
    if(SYSTEM_NAME STREQUAL "Linux")
        run_selfhost_script("${backend} C data symbols run" assert-run.cmake
            "-DSOURCE=${ROOT}/tests/cases/accept/c-data-symbols.fn"
            "-DEXPECTED=${ROOT}/tests/cases/accept/c-data-symbols.out"
            "-DBACKEND=${backend}")
        if(GST_INSPECT)
            run_selfhost_script("${backend} GStreamer plugin" assert-gstreamer-plugin.cmake
                "-DPROJECT=${ROOT}/tests/projects/gstreamer-plugin"
                "-DWORK=${PARITY_DIRECTORY}/gstreamer-plugin-${backend}"
                "-DINSPECT=${GST_INSPECT}"
                "-DBACKEND=${backend}")
        endif()
    endif()
    run_selfhost_script("${backend} raw pointer field run" assert-run.cmake
        "-DSOURCE=${ROOT}/tests/cases/accept/raw-pointer-field.fn"
        "-DEXPECTED=${ROOT}/tests/cases/accept/raw-pointer-field.out"
        "-DBACKEND=${backend}")
    run_selfhost_script("${backend} raw pointer C record run" assert-run.cmake
        "-DSOURCE=${ROOT}/tests/cases/accept/raw-pointer-c-record.fn"
        "-DEXPECTED=${ROOT}/tests/cases/accept/raw-pointer-c-record.out"
        "-DBACKEND=${backend}")
    run_selfhost_script("${backend} call on the next line run" assert-run.cmake
        "-DSOURCE=${ROOT}/tests/cases/accept/call-next-line.fn"
        "-DEXPECTED=${ROOT}/tests/cases/accept/call-next-line.out"
        "-DBACKEND=${backend}")
    run_selfhost_script("${backend} variadic C pointer cast run" assert-run.cmake
        "-DSOURCE=${ROOT}/tests/cases/accept/c-variadic-pointer-cast.fn"
        "-DEXPECTED=${ROOT}/tests/cases/accept/c-variadic-pointer-cast.out"
        "-DBACKEND=${backend}")
    run_selfhost_script("${backend} integer literal as floating run" assert-run.cmake
        "-DSOURCE=${ROOT}/tests/cases/accept/integer-literal-floating.fn"
        "-DEXPECTED=${ROOT}/tests/cases/accept/integer-literal-floating.out"
        "-DBACKEND=${backend}")
endforeach()
foreach(callback_case IN ITEMS
        "ambiguous;FDN2512" "edit-capture;FDN2513" "readonly;FDN2077")
    list(GET callback_case 0 callback_name)
    list(GET callback_case 1 callback_code)
    require_rejected_parity("c-callback-${callback_name}" 1 "${callback_code}"
        check "${ROOT}/tests/cases/reject/c-callback-${callback_name}.fn")
endforeach()
set(callback_gio_result 1)
if(SYSTEM_NAME STREQUAL "Linux" AND C_COMPILER)
    find_program(CALLBACK_PKG_CONFIG pkg-config)
    if(CALLBACK_PKG_CONFIG)
        execute_process(COMMAND "${CALLBACK_PKG_CONFIG}" --exists gio-2.0
            RESULT_VARIABLE callback_gio_result)
    endif()
endif()
foreach(backend IN ITEMS llvm c)
    if(callback_gio_result EQUAL 0)
        run_selfhost_script("${backend} GLib C callback run" assert-c-callback-glib.cmake
            "-DCC=${C_COMPILER}"
            "-DWORK=${PARITY_DIRECTORY}/c-callback-glib-${backend}"
            "-DBACKEND=${backend}")
    endif()
    run_selfhost_script("${backend} C callback run" assert-run-native-single.cmake
        "-DSOURCE=${ROOT}/tests/cases/accept/c-callback.fn"
        "-DNATIVE=${ROOT}/tests/fixtures/c_callback.c"
        "-DEXPECTED=${ROOT}/tests/cases/accept/c-callback.out"
        "-DBACKEND=${backend}")
    run_selfhost_script("${backend} C struct result run" assert-run-native-single.cmake
        "-DSOURCE=${ROOT}/tests/cases/accept/c-struct-result.fn"
        "-DNATIVE=${ROOT}/tests/fixtures/c_struct_result.c"
        "-DEXPECTED=${ROOT}/tests/cases/accept/c-struct-result.out"
        "-DBACKEND=${backend}")
    run_selfhost_script("${backend} variadic C call run" assert-run-native-single.cmake
        "-DSOURCE=${ROOT}/tests/cases/accept/c-variadic.fn"
        "-DNATIVE=${ROOT}/tests/fixtures/c_variadic.c"
        "-DEXPECTED=${ROOT}/tests/cases/accept/c-variadic.out"
        "-DBACKEND=${backend}")
    run_selfhost_script("${backend} variadic C pointer call run" assert-run-native-single.cmake
        "-DSOURCE=${ROOT}/tests/cases/accept/c-variadic-pointer.fn"
        "-DNATIVE=${ROOT}/tests/fixtures/c_variadic.c"
        "-DEXPECTED=${ROOT}/tests/cases/accept/c-variadic-pointer.out"
        "-DBACKEND=${backend}")
    run_selfhost_script("${backend} shared C import run" assert-run.cmake
        "-DSOURCE=${ROOT}/tests/cases/accept/c-import-shared.fn"
        "-DEXPECTED=${ROOT}/tests/cases/accept/c-import-shared.out"
        "-DBACKEND=${backend}")
endforeach()
run_selfhost_script("checked arithmetic" assert-checked-arithmetic.cmake
    "-DACCEPT=${ROOT}/tests/cases/accept/checked-arithmetic.fn"
    "-DEXPECTED=${ROOT}/tests/cases/accept/checked-arithmetic.out"
    "-DPANIC=${ROOT}/tests/cases/panic/checked-arithmetic.fn"
    "-DWORK=${OUTPUT_DIRECTORY}/checked-arithmetic"
    "-DEXECUTABLE_SUFFIX=${EXECUTABLE_SUFFIX}")
if(DEFINED ENV{FOUNDATION_CLANG})
    run_selfhost_script("LLVM toolchain" assert-llvm-toolchain.cmake
        "-DSOURCE=${ROOT}/tests/cases/accept/hello.fn"
        "-DCLANG=$ENV{FOUNDATION_CLANG}"
        "-DWORK=${OUTPUT_DIRECTORY}/llvm-toolchain"
        "-DEXECUTABLE_SUFFIX=${EXECUTABLE_SUFFIX}")
endif()
run_selfhost_script("LLVM ownership attributes" assert-llvm-ownership-attributes.cmake
    "-DSOURCE=${ROOT}/tests/cases/accept/ownership-attributes.fn"
    "-DEXPECTED=${ROOT}/tests/cases/accept/ownership-attributes.out"
    "-DWORK=${OUTPUT_DIRECTORY}/ownership-attributes"
    "-DCHECK_SELFHOST_OPTIMIZATIONS=ON")

if(GDB AND SYSTEM_NAME STREQUAL "Linux")
    run_selfhost_script("debug info" assert-debug-info.cmake
        "-DSOURCE=${ROOT}/tests/cases/debug/debug.fn"
        "-DWORK=${PARITY_DIRECTORY}/debug-info"
        "-DGDB=${GDB}"
        "-DREADELF=${READELF}")
endif()
run_selfhost_script("frame elision" assert-frame-elision.cmake
    "-DSOURCE=${ROOT}/tests/cases/frames/elision.fn"
    "-DWORK=${PARITY_DIRECTORY}/frame-elision")
foreach(backend IN ITEMS llvm c)
    run_selfhost_script("${backend} panic locations" assert-panic-locations.cmake
        "-DDIRECTORY=${ROOT}/tests/cases/panic/locations"
        "-DBACKEND=${backend}")
endforeach()
foreach(backend IN ITEMS llvm c)
    run_checked("${backend} nested variant payload test" "${COMPILER}" test
        "${ROOT}/tests/cases/accept/variant-payload-nested.fn" --backend "${backend}")
endforeach()

require_rejected_parity("c-layout-field" 1 "FDN2500]: field Name has no C representation"
    check "${ROOT}/tests/cases/reject/c-layout-field.fn")
require_rejected_parity("c-layout-argument" 1 "FDN2500]: @layout accepts only c"
    check "${ROOT}/tests/cases/reject/c-layout-argument.fn")
require_rejected_parity("c-layout-empty-array" 1 "FDN2500]: field Items has no C representation"
    check "${ROOT}/tests/cases/reject/c-layout-empty-array.fn")
require_rejected_parity("c-layout-generic" 1 "FDN2500]: @layout\\(c\\) requires a non-generic struct"
    check "${ROOT}/tests/cases/reject/c-layout-generic.fn")
require_rejected_parity("c-layout-target" 1 "FDN2500]: @layout can only target a struct"
    check "${ROOT}/tests/cases/reject/c-layout-target.fn")
require_rejected_parity("offset-of-field" 1 "FDN2505]: offsetOf names unknown field Missing of Good"
    check "${ROOT}/tests/cases/reject/offset-of-field.fn")
require_rejected_parity("offset-of-plain" 1 "FDN2505]: offsetOf requires a @layout\\(c\\) struct"
    check "${ROOT}/tests/cases/reject/offset-of-plain.fn")
require_rejected_parity("c-import-mismatch" 1 "FDN2111]: duplicate C symbol free"
    check "${ROOT}/tests/cases/reject/c-import-mismatch.fn")
require_rejected_parity("c-export-reserved" 1 "FDN2115]: C ABI symbol is reserved _hidden_export"
    check "${ROOT}/tests/cases/reject/c-export-reserved.fn")
require_rejected_parity("c-variadic-string" 1 "FDN2510]: variadic C argument must be a machine scalar"
    check "${ROOT}/tests/cases/reject/c-variadic-string.fn")
require_rejected_parity("c-variadic-unsafe" 1 "FDN2213]: variadic C call requires an unsafe block"
    check "${ROOT}/tests/cases/reject/c-variadic-unsafe.fn")
require_rejected_parity("c-variadic-body" 1 "FDN2511]: ... is valid only after a fixed parameter"
    check "${ROOT}/tests/cases/reject/c-variadic-body.fn")
require_rejected_parity("c-variadic-local" 1 "FDN2511]: ... ends only the parameters of an extern c fn"
    check "${ROOT}/tests/cases/reject/c-variadic-local.fn")
require_rejected_parity("c-variadic-pointer-unsafe" 1 "FDN2213]: variadic C call requires an unsafe block"
    check "${ROOT}/tests/cases/reject/c-variadic-pointer-unsafe.fn")
require_rejected_parity("c-variadic-pointer-fixed" 1 "FDN2511]: variadic C function is a value only as a variadic extern c fn pointer"
    check "${ROOT}/tests/cases/reject/c-variadic-pointer-fixed.fn")
require_rejected_parity("c-array-plain-record" 1 "FDN2114]: parameter type is not C ABI safe"
    check "${ROOT}/tests/cases/reject/c-array-plain-record.fn")
require_rejected_parity("c-layout-packed-borrow" 1 "FDN2508]: field Length of a packed struct may be misaligned"
    check "${ROOT}/tests/cases/reject/c-layout-packed-borrow.fn")
require_rejected_parity("c-layout-align-power" 1 "FDN2502]: @align value 3 is not a power of two"
    check "${ROOT}/tests/cases/reject/c-layout-align-power.fn")
require_rejected_parity("c-layout-align-natural" 1 "FDN2502]: @align\\(2\\) is below the natural alignment 4 of field Length"
    check "${ROOT}/tests/cases/reject/c-layout-align-natural.fn")
require_rejected_parity("c-layout-align-target" 1 "FDN2502]: @align can only target a struct or a field"
    check "${ROOT}/tests/cases/reject/c-layout-align-target.fn")
require_rejected_parity("c-layout-flexible-last" 1 "FDN2501]: flexible member Data must be the last field"
    check "${ROOT}/tests/cases/reject/c-layout-flexible-last.fn")
require_rejected_parity("c-layout-flexible-type" 1 "FDN2501]: flexible member Data must have type \\[0\\]T"
    check "${ROOT}/tests/cases/reject/c-layout-flexible-type.fn")
require_rejected_parity("c-layout-flexible-access" 1 "FDN2501]: flexible member Data is reached only through raw pointers"
    check "${ROOT}/tests/cases/reject/c-layout-flexible-access.fn")
require_rejected_parity("c-layout-flexible-nested" 1 "FDN2501]: struct Message has a flexible member and cannot be nested"
    check "${ROOT}/tests/cases/reject/c-layout-flexible-nested.fn")
require_rejected_parity("c-layout-packed-layout" 1 "FDN2500]: @packed requires @layout\\(c\\)"
    check "${ROOT}/tests/cases/reject/c-layout-packed-layout.fn")
require_rejected_parity("c-layout-flexible-alone" 1 "FDN2501]: flexible member Data needs another field before it"
    check "${ROOT}/tests/cases/reject/c-layout-flexible-alone.fn")
set(bitfield_expected "${ROOT}/tests/cases/accept/c-union-bitfield.out")
if(SYSTEM_NAME STREQUAL "Windows")
    set(bitfield_expected "${ROOT}/tests/cases/accept/c-union-bitfield.windows.out")
endif()
foreach(backend IN ITEMS llvm c)
    run_selfhost_script("${backend} C layout run" assert-run-native-single.cmake
        "-DSOURCE=${ROOT}/tests/cases/accept/c-layout.fn"
        "-DNATIVE=${ROOT}/tests/fixtures/c_layout.c"
        "-DEXPECTED=${ROOT}/tests/cases/accept/c-layout.out"
        "-DBACKEND=${backend}")
    run_selfhost_script("${backend} C union and bitfield run" assert-run-native-single.cmake
        "-DSOURCE=${ROOT}/tests/cases/accept/c-union-bitfield.fn"
        "-DNATIVE=${ROOT}/tests/fixtures/c_union_bitfield.c"
        "-DEXPECTED=${bitfield_expected}"
        "-DBACKEND=${backend}")
    run_selfhost_script("${backend} bitfield overflow run" assert-run-fail.cmake
        "-DSOURCE=${ROOT}/tests/cases/reject/bitfield-overflow.fn"
        "-DPATTERN=bitfield.overflow"
        "-DBACKEND=${backend}")
    run_selfhost_script("${backend} packed C layout run" assert-run-native-single.cmake
        "-DSOURCE=${ROOT}/tests/cases/accept/c-layout-packed.fn"
        "-DNATIVE=${ROOT}/tests/fixtures/c_layout_packed.c"
        "-DEXPECTED=${ROOT}/tests/cases/accept/c-layout-packed.out"
        "-DBACKEND=${backend}")
    run_selfhost_script("${backend} loop stack slots run" assert-run.cmake
        "-DSOURCE=${ROOT}/tests/cases/accept/loop-stack-slots.fn"
        "-DEXPECTED=${ROOT}/tests/cases/accept/loop-stack-slots.out"
        "-DBACKEND=${backend}")
    run_selfhost_script("${backend} JSON limits run" assert-run.cmake
        "-DSOURCE=${ROOT}/tests/cases/accept/json-limits.fn"
        "-DEXPECTED=${ROOT}/tests/cases/accept/json-limits.out"
        "-DBACKEND=${backend}")
endforeach()

run_checked("package inspect" "${COMPILER}" package inspect "${PROJECT}")
if(NOT command_output MATCHES "format foundation.package/v1" OR
   NOT command_output MATCHES "format foundation.lock/v1")
    message(FATAL_ERROR "package inspect output is incomplete:\n${command_output}")
endif()

set(initialized "${OUTPUT_DIRECTORY}/package-init")
file(REMOVE_RECURSE "${initialized}")
run_checked("package init" "${COMPILER}" package init "${initialized}" selfhost.initialized)
file(READ "${initialized}/foundation.package" initialized_manifest)
if(NOT initialized_manifest MATCHES "language 1")
    message(FATAL_ERROR "self-hosted package init omitted Language 1")
endif()
run_checked("package resolve" "${COMPILER}" package resolve "${initialized}")

foreach(version IN ITEMS 0.1.0 1.0.0 1.0.1 1.0.2 1.1.0 1.1.1 2.0.0)
    set(sdk_project "${OUTPUT_DIRECTORY}/package-sdk-${version}")
    file(MAKE_DIRECTORY "${sdk_project}/src")
    file(WRITE "${sdk_project}/foundation.package"
        "format foundation.package/v1\nname selfhost.sdk\nversion 0.1.0\nsdk ^${version}\nsource src\n")
    file(WRITE "${sdk_project}/src/main.fn"
        "package selfhost.sdk\n\nfn main() i32 {\n    0\n}\n")
    if(version STREQUAL "2.0.0")
        require_rejected_parity("future SDK requirement" 1
            "FDN4050.*SDK [0-9]+\\.[0-9]+\\.[0-9]+ does not satisfy root requirement \\^2\\.0\\.0"
            package resolve "${sdk_project}")
    else()
        run_checked("stage0 SDK ${version}" "${STAGE0}" package resolve "${sdk_project}")
        file(REMOVE "${sdk_project}/foundation.lock")
        run_checked("selfhost SDK ${version}" "${COMPILER}" package resolve "${sdk_project}")
        require_command_parity("check SDK ${version}" check "${sdk_project}")
        if(NOT command_status EQUAL 0)
            message(FATAL_ERROR "compatible SDK requirement ^${version} failed during check")
        endif()
    endif()
endforeach()

set(c_abi "${ROOT}/examples/c-abi")
set(application_plan "${ROOT}/tests/cases/accept/application-plan.fn")
set(web_application "${ROOT}/tests/projects/application-host-web-middleware")
set(state_machine "${ROOT}/examples/state-machine")
set(openapi "${ROOT}/tests/projects/openapi-document")

require_emit_parity("emit-c-header" "c-abi.h" emit-c-header "${c_abi}")
require_emit_parity("C layout emit-c-header" "c-layout-header.h" emit-c-header
    "${ROOT}/tests/cases/accept/c-layout-header.fn")
require_emit_parity("packed C layout emit-c-header" "c-layout-packed-header.h" emit-c-header
    "${ROOT}/tests/cases/accept/c-layout-packed-header.fn")
require_rejected_parity("emit-c-header target" 2 "emit-c-header <source-or-project>"
    emit-c-header "${c_abi}" -o "${PARITY_DIRECTORY}/invalid.h" --target plan9)
require_rejected_parity("emit-c-header output" 2 "emit-c-header <source-or-project>"
    emit-c-header "${c_abi}" -o)

require_emit_parity("emit-app-plan" "application-plan.json" emit-app-plan "${application_plan}")
require_same_file("emit-app-plan fixture"
    "${ROOT}/tests/cases/accept/application-plan.json"
    "${PARITY_DIRECTORY}/selfhost/application-plan.json")
require_emit_parity("emit-app-plan web" "web-plan.json" emit-app-plan "${web_application}")
require_rejected_parity("emit-app-plan arguments" 2 "emit-app-plan <source-or-project>"
    emit-app-plan "${application_plan}" -o "${PARITY_DIRECTORY}/invalid.json" --target linux)

run_checked("selfhost state machine LLVM" "${COMPILER}" run "${state_machine}" --backend llvm)
file(READ "${state_machine}/expected.out" state_machine_output)
string(REPLACE "\r\n" "\n" state_machine_run "${command_output}")
string(REPLACE "\r\n" "\n" state_machine_output "${state_machine_output}")
if(NOT state_machine_run STREQUAL state_machine_output)
    message(FATAL_ERROR "selfhost state machine LLVM output differs:\n${state_machine_run}")
endif()

require_emit_parity("emit-fsm Mermaid" "machine.mmd" emit-fsm "${state_machine}"
    --format mermaid --machine Order)
require_emit_parity("emit-fsm default machine" "default.mmd" emit-fsm "${state_machine}"
    --format mermaid)
require_emit_parity("emit-fsm Graphviz" "machine.dot" emit-fsm "${state_machine}"
    --machine Order --format graphviz)
require_same_file("emit-fsm fixture" "${state_machine}/expected.dot"
    "${PARITY_DIRECTORY}/selfhost/machine.dot")
require_rejected_parity("emit-fsm format" 2 "emit-fsm <source-or-project>"
    emit-fsm "${state_machine}" -o "${PARITY_DIRECTORY}/invalid.mmd" --format invalid)
require_rejected_parity("emit-fsm missing format" 2 "emit-fsm <source-or-project>"
    emit-fsm "${state_machine}" -o "${PARITY_DIRECTORY}/invalid.mmd" --machine Order)
require_rejected_parity("emit-fsm machine" 1 "FDN2422"
    emit-fsm "${state_machine}" -o "${PARITY_DIRECTORY}/invalid.mmd"
    --format mermaid --machine Missing)

require_emit_parity("emit-openapi" "openapi.json" emit-openapi "${openapi}")
require_emit_parity("emit-openapi override" "openapi-override.json" emit-openapi "${openapi}"
    --title "Users API" --version "9.8.7")
require_rejected_parity("emit-openapi extension" 2
    "OpenAPI output must use the \\.json extension"
    emit-openapi "${openapi}" -o "${PARITY_DIRECTORY}/openapi.txt")
require_rejected_parity("emit-openapi duplicate" 2 "emit-openapi <source-or-project>"
    emit-openapi "${openapi}" -o "${PARITY_DIRECTORY}/invalid.json"
    --title First --title Second)

require_snapshot_parity("package-snapshot" "${ROOT}/tests/package-workflow/app")
require_snapshot_parity("native-snapshot" "${ROOT}/tests/package-workflow/native")
require_rejected_parity("package snapshot output" 2 "package snapshot <project> -o <directory>"
    package snapshot "${ROOT}/tests/package-workflow/app" -o)
require_rejected_parity("package snapshot option" 2 "package snapshot <project> -o <directory>"
    package snapshot "${ROOT}/tests/package-workflow/app"
    --output "${PARITY_DIRECTORY}/invalid-snapshot")

# The self-hosted compiler reports every freestanding rejection with the stage0 code at the stage0
# location.
foreach(rejection IN ITEMS
        "task-declaration;FDN2186" "spawn;FDN2186" "channel-construction;FDN2187"
        "channel-send;FDN2187" "select;FDN2187" "blocking-import;FDN2188"
        "callback-import;FDN2188" "retry;FDN2189" "import-fs;FDN3011"
        "import-concurrent;FDN3011" "import-collections;FDN3011" "main;FDN3012"
        "usize-literal;FDN2005")
    list(GET rejection 0 name)
    list(GET rejection 1 code)
    set(fixture "${ROOT}/tests/cases/freestanding-reject/${name}.fn")
    foreach(compiler IN ITEMS COMPILER STAGE0)
        execute_process(
            COMMAND "${${compiler}}" check "${fixture}" --target freestanding
            RESULT_VARIABLE status
            OUTPUT_VARIABLE output
            ERROR_VARIABLE error
        )
        # Stage0 ends the location with a colon and the self-hosted compiler does not.
        string(REGEX MATCHALL ":[0-9]+:[0-9]+:? error\\[${code}\\]" locations "${error}")
        list(TRANSFORM locations REPLACE ":? error\\[.*$" "")
        list(SORT locations)
        if(status EQUAL 0 OR NOT locations)
            message(FATAL_ERROR
                "${compiler} did not reject ${name} with ${code}:\n${output}${error}")
        endif()
        set(${compiler}_locations "${locations}")
    endforeach()
    if(NOT COMPILER_locations STREQUAL STAGE0_locations)
        message(FATAL_ERROR
            "${name} reports ${code} at ${COMPILER_locations} instead of ${STAGE0_locations}")
    endif()
endforeach()

# Both compilers reject the hosted-only UUID constructors with their existing unknown
# associated function diagnostics, which already differ for hosted programs.
set(fixture "${ROOT}/tests/cases/freestanding-reject/uuid-new-v4.fn")
foreach(compiler IN ITEMS COMPILER STAGE0)
    execute_process(
        COMMAND "${${compiler}}" check "${fixture}" --target freestanding
        RESULT_VARIABLE status
        OUTPUT_VARIABLE output
        ERROR_VARIABLE error
    )
    if(status EQUAL 0 OR NOT error MATCHES ":2:[0-9]+:? error\\[FDN[0-9]+\\]")
        message(FATAL_ERROR
            "${compiler} did not reject UUID.NewV4 for freestanding:\n${output}${error}")
    endif()
    if(compiler STREQUAL "STAGE0" AND NOT error MATCHES ":2:10: error\\[FDN2190\\]")
        message(FATAL_ERROR "STAGE0 did not reject UUID.NewV4 with FDN2190:\n${error}")
    endif()
endforeach()

run_checked("freestanding selection" "${CMAKE_COMMAND}"
    "-DCOMPILER=${COMPILER}"
    "-DPROJECT=${ROOT}/tests/projects/freestanding-selection"
    "-DWORK=${OUTPUT_DIRECTORY}/freestanding-selection"
    -P "${ROOT}/tests/assert-freestanding-selection.cmake")

set(freestanding_c "${OUTPUT_DIRECTORY}/freestanding.c")
run_checked("freestanding C emission" "${COMPILER}" emit-c
    "${ROOT}/tests/projects/freestanding-library" -o "${freestanding_c}" --target freestanding)
file(READ "${freestanding_c}" freestanding_source)
if(freestanding_source MATCHES "foundation/runtime\\.h" OR freestanding_source MATCHES "int main")
    message(FATAL_ERROR "freestanding C emission contains hosted code")
endif()
if(DEFINED ENV{FOUNDATION_CLANG} AND NOT "$ENV{FOUNDATION_CLANG}" STREQUAL "")
    run_checked("freestanding C compilation" "$ENV{FOUNDATION_CLANG}"
        --target=wasm32-unknown-unknown -std=c11 -ffreestanding -nostdlibinc -O2 -Wall -Wextra
        -Wpedantic -Werror -DFOUNDATION_FREESTANDING=1 -I "${ROOT}/runtime/include"
        -c "${freestanding_c}" -o "${OUTPUT_DIRECTORY}/freestanding.o")
    if(WASM_LLVM_TARGET)
        set(freestanding_wasm_ir "${OUTPUT_DIRECTORY}/freestanding-wasm32.ll")
        run_checked("freestanding wasm32 LLVM emission" "${COMPILER}" emit-llvm
            "${ROOT}/tests/projects/freestanding-silent" -o "${freestanding_wasm_ir}"
            --target freestanding --triple wasm32-unknown-unknown --cc "$ENV{FOUNDATION_CLANG}")
        file(READ "${freestanding_wasm_ir}" freestanding_ir)
        if(freestanding_ir MATCHES "@fdn_frame_current_slot" OR
           NOT freestanding_ir MATCHES "call void @fdn_frame_enter_native")
            message(FATAL_ERROR "freestanding LLVM frames must use the runtime hooks")
        endif()
        run_checked("freestanding wasm32 LLVM compilation" "$ENV{FOUNDATION_CLANG}"
            --target=wasm32-unknown-unknown -c "${freestanding_wasm_ir}"
            -o "${OUTPUT_DIRECTORY}/freestanding-wasm32.o")
    endif()
endif()

set(native_first "${PARITY_DIRECTORY}/native-first/project")
set(native_second "${PARITY_DIRECTORY}/native-second/nested/project")
file(MAKE_DIRECTORY "${native_first}" "${native_second}")
file(COPY "${ROOT}/tests/projects/native-interface/" DESTINATION "${native_first}")
file(COPY "${ROOT}/tests/projects/native-interface/" DESTINATION "${native_second}")
run_checked("native package resolve" "${COMPILER}" package resolve "${native_first}")
run_checked("second native package resolve" "${COMPILER}" package resolve "${native_second}")
require_emit_parity("emit-pii" "native.pii.json" emit-pii "${native_first}")
run_checked("emit-pii second checkout" "${COMPILER}" emit-pii "${native_second}"
    -o "${PARITY_DIRECTORY}/selfhost/native-second.pii.json")
require_same_file("emit-pii checkout path" "${PARITY_DIRECTORY}/selfhost/native.pii.json"
    "${PARITY_DIRECTORY}/selfhost/native-second.pii.json")
require_rejected_parity("emit-pii output" 2 "emit-pii <project> -o <output.json>"
    emit-pii "${native_first}" -o)
require_rejected_parity("emit-pii native library" 2 "emit-pii requires native_library c"
    emit-pii "${ROOT}/tests/package-workflow/app" -o "${PARITY_DIRECTORY}/invalid.json")
file(READ "${native_second}/foundation.package" reserved_manifest)
string(REPLACE "native_source native/libfuse/increment.c\n" "" reserved_manifest
    "${reserved_manifest}")
string(REPLACE "path native/libfuse" "registry default" reserved_manifest
    "${reserved_manifest}")
file(WRITE "${native_second}/foundation.package" "${reserved_manifest}")
require_rejected_parity("emit-pii reserved resolver" 1 "FDN4057"
    emit-pii "${native_second}" -o "${PARITY_DIRECTORY}/reserved.json")
require_rejected_parity("emit-pii freestanding lock" 2
    "emit-pii requires --triple for a freestanding lock"
    emit-pii "${ROOT}/tests/projects/freestanding-library"
    -o "${PARITY_DIRECTORY}/freestanding.json")
require_rejected_parity("emit-pii hosted triple" 1 "error\\[FDN8009\\]"
    emit-pii "${native_first}" -o "${PARITY_DIRECTORY}/hosted.json"
    --triple x86_64-unknown-none-elf)
require_emit_parity("emit-pii host cpu" "hosted-cpu.json" emit-pii "${native_first}"
    --cpu generic)
require_emit_parity("emit-pii freestanding triple" "freestanding.pii.json" emit-pii
    "${ROOT}/tests/projects/freestanding-library" --triple thumbv7em-none-eabi --cpu cortex-m4
    --features +dsp,-fp-armv8)

require_emit_parity("emit-metadata" "workflows.metadata.json" emit-metadata
    "${ROOT}/tests/cases/accept/workflows.fn")
run_checked("emit-metadata with the whole library" ${WITH_WHOLE_LIBRARY} "${COMPILER}" emit-metadata
    "${ROOT}/tests/cases/accept/workflows.fn" -o "${PARITY_DIRECTORY}/workflows.metadata.json")
require_same_file("emit-metadata fixture" "${ROOT}/tests/cases/accept/workflows.metadata.json"
    "${PARITY_DIRECTORY}/workflows.metadata.json")
require_emit_parity("emit-metadata project" "typed-attributes.metadata.json" emit-metadata
    "${ROOT}/tests/projects/typed-attributes")
run_checked("emit-metadata project with the whole library" ${WITH_WHOLE_LIBRARY} "${COMPILER}"
    emit-metadata "${ROOT}/tests/projects/typed-attributes"
    -o "${PARITY_DIRECTORY}/typed-attributes.metadata.json")
require_same_file("emit-metadata project fixture"
    "${ROOT}/tests/projects/typed-attributes/expected.metadata.json"
    "${PARITY_DIRECTORY}/typed-attributes.metadata.json")
require_rejected_parity("emit-metadata target" 2 "emit-metadata <source-or-project>"
    emit-metadata "${ROOT}/tests/cases/accept/workflows.fn"
    -o "${PARITY_DIRECTORY}/invalid.json" --target plan9)
# Stage0 keeps std.bytes and std.concurrent out of freestanding programs, so its file has no entries.
run_checked("emit-metadata freestanding with the whole library" ${WITH_WHOLE_LIBRARY} "${COMPILER}"
    emit-metadata "${ROOT}/tests/projects/freestanding-library"
    -o "${PARITY_DIRECTORY}/freestanding.metadata.json" --target freestanding)
require_same_file("emit-metadata freestanding fixture"
    "${ROOT}/tests/projects/freestanding-library/expected.metadata.json"
    "${PARITY_DIRECTORY}/freestanding.metadata.json")

set(imports_source "${ROOT}/tests/imports/messy.fn")
set(imports_expected "${ROOT}/tests/imports/expected.fn")
require_command_parity("imports stdout" imports "${imports_source}")
if(NOT command_output STREQUAL "")
    file(READ "${imports_expected}" imports_organized)
    if(NOT command_output STREQUAL imports_organized)
        message(FATAL_ERROR "imports stdout differs from ${imports_expected}")
    endif()
endif()
require_command_parity("imports check" imports --check "${imports_source}")
if(NOT command_status EQUAL 1)
    message(FATAL_ERROR "imports check did not report the unorganized source")
endif()
require_command_parity("imports clean check" imports --check "${imports_expected}")
require_write_parity("imports-write" imports "${imports_source}" "${imports_expected}")
require_rejected_parity("imports mode" 2 "imports --check <source-or-project>"
    imports --bogus "${imports_source}")

foreach(fixture IN ITEMS local-counters thread-local-variable task-local-variable
        vector-types vector-declared vector-function)
    run_checked("format ${fixture}" "${COMPILER}" format --check
        "${ROOT}/tests/cases/selfhost/${fixture}.fn")
endforeach()

set(format_source "${ROOT}/tests/formatter/messy.fn")
set(format_expected "${ROOT}/tests/formatter/expected.fn")
require_command_parity("format stdout" format "${format_source}")
file(READ "${format_expected}" format_layout)
if(NOT command_output STREQUAL format_layout)
    message(FATAL_ERROR "format stdout differs from ${format_expected}")
endif()
require_command_parity("format check" format --check "${format_source}")
require_command_parity("format clean check" format --check "${format_expected}")
require_command_parity("format invalid" format "${ROOT}/tests/formatter/invalid.fn")
require_write_parity("format-write" format "${format_source}" "${format_expected}")
require_rejected_parity("format mode" 2 "format --check <source-or-project>"
    format --bogus "${format_source}")

set(documentation_source "${ROOT}/tests/projects/documentation-api")
require_emit_parity("documentation" "reference.md" documentation "${documentation_source}"
    --target linux)
require_same_file("documentation fixture" "${documentation_source}/expected.md"
    "${PARITY_DIRECTORY}/selfhost/reference.md")
require_rejected_parity("documentation extension" 2
    "documentation output must use the \\.md extension"
    documentation "${documentation_source}" -o "${PARITY_DIRECTORY}/reference.txt")
require_rejected_parity("documentation target" 2 "documentation <source-or-project>"
    documentation "${documentation_source}" -o "${PARITY_DIRECTORY}/reference.md"
    --target plan9)
require_emit_parity("documentation freestanding" "freestanding.md" documentation
    "${ROOT}/tests/projects/freestanding-library" --target freestanding)

set(lint_work "${PARITY_DIRECTORY}/lint")
file(MAKE_DIRECTORY "${lint_work}/fcs-rules" "${lint_work}/fcs-violations")
file(COPY "${ROOT}/tests/projects/lint-profile/" DESTINATION "${lint_work}")
write_lint_lock("${lint_work}" lint.fixture)
file(COPY "${ROOT}/tests/projects/fcs-rules/" DESTINATION "${lint_work}/fcs-rules")
write_lint_lock("${lint_work}/fcs-rules" fcs.rules)
file(COPY "${ROOT}/tests/projects/fcs-violations/" DESTINATION "${lint_work}/fcs-violations")
write_lint_lock("${lint_work}/fcs-violations" fcs.violations)
require_command_parity("lint suppression" lint "${lint_work}/fcs-rules")
require_command_parity("lint violations" lint "${lint_work}/fcs-violations")
if(NOT command_status EQUAL 1)
    message(FATAL_ERROR "lint accepted the strict violation fixture")
endif()
require_command_parity("lint violations valid" lint "${lint_work}/fcs-violations"
    --profile valid)
require_command_parity("lint strict manifest" lint "${lint_work}")
require_command_parity("lint standard" lint "${lint_work}" --profile standard)
require_command_parity("lint advisory rule" lint "${lint_work}" --profile standard
    --rule FCS2001=error)
require_command_parity("lint rule severity" lint "${lint_work}" --rule FCS1001=error)
require_command_parity("lint valid" lint "${lint_work}" --profile valid)
require_rejected_parity("lint profile" 2 "lint <source-or-project>"
    lint "${lint_work}" --profile custom)
require_rejected_parity("lint unknown rule" 2 "lint <source-or-project>"
    lint "${lint_work}" --rule FCS9999=off)
require_rejected_parity("lint fixed rule" 2 "lint <source-or-project>"
    lint "${lint_work}" --rule FCS9001=off)
require_rejected_parity("lint compiler errors" 1 "error\\[FDN"
    lint "${ROOT}/tests/cases/reject/unknown-associated-function.fn" --profile valid)

set(library_work "${PARITY_DIRECTORY}/library")
set(library_project "${library_work}/project")
file(MAKE_DIRECTORY "${library_project}")
file(COPY "${ROOT}/tests/projects/native-interface/" DESTINATION "${library_project}")
run_checked("library package resolve" "${STAGE0}" package resolve "${library_project}")
foreach(kind IN ITEMS static shared)
    require_report_parity("build-library ${kind}" "${library_work}" build-library
        "${library_project}" -o "${library_work}/<side>-${kind}" --kind ${kind})
    foreach(file IN ITEMS include/sample_native.h include/foundation/library.h
            share/foundation/sample_native.pii.json)
        require_same_file("build-library ${kind} ${file}"
            "${library_work}/stage0-${kind}/${file}" "${library_work}/selfhost-${kind}/${file}")
    endforeach()
    file(GLOB expected_libraries RELATIVE "${library_work}/stage0-${kind}/lib"
        "${library_work}/stage0-${kind}/lib/*")
    file(GLOB actual_libraries RELATIVE "${library_work}/selfhost-${kind}/lib"
        "${library_work}/selfhost-${kind}/lib/*")
    list(SORT expected_libraries)
    list(SORT actual_libraries)
    if(NOT actual_libraries STREQUAL expected_libraries)
        message(FATAL_ERROR
            "build-library ${kind} published ${actual_libraries}, stage0 ${expected_libraries}")
    endif()
endforeach()
if(CMAKE_HOST_SYSTEM_NAME STREQUAL "Linux")
    set(dependency_work "${PARITY_DIRECTORY}/library-dependency-link")
    file(MAKE_DIRECTORY "${dependency_work}")
    file(COPY "${ROOT}/tests/projects/library-dependency-link/"
        DESTINATION "${dependency_work}/projects")
    set(dependency_project "${dependency_work}/projects/consumer")
    run_checked("dependency link package resolve" "${STAGE0}" package resolve
        "${dependency_project}")
    require_report_parity("build-library dependency link" "${dependency_work}" build-library
        "${dependency_project}" -o "${dependency_work}/<side>-shared" --kind shared)
endif()
require_rejected_parity("build-library redundant pic" 2 "usage:"
    build-library "${library_project}" -o "${library_work}/redundant" --kind shared --pic)
require_rejected_parity("build-library missing kind" 2 "usage:"
    build-library "${library_project}" -o "${library_work}/missing")
require_rejected_parity("build-library freestanding without triple" 2 "usage:"
    build-library "${library_project}" -o "${library_work}/freestanding" --kind static
    --target freestanding)
require_rejected_parity("build-library freestanding triple for a hosted lock" 1
    "error\\[FDN8009\\]"
    build-library "${library_project}" -o "${library_work}/freestanding" --kind static
    --triple wasm32-unknown-unknown)
require_rejected_parity("build-library freestanding shared" 2 "usage:"
    build-library "${library_project}" -o "${library_work}/freestanding" --kind shared
    --target freestanding --triple wasm32-unknown-unknown)
require_rejected_parity("build-library freestanding hosted lock" 1
    "error\\[FDN8009\\]"
    build-library "${library_project}" -o "${library_work}/freestanding" --kind static
    --target freestanding --triple wasm32-unknown-unknown)
require_rejected_parity("build-library hosted freestanding lock" 2
    "build-library requires a lock for the host target"
    build-library "${ROOT}/tests/projects/freestanding-library"
    -o "${library_work}/freestanding" --kind static)
if(CROSS_TESTS)
    foreach(backend IN ITEMS llvm c)
        run_selfhost_script("cross build ${backend}" assert-cross-target.cmake
            "-DPROJECT=${ROOT}/tests/projects/cross-target"
            "-DWORK=${PARITY_DIRECTORY}/cross-${backend}"
            "-DBACKEND=${backend}"
            "-DHOST_TRIPLE=${HOST_TRIPLE}"
            "-DCROSS_TRIPLE=aarch64-unknown-linux-gnu"
            "-DCROSS_MACHINE=b700"
            "-DSYSROOT=${CROSS_SYSROOT}"
            "-DQEMU=${QEMU}"
            "-DQEMU_PREFIX=${QEMU_PREFIX}")
    endforeach()
endif()
string(TOLOWER "${CMAKE_HOST_SYSTEM_NAME}" package_workflow_target)
if(package_workflow_target STREQUAL "darwin")
    set(package_workflow_target "macos")
endif()
run_selfhost_script("package workflow" assert-package-workflow.cmake
    "-DPROGRAM=${COMPILER}"
    "-DFIXTURE=${ROOT}/tests/package-workflow"
    "-DWORK=${PARITY_DIRECTORY}/package-workflow"
    "-DHOST_TARGET=${package_workflow_target}")
run_selfhost_script("package targets" assert-package-targets.cmake
    "-DPROGRAM=${COMPILER}"
    "-DFIXTURE=${ROOT}/tests/package-targets"
    "-DWORK=${PARITY_DIRECTORY}/package-targets")
require_snapshot_parity("target-snapshot" "${ROOT}/tests/package-targets/linux")
run_selfhost_script("package store" assert-package-store.cmake
    "-DPROGRAM=${COMPILER}"
    "-DFIXTURE=${ROOT}/tests/package-workflow"
    "-DWORK=${PARITY_DIRECTORY}/package-store")
if(DEFINED C_COMPILER AND NOT C_COMPILER STREQUAL "")
    run_selfhost_script("build-library artifacts" assert-library-artifacts.cmake
        "-DSOURCE=${ROOT}/tests/projects/native-interface"
        "-DWORK=${PARITY_DIRECTORY}/library-artifacts"
        "-DC_COMPILER=${C_COMPILER}"
        "-DCXX_COMPILER=${CXX_COMPILER}"
        "-DC_COMPILER_ID=${C_COMPILER_ID}"
        "-DSYSTEM_NAME=${SYSTEM_NAME}"
        "-DNM=${NM}"
        "-DREADELF=${READELF}")
    if(NOT C_COMPILER_ID STREQUAL "MSVC")
        run_selfhost_script("let-else C warnings" assert-c-warnings.cmake
            "-DC_COMPILER=${C_COMPILER}"
            "-DSOURCE=${ROOT}/tests/cases/accept/let-else-unused.fn"
            "-DGENERATED=${PARITY_DIRECTORY}/let-else-unused.c"
            "-DRUNTIME_INCLUDE=${ROOT}/runtime/include")
        run_selfhost_script("C layout header" assert-c-layout-header.cmake
            "-DC_COMPILER=${C_COMPILER}"
            "-DSOURCE=${ROOT}/tests/cases/accept/c-layout-header.fn"
            "-DCHECK=${ROOT}/tests/fixtures/c_layout_header.c"
            "-DWORK=${PARITY_DIRECTORY}/c-layout-header"
            "-DRUNTIME_INCLUDE=${ROOT}/runtime/include")
        run_selfhost_script("C data header" assert-c-layout-header.cmake
            "-DC_COMPILER=${C_COMPILER}"
            "-DSOURCE=${ROOT}/tests/cases/accept/c-data-header.fn"
            "-DCHECK=${ROOT}/tests/fixtures/c_data_header.c"
            "-DWORK=${PARITY_DIRECTORY}/c-data-header"
            "-DRUNTIME_INCLUDE=${ROOT}/runtime/include")
        run_selfhost_script("build-library runtime model" assert-library-runtime-model.cmake
            "-DSOURCE=${ROOT}/tests/projects/native-interface"
            "-DWORK=${PARITY_DIRECTORY}/library-runtime-model"
            "-DC_COMPILER=${C_COMPILER}"
            "-DRUNTIME_INCLUDE=${ROOT}/runtime/include"
            "-DRUNTIME_CORE=${ROOT}/runtime/src/core.c"
            "-DSYSTEM_NAME=${SYSTEM_NAME}"
            "-DSYSTEM_PROCESSOR=${SYSTEM_PROCESSOR}"
            "-DNM=${NM}"
            "-DAR=${AR}")
    endif()
endif()

if(SYSTEM_NAME STREQUAL "Windows" AND EXISTS "$ENV{FOUNDATION_CLANG}")
    get_filename_component(clang_directory "$ENV{FOUNDATION_CLANG}" DIRECTORY)
    get_filename_component(clang_name "$ENV{FOUNDATION_CLANG}" NAME)
    run_checked("build-library with native tools on PATH"
        "${CMAKE_COMMAND}" -E env "--modify" "PATH=path_list_prepend:${clang_directory}"
        "FOUNDATION_CLANG=${clang_name}" --unset=FOUNDATION_C_COMPILER
        --unset=FOUNDATION_ARCHIVER --unset=CC
        "${COMPILER}" build-library "${library_project}"
        -o "${library_work}/path-tools" --kind static --backend llvm)
    if(NOT EXISTS "${library_work}/path-tools/lib/sample_native.lib")
        message(FATAL_ERROR "build-library did not publish a static library with tools on PATH")
    endif()
endif()

set(export_work "${PARITY_DIRECTORY}/export")
set(export_project "${export_work}/project")
file(MAKE_DIRECTORY "${export_project}")
file(COPY "${ROOT}/tests/projects/native-interface/" DESTINATION "${export_project}")
run_checked("export package resolve" "${STAGE0}" package resolve "${export_project}")
set(layout_work "${PARITY_DIRECTORY}/layout-export")
set(layout_project "${layout_work}/project")
file(MAKE_DIRECTORY "${layout_project}")
file(COPY "${ROOT}/tests/projects/c-layout-interface/" DESTINATION "${layout_project}")
run_checked("layout package resolve" "${STAGE0}" package resolve "${layout_project}")
if(SYSTEM_NAME STREQUAL "Linux")
    foreach(format IN ITEMS zig rust go-cgo go-dynamic)
        require_report_parity("package export ${format}" "${export_work}" package export
            "${export_project}" -o "${export_work}/<side>-${format}" --format ${format}
            --native "${export_project}/native/libfuse/increment.c")
        package_export_files(${format} sample_native export_files)
        foreach(file IN LISTS export_files ITEMS native/include/sample_native.h
                native/share/foundation/sample_native.pii.json)
            require_same_file("package export ${format} ${file}"
                "${export_work}/stage0-${format}/${file}" "${export_work}/selfhost-${format}/${file}")
        endforeach()
    endforeach()
    foreach(format IN ITEMS zig rust go-cgo)
        require_report_parity("layout package export ${format}" "${layout_work}" package export
            "${layout_project}" -o "${layout_work}/<side>-${format}" --format ${format})
        package_export_files(${format} sample_layout layout_files)
        foreach(file IN LISTS layout_files ITEMS native/include/sample_layout.h
                native/share/foundation/sample_layout.pii.json)
            require_same_file("layout package export ${format} ${file}"
                "${layout_work}/stage0-${format}/${file}" "${layout_work}/selfhost-${format}/${file}")
        endforeach()
    endforeach()
    file(READ "${layout_work}/selfhost-zig/native/share/foundation/sample_layout.pii.json" layout_pii)
    if(NOT layout_pii MATCHES "\"kind\":\"array\",\"length\":3")
        message(FATAL_ERROR "PII does not record the array length:\n${layout_pii}")
    endif()
    require_rejected_parity("layout package export go-dynamic" 1
        "go-dynamic cannot return a struct by value" package export "${layout_project}"
        -o "${layout_work}/dynamic" --format go-dynamic)
else()
    foreach(format IN ITEMS zig rust go-cgo go-dynamic vala)
        require_rejected_parity("package export ${format} without a sandbox" 1
            "FDN4141: generator ${format} cannot run: the generator sandbox is not available"
            package export "${export_project}"
            -o "${export_work}/${format}" --format ${format})
    endforeach()
endif()
require_command_parity("package export format" package export "${export_project}"
    -o "${export_work}/invalid" --format cobol)
foreach(directive IN ITEMS "binding_generator Bad" "binding_generator a library dll"
        "dependency x 1.0.0 registry default scope generator")
    string(MAKE_C_IDENTIFIER "${directive}" directive_name)
    set(directive_project "${layout_work}/manifest-${directive_name}")
    file(COPY "${ROOT}/tests/projects/c-layout-interface/" DESTINATION "${directive_project}")
    file(APPEND "${directive_project}/foundation.package" "${directive}\n")
    require_command_parity("manifest ${directive}" package resolve "${directive_project}")
endforeach()
foreach(side IN ITEMS stage0 selfhost)
    set(generator_project "${layout_work}/${side}-generator-dependency")
    file(COPY "${ROOT}/tests/projects/c-layout-interface/" DESTINATION "${generator_project}")
    file(APPEND "${generator_project}/foundation.package"
        "binding_generator layout-probe\ndependency x 1.0.0 path ../absent scope generator\n")
endforeach()
require_report_parity("generator dependency resolve" "${layout_work}"
    package resolve "${layout_work}/<side>-generator-dependency")
require_same_file("generator dependency lock"
    "${layout_work}/stage0-generator-dependency/foundation.lock"
    "${layout_work}/selfhost-generator-dependency/foundation.lock")
# Stage0 and self-hosted list different package subcommands in their usage.
require_rejected_parity("package export generator name" 2
    "foundationc package export <project>" package export "${export_project}"
    -o "${export_work}/invalid" --format Zig)
require_rejected_parity("package export missing format" 2
    "foundationc package export <project>" package export "${export_project}"
    -o "${export_work}/invalid")
require_command_parity("package export project" package export "${hello}"
    -o "${export_work}/invalid" --format zig)
if(NOT command_status EQUAL 2)
    message(FATAL_ERROR "package export accepted a source file instead of a package project")
endif()
foreach(format IN ITEMS zig go-source)
    require_rejected_parity("package export freestanding ${format}" 2
        "package export does not support the freestanding target"
        package export "${ROOT}/tests/projects/freestanding-library"
        -o "${export_work}/freestanding-${format}" --format ${format})
endforeach()

if(SYSTEM_NAME STREQUAL "Linux")
    run_selfhost_script("package generators" assert-package-generators.cmake
        "-DNATIVE_SOURCE=${ROOT}/tests/projects/native-interface"
        "-DLAYOUT_SOURCE=${ROOT}/tests/projects/c-layout-interface"
        "-DVALA_SOURCE=${ROOT}/tests/projects/vala-interface"
        "-DPROBE_SOURCE=${ROOT}/tests/projects/generator-probe"
        "-DGOLDEN=${ROOT}/tests/fixtures/package-export/golden"
        "-DWORK=${PARITY_DIRECTORY}/package-generators")
    find_program(selfhost_valac NAMES valac)
    if(selfhost_valac AND C_COMPILER_ID MATCHES "GNU|Clang")
        run_selfhost_script("Vala export" assert-package-vala.cmake
            "-DSOURCE=${ROOT}/tests/projects/vala-interface"
            "-DPROGRAM=${ROOT}/tests/fixtures/package-export/vala/main.vala"
            "-DWORK=${PARITY_DIRECTORY}/package-vala"
            "-DVALAC=${selfhost_valac}"
            "-DC_COMPILER=${C_COMPILER}")
    endif()
endif()

find_program(selfhost_zig NAMES zig HINTS "$ENV{HOME}/.local/zig-0.16.0")
find_program(selfhost_cargo NAMES cargo)
find_program(selfhost_go NAMES go go.exe)
if(SYSTEM_NAME STREQUAL "Linux" AND selfhost_zig AND selfhost_cargo AND selfhost_go)
    run_selfhost_script("package export" assert-package-export.cmake
        "-DSOURCE=${ROOT}/tests/projects/native-interface"
        "-DWORK=${PARITY_DIRECTORY}/package-export"
        "-DZIG_EXECUTABLE=${selfhost_zig}"
        "-DCARGO_EXECUTABLE=${selfhost_cargo}"
        "-DGO_EXECUTABLE=${selfhost_go}"
        "-DSYSTEM_NAME=${SYSTEM_NAME}")
endif()

set(go_source_work "${PARITY_DIRECTORY}/go-source")
set(go_source_project "${go_source_work}/go-source-interface")
file(MAKE_DIRECTORY "${go_source_project}")
file(COPY "${ROOT}/tests/projects/go-source-interface/" DESTINATION "${go_source_project}")
run_checked("go-source package resolve" "${STAGE0}" package resolve "${go_source_project}")
require_report_parity("package export go-source" "${go_source_work}" package export
    "${go_source_project}" -o "${go_source_work}/<side>-output" --format go-source)
foreach(file IN ITEMS go.mod sample_source.go foundation.pii.json)
    require_same_file("package export go-source ${file}"
        "${go_source_work}/stage0-output/${file}" "${go_source_work}/selfhost-output/${file}")
endforeach()
set(go_source_rejections
    go-source-unsupported-conditional-escape
    go-source-unsupported-contract-conflict
    go-source-unsupported-generic-struct
    go-source-unsupported-multiple
    go-source-unsupported-name-collision
    go-source-unsupported-open-generic
    go-source-unsupported-owned-contract
    go-source-unsupported-owner-cycle
    go-source-unsupported-task
    go-source-unsupported-unsafe
    native-interface)
foreach(fixture IN LISTS go_source_rejections)
    set(rejected "${go_source_work}/${fixture}")
    file(MAKE_DIRECTORY "${rejected}")
    file(COPY "${ROOT}/tests/projects/${fixture}/" DESTINATION "${rejected}")
    run_checked("${fixture} package resolve" "${STAGE0}" package resolve "${rejected}")
    require_command_parity("go-source ${fixture}" package export "${rejected}"
        -o "${go_source_work}/${fixture}-output" --format go-source)
    if(NOT command_status EQUAL 1)
        message(FATAL_ERROR "go-source did not reject ${fixture}")
    endif()
endforeach()
if(selfhost_go)
    run_selfhost_script("go-source export" assert-go-source-export.cmake
        "-DSOURCE=${ROOT}/tests/projects/go-source-interface"
        "-DUNSUPPORTED_SOURCE=${ROOT}/tests/projects/native-interface"
        "-DRUNTIME_SOURCE=${ROOT}/tests/projects/go-source-unsupported-task"
        "-DESCAPE_SOURCE=${ROOT}/tests/projects/go-source-unsupported-conditional-escape"
        "-DOWNER_CYCLE_SOURCE=${ROOT}/tests/projects/go-source-unsupported-owner-cycle"
        "-DOPEN_GENERIC_SOURCE=${ROOT}/tests/projects/go-source-unsupported-open-generic"
        "-DGENERIC_STRUCT_SOURCE=${ROOT}/tests/projects/go-source-unsupported-generic-struct"
        "-DMULTIPLE_SOURCE=${ROOT}/tests/projects/go-source-unsupported-multiple"
        "-DOWNED_CONTRACT_SOURCE=${ROOT}/tests/projects/go-source-unsupported-owned-contract"
        "-DCONTRACT_CONFLICT_SOURCE=${ROOT}/tests/projects/go-source-unsupported-contract-conflict"
        "-DUNSAFE_SOURCE=${ROOT}/tests/projects/go-source-unsupported-unsafe"
        "-DNAME_COLLISION_SOURCE=${ROOT}/tests/projects/go-source-unsupported-name-collision"
        "-DFIXTURE=${ROOT}/tests/fixtures/package-export/go-source/source_test.go"
        "-DWORK=${PARITY_DIRECTORY}/go-source-export"
        "-DGO_EXECUTABLE=${selfhost_go}")
endif()

run_selfhost_script("diagnostic parity" assert-diagnostic-parity.cmake
    "-DSTAGE0=${STAGE0}"
    "-DROOT=${ROOT}"
    "-DSHARED_LIBRARY=$ENV{FOUNDATION_SDK_ROOT}"
    "-DWORK=${PARITY_DIRECTORY}/diagnostics")

message(STATUS "self-hosted compiler commands passed")
