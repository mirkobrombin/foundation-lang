# `std.text`

`std.text` provides allocation-aware operations for immutable UTF-8 `String` values. Byte offsets
are explicit because protocol parsers and file formats address encoded bytes rather than Unicode
scalar positions.

`std.text` is available on every target, including `freestanding`.

```foundation
fn Copy(value String) String
fn ByteLen(value String) u64
fn IsEmpty(value String) bool
fn Contains(value String, part String) bool
fn StartsWith(value String, prefix String) bool
fn EndsWith(value String, suffix String) bool
fn Slice(value String, start u64, end u64) Result<String, RangeError>
fn ByteAt(value String, index u64) Result<u64, RangeError>
fn Find(value String, part String) Option<u64>
fn FindFrom(value String, part String, start u64) Option<u64>
fn Trim(value String) String
fn Cut(value String, separator String) Option<Halves>
fn Lower(value String) String
fn Upper(value String) String
fn Replace(value String, part String, fresh String) String
fn Repeat(value String, count u64) String
fn PadLeft(value String, width u64) String
fn PadRight(value String, width u64) String
fn Compare(left String, right String) i32
fn Equal(left String, right String) bool
fn FindByte(data [u8], start usize, limit usize, wanted u8) usize
fn Part(value String, start usize, end usize) String
fn NewBuilder() own Builder
```

`Slice` uses a half-open byte range and requires both offsets to be UTF-8 code point boundaries.
It returns an owned copy. `ByteAt` intentionally returns an encoded byte from 0 through 255 and
does not claim to return a character. `Find` returns a byte offset.

`FindByte` returns the place of the first byte of a kind from `start` to before `limit`, or `limit`
when there is none. `Part` returns the same text as `Slice` for a program that knows its offsets, and
panics where `Slice` returns an error.

`Trim` drops ASCII white space, and `Lower` and `Upper` change ASCII letters only. `Cut` gives the
text `Before` and `After` the first separator. `Replace` with an empty part changes nothing. The
padding functions add spaces up to a width in bytes. [`std.split`](split.md) makes arrays of parts.

`Compare` orders encoded bytes and normalizes its result to -1, 0, or 1. `Builder` appends valid
Strings and Unicode scalar values without repeated whole-String copies. `Finish` transfers one
owned String and closes the builder. Custom drop releases a builder that was not finished.
