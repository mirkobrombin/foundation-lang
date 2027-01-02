# A build shares a large program among copies of itself. The program has to be the one that a
# build on a single processor makes, and the next build has to find all of its functions.
if(NOT COMPILER OR NOT CC OR NOT WORK OR NOT RUNTIME)
    message(FATAL_ERROR "native helper assertion requires COMPILER, CC, RUNTIME and WORK")
endif()

file(REMOVE_RECURSE "${WORK}")
file(MAKE_DIRECTORY "${WORK}")
set(source [=[
struct Word {
    text String

    fn count(&self) u64 { u64.From(len(self.text)) + 1 }

    fn drop(&self) void { self.text = "" }
}
]=])
set(calls "")
foreach(i RANGE 1 400)
    math(EXPR next "${i} + 1")
    string(APPEND source "
fn step${i}(seed u64, limit u64) u64 {
    var words = Word { text = \"w${i}\" }
    var sum = seed
    var i u64 = 0
    while i < limit {
        if sum % ${next} == 0 { sum = sum / 2 + words.count() } else { sum = sum * 3 % 1000003 + i }
        i += 1
    }
    if limit > 3 { sum += step${next}(sum % 7919, limit - 1) }
    sum % 1000003
}
")
    math(EXPR tenth "${i} % 10")
    if(tenth EQUAL 0)
        string(APPEND calls "    sum += step${i}(sum % 977, 9)\n")
    endif()
endforeach()
string(APPEND source "
fn step401(seed u64, limit u64) u64 { seed + limit }

fn main() i32 {
    var sum u64 = 1
${calls}    if sum % 2 == 0 { 20 } else { 21 }
}
")
file(WRITE "${WORK}/shared.fn" "${source}")
set(build "${CMAKE_COMMAND}" -E env "FOUNDATION_C_RUNTIME_ARCHIVE=${RUNTIME}"
    "FOUNDATION_C_COMPILER=${CC}" "FOUNDATION_CLANG=/nonexistent-clang"
    "FOUNDATION_BUILD_TIMINGS=1" "${COMPILER}" build shared.fn --backend forge)
find_program(TASKSET taskset)

function(build_program name)
    execute_process(COMMAND ${ARGN} WORKING_DIRECTORY "${WORK}"
        RESULT_VARIABLE status ERROR_VARIABLE trace OUTPUT_QUIET TIMEOUT 120)
    if(NOT status EQUAL 0)
        message(FATAL_ERROR "build of ${name}: ${status}: ${trace}")
    endif()
    string(REGEX MATCH "native cache hits ([0-9]+) misses ([0-9]+)" found "${trace}")
    set(hits "${CMAKE_MATCH_1}" PARENT_SCOPE)
    set(misses "${CMAKE_MATCH_2}" PARENT_SCOPE)
endfunction()

build_program(shared ${build} --incremental-cache shared-cache -o shared)
set(shared_hits "${hits}")
execute_process(COMMAND "${WORK}/shared" RESULT_VARIABLE answer TIMEOUT 30)
if(NOT answer EQUAL 20 AND NOT answer EQUAL 21)
    message(FATAL_ERROR "the shared program ended with ${answer}")
endif()
if(TASKSET)
    build_program(alone "${TASKSET}" -c 0 ${build} --incremental-cache alone-cache -o alone)
    if(NOT hits EQUAL 0 OR misses LESS 300)
        message(FATAL_ERROR "a build on one processor: hits ${hits} misses ${misses}")
    endif()
    cmake_host_system_information(RESULT processors QUERY NUMBER_OF_LOGICAL_CORES)
    if(processors GREATER 1 AND shared_hits LESS 300)
        message(FATAL_ERROR "the copies made ${shared_hits} functions")
    endif()
    file(SHA256 "${WORK}/shared" shared)
    file(SHA256 "${WORK}/alone" alone)
    if(NOT shared STREQUAL alone)
        message(FATAL_ERROR "a shared build made another program")
    endif()
endif()
# A whole result would hide the functions.
file(REMOVE_RECURSE "${WORK}/shared-cache/result-v1")
build_program(next ${build} --incremental-cache shared-cache -o next)
if(NOT misses EQUAL 0)
    message(FATAL_ERROR "the next build missed ${misses} functions")
endif()
file(REMOVE_RECURSE "${WORK}")
