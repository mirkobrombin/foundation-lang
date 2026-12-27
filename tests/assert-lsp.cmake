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
send_message([=[{"jsonrpc":"2.0","id":4,"method":"textDocument/completion","params":{"textDocument":{"uri":"@URI@"},"position":{"line":1,"character":16}}}]=])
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
# The comparison with stage0 leaves these out, so they are checked here.
foreach(builtin IN ITEMS "fn moveInto<T>(pointer *T, $value T) void" "fn moveFrom<T>(pointer *T) T")
    string(FIND "${output}" "\"detail\":\"${builtin}\"" found)
    if(found EQUAL -1)
        message(FATAL_ERROR "The language server does not complete ${builtin}\n${output}")
    endif()
endforeach()
