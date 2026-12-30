cmake_minimum_required(VERSION 3.20)

file(MAKE_DIRECTORY "${WORK}/src" "${WORK}/sdk/std/prelude" "${WORK}/sdk/foundation")
file(WRITE "${WORK}/src/sample.fn" "package sample\nfn main() i32 { 0 }\n")
set(uri "file://${WORK}/src/sample.fn")
if(WIN32)
    set(uri "file:///${WORK}/src/sample.fn")
endif()
string(REPLACE " " "%20" uri "${uri}")
set(input "${WORK}/lsp-input")
# CMake text writes can expand LF to CRLF on Windows.
file(WRITE "${input}" "\n")
file(READ "${input}" newline HEX)
set(eol "\r\n")
if(newline STREQUAL "0d0a")
    set(eol "\n")
endif()
file(WRITE "${input}" "")
function(send_message message)
    string(REPLACE "@URI@" "${uri}" message "${message}")
    string(LENGTH "${message}" size)
    file(APPEND "${input}" "Content-Length: ${size}${eol}${eol}${message}")
endfunction()

send_message([=[{"jsonrpc":"2.0","id":1,"method":"initialize","params":{"processId":null,"rootUri":null,"capabilities":{}}}]=])
send_message([=[{"jsonrpc":"2.0","method":"initialized","params":{}}]=])
send_message([=[{"jsonrpc":"2.0","method":"textDocument/didOpen","params":{"textDocument":{"uri":"@URI@","languageId":"foundation","version":1,"text":"package sample\nfn main() i32 { 0 }\n"}}}]=])
send_message([=[{"jsonrpc":"2.0","id":2,"method":"textDocument/documentSymbol","params":{"textDocument":{"uri":"@URI@"}}}]=])
# Sources write Vector for a struct of std.simd with another name, which the server must not take
# from the comment behind it.
file(MAKE_DIRECTORY "${WORK}/vectors")
file(COPY "${CMAKE_CURRENT_LIST_DIR}/../std/simd" "${CMAKE_CURRENT_LIST_DIR}/../std/bits"
    "${CMAKE_CURRENT_LIST_DIR}/../std/compiler" DESTINATION "${WORK}/sdk/std")
set(vectors "package sample\nimport std.simd\nfn keep(value Vector<f64, 4>) void {}\n// f64x4\n")
file(WRITE "${WORK}/vectors/main.fn" "${vectors}")
string(REPLACE "src/sample.fn" "vectors/main.fn" vectors_uri "${uri}")
string(REPLACE "\n" "\\n" vectors "${vectors}")
string(CONCAT opened [=[{"jsonrpc":"2.0","method":"textDocument/didOpen","params":{"textDocument":{]=]
    [=["uri":"@VECTORS@","languageId":"foundation","version":1,"text":"@TEXT@"}}}]=])
string(REPLACE "@TEXT@" "${vectors}" opened "${opened}")
string(REPLACE "@VECTORS@" "${vectors_uri}" opened "${opened}")
send_message("${opened}")
foreach(request IN ITEMS "4;hover;16" "5;definition;16" "6;hover;3" "7;documentSymbol;0")
    list(GET request 0 id)
    list(GET request 1 method)
    list(GET request 2 character)
    send_message("{\"jsonrpc\":\"2.0\",\"id\":${id},\"method\":\"textDocument/${method}\",\"params\":{\"textDocument\":{\"uri\":\"${vectors_uri}\"},\"position\":{\"line\":2,\"character\":${character}}}}")
endforeach()
send_message([=[{"jsonrpc":"2.0","id":8,"method":"textDocument/completion","params":{"textDocument":{"uri":"@URI@"},"position":{"line":1,"character":16}}}]=])
send_message([=[{"jsonrpc":"2.0","id":3,"method":"shutdown"}]=])
send_message([=[{"jsonrpc":"2.0","method":"exit"}]=])

execute_process(
    COMMAND "${CMAKE_COMMAND}" -E env "FOUNDATION_SDK_ROOT=${WORK}/sdk" "${SERVER}"
    INPUT_FILE "${input}"
    OUTPUT_VARIABLE output
    ERROR_VARIABLE diagnostics
    RESULT_VARIABLE status
    TIMEOUT 60
)
if(NOT status EQUAL 0 OR NOT output MATCHES "\"name\":\"foundation-ls\"" OR
   NOT output MATCHES "\"name\":\"main\"" OR NOT output MATCHES "\"id\":3,\"jsonrpc\":\"2.0\",\"result\":null")
    message(FATAL_ERROR "Unexpected language server response: ${status}\n${output}\n${diagnostics}")
endif()
if(NOT output MATCHES "\"id\":4,[^\n]*struct Vector<f64, 4>" OR
   NOT output MATCHES "\"id\":5,[^\n]*std/simd/simd[.]fn" OR
   NOT output MATCHES "\"id\":6,[^\n]*fn keep\\(value Vector<f64, 4>\\)" OR
   NOT output MATCHES "\"id\":7,[^\n]*fn keep\\(value Vector<f64, 4>\\)")
    message(FATAL_ERROR "The language server does not find a vector:\n${output}\n${diagnostics}")
endif()
# The comparison with stage0 leaves these out, so they are checked here.
foreach(item IN ITEMS "\"detail\":\"fn moveInto<T>(pointer *T, $value T) void\""
        "\"detail\":\"fn moveFrom<T>(pointer *T) T\"" "{\"kind\":25,\"label\":\"Vector\"}")
    string(FIND "${output}" "${item}" found)
    if(found EQUAL -1)
        message(FATAL_ERROR "The language server does not complete ${item}\n${output}")
    endif()
endforeach()
# Names that the compiler replaces before it checks a program, and calls that it answers itself.
file(MAKE_DIRECTORY "${WORK}/forms")
file(WRITE "${input}" "")
send_message([=[{"jsonrpc":"2.0","id":1,"method":"initialize","params":{"processId":null,"rootUri":null,"capabilities":{}}}]=])
file(READ "${CMAKE_CURRENT_LIST_DIR}/cases/lsp/forms.fn" forms)
file(WRITE "${WORK}/forms/main.fn" "${forms}")
string(REPLACE "src/sample.fn" "forms/main.fn" forms_uri "${uri}")
string(REPLACE "\\" "\\\\" forms "${forms}")
string(REPLACE "\"" "\\\"" forms "${forms}")
string(REPLACE "\n" "\\n" forms "${forms}")
string(CONCAT opened [=[{"jsonrpc":"2.0","method":"textDocument/didOpen","params":{"textDocument":{]=]
    [=["uri":"@FORMS@","languageId":"foundation","version":1,"text":"@TEXT@"}}}]=])
string(REPLACE "@FORMS@" "${forms_uri}" opened "${opened}")
string(REPLACE "@TEXT@" "${forms}" opened "${opened}")
send_message("${opened}")
foreach(request IN ITEMS "20;hover;9;16" "21;definition;9;16" "22;definition;12;59" "23;hover;10;13"
        "24;hover;14;17" "25;completion;15;17" "26;documentSymbol;0;0" "27;completion;16;4"
        "28;hover;21;27" "29;definition;21;27")
    list(GET request 0 id)
    list(GET request 1 method)
    list(GET request 2 line)
    list(GET request 3 character)
    send_message("{\"jsonrpc\":\"2.0\",\"id\":${id},\"method\":\"textDocument/${method}\",\"params\":{\"textDocument\":{\"uri\":\"${forms_uri}\"},\"position\":{\"line\":${line},\"character\":${character}}}}")
endforeach()
send_message([=[{"jsonrpc":"2.0","id":3,"method":"shutdown"}]=])
send_message([=[{"jsonrpc":"2.0","method":"exit"}]=])
execute_process(
    COMMAND "${CMAKE_COMMAND}" -E env "FOUNDATION_SDK_ROOT=${CMAKE_CURRENT_LIST_DIR}/.." "${SERVER}"
    INPUT_FILE "${input}"
    OUTPUT_VARIABLE output
    ERROR_VARIABLE diagnostics
    TIMEOUT 120
)
foreach(answer IN ITEMS
        "20,[^\n]*const Limit i32 = 10_000"
        "21,[^\n]*\"character\":6,\"line\":2}"
        "22,[^\n]*\"character\":4,\"line\":11}"
        "23,[^\n]*fn listen\\(port i32 = 8080\\) i32"
        "24,[^\n]*name String"
        "25,[^\n]*\"label\":\"Contains\"[^\n]*\"label\":\"Last\""
        "26,[^\n]*\"detail\":\"const Limit i32\""
        "28,[^\n]*const Months \\[2\\]String[^ ]"
        "29,[^\n]*\"character\":6,\"line\":19}")
    if(NOT output MATCHES "\"id\":${answer}")
        message(FATAL_ERROR "The language server does not answer ${answer}\n${output}\n${diagnostics}")
    endif()
endforeach()
string(FIND "${output}" "$leave" found)
if(NOT found EQUAL -1)
    message(FATAL_ERROR "The language server shows a name of the compiler\n${output}")
endif()
