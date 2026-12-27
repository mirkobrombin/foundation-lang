# `std.cstring`

`std.cstring` copies text to and from the NUL-terminated strings of C.

```foundation
import std.cstring
import std.format

extern c fn lengthNative(value *const u8) usize as strlen

const name = cstring.New("Ada")
// SAFETY: lifetime: the copy lives until the end of the function.
unsafe { print(format.Usize(lengthNative(name.Pointer()))) }
```

```foundation
struct CString {
    fn Pointer(self) *const u8
}

fn New(value String) CString
fn NewOrNull(value String) CString
fn Read(pointer *const u8) String
fn Take(pointer *u8) String
```

The pointer is valid while its `CString` lives, so keep it in a constant and not in a temporary.
`NewOrNull` gives a null pointer for an empty text. `Read` copies a string that C keeps, and `Take`
copies one that the caller owns and releases it with `free`. Both give an empty text for null and
for bytes that are not UTF-8. C sees a text that contains a zero byte only up to that byte.
