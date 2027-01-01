---
name: foundation
description: Write, check, test and verify Foundation programs. Use before writing or changing any .fn file, a foundation.package manifest, or code that calls the standard library.
---

# Writing Foundation

Foundation reads like several other languages and is none of them. Write the forms below, then let
the compiler correct the rest: its errors say what to write.

## The loop

```sh
foundationc check .              # or one file: foundationc check main.fn
foundationc format --write FILE
foundationc lint .
foundationc test .
foundationc run main.fn
```

Fix the first error, then check again. Nothing is done until `check` and `test` pass.

Look names up, do not guess them. All of this works offline and is about the installed version:

```sh
foundationc guide std            # the modules of the standard library
foundationc guide std.array      # every signature of one module
foundationc guide errors         # what the common error codes want
foundationc guide FDN2073        # one code
foundationc guide words          # an example: words, errors, ownership, shapes, tasks
foundationc guide language tasks # a chapter of the language reference
foundationc guide verification   # requires, ensures and proofs of language 2
```

## Write this

| Write | Not |
| --- | --- |
| `fn add(a i64, b i64) i64 { a + b }` | `fn add(a: i64, b: i64) -> i64` |
| `const a = 1`, `var b u64 = 0` | `let a = 1`, `let mut b: u64 = 0` |
| `Point { x = 1 y = 2 }` | `Point { x: 1, y: 2 }` |
| struct fields on their own lines, `x i64` | `x: i64,` |
| `if a { ... } else if b { ... } else { ... }` | `elif`, `elsif` |
| `if a < 0 return 0` | `if a < 0 a = 0`: without braces only return, break and continue |
| `const m = if a > b { a } else { b }` | `a > b ? a : b` |
| `Some(value): value` in a `match` | `Some(value) => value` |
| `const v = f()?`, or `const v = f() else { return 1 }` | `f().unwrap()` |
| `if const v = f() { ... } else { ... }` | `if let Some(v) = f()` |
| `200 \| 204: "ok"` and `_:` in a `match` on a number or a text | `case 200, 204:` |
| `spot with { x = 9 }` | `Spot { x: 9, ..spot }` |
| `u64.From(value)` | `value as u64` |
| `i += 1` | `i++` |
| `for i in 0..n { ... }` | `for (i = 0; i < n; i++)`, `0..=n` |
| `sum(items[2..5])`: a part goes to a call or a loop | `const part = items[2..5]` |
| `for item in items { ... }` | `items.iter()`, `items.forEach(...)` |
| `print(f"n ${n}")`, `print(n)` | `println!("{}", n)` |
| `const Limit = 40` outside of the functions | `static`, `#define` |
| `Name` for what a package exports, `name` for the rest | `pub fn name` |
| `fn larger<T Shape>(a T, b T)` | `<T: Shape>` |
| `struct Square implements Shape` | matching methods alone |
| `fn(n i64) void capture(&total) { total += n }` | a closure without its list of captures |
| `Option<T>` with `.Some(v)` and `.None` | `null` |

A line ends a statement, there is no `;`. The last expression of a block is its value.

These words cannot be names: `action`, `capture`, `channel`, `edit`, `new`, `own`, `package`,
`spawn`, `task`, `view`.

## Values, loans and transfers

Every value has one owner. The marks are the same in the declaration and at the call.

| Parameter | Call | Meaning |
| --- | --- | --- |
| `value T` | `f(value)` | reads the value |
| `&value T` | `f(&value)` | edits the value of the caller |
| `$value T` | `f($value)` | takes the value, which is gone for the caller |

- A receiver is `self`, `&self` or `$self`, and the call is `value.Method()` for the first two.
- A loan cannot be returned or stored. Return a copy: `text.Copy(name)`.
- An element with an owner inside does not move out of a list. Copy it, or use `Remove` or `Pop`.
- A place that is edited cannot be read in the same call or update. Read it first:

  ```foundation
  fn addInterest(&balance i64, percent i64) void {
      const interest = balance * percent / 100
      balance += interest
  }
  ```

- `Result` and other results have to be used. Write `discard f()` to drop one.

## Numbers

Integer arithmetic, indexes and divisions are checked and panic when they fail. `From` between
integer types that do not fit gives a `Result`. Indexes and `len` are `usize`, `std.text` counts
with `u64`. The first literal decides the type: write `var total u64 = 0`.

## Lists, maps and text

```foundation
import std.array
import std.map
import std.text

fn main() i32 {
    var names = array.New<String>()
    names.Push("ada")
    names.Push("bob")
    var ages = map.NewText<u64>()
    for name in names { discard ages.Set(text.Copy(name), text.ByteLen(name)) }
    if names.Len() != 2 return 1
    const age = ages.Get("ada", fn(n u64) u64 { n }) else { 0 }
    print(f"${names[0]} ${age}")
    0
}
```

`[1, 2, 3]` has a fixed length, `[value; 100]` repeats one value, and `std.array` grows. A
parameter `values [T]` takes any of them.

## Failures

```foundation
import std.parse

fn half(source String) Result<i64, String> {
    const value = parse.I64(source) else { return .Err("not a number") }
    if value % 2 != 0 return .Err("odd")
    .Ok(value / 2)
}

fn main() i32 {
    match half("84") {
        Ok(value): print(value)
        Err(problem): print(problem)
    }
    0
}
```

## Before writing a parser, a client or a format

Look in `foundationc guide std` first: JSON, TOML, YAML, CSV and command lines are there. Then look in the registry: `reference_search` of the MCP server, or
`foundation registry search regex`. The result gives the line for `foundation.package`.

## Never

- Never use `unsafe` to get past an error. Where it is needed, the line above says why it holds:
  `// SAFETY: bounds: ...`.
- Never weaken a contract, lower the FCS profile or change `language` to make a check pass.
- Never report code as working without the output of `check` and `test`.
