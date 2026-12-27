# Common errors

What each code usually wants. The compiler's message has the names and the place.

| Code | Cause | Write |
| --- | --- | --- |
| FDN0001 | A character that Foundation does not have, such as `;` or `?` | End a statement with its line. Use `const value = result else { ... }` |
| FDN1001 | Something at the top level that is no declaration | `import`, `const` in a function, `fn`, `struct`, `enum`, `contract`, `methods` |
| FDN1007 | `->` or `:` before a result type | `fn name() i32 { ... }` |
| FDN1008 | A block is missing, often after `else if` | `else { if ... { ... } }`, or `match` |
| FDN1018 | A reserved word as a name | Another name |
| FDN1019 | `:` after the name of a binding | `const count u64 = 1` |
| FDN1023 | No expression starts here, such as `a++` or `a as i32` | `a += 1`, `i32.From(a)` |
| FDN1026 | A comma behind the last parameter | Remove it |
| FDN1028 | `:` after the name of a parameter | `fn name(count u64)` |
| FDN1034 | A comma between struct fields | One field on each line |
| FDN1038 | A comma in a struct literal | `Point { x = 1 y = 2 }` |
| FDN1039 | `:` in a struct literal | `x = 1` |
| FDN1051 | `0..10` | `while i < 10 { ... i += 1 }` |
| FDN1059 | `=>` in a match | `Some(value): value` |
| FDN1062 | `:` in a type parameter | `<T Shape>` |
| FDN1184 | `let` | `const`, or `var` for a binding that changes |
| FDN2004 | An unknown name, often a missing import | `import std.format` |
| FDN2009 | An unknown function | `print`, or the name of its package before it |
| FDN2011 | A value of another type | `format.U64(n)` for text, `u64.From(n)` for a number, `text.Copy(s)` to keep a loan |
| FDN2013 | An assignment to a `const` | `var` |
| FDN2050 | A method on a value without methods, often a fixed array | `std.array` for a list that grows |
| FDN2073 | A place that is edited is also read or lent | Read it into a `const` on the line before |
| FDN2075 | A place that is lent is edited or replaced | End the loan first |
| FDN2078 | A field with an owner moves out of its struct | `const Name { first second } = value`, or copy the field |
| FDN2083 | An element with an owner moves out of a list | `text.Copy(list[i])`, `list.Remove(i)` |
| FDN2120 | A closure uses a name that is not in its list | `fn(n i64) void capture(&total) { ... }` |
| FDN2163 | `spawn` on a function, or a task called without it | `task work() u64`, `const handle = spawn work()`, `$handle.wait()` |
| FDN2192 | An edit parameter without its mark | `f(&value)` |
| FDN2193 | A transfer parameter without its mark | `f($value)` |
| FDN2251 | A type does not implement the contract of a type parameter | `struct Square implements Shape` |
| FDN3009 | A package does not export this name | `foundationc guide std.format` lists the names |
