file(MAKE_DIRECTORY "${TEST_DIRECTORY}")

function(assert_parse_error name source code message)
    set(file "${TEST_DIRECTORY}/${name}.fn")
    file(WRITE "${file}" "${source}")
    execute_process(
        COMMAND "${COMPILER}" check "${file}"
        RESULT_VARIABLE status ERROR_VARIABLE errors
    )
    string(REGEX MATCHALL "error\[FDN[0-9]+\]" diagnostics "${errors}")
    if(NOT status EQUAL 1 OR NOT diagnostics STREQUAL "error[${code}]")
        message(FATAL_ERROR "${name}: expected one ${code}, got ${status}\n${errors}")
    endif()
    string(FIND "${errors}" "${message}" found)
    if(found EQUAL -1)
        message(FATAL_ERROR "${name}: expected '${message}'\n${errors}")
    endif()
endfunction()

assert_parse_error(reserved-binding [=[
fn main() i32 {
    const action = 1
    0
}
]=] FDN1018 "reserved word 'action' cannot be a binding name")

assert_parse_error(function-parameters [=[
fn Value(
    value i32,
) i32 { value }

fn main() i32 { Value(1) }
]=] FDN1026 "trailing comma is not allowed in a parameter list")

assert_parse_error(extern-parameters [=[
extern c fn Value(
    value i32,
) i32 as parser_diagnostics_value

fn main() i32 { 0 }
]=] FDN1026 "trailing comma is not allowed in a parameter list")

assert_parse_error(call-arguments [=[
fn Value(value i32) i32 { value }

fn main() i32 { Value(1,) }
]=] FDN1023 "trailing comma is not allowed in a call")

assert_parse_error(discard-else [=[
fn main() i32 {
    discard attempt() else { return 1 }
    0
}
]=] FDN1023 "discard cannot use else")

assert_parse_error(assignment-else [=[
fn main() i32 {
    var value = 0
    value = attempt() else { return 1 }
    value
}
]=] FDN1023 "assignment cannot use else")

execute_process(
    COMMAND "${COMPILER}" check "${ROOT}/tests/cases/accept/result-else-without-binding.fn"
    RESULT_VARIABLE status ERROR_VARIABLE errors
)
if(NOT status EQUAL 0)
    message(FATAL_ERROR "valid Result else syntax failed validation\n${errors}")
endif()
