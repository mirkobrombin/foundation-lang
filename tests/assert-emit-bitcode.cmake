if(NOT COMPILER OR NOT CC OR NOT WORK)
    message(FATAL_ERROR "bitcode assertion requires COMPILER, CC and WORK")
endif()
file(MAKE_DIRECTORY "${WORK}")
set(cases "${CMAKE_CURRENT_LIST_DIR}/bitcode")
set(bitcode "${CC}" -w -O0 -Xclang -disable-O0-optnone -c -emit-llvm)

function(check_success)
    execute_process(COMMAND ${ARGN} WORKING_DIRECTORY "${WORK}"
        RESULT_VARIABLE status OUTPUT_VARIABLE output ERROR_VARIABLE errors TIMEOUT 60)
    if(NOT status EQUAL 0 OR errors)
        message(FATAL_ERROR "${ARGN}: got ${status}: ${errors}")
    endif()
    set(output "${output}" PARENT_SCOPE)
endfunction()

# The same bitcode through both compilers makes programs with the same output.
function(check_program name)
    set(source "${cases}/${name}.c")
    if(EXISTS "${cases}/${name}.ll")
        set(source "${cases}/${name}.ll")
    endif()
    check_success(${bitcode} ${ARGN} "${source}" -o "${name}.bc")
    check_success("${CC}" -w -O0 "${name}.bc" -o expected -pthread -lm)
    check_success("${COMPILER}" emit-native "${name}.bc" -o "${name}.o")
    check_success("${CC}" "${name}.o" -o actual -pthread -lm)
    check_success("${WORK}/expected")
    set(expected "${output}")
    check_success("${WORK}/actual")
    if(expected STREQUAL "" OR NOT output STREQUAL expected)
        message(FATAL_ERROR "${name} ${ARGN}: expected\n${expected}\ngot\n${output}")
    endif()
endfunction()

foreach(name values calls numbers jumps sections widths merges strides updates turned behind leaving long last counts
        recall highest handover shifts inplace bytes choices late answers globals labels kinds assembly bodies narrow
        unions zones products lower apart folded far reached)
    check_program(${name})
    # What a compiler gives its optimizer. The functions can go into their callers here.
    check_program(${name} -O2 -Xclang -disable-llvm-passes)
endforeach()
# Optimized bitcode keeps its numbers in merges instead of variables.
foreach(level 1 2)
    foreach(name values jumps sections merges strides updates long last recall highest handover shifts inplace counts
            bytes choices late answers globals labels kinds assembly narrow unions zones products lower apart
            folded far reached)
        check_program(${name} -O${level} -fno-vectorize -fno-slp-vectorize)
    endforeach()
endforeach()
check_program(jumps)

# What the reader does not know stops the compilation, and no object is left.
function(check_refusal name reason source)
    file(WRITE "${WORK}/${name}.c" "${source}\n")
    check_success(${bitcode} ${ARGN} "${name}.c" -o "${name}.bc")
    file(REMOVE "${WORK}/${name}.o")
    execute_process(COMMAND "${COMPILER}" emit-native "${name}.bc" -o "${name}.o"
        WORKING_DIRECTORY "${WORK}" RESULT_VARIABLE status ERROR_VARIABLE errors TIMEOUT 30)
    string(FIND "${errors}" "${reason}" at)
    if(NOT status EQUAL 1 OR at EQUAL -1 OR EXISTS "${WORK}/${name}.o")
        message(FATAL_ERROR "${name}: expected a refusal with '${reason}', got ${status}: ${errors}")
    endif()
endfunction()

check_refusal(statement "the function main needs assembly that this compiler does not know"
    "int main(void) { __asm__(\"hlt\"); return 0; }")
check_refusal(vector "the function twice needs operations on vectors"
    "typedef int four __attribute__((vector_size(16)));
     int twice(int n) { four a = {n, 2, 3, 4}; a += a; return a[2]; }")
check_refusal(quad "a float of another size than 32, 64 and 80 bits"
    "int whole(__float128 a) { return (int)(a * a); }")
check_refusal(target "the file is for another system than Linux on x86-64"
    "int main(void) { return 0; }" --target=aarch64-unknown-linux-gnu)

file(WRITE "${WORK}/text.bc" "hello\n")
file(WRITE "${WORK}/text.ll" "")
foreach(row "text.bc|1|the file holds no bitcode of LLVM" "text.ll|2|turn the text into it with llvm-as")
    string(REPLACE "|" ";" row "${row}")
    list(GET row 0 input)
    list(GET row 1 expected)
    list(GET row 2 reason)
    execute_process(COMMAND "${COMPILER}" emit-native "${input}" -o text.o
        WORKING_DIRECTORY "${WORK}" RESULT_VARIABLE status ERROR_VARIABLE errors TIMEOUT 30)
    string(FIND "${errors}" "${reason}" at)
    if(NOT status EQUAL expected OR at EQUAL -1)
        message(FATAL_ERROR "${input}: expected ${expected} and '${reason}', got ${status}: ${errors}")
    endif()
endforeach()

# In this file a function jumps to its first block, which no compiler writes: entry.ll without the
# check of llvm-as.
execute_process(COMMAND "${COMPILER}" emit-native "${cases}/entry.bc" -o "${WORK}/entry.o"
    RESULT_VARIABLE status ERROR_VARIABLE errors TIMEOUT 30)
if(NOT status EQUAL 1 OR NOT errors MATCHES "the function again is damaged")
    message(FATAL_ERROR "a jump to the first block gave ${status}: ${errors}")
endif()

# A damaged file is refused at every length and never read past its end.
file(SIZE "${WORK}/jumps.bc" size)
foreach(part RANGE 1 23)
    math(EXPR length "${size} * ${part} / 24 / 4 * 4")
    execute_process(COMMAND head -c ${length} jumps.bc OUTPUT_FILE "${WORK}/part.bc"
        WORKING_DIRECTORY "${WORK}")
    execute_process(COMMAND "${COMPILER}" emit-native part.bc -o part.o
        WORKING_DIRECTORY "${WORK}" RESULT_VARIABLE status ERROR_VARIABLE errors TIMEOUT 30)
    if(NOT status EQUAL 1 OR NOT errors MATCHES "cannot compile")
        message(FATAL_ERROR "a file of ${length} bytes gave ${status}: ${errors}")
    endif()
endforeach()
