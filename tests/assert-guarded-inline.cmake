function(check_inline expected)
    foreach(name IN LISTS ARGN)
        # A function that writes the line of its caller has its body in a version of its own.
        string(REGEX MATCH "define [^\n]*@fdn_fn_${name}_[0-9]+[.]placed[(][^\n]*" header "${module}")
        if(header STREQUAL "")
            string(REGEX MATCH "define [^\n]*@fdn_fn_${name}_[0-9]+[(][^\n]*" header "${module}")
        endif()
        if(header STREQUAL "")
            message(FATAL_ERROR "missing LLVM definition for ${name}")
        endif()
        if(name STREQUAL expected)
            if(NOT header MATCHES " alwaysinline")
                message(FATAL_ERROR "guarded fast path left out of line: ${header}")
            endif()
        elseif(header MATCHES " alwaysinline")
            message(FATAL_ERROR "unexpected forced inlining: ${header}")
        endif()
    endforeach()
endfunction()

execute_process(
    COMMAND "${COMPILER}" emit-llvm "${SOURCE}" -o "${OUTPUT}"
    COMMAND_ERROR_IS_FATAL ANY
)
file(READ "${OUTPUT}" module)
check_inline(push push reserve increment check)
execute_process(
    COMMAND "${COMPILER}" emit-llvm "${CMAKE_CURRENT_LIST_DIR}/native/inlinetail.fn" -o "${OUTPUT}"
    COMMAND_ERROR_IS_FATAL ANY
)
file(READ "${OUTPUT}" module)
check_inline(bump bump hollow long descend nested)
