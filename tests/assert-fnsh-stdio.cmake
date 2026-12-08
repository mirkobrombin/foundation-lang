file(MAKE_DIRECTORY "${TEST_DIRECTORY}/config")
file(WRITE "${TEST_DIRECTORY}/handoff.fn" [=[
fn main(args [String]) i32 {
    print("parent")
    if args[1] == "replace" {
        exec(args[0], ["-E", "echo", "child"]) else { return 1 }
        return 2
    }
    const status = run(args[0], ["-E", "echo", "child"]) else { return 1 }
    print("next")
    status
}
]=])

execute_process(
    COMMAND "${CMAKE_COMMAND}" -E env
        "FOUNDATION_SDK_ROOT=${ROOT}" "XDG_CONFIG_HOME=${TEST_DIRECTORY}/config"
        "${COMPILER}" shell-build "${TEST_DIRECTORY}/handoff.fn" -o "${TEST_DIRECTORY}/handoff"
    RESULT_VARIABLE status
    ERROR_VARIABLE diagnostics
    TIMEOUT 90
)
if(NOT status EQUAL 0)
    message(FATAL_ERROR "fnsh script build failed: ${status}\n${diagnostics}")
endif()

foreach(mode IN ITEMS run replace)
    execute_process(
        COMMAND "${TEST_DIRECTORY}/handoff" "${CMAKE_COMMAND}" "${mode}"
        RESULT_VARIABLE status
        OUTPUT_VARIABLE output
        ERROR_VARIABLE diagnostics
        TIMEOUT 10
    )
    set(expected "parent\nchild\n")
    if(mode STREQUAL "run")
        string(APPEND expected "next\n")
    endif()
    if(NOT status EQUAL 0 OR NOT output STREQUAL expected OR NOT diagnostics STREQUAL "")
        message(FATAL_ERROR "Unexpected ${mode} output order: ${status}\n${output}\n${diagnostics}")
    endif()
endforeach()
