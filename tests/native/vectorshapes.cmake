# Writes a program that compares every operation of every shape of Vector of the given types with
# loops over lanes.
function(write_vector_shapes target)
    file(STRINGS "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/vectorshape.fn.in" lines)
    set(source "import std.bits\nimport std.simd\n
fn next(&state u64) u64 {
    state = bits.Add(bits.Mul(state, 6364136223846793005), 1442695040888963407)
    state ^ (state >> 29)
}

fn expect(right bool, work String, shape String) void {
    if !right { panic(\"wrong \" + work + \" of \" + shape) }
}

fn magnitude(value i64) u64 {
    const kept = u64.From(value) else { panic(\"negative\") }
    kept
}
")
    foreach(width IN ITEMS 32 64)
        string(APPEND source "
fn truncated${width}(value f${width}) f${width} {
    var whole f${width} = 0.0
    while whole + 1.0 <= value { whole += 1.0 }
    while whole - 1.0 >= value { whole -= 1.0 }
    whole
}
")
    endforeach()
    set(calls "")
    foreach(type IN LISTS ARGN)
        string(SUBSTRING "${type}" 0 1 kind)
        string(SUBSTRING "${type}" 1 -1 width)
        math(EXPR digits "${width} / 4")
        string(REPEAT F ${digits} ones)
        set(kinds int uint small)
        if(type STREQUAL "u64")
            set(kinds int word small)
        endif()
        set(zero 0)
        if(kind STREQUAL "i")
            set(kinds int sign)
        elseif(kind STREQUAL "f")
            set(kinds real)
            set(zero 0.0)
            if(width EQUAL 64)
                list(APPEND kinds double)
            else()
                list(APPEND kinds single)
            endif()
        endif()
        foreach(lanes IN ITEMS 2 4 8 16 32 64)
            math(EXPR room "${lanes} + 1")
            math(EXPR double "${lanes} * 2")
            foreach(line IN LISTS lines)
                if(line MATCHES "^#([a-z]+) (.*)$")
                    set(rest "${CMAKE_MATCH_2}")
                    list(FIND kinds "${CMAKE_MATCH_1}" known)
                    if(known EQUAL -1)
                        continue()
                    endif()
                    set(line "${rest}")
                endif()
                string(REPLACE "#S" "${type}x${lanes}" line "${line}")
                string(REPLACE "#T" "${type}" line "${line}")
                string(REPLACE "#N" "${lanes}" line "${line}")
                string(REPLACE "#B" "${width}" line "${line}")
                string(REPLACE "#A" "0x${ones}" line "${line}")
                string(REPLACE "#P" "${room}" line "${line}")
                string(REPLACE "#D" "${double}" line "${line}")
                string(REPLACE "#0" "${zero}" line "${line}")
                string(APPEND source "${line}\n")
            endforeach()
            string(APPEND calls "        check${type}x${lanes}(&state)\n")
        endforeach()
    endforeach()
    string(APPEND source "
fn main() i32 {
    var state u64 = 88172645463325252
    var round = 0
    while round < 20 {
${calls}        round += 1
    }
    print(\"ok\")
    0
}
")
    file(WRITE "${target}" "${source}")
endfunction()
