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

fn CharacterEnds(value String) array.Array<u64>
fn WordEnds(value String) array.Array<u64>
fn LineEnds(value String) array.Array<LineEnd>
fn GoesLeft(value String) bool
fn ReadDirections(value String, base Direction) Directions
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

## Parts of a text

What a reader calls one character can be several code points: a letter with its marks, a flag, or a
family of emoji. `CharacterEnds` gives the byte offset after each of them, and `WordEnds` the offset
after each word and after each run of spaces or signs between words. Both follow Unicode Standard
Annex 29.

```foundation
var from u64 = 0
for end in unicode.CharacterEnds("é👍🏽") {
    print(format.U64(end - from))
    from = end
}
```

This prints 3 and 8.

`LineEnds` gives the places where a text can go on in a new line, by Annex 14. `Must` is true after a
line break and at the end of the text. Thai, Lao, Khmer and Burmese put no space between words, and
their words need a dictionary, which this package does not have. A line of them can end only at a
space or a sign.

## Texts that go to the left

`GoesLeft` says whether a text has letters that go to the left, as those of Arabic and Hebrew. A text
without any shows its letters in the order of its bytes.

`ReadDirections` reads a text by Annex 9. `Line` then gives the parts of one line from the left to the
right of the screen. A part with `RightToLeft` has its first letter on its right side.

```foundation
const read = unicode.ReadDirections(value, .FromText)
for span in read.Line(0, text.ByteLen(value)) { draw(span.Start, span.End, span.RightToLeft) }
```

With `.FromText` the first strong letter of each paragraph says where it starts. `FromRight` gives
that for the paragraph with an offset. `.LeftToRight` and `.RightToLeft` decide it for all of them.

The tables come from the Unicode Character Database, under the license in
`std/unicode/LICENSE-UNICODE.txt`.
