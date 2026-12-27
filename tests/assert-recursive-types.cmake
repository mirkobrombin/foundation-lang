# A type may hold itself behind a pointer, also when another package wraps it. One that grows
# without end stays an error.
file(MAKE_DIRECTORY "${WORK}/shapes/src" "${WORK}/reader/src")
set(ENV{FOUNDATION_HOME} "${WORK}/home")
file(WRITE "${WORK}/shapes/foundation.package"
    "format foundation.package/v1\nname shapes\nversion 1.0.0\nsdk ^0.1.0\nsource src\n")
file(WRITE "${WORK}/reader/foundation.package"
    "format foundation.package/v1\nname reader\nversion 1.0.0\nsdk ^0.1.0\nsource src\ndependency shapes 1.0.0 path ../shapes\n")
file(WRITE "${WORK}/shapes/src/shapes.fn" [=[
package shapes

import std.text

struct leaf<T> {
    items [2]Option<T>
    next Option<own leaf<T>>
}

struct Row<T> {
    first Option<own leaf<T>>
}

struct Status {
    Name String
    Shared Row<Status>
}

fn NewStatus(name String) Status {
    Status { Name = text.Copy(name) Shared = Row<Status> { first = .None } }
}
]=])
file(WRITE "${WORK}/reader/src/main.fn" [=[
package main

import shapes

struct entry {
    post Option<shapes.Status>
}

fn show(post Option<shapes.Status>) void {
    match post {
        Some(found): { print(found.Name) }
        None: {}
    }
}

fn main() i32 {
    const one = entry { post = .Some(shapes.NewStatus("shared")) }
    show(one.post)
    0
}
]=])
execute_process(COMMAND "${COMPILER}" package resolve "${WORK}/reader"
    RESULT_VARIABLE status OUTPUT_QUIET ERROR_VARIABLE errors)
if(status EQUAL 0)
    execute_process(COMMAND "${COMPILER}" build "${WORK}/reader" -o "${WORK}/run"
        RESULT_VARIABLE status ERROR_VARIABLE errors)
endif()
if(NOT status EQUAL 0)
    message(FATAL_ERROR "wrapped type: ${errors}")
endif()
execute_process(COMMAND "${WORK}/run" RESULT_VARIABLE status OUTPUT_VARIABLE output)
if(NOT status EQUAL 0 OR NOT output STREQUAL "shared\n")
    message(FATAL_ERROR "wrapped type: ${status}: ${output}")
endif()

function(refuse name source)
    file(WRITE "${WORK}/${name}.fn" "${source}\nfn main() i32 { 0 }\n")
    execute_process(COMMAND "${COMPILER}" check "${WORK}/${name}.fn"
        RESULT_VARIABLE status ERROR_VARIABLE errors TIMEOUT 20)
    if(NOT status EQUAL 1 OR NOT errors MATCHES "error.FDN2023")
        message(FATAL_ERROR "${name}: expected FDN2023, got ${status}\n${errors}")
    endif()
endfunction()

refuse(direct "struct Node { next Option<Node> }")
refuse(mutual "struct Left { right Option<Right> }\nstruct Right { left [2]Left }")
refuse(growing "struct Grow<T> { value T next Option<Grow<Option<T>>> }\nstruct Use { all Grow<i32> }")
refuse(growing-pair "struct Box<T> { value T }\nstruct Grow<T> { next Option<Pair<Box<T>>> }\nstruct Pair<T> { value T rest Option<Grow<T>> }\nstruct Use { all Grow<i32> }")
refuse(through-argument "struct Row<T> { first Option<T> }\nstruct Status { shared Row<Option<Status>> }\nstruct Use { post Option<Status> }")
