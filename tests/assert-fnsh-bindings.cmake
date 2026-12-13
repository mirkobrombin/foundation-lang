file(MAKE_DIRECTORY "${TEST_DIRECTORY}/config")
file(WRITE "${TEST_DIRECTORY}/input.fn" [=[
6 * 7
1 / 0
status()
6 * 7
var values = [7, 11]
values[0] = 39
values[0]
const prefix = "abc"
const render = fn() String capture($prefix) { text.Copy(prefix) }
render()
prefix
fn double(value i32) i32 { value * 2 }
double(values[1])
struct Ticket {
    value i32
}
const ticket = Ticket { value = values[0] }
methods Ticket {
    fn Double(self) i32 {
        self.value * 2
    }
}
ticket.Double()
enum Stage {
    Open
    Closed
}
const stage Stage = .Open
match stage {
    Open: "open"
    Closed: "closed"
}
]=])
file(APPEND "${TEST_DIRECTORY}/input.fn" [=[
fn countArgs(values [String]) i32 {
    if len(values) == 0 { return 0 }
    1
}
countArgs([])
]=])

execute_process(
    COMMAND "${CMAKE_COMMAND}" -E env
        "FOUNDATION_SDK_ROOT=${ROOT}" "XDG_CONFIG_HOME=${TEST_DIRECTORY}/config"
        "${COMPILER}" shell-session
    INPUT_FILE "${TEST_DIRECTORY}/input.fn"
    RESULT_VARIABLE status
    OUTPUT_VARIABLE output
    ERROR_VARIABLE diagnostics
    TIMEOUT 240
)
string(REPLACE "fnsh> " "" output "${output}")
string(REPLACE "...> " "" output "${output}")
string(REGEX MATCHALL "error\\[FDN[0-9]+\\]" errors "${diagnostics}")
if(NOT status EQUAL 0 OR NOT output STREQUAL "42\n1\n42\n39\nabc\n22\n78\nopen\n0\n"
    OR NOT errors STREQUAL "error[FDN2004]"
    OR NOT diagnostics MATCHES "unknown binding prefix"
    OR NOT diagnostics MATCHES "arithmetic error: division by zero")
    message(FATAL_ERROR "Unexpected fnsh binding behavior: ${status}\n${output}\n${diagnostics}")
endif()


file(MAKE_DIRECTORY "${TEST_DIRECTORY}/derived/fnsh")
file(WRITE "${TEST_DIRECTORY}/derived/fnsh/config.fn" [=[
import foundation.validation

@validation.Validatable()
struct Example {
    @validation.Required()
    Name String
}
]=])
file(WRITE "${TEST_DIRECTORY}/derived/input.fn" [=[
const sample = Example { Name = "" }
const issues = sample.Validate()
issues.Len()
]=])

execute_process(
    COMMAND "${CMAKE_COMMAND}" -E env
        "FOUNDATION_SDK_ROOT=${ROOT}" "XDG_CONFIG_HOME=${TEST_DIRECTORY}/derived"
        "${COMPILER}" shell-session
    INPUT_FILE "${TEST_DIRECTORY}/derived/input.fn"
    RESULT_VARIABLE status
    OUTPUT_VARIABLE output
    ERROR_VARIABLE diagnostics
    TIMEOUT 240
)
string(REPLACE "fnsh> " "" output "${output}")
if(NOT status EQUAL 0 OR NOT output STREQUAL "1\n" OR diagnostics)
    message(FATAL_ERROR "Unexpected fnsh derived configuration: ${status}\n${output}\n${diagnostics}")
endif()
