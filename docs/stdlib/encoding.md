# `std.encoding`

`std.encoding` writes bytes as letters and reads them back.

```foundation
import std.buffer
import std.encoding

const data = buffer.FromText("hello")
print(encoding.Encode(data, .Base32))
const read = encoding.Decode("68656C6c6f", .Base16) else { return }
const word = read.Text() else { return }
print(word)
```

```foundation
enum Alphabet {
    Base16
    Base32
    Base32Hex
    Crockford
    Base58
    Base64
    Base64URL
    Ascii85
    Z85
}

fn Encode(data buffer.Buffer, alphabet Alphabet) String
fn Decode(value String, alphabet Alphabet) Option<buffer.Buffer>
```

`Decode` returns nothing for a letter outside the alphabet, for a length that cannot be, and for a
last letter with bits that belong to no byte. Two texts never give the same bytes that way. Padding
may be missing as a whole. `Z85` needs a multiple of four bytes, and `Encode` returns an empty text
otherwise. `Base58` takes time with the square of the size.
