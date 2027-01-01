# `std.json`

`std.json` parses RFC 8259 values into mutable trees or read-only documents. It uses no host JSON library.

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
Parsed objects retain source order. `Object.Set` appends a new field, and `Object.Take`
preserves the order of the fields it leaves behind.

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

## Read-only documents

```foundation
fn ParseDocument(source String) Option<own Document>
fn TakeDocument($source String) Option<own Document>
fn TokenAt(self, index u64) Option<Token>
fn CopyText(self, index u64) Option<String>
```

`ParseDocument` copies the input and validates the whole document, including duplicate object keys.
`TakeDocument` does the same and keeps the text that it gets, so a large one is not in memory twice.
It returns `.None` on invalid input. It accepts up to 128 open containers and up to 536,870,911
input bytes and tokens. Use `Parse` for a mutable tree or a parse error with a byte offset.

Token indexes follow source order, starting at zero. Arrays and objects appear before their
contents, and object keys appear before their values. `Token.Next` points past the token and its
descendants. The next sibling can be read with `TokenAt(token.Next)`. `ByteLen` reports the
decoded UTF-8 length of strings and keys and the original byte length of numbers. It is zero for
other tokens.

`CopyText` returns the decoded text of a string or key, or the original spelling of a number.
The returned string owns its storage and can outlive the document.
