# A contract over more than 255 types: every table keeps the number of its type.
string(REPLACE "," ";" backends "${BACKENDS}")
file(MAKE_DIRECTORY "${WORK}")
set(types "")
set(calls "")
foreach(number RANGE 0 319)
    string(APPEND types "struct S${number} implements Shape {\n    a i64\n    fn Area(self) i64 { self.a * ${number} }\n}\n\n")
    string(APPEND calls "    sum = sum + measure(S${number} { a = 1 })\n")
endforeach()
file(WRITE "${WORK}/many.fn" "contract Shape {
    fn Area(self) i64
    fn Twice(self) i64 { self.Area() * 2 }
}

${types}fn measure(value Shape) i64 { value.Area() + value.Twice() }

fn main() i32 {
    var sum i64 = 0
${calls}    if sum != 153120 return 1
    return 0
}
")
foreach(backend IN LISTS backends)
    execute_process(COMMAND "${COMPILER}" build "${WORK}/many.fn" --backend ${backend} -o "${WORK}/many-${backend}"
        RESULT_VARIABLE status ERROR_VARIABLE errors)
    if(NOT status EQUAL 0)
        message(FATAL_ERROR "${backend}: ${errors}")
    endif()
    execute_process(COMMAND "${WORK}/many-${backend}" RESULT_VARIABLE status ERROR_VARIABLE errors)
    if(NOT status EQUAL 0)
        message(FATAL_ERROR "${backend}: exit ${status}\n${errors}")
    endif()
endforeach()
