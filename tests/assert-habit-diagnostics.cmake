# Forms of other languages: one error for each, and it says what to write.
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
        message(SEND_ERROR "${name}: expected one ${code}, got ${status}\n${errors}")
    endif()
    string(FIND "${errors}" "${message}" found)
    if(found EQUAL -1)
        message(SEND_ERROR "${name}: expected '${message}'\n${errors}")
    endif()
endfunction()

assert_parse_error(else-if [=[
fn main() i32 {
    var a = 1
    if a == 1 { a = 2 } else if a == 2 { a = 3 } else { a = 4 }
    0
}
]=] FDN1008 "Write else { if ... } or use match")

assert_parse_error(else-if-value [=[
fn sign(a i32) i32 {
    const b = if a < 0 { 1 } else if a == 0 { 2 } else { 3 }
    b
}

fn main() i32 {
    0
}
]=] FDN1008 "Write else { if ... } or use match")

assert_parse_error(arrow-return [=[
fn main() -> i32 {
    0
}
]=] FDN1007 "the return type follows the parameters without ->")

assert_parse_error(colon-return [=[
fn main(): i32 {
    0
}
]=] FDN1007 "the return type follows the parameters without :")

assert_parse_error(colon-parameter [=[
fn twice(a: i32) i32 { a * 2 }

fn main() i32 {
    0
}
]=] FDN1028 "the type follows the name without :")

assert_parse_error(colon-binding [=[
fn main() i32 {
    const a: i32 = 1
    0
}
]=] FDN1019 "the type follows the name without :")

assert_parse_error(colon-field [=[
struct Point {
    x: i32
}

fn main() i32 {
    0
}
]=] FDN1036 "the type follows the name without :")

assert_parse_error(comma-field [=[
struct Point {
    x i32,
    y i32
}

fn main() i32 {
    0
}
]=] FDN1034 "a field ends with its line, without ,")

assert_parse_error(colon-value [=[
struct Point {
    x i32
}

fn main() i32 {
    const p = Point { x: 1 }
    0
}
]=] FDN1039 "a field takes its value with =")

assert_parse_error(match-arrow [=[
fn main() i32 {
    const a Option<i32> = .None
    match a {
        Some(value) => { return value }
        None: {}
    }
    0
}
]=] FDN1059 "a match arm takes : before its value")

assert_parse_error(as [=[
fn main() i32 {
    const a u64 = 1
    const b = a as i32
    0
}
]=] FDN1023 "Use i32.From(value)")

assert_parse_error(increment [=[
fn main() i32 {
    var a = 1
    a++
    0
}
]=] FDN1023 "Write += 1")

assert_parse_error(range [=[
fn main() i32 {
    for i in 0..10 { print("x") }
    0
}
]=] FDN1051 "there is no range operator")

assert_parse_error(semicolon [=[
fn main() i32 {
    const a = 1;
    0
}
]=] FDN0001 "A statement ends with its line")

assert_parse_error(question [=[
fn main() i32 {
    const a = attempt()?
    0
}
]=] FDN0001 "Use const value = result else { ... } or match")

assert_parse_error(let-mut [=[
fn main() i32 {
    let mut a = 1
    a = 2
    0
}
]=] FDN1184 "or var for a binding that changes")

assert_parse_error(pub [=[
pub fn Twice(a i32) i32 { a * 2 }

fn main() i32 {
    0
}
]=] FDN1001 "a name with a capital letter is exported. Remove pub")

assert_parse_error(println [=[
fn main() i32 {
    println("x")
    0
}
]=] FDN2009 "Use print(text)")

assert_parse_error(null [=[
fn main() i32 {
    const a = null
    0
}
]=] FDN2004 "Use an Option with .None for a missing value")

assert_parse_error(import [=[
fn main() i32 {
    print(format.U64(3))
    0
}
]=] FDN2004 "Use import std.format")

assert_parse_error(nearest [=[
import std.format

fn main() i32 {
    print(format.Uint64(3))
    0
}
]=] FDN3009 "Did you mean U64?")

assert_parse_error(print-number [=[
fn main() i32 {
    const a u64 = 1
    print(a)
    0
}
]=] FDN2011 "Use std.format.U64(value)")

assert_parse_error(mixed-numbers [=[
fn main() i32 {
    const a u32 = 1
    const b u64 = a
    0
}
]=] FDN2011 "Use u64.From(value)")

assert_parse_error(push [=[
fn main() i32 {
    var a = [1, 2]
    a.push(3)
    0
}
]=] FDN2050 "A list that grows is std.array.New<T>()")
