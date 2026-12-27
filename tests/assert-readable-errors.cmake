# Mistakes that used to stop the compiler get an error at their place.
file(MAKE_DIRECTORY "${WORK}")

function(assert_error name code source)
    file(WRITE "${WORK}/${name}.fn" "${source}")
    execute_process(COMMAND "${COMPILER}" check "${WORK}/${name}.fn"
        RESULT_VARIABLE status ERROR_VARIABLE errors)
    if(NOT status EQUAL 1 OR NOT errors MATCHES "error.${code}" OR errors MATCHES "panic")
        message(FATAL_ERROR "${name}: expected ${code}, got ${status}\n${errors}")
    endif()
endfunction()

assert_error(text-of-a-variable FDN2010 "extern c fn length(text *const u8) usize as strlen

fn size(name String) usize {
    // SAFETY: The name lives as long as the call.
    unsafe { return length(cString(name)) }
}

fn main() i32 { 0 }
")

# The excerpt of a long line is cut between two letters, wherever the cut falls.
string(REPEAT "è" 61 before)
string(REPEAT "à" 70 after)
foreach(lead IN ITEMS "" "a")
    assert_error("accents${lead}" FDN2009
        "fn main() i32 {\n    print(\"${lead}${before}\" + missing(\"${after}\"))\n    0\n}\n")
endforeach()
