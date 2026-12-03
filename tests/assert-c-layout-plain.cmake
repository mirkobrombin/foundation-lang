if(NOT DEFINED COMPILER OR NOT DEFINED SOURCE OR NOT DEFINED GENERATED)
    message(FATAL_ERROR "C layout plain field test requires COMPILER, SOURCE, and GENERATED")
endif()

execute_process(
    COMMAND "${COMPILER}" emit-c "${SOURCE}" -o "${GENERATED}"
    RESULT_VARIABLE emit_result
    OUTPUT_VARIABLE emit_output
    ERROR_VARIABLE emit_error
)
if(NOT emit_result EQUAL 0)
    message(FATAL_ERROR "C emission failed:\n${emit_output}${emit_error}")
endif()

file(READ "${GENERATED}" generated)
string(FIND "${generated}" "union {" union_at)
if(NOT union_at EQUAL -1)
    message(FATAL_ERROR "C layout struct fields must be plain C fields, not unions: "
                        "MSVC arm64 no longer returns such float structs in vector registers")
endif()
