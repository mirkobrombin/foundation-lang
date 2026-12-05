if(NOT DEFINED COMPILER OR NOT DEFINED SOURCE OR NOT DEFINED EXPECTED OR NOT DEFINED WORK)
    message(FATAL_ERROR
        "ownership attribute assertion requires COMPILER, SOURCE, EXPECTED, and WORK")
endif()

file(REMOVE_RECURSE "${WORK}")
file(MAKE_DIRECTORY "${WORK}")
file(READ "${EXPECTED}" expected_output)
foreach(backend IN ITEMS llvm c)
    execute_process(
        COMMAND "${COMPILER}" run "${SOURCE}" --backend ${backend}
        RESULT_VARIABLE status
        OUTPUT_VARIABLE output
        ERROR_VARIABLE error
    )
    if(NOT status EQUAL 0 OR NOT output STREQUAL expected_output)
        message(FATAL_ERROR "${backend} run failed with ${status}:\n${output}${error}")
    endif()
endforeach()

execute_process(
    COMMAND "${COMPILER}" emit-llvm "${SOURCE}" -o "${WORK}/ownership.ll"
    RESULT_VARIABLE status
    OUTPUT_VARIABLE output
    ERROR_VARIABLE error
)
if(NOT status EQUAL 0)
    message(FATAL_ERROR "emit-llvm failed with ${status}:\n${output}${error}")
endif()
file(READ "${WORK}/ownership.ll" contents)
foreach(expectation IN ITEMS
        "@fdn_fn_bump_[0-9]+\\(ptr noalias nonnull [^%]*dereferenceable\\(16\\)"
        "@fdn_fn_boxed_[0-9]+\\(ptr noalias nonnull [^%]*dereferenceable\\(16\\)"
        "@fdn_fn_weigh_[0-9]+\\(ptr noalias nonnull readonly [^%]*dereferenceable\\(32\\)")
    if(NOT contents MATCHES "${expectation}")
        message(FATAL_ERROR "missing ownership attributes: ${expectation}")
    endif()
endforeach()
if(contents MATCHES "@fdn_fn_bump_[0-9]+\\(ptr noalias nonnull readonly")
    message(FATAL_ERROR "an exclusive borrow is marked readonly")
endif()

execute_process(
    COMMAND "${COMPILER}" emit-llvm "${SOURCE}" -o "${WORK}/ownership-i686.ll"
        --triple i686-unknown-linux-gnu
    RESULT_VARIABLE status
    OUTPUT_VARIABLE output
    ERROR_VARIABLE error
)
if(NOT status EQUAL 0)
    message(FATAL_ERROR "i686 emit-llvm failed with ${status}:\n${output}${error}")
endif()
file(READ "${WORK}/ownership-i686.ll" contents)
foreach(expectation IN ITEMS
        "@fdn_fn_weigh_[0-9]+\\(ptr noalias nonnull readonly [^%]*dereferenceable\\(20\\)"
        "@fdn_fn_advance_[0-9]+\\(ptr noalias nonnull [^%]*dereferenceable\\(4\\)")
    if(NOT contents MATCHES "${expectation}")
        message(FATAL_ERROR "incorrect i686 ownership attributes: ${expectation}")
    endif()
endforeach()

message(STATUS "owners and borrows carry noalias, nonnull, and dereferenceable")
