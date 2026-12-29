if(NOT DEFINED COMPILER OR NOT DEFINED SOURCE OR NOT DEFINED WORK)
    message(FATAL_ERROR "frame elision assertion requires COMPILER, SOURCE, and WORK")
endif()

file(REMOVE_RECURSE "${WORK}")
file(MAKE_DIRECTORY "${WORK}")

function(run_compiler label)
    execute_process(
        COMMAND "${COMPILER}" ${ARGN}
        RESULT_VARIABLE status
        OUTPUT_VARIABLE output
        ERROR_VARIABLE error
    )
    if(NOT status EQUAL 0)
        message(FATAL_ERROR "${label} exited with ${status}:\n${output}${error}")
    endif()
endfunction()

# Returns the text of one function definition: the header that matches the
# pattern up to the closing brace at the start of a line. When a function only passes its
# arguments on to its body, which has ".placed" after its name, this is the text of the body.
function(function_body text pattern result)
    string(REGEX REPLACE "\\\\[(]$" "[.]placed[(]" placed "${pattern}")
    string(REGEX MATCH "${placed}" header "${text}")
    if(header STREQUAL "")
        string(REGEX MATCH "${pattern}" header "${text}")
    endif()
    if(header STREQUAL "")
        message(FATAL_ERROR "no definition matches ${pattern}")
    endif()
    string(FIND "${text}" "${header}" start)
    string(SUBSTRING "${text}" ${start} -1 rest)
    string(FIND "${rest}" "\n}\n" end)
    string(SUBSTRING "${rest}" 0 ${end} body)
    set(${result} "${body}" PARENT_SCOPE)
endfunction()

foreach(backend IN ITEMS c llvm)
    run_compiler("${backend} run" run "${SOURCE}" --backend ${backend})
endforeach()

run_compiler("C emission" emit-c "${SOURCE}" -o "${WORK}/elision.c")
file(READ "${WORK}/elision.c" generated)
foreach(symbol IN ITEMS fdn_frame_enter fdn_frame_enter_native fdn_frame_leave)
    if(generated MATCHES "${symbol}\\(")
        message(FATAL_ERROR "generated C calls ${symbol}")
    endif()
endforeach()
function_body("${generated}" "[^\n]* fdn_fn_smaller_[0-9]+\\([^;{\n]*\\) {\n" leaf)
if(leaf MATCHES "fdn_frame")
    message(FATAL_ERROR "generated C gives the leaf function a frame:\n${leaf}")
endif()
function_body("${generated}" "[^\n]* fdn_fn_total_[0-9]+\\([^;{\n]*\\) {\n" loop)
if(NOT loop MATCHES "fdn_bounds_check_from\\([^\n]*&fdn_site")
    message(FATAL_ERROR "generated C omits the frame of a function that can panic:\n${loop}")
endif()
if(loop MATCHES "fdn_frame_(push|need)\\(")
    message(FATAL_ERROR "generated C links the frame of a function that calls nothing:\n${loop}")
endif()
if(loop MATCHES "fdn_frame_location\\(")
    message(FATAL_ERROR "generated C writes a location on the success path:\n${loop}")
endif()

run_compiler("LLVM emission" emit-llvm "${SOURCE}" -o "${WORK}/elision.ll")
file(READ "${WORK}/elision.ll" module)
foreach(symbol IN ITEMS fdn_frame_enter fdn_frame_enter_native fdn_frame_leave)
    if(module MATCHES "call void @${symbol}\\(")
        message(FATAL_ERROR "generated LLVM calls ${symbol}")
    endif()
endforeach()
if(NOT module MATCHES "@fdn_frame_current_slot = external [a-z ]*thread_local")
    message(FATAL_ERROR "generated LLVM does not declare the thread-local frame slot")
endif()
if(CMAKE_HOST_SYSTEM_NAME STREQUAL "Linux" AND
   module MATCHES "insertvalue %fdn.frame { ptr null, ptr @fdn.string")
    message(FATAL_ERROR "generated LLVM writes the names of a function into its frame")
endif()
function_body("${module}" "define [^\n]*@fdn_fn_smaller_[0-9]+\\(" leaf)
if(leaf MATCHES "fdn_frame")
    message(FATAL_ERROR "generated LLVM gives the leaf function a frame:\n${leaf}")
endif()
function_body("${module}" "define [^\n]*@fdn_fn_total_[0-9]+\\(" loop)
if(NOT loop MATCHES "@fdn_frame_current_slot")
    message(FATAL_ERROR "generated LLVM omits the frame of a function that can panic:\n${loop}")
endif()

# Every store of the frame location must sit on a failure path.
string(REPLACE ";" "," loop "${loop}")
string(REPLACE "\n" ";" lines "${loop}")
set(location_addresses "")
set(block "entry")
set(location_stores 0)
foreach(line IN LISTS lines)
    if(line MATCHES "^([A-Za-z0-9_.]+):")
        set(block "${CMAKE_MATCH_1}")
    elseif(line MATCHES "^ *(%[A-Za-z0-9_.]+) = getelementptr inbounds (nuw )?(%fdn\\.frame, ptr %[A-Za-z0-9_.]+, i32 0, i32 4|i8, ptr %[A-Za-z0-9_.]+, i64 32)")
        list(APPEND location_addresses "${CMAKE_MATCH_1}")
    elseif(line MATCHES "^ *store [^%]*, ptr (%[A-Za-z0-9_.]+)")
        list(FIND location_addresses "${CMAKE_MATCH_1}" location)
        if(NOT location EQUAL -1)
            math(EXPR location_stores "${location_stores} + 1")
            if(NOT block MATCHES "^check\\.failed")
                message(FATAL_ERROR "generated LLVM writes a location in block ${block}:\n${loop}")
            endif()
        endif()
    endif()
endforeach()
if(location_stores EQUAL 0)
    message(FATAL_ERROR "generated LLVM never writes the failure location:\n${loop}")
endif()

if(NOT CHECK_SELFHOST_OPTIMIZATIONS)
    return()
endif()

function_body("${module}" "define [^\n]*@fdn_fn_rawFrameAddress_[0-9]+\\(" raw_leaf)
if(raw_leaf MATCHES "fdn_frame")
    message(FATAL_ERROR "generated LLVM gives the raw pointer leaf a frame:\n${raw_leaf}")
endif()

function_body("${module}" "define [^\n]*@fdn_fn_increment_[0-9]+\\(" checked_leaf)
string(FIND "${checked_leaf}" "\ncheck.failed." failure_start)
if(failure_start LESS 0)
    message(FATAL_ERROR "generated LLVM has no failure block for the leaf:\n${checked_leaf}")
endif()
string(SUBSTRING "${checked_leaf}" 0 ${failure_start} entry_path)
if(entry_path MATCHES "@fdn_frame_current_slot")
    message(FATAL_ERROR "generated LLVM links the checked leaf frame on entry:\n${checked_leaf}")
endif()
string(SUBSTRING "${checked_leaf}" ${failure_start} -1 failure_path)
if(NOT failure_path MATCHES "store ptr [^\n]*@fdn_frame_current_slot")
    message(FATAL_ERROR "generated LLVM omits the checked leaf frame on failure:\n${checked_leaf}")
endif()

execute_process(
    COMMAND "${COMPILER}" run "${SOURCE}" --backend llvm -- overflow
    RESULT_VARIABLE status
    OUTPUT_VARIABLE output
    ERROR_VARIABLE error
)
if(status STREQUAL "0" OR NOT error MATCHES "arithmetic error: i32 overflow" OR
   NOT error MATCHES "at main.increment" OR NOT error MATCHES "at main.main")
    message(FATAL_ERROR "checked leaf overflow lost its traceback (${status}):\n${output}${error}")
endif()

function_body("${module}" "define [^\n]*@fdn_fn_fraction_[0-9]+\\(" remainder)
string(FIND "${remainder}" "\ncheck.failed." remainder_failure_start)
if(remainder_failure_start LESS 0)
    message(FATAL_ERROR "generated LLVM has no remainder failure block:\n${remainder}")
endif()
string(SUBSTRING "${remainder}" 0 ${remainder_failure_start} remainder_entry)
if(remainder_entry MATCHES "@fdn_frame_current_slot")
    message(FATAL_ERROR "generated LLVM links the remainder frame on entry:\n${remainder}")
endif()
execute_process(
    COMMAND "${COMPILER}" run "${SOURCE}" --backend llvm -- remainder
    RESULT_VARIABLE status
    OUTPUT_VARIABLE output
    ERROR_VARIABLE error
)
if(status STREQUAL "0" OR NOT error MATCHES "arithmetic error: remainder by zero" OR
   NOT error MATCHES "at main.fraction" OR NOT error MATCHES "at main.main")
    message(FATAL_ERROR "remainder by zero lost its traceback (${status}):\n${output}${error}")
endif()

get_filename_component(source_directory "${SOURCE}" DIRECTORY)
set(loop_source "${source_directory}/loop-bounds.fn")
run_compiler("counted loop run" run "${loop_source}" --backend llvm)
run_compiler("counted loop emission" emit-llvm "${loop_source}" -o "${WORK}/loop-bounds.ll")
file(READ "${WORK}/loop-bounds.ll" module)
function_body("${module}" "define [^\n]*@fdn_fn_bounded_[0-9]+\\(" bounded)
if(NOT bounded MATCHES "call void @llvm.assume")
    message(FATAL_ERROR "generated LLVM gives no range information for a bounded loop:\n${bounded}")
endif()
if(NOT bounded MATCHES "!llvm.loop" OR NOT module MATCHES "llvm.loop.unroll.count")
    message(FATAL_ERROR "generated LLVM gives no unroll hint for the masked counter:\n${bounded}")
endif()
function_body("${module}" "define [^\n]*@fdn_fn_countZeroes_[0-9]+\\(" counted)
if(NOT counted MATCHES "call void @llvm.assume")
    message(FATAL_ERROR "generated LLVM gives no range information for a bounded count:\n${counted}")
endif()
function_body("${module}" "define [^\n]*@fdn_fn_boundedDot_[0-9]+\\(" dot)
if(NOT dot MATCHES "call void @llvm.assume")
    message(FATAL_ERROR "generated LLVM gives no range information for a bounded dot product:\n${dot}")
endif()
function_body("${module}" "define [^\n]*@fdn_fn_fixedDot_[0-9]+\\(" narrow_dot)
if(NOT narrow_dot MATCHES "add nuw nsw i32" OR narrow_dot MATCHES "call void @llvm.assume")
    message(FATAL_ERROR "generated LLVM does not narrow the fixed dot product:\n${narrow_dot}")
endif()
function_body("${module}" "define [^\n]*@fdn_fn_wideDot_[0-9]+\\(" wide_dot)
if(wide_dot MATCHES "add nuw nsw i32")
    message(FATAL_ERROR "generated LLVM narrowed a dot product outside the proven range:\n${wide_dot}")
endif()
function_body("${module}" "define [^\n]*@fdn_fn_shortCircuitGuards_[0-9]+\\(" while_guard)
foreach(flag IN ITEMS 1 0)
    if(NOT while_guard MATCHES "\n([a-zA-Z0-9_.]+):\n(  [^\n]*\n)*  [^\n]*call i1 @fdn_fn_recordGuard_[0-9]+([.]placed)?[(][^\n]*i1 ${flag}[)]")
        message(FATAL_ERROR "missing short-circuit call for ${flag}:\n${while_guard}")
    endif()
    string(REPLACE "." "[.]" rhs "${CMAKE_MATCH_1}")
    set(edge "br i1 %[^,]+, label %${rhs}, label %")
    if(NOT flag)
        set(edge "br i1 %[^,]+, label %[^,]+, label %${rhs}[,\n]")
    endif()
    if(NOT while_guard MATCHES "${edge}")
        message(FATAL_ERROR "loop guard does not short circuit for ${flag}:\n${while_guard}")
    endif()
endforeach()
foreach(name IN ITEMS borrowed variableStride guardedOverflow aliasingGuard)
    function_body("${module}" "define [^\n]*@fdn_fn_${name}_[0-9]+\\(" unbounded)
    # The counter of a borrowed total is the only sum there, and it stays below its limit.
    set(checked "@llvm.uadd.with.overflow.i64")
    if(name STREQUAL "borrowed")
        set(checked "= add nuw i64 %[a-z0-9]+, 1[,\n]")
    endif()
    if(unbounded MATCHES "call void @llvm.assume" OR NOT unbounded MATCHES "${checked}")
        message(FATAL_ERROR "generated LLVM assumes a bound on ${name}:\n${unbounded}")
    endif()
    if(unbounded MATCHES "!llvm[.]loop !([0-9]+)")
        set(loop "${CMAKE_MATCH_1}")
        if(NOT name MATCHES "^(guardedOverflow|aliasingGuard)$" OR
           NOT module MATCHES "\n!${loop} = distinct ![{]!${loop}, !([0-9]+)[}]")
            message(FATAL_ERROR "unexpected loop metadata in ${name}")
        endif()
        set(hint "${CMAKE_MATCH_1}")
        if(NOT module MATCHES "\n!${hint} = ![{]!\"llvm[.]loop[.]unroll[.]count\", i32 3[}]")
            message(FATAL_ERROR "unexpected loop hint in ${name}")
        endif()
    endif()
endforeach()
execute_process(
    COMMAND "${COMPILER}" run "${loop_source}" --backend llvm -- overflow
    RESULT_VARIABLE status
    OUTPUT_VARIABLE output
    ERROR_VARIABLE error
)
if(status STREQUAL "0" OR NOT error MATCHES "arithmetic error: u64 overflow")
    message(FATAL_ERROR "counted loop lost an overflow check (${status}):\n${output}${error}")
endif()

execute_process(
    COMMAND "${COMPILER}" run "${loop_source}" --backend llvm -- guarded
    RESULT_VARIABLE status
    OUTPUT_VARIABLE output
    ERROR_VARIABLE error
)
if(status STREQUAL "0" OR NOT error MATCHES "arithmetic error: u64 overflow" OR
   NOT error MATCHES "at main.guardedOverflow")
    message(FATAL_ERROR "guarded count lost an overflow check (${status}):\n${output}${error}")
endif()

execute_process(
    COMMAND "${COMPILER}" run "${loop_source}" --backend llvm -- alias
    RESULT_VARIABLE status
    OUTPUT_VARIABLE output
    ERROR_VARIABLE error
)
if(status STREQUAL "0" OR NOT error MATCHES "arithmetic error: u64 overflow" OR
   NOT error MATCHES "at main.aliasingGuard")
    message(FATAL_ERROR "aliasing guard lost an overflow check (${status}):\n${output}${error}")
endif()

execute_process(
    COMMAND "${COMPILER}" run "${loop_source}" --backend llvm -- dot
    RESULT_VARIABLE status
    OUTPUT_VARIABLE output
    ERROR_VARIABLE error
)
if(status STREQUAL "0" OR NOT error MATCHES "arithmetic error: u64 overflow" OR
   NOT error MATCHES "at main.overflowingDot")
    message(FATAL_ERROR "dot product lost an overflow check (${status}):\n${output}${error}")
endif()

set(leaf_source "${source_directory}/leaf-values.fn")
run_compiler("scalar leaf C run" run "${leaf_source}" --backend c)
run_compiler("scalar leaf run" run "${leaf_source}" --backend llvm)
run_compiler("scalar leaf emission" emit-llvm "${leaf_source}" -o "${WORK}/leaf-values.ll")
file(READ "${WORK}/leaf-values.ll" module)
function_body("${module}" "define [^\n]*@fdn_fn_orderRaw_[0-9]+\\(" raw_leaf)
if(raw_leaf MATCHES "@fdn_frame_current_slot")
    message(FATAL_ERROR "generated LLVM gives the scalar raw leaf a frame:\n${raw_leaf}")
endif()
function_body("${module}" "define [^\n]*@fdn_fn_divideRaw_[0-9]+\\(" raw_checked)
string(FIND "${raw_checked}" "\ncheck.failed." raw_failure)
if(raw_failure LESS 0)
    message(FATAL_ERROR "generated LLVM omits division checks in the raw leaf")
endif()
string(SUBSTRING "${raw_checked}" 0 ${raw_failure} raw_entry)
if(raw_entry MATCHES "@fdn_frame_current_slot")
    message(FATAL_ERROR "generated LLVM links the checked raw leaf frame eagerly")
endif()
execute_process(
    COMMAND "${COMPILER}" run "${leaf_source}" --backend llvm -- panic
    RESULT_VARIABLE status
    ERROR_VARIABLE error
)
if(status STREQUAL "0" OR NOT error MATCHES "division by zero" OR
   NOT error MATCHES "at main.divideRaw")
    message(FATAL_ERROR "checked raw leaf lost its panic frame (${status}):\n${error}")
endif()
foreach(symbol IN ITEMS std_text_ByteAt sample rounded)
    function_body("${module}" "define [^\n]*@fdn_fn_${symbol}_[0-9]+\\(" leaf)
    if(leaf MATCHES "fdn_frame_current_slot")
        message(FATAL_ERROR "generated LLVM gives ${symbol} a frame:\n${leaf}")
    endif()
endforeach()

# The same failures leave the same trace when C defers the frame.
function(check_c_trace source mode message place)
    execute_process(
        COMMAND "${COMPILER}" run "${source}" --backend c -- "${mode}"
        RESULT_VARIABLE status
        ERROR_VARIABLE error
    )
    if(status STREQUAL "0" OR NOT error MATCHES "${message}" OR
       NOT error MATCHES "at main.${place}[^\n]*\n.*at main.main")
        message(FATAL_ERROR "C lost the trace of ${mode} (${status}):\n${error}")
    endif()
endfunction()
check_c_trace("${SOURCE}" overflow "arithmetic error: i32 overflow" increment)
check_c_trace("${SOURCE}" remainder "arithmetic error: remainder by zero" fraction)
check_c_trace("${leaf_source}" panic "division by zero" divideRaw)
check_c_trace("${source_directory}/guarded-call.fn" raw "guarded call failed" guardedRaw)
check_c_trace("${source_directory}/guarded-call.fn" call "guarded call failed" guarded)

set(owner_source "${source_directory}/moved-owners.fn")
foreach(backend IN ITEMS c llvm)
    execute_process(
        COMMAND "${COMPILER}" run "${owner_source}" --backend ${backend}
        RESULT_VARIABLE status
        OUTPUT_VARIABLE output
        ERROR_VARIABLE error
    )
    string(REPLACE "\r\n" "\n" output "${output}")
    if(NOT status EQUAL 0 OR NOT output STREQUAL "token\ntoken\n")
        message(FATAL_ERROR "${backend} moved owner cleanup failed (${status}):\n${output}${error}")
    endif()
endforeach()
run_compiler("moved owners emission" emit-llvm "${owner_source}" -o "${WORK}/moved-owners.ll")
file(READ "${WORK}/moved-owners.ll" module)
function_body("${module}" "define [^\n]*@fdn_fn_unbox_[0-9]+\\(" moved)
if(NOT moved MATCHES "call void @(fdn_dealloc|fdn[.]block[.]give)[(]" OR moved MATCHES "call void @fdn_drop_(enum|struct)")
    message(FATAL_ERROR "generated LLVM retains redundant cleanup for a moved owner:\n${moved}")
endif()
function_body("${module}" "define [^\n]*@fdn_fn_unwrap_[0-9]+\\(" matched)
if(matched MATCHES "call void @fdn_drop_enum")
    message(FATAL_ERROR "generated LLVM retains redundant cleanup for a moved enum payload:\n${matched}")
endif()
function_body("${module}" "define [^\n]*@fdn_fn_discardToken_[0-9]+\\(" retained)
if(NOT retained MATCHES "call void @fdn_drop_enum")
    message(FATAL_ERROR "generated LLVM omits the drop of an unbound payload:\n${retained}")
endif()

set(guarded_source "${source_directory}/guarded-call.fn")
run_compiler("guarded call run" run "${guarded_source}" --backend llvm)
run_compiler("guarded call emission" emit-llvm "${guarded_source}" -o "${WORK}/guarded-call.ll")
file(READ "${WORK}/guarded-call.ll" module)
function_body("${module}" "define [^\n]*@fdn_fn_guarded_[0-9]+\\(" guarded)
string(FIND "${guarded}" "\ncheck.failed" guarded_failure)
if(guarded_failure LESS 0)
    message(FATAL_ERROR "generated LLVM omits the guarded overflow path:\n${guarded}")
endif()
# The way to the guarded call may come before the failure, and only what is before both is on entry.
string(FIND "${guarded}" "\nif.then" guarded_call)
if(guarded_call LESS 0)
    message(FATAL_ERROR "generated LLVM omits the guarded call:\n${guarded}")
endif()
if(guarded_call LESS guarded_failure)
    set(guarded_failure ${guarded_call})
endif()
string(SUBSTRING "${guarded}" 0 ${guarded_failure} guarded_entry)
if(guarded_entry MATCHES "fdn_frame_current_slot")
    message(FATAL_ERROR "generated LLVM links the guarded frame on entry:\n${guarded}")
endif()
function_body("${module}" "define [^\n]*@fdn_fn_guardedRaw_[0-9]+\\(" guarded_raw)
string(REGEX MATCHALL "store ptr [^\n]*@fdn_frame_current_slot" raw_frame_stores "${guarded_raw}")
list(LENGTH raw_frame_stores raw_frames)
if(NOT raw_frames EQUAL 2)
    message(FATAL_ERROR "only the guarded fallback may link a frame:\n${guarded_raw}")
endif()
execute_process(
    COMMAND "${COMPILER}" run "${guarded_source}" --backend llvm -- raw
    RESULT_VARIABLE status
    ERROR_VARIABLE error
)
if(status STREQUAL "0" OR NOT error MATCHES "guarded call failed" OR
   NOT error MATCHES "at main.guardedRaw")
    message(FATAL_ERROR "guarded raw fallback lost its panic frame (${status}):\n${error}")
endif()
foreach(mode IN ITEMS call overflow)
    if(mode STREQUAL "call")
        set(expected "guarded call failed")
    else()
        set(expected "arithmetic error: u64 overflow")
    endif()
    execute_process(
        COMMAND "${COMPILER}" run "${guarded_source}" --backend llvm -- "${mode}"
        RESULT_VARIABLE status
        ERROR_VARIABLE error
    )
    if(status STREQUAL "0" OR NOT error MATCHES "${expected}" OR
       NOT error MATCHES "at main.guarded")
        message(FATAL_ERROR "guarded frame missing on ${mode} (${status}):\n${error}")
    endif()
endforeach()
