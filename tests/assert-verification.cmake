if(NOT DEFINED COMPILER OR NOT DEFINED ROOT OR NOT DEFINED WORK)
    message(FATAL_ERROR "COMPILER, ROOT and WORK are required")
endif()
file(MAKE_DIRECTORY "${WORK}")
set(ENV{FOUNDATION_SDK_ROOT} "${ROOT}")

function(expect_check project expected_code expect_success)
    execute_process(
        COMMAND "${COMPILER}" check "${project}"
        RESULT_VARIABLE status
        OUTPUT_VARIABLE output
        ERROR_VARIABLE error
    )
    if(expect_success)
        if(NOT status EQUAL 0)
            message(FATAL_ERROR "expected success for ${project}, got ${status}\n${output}\n${error}")
        endif()
    else()
        if(status EQUAL 0)
            message(FATAL_ERROR "expected failure for ${project}\n${output}\n${error}")
        endif()
        string(FIND "${output}${error}" "${expected_code}" position)
        if(position EQUAL -1)
            message(FATAL_ERROR "expected ${expected_code} for ${project}\n${output}\n${error}")
        endif()
    endif()
endfunction()

# Accepted Language 2 project, report determinism and content.
set(report_one "${WORK}/accept-one.json")
set(report_two "${WORK}/accept-two.json")
execute_process(
    COMMAND "${COMPILER}" check "${ROOT}/tests/verification/accept" --report "${report_one}"
    RESULT_VARIABLE accept_status
    OUTPUT_VARIABLE accept_output
    ERROR_VARIABLE accept_error
)
if(NOT accept_status EQUAL 0)
    message(FATAL_ERROR "accept check failed\n${accept_output}\n${accept_error}")
endif()
execute_process(
    COMMAND "${COMPILER}" check "${ROOT}/tests/verification/accept" --report "${report_two}"
    RESULT_VARIABLE accept_status_two
)
if(NOT accept_status_two EQUAL 0)
    message(FATAL_ERROR "second accept check failed")
endif()
execute_process(
    COMMAND "${CMAKE_COMMAND}" -E compare_files "${report_one}" "${report_two}"
    RESULT_VARIABLE compare_status
)
if(NOT compare_status EQUAL 0)
    message(FATAL_ERROR "verdict report is not deterministic")
endif()
file(READ "${report_one}" report_text)
foreach(required "\"schema\": \"foundation.verdict/v1\"" "\"verified\": true" "\"languageLevel\": 2" "\"proveStatements\": 1" "\"expression\": \"(len(values) > 0)\"" "\"safety\": \"adjacent\"")
    string(FIND "${report_text}" "${required}" found)
    if(found EQUAL -1)
        message(FATAL_ERROR "verdict report missing ${required}\n${report_text}")
    endif()
endforeach()

# Build accepts --report and records the same verified verdict.
set(build_report "${WORK}/build-report.json")
execute_process(
    COMMAND "${COMPILER}" build "${ROOT}/tests/verification/accept"
        -o "${WORK}/accept-bin" --report "${build_report}"
    RESULT_VARIABLE build_status
    OUTPUT_VARIABLE build_output
    ERROR_VARIABLE build_error
)
if(NOT build_status EQUAL 0)
    message(FATAL_ERROR "accept build failed\n${build_output}\n${build_error}")
endif()
file(READ "${build_report}" build_report_text)
foreach(required "\"schema\": \"foundation.verdict/v1\"" "\"verified\": true" "\"languageLevel\": 2")
    string(FIND "${build_report_text}" "${required}" found)
    if(found EQUAL -1)
        message(FATAL_ERROR "build verdict report missing ${required}\n${build_report_text}")
    endif()
endforeach()

# Report write failure.
execute_process(
    COMMAND "${COMPILER}" check "${ROOT}/tests/verification/accept" --report "${WORK}"
    RESULT_VARIABLE write_status
    OUTPUT_VARIABLE write_output
    ERROR_VARIABLE write_error
)
if(write_status EQUAL 0)
    message(FATAL_ERROR "expected report write failure")
endif()
string(FIND "${write_output}${write_error}" "FDN8015" write_position)
if(write_position EQUAL -1)
    message(FATAL_ERROR "expected FDN8015 for report write failure\n${write_output}\n${write_error}")
endif()

# Language 1 identifiers that match Language 2 words still compile.
expect_check("${ROOT}/tests/verification/identifiers" "" TRUE)

# Rejections.
expect_check("${ROOT}/tests/verification/reject_language1" "FDN2601" FALSE)
expect_check("${ROOT}/tests/verification/reject_proved" "FDN2605" FALSE)
expect_check("${ROOT}/tests/verification/reject_assume" "FDN2608" FALSE)
expect_check("${ROOT}/tests/verification/reject_total" "FDN2609" FALSE)
expect_check("${ROOT}/tests/verification/reject_impure" "FDN2602" FALSE)
expect_check("${ROOT}/tests/verification/reject_caller" "FDN2605" FALSE)
expect_check("${ROOT}/tests/verification/reject_type" "FDN2604" FALSE)
expect_check("${ROOT}/tests/verification/reject_unsafe" "FDN2607" FALSE)
expect_check("${ROOT}/tests/verification/reject_prove" "FDN2605" FALSE)
expect_check("${ROOT}/tests/verification/reject_fragment" "FDN2612" FALSE)
expect_check("${ROOT}/tests/verification/reject_bodyless" "FDN2613" FALSE)
expect_check("${ROOT}/tests/verification/reject_extern" "FDN2607" FALSE)
expect_check("${ROOT}/tests/verification/reject_assume_safety" "FDN2607" FALSE)
expect_check("${ROOT}/tests/verification/reject_spec_divzero" "FDN2612" FALSE)

# Check elision: proved index omits the runtime bounds check; Language 1 keeps it.
set(proved_c "${WORK}/proved.c")
execute_process(
    COMMAND "${COMPILER}" emit-c "${ROOT}/tests/verification/report" -o "${proved_c}"
    RESULT_VARIABLE emitted_status
    OUTPUT_VARIABLE emitted_output
    ERROR_VARIABLE emitted_error
)
if(NOT emitted_status EQUAL 0)
    message(FATAL_ERROR "emit-c failed for proved project\n${emitted_output}\n${emitted_error}")
endif()
file(READ "${proved_c}" proved_text)
string(FIND "${proved_text}" "fdn_bounds_check_from" proved_check)
if(NOT proved_check EQUAL -1)
    message(FATAL_ERROR "proved index still emits fdn_bounds_check_from")
endif()
set(plain_c "${WORK}/plain.c")
execute_process(
    COMMAND "${COMPILER}" emit-c "${ROOT}/tests/verification/elision_plain" -o "${plain_c}"
    RESULT_VARIABLE plain_status
    OUTPUT_VARIABLE plain_output
    ERROR_VARIABLE plain_error
)
if(NOT plain_status EQUAL 0)
    message(FATAL_ERROR "emit-c failed for plain project\n${plain_output}\n${plain_error}")
endif()
file(READ "${plain_c}" plain_text)
string(FIND "${plain_text}" "fdn_bounds_check_from" plain_check)
if(plain_check EQUAL -1)
    message(FATAL_ERROR "plain Language 1 index lost its runtime bounds check")
endif()

# Forge names the failed check in the object only when it keeps the check.
if(FORGE)
    foreach(project IN ITEMS report elision_plain)
        execute_process(
            COMMAND "${COMPILER}" emit-native "${ROOT}/tests/verification/${project}"
                -o "${WORK}/${project}.o"
            RESULT_VARIABLE native_status
            ERROR_VARIABLE native_error
        )
        if(NOT native_status EQUAL 0)
            message(FATAL_ERROR "emit-native failed for ${project}\n${native_error}")
        endif()
        file(STRINGS "${WORK}/${project}.o" native_check REGEX "index out of bounds")
        if(project STREQUAL "report" AND native_check)
            message(FATAL_ERROR "proved index still has a bounds check in the Forge object")
        endif()
        if(project STREQUAL "elision_plain" AND NOT native_check)
            message(FATAL_ERROR "plain index lost its bounds check in the Forge object")
        endif()
    endforeach()
    execute_process(
        COMMAND "${COMPILER}" run "${ROOT}/tests/verification/arithmetic" --backend forge
        RESULT_VARIABLE native_status
        ERROR_VARIABLE native_error
    )
    if(NOT native_status EQUAL 0)
        message(FATAL_ERROR "verified program failed with Forge\n${native_error}")
    endif()
endif()

# PII minor 7 records specifications and leaves Language 1 output unchanged.
set(pii_language2 "${WORK}/pii-language2.json")
execute_process(
    COMMAND "${COMPILER}" emit-pii "${ROOT}/tests/verification/pii" -o "${pii_language2}"
    RESULT_VARIABLE pii_language2_status
    OUTPUT_VARIABLE pii_language2_output
    ERROR_VARIABLE pii_language2_error
)
if(NOT pii_language2_status EQUAL 0)
    message(FATAL_ERROR "emit-pii failed for Language 2\n${pii_language2_output}\n${pii_language2_error}")
endif()
file(READ "${pii_language2}" pii_language2_text)
foreach(required
        "\"abi_minor\":7"
        "\"specifications\":["
        "\"foundation_name\":\"verification.pii.Get\""
        "\"proved\":true"
        "\"parameters\":[{\"name\":\"value\",\"type\":\"i32\"}],\"result\":\"i32\""
        "\"requires\":[\"Positive(value)\"],\"ensures\":[\"(result == value)\"]"
        "\"foundation_name\":\"verification.pii.Positive\""
        "\"spec_function\":true"
        "\"body\":\"(value > 0)\"")
    string(FIND "${pii_language2_text}" "${required}" found)
    if(found EQUAL -1)
        message(FATAL_ERROR "Language 2 PII missing ${required}\n${pii_language2_text}")
    endif()
endforeach()
set(pii_language1 "${WORK}/pii-language1.json")
execute_process(
    COMMAND "${COMPILER}" emit-pii "${ROOT}/tests/verification/pii_plain" -o "${pii_language1}"
    RESULT_VARIABLE pii_language1_status
    OUTPUT_VARIABLE pii_language1_output
    ERROR_VARIABLE pii_language1_error
)
if(NOT pii_language1_status EQUAL 0)
    message(FATAL_ERROR "emit-pii failed for Language 1\n${pii_language1_output}\n${pii_language1_error}")
endif()
file(READ "${pii_language1}" pii_language1_text)
string(FIND "${pii_language1_text}" "\"specifications\"" pii_language1_key)
if(NOT pii_language1_key EQUAL -1)
    message(FATAL_ERROR "Language 1 PII gained a specifications key")
endif()
string(FIND "${pii_language1_text}" "\"abi_minor\":7" pii_language1_minor)
if(NOT pii_language1_minor EQUAL -1)
    message(FATAL_ERROR "Language 1 PII changed to minor 7")
endif()

# FCS5002 is off by default and fires when enabled.
execute_process(
    COMMAND "${COMPILER}" lint "${ROOT}/tests/verification/lint" --profile standard
    RESULT_VARIABLE lint_default_status
    OUTPUT_VARIABLE lint_default_output
    ERROR_VARIABLE lint_default_error
)
if(NOT lint_default_status EQUAL 0)
    message(FATAL_ERROR "default lint should not report FCS5002\n${lint_default_output}\n${lint_default_error}")
endif()
execute_process(
    COMMAND "${COMPILER}" lint "${ROOT}/tests/verification/lint" --profile standard --rule FCS5002=error
    RESULT_VARIABLE lint_status
    OUTPUT_VARIABLE lint_output
    ERROR_VARIABLE lint_error
)
if(lint_status EQUAL 0)
    message(FATAL_ERROR "enabled FCS5002 did not report a finding")
endif()
string(FIND "${lint_output}${lint_error}" "FCS5002" lint_position)
if(lint_position EQUAL -1)
    message(FATAL_ERROR "enabled lint missing FCS5002\n${lint_output}\n${lint_error}")
endif()
execute_process(
    COMMAND "${COMPILER}" lint "${ROOT}/tests/verification/lint_valid" --profile standard --rule FCS5002=error
    RESULT_VARIABLE lint_valid_status
    OUTPUT_VARIABLE lint_valid_output
    ERROR_VARIABLE lint_valid_error
)
if(NOT lint_valid_status EQUAL 0)
    message(FATAL_ERROR "categorized SAFETY comment failed FCS5002\n${lint_valid_output}\n${lint_valid_error}")
endif()
message(STATUS "verification fixtures passed")
