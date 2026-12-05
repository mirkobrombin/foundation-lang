# `std.json`

`std.json` parses RFC 8259 values in Foundation source. It does not call a host JSON library.

`std.json` is available on every target, including `freestanding`.

```foundation
fn Parse(source String) Result<Value, Error>
fn ParseWithOptions(source String, options ParseOptions) Result<Value, Error>
fn DefaultParseOptions() ParseOptions
fn Stringify($value Value) Result<String, WriteError>
fn StringifyWithOptions($value Value, options StringifyOptions) Result<String, WriteError>
fn DefaultStringifyOptions() StringifyOptions
```

`Value` has `Null`, `Bool`, `Number`, `Text`, `Array`, and `Object` variants. Numbers retain their
validated source spelling so parsing does not lose precision. `Array.PopFront` and `Object.Take`
transfer owned values without copying the remaining tree. `Object.PopFront` removes the first
remaining field and returns both its owned `Key` and `Value` as an `ObjectEntry`.

The parser validates escapes, UTF-16 surrogate pairs, number grammar, trailing input, duplicate
object keys, and nesting depth. `Error` reports an `ErrorKind` and byte offset. Input is borrowed
for the parse; every String stored in the result is an owned copy.

`Stringify` consumes its tree, validates retained number spellings, escapes control bytes and JSON
syntax characters, sorts object keys lexically, and enforces the same nesting limit.

`ParseOptions.MaxDepth` and `StringifyOptions.MaxDepth` bound how many containers may enclose a
value; the root value encloses none. A value nested deeper fails with `DepthLimit`. `Parse` and
`Stringify` use 128. Parsing, writing, and releasing a tree use explicit work lists rather than
recursion, so the stack does not grow with nesting depth or container length and a larger limit
only costs heap.
`Array.Add`, `Object.Set`, `NewArray`, and `NewObject` build owned trees without a host JSON library.
`Object.Set` rejects duplicate keys.
