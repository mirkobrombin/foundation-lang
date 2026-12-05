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
if(CHECK_SELFHOST_OPTIMIZATIONS)
    string(REGEX MATCH "define void @fdn_fn_discardPayload_[0-9]+" discard_header "${contents}")
    string(FIND "${contents}" "${discard_header}" discard_start)
    string(SUBSTRING "${contents}" ${discard_start} -1 discard_tail)
    string(FIND "${discard_tail}" "\n}" discard_end)
    string(SUBSTRING "${discard_tail}" 0 ${discard_end} discard_body)
    if(NOT discard_header OR discard_body MATCHES "@fdn_(alloc|dealloc)")
        message(FATAL_ERROR "discarded scalar owner must not allocate a box")
    endif()
    foreach(callee IN ITEMS payloadResult requirePayload)
        if(NOT contents MATCHES "define internal [^\n]*@fdn_fn_${callee}_[0-9]+[.]owner_slot\\(ptr nonnull")
            message(FATAL_ERROR "missing caller-slot return variant for ${callee}")
        endif()
    endforeach()
    if(NOT contents MATCHES "call ptr @fdn_fn_requirePayload_[0-9]+\\(" OR
       contents MATCHES "@fdn_fn_forwardPayload_[0-9]+[.]owner_slot")
        message(FATAL_ERROR "escaping owner must retain the heap return path")
    endif()
    string(REGEX MATCH "define i64 @fdn_fn_reinitializePayload_[0-9]+" reuse_header "${contents}")
    if(NOT reuse_header)
        message(FATAL_ERROR "missing owner reassignment fixture")
    endif()
    string(FIND "${contents}" "${reuse_header}" reuse_start)
    string(SUBSTRING "${contents}" ${reuse_start} -1 reuse_tail)
    string(FIND "${reuse_tail}" "\n}" reuse_end)
    string(SUBSTRING "${reuse_tail}" 0 ${reuse_end} reuse_body)
    string(REGEX MATCHALL "call ptr @fdn_fn_requirePayload_[0-9]+[.]owner_slot\\(ptr %[a-zA-Z0-9]+"
        reuse_calls "${reuse_body}")
    list(LENGTH reuse_calls reuse_count)
    list(REMOVE_DUPLICATES reuse_calls)
    list(LENGTH reuse_calls reuse_slots)
    if(NOT reuse_count EQUAL 2 OR NOT reuse_slots EQUAL 1)
        message(FATAL_ERROR "discard and reassignment must reuse the same owner slot")
    endif()
endif()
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
