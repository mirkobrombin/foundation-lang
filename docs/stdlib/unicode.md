# `std.unicode`

`std.unicode` reads the characters of a text, classifies them under Unicode 17.0, and quotes text.

```foundation
struct Rune {
    Code u64
    Width u64
    Valid bool
}

fn At(value String, offset u64) Rune
fn FromCode(code u64) String
fn IsLetter(code u64) bool
fn IsDigit(code u64) bool
fn IsNumber(code u64) bool
fn IsAlphanumeric(code u64) bool
fn IsSpace(code u64) bool
fn IsControl(code u64) bool
fn IsPrintable(code u64) bool
fn Trim(value String) String
fn Quote(value String) String
fn QuoteAt(value String, offset u64) String
fn QuoteJSON(value String) String
fn FromBytes(data bytes.Bytes, runs bool) String
```

`At` takes a byte offset. Add `Width` to it to reach the next character. Inside a character the
result is U+FFFD with a width of 1 and `Valid` is false, and past the end the width is 0.

`IsDigit` accepts the decimal digits of any script. `IsNumber` also accepts numerals and fractions.
`Trim` drops the white space of any script, while `text.Trim` drops ASCII white space only.

`Quote` writes a text between double quotes and escapes what does not show, to name a value in a
message. `QuoteJSON` writes a JSON string and also escapes `<`, `>` and `&`, so the result can go
inside a web page.

`FromBytes` makes text of bytes that may not be valid UTF-8. Each wrong byte becomes U+FFFD, or each
run of them when `runs` is true.
