# 0065: Texts as lists of bytes

Status: accepted

## User problem

A program that looks at every byte of a text calls `text.ByteAt`, which gives a `Result` for each
one. That takes 4 to 9 times as long as the same loop over a list. Copying the text into a list
first costs memory. A list of bytes becomes a text only through `std.bytes` and `unsafe`.

## Design

A read parameter of type `[u8]` accepts a `String`. The function sees the UTF-8 bytes of the text
and copies nothing:

```foundation
fn spaces(data [u8]) usize {
    var count usize = 0
    for one in data { if one == 32 { count += 1 } }
    count
}

fn main() i32 {
    print(spaces("one two three"))
    0
}
```

The loan ends with the call, as for every other list. An edit parameter `&[u8]` does not accept a
text, because its bytes would no longer have to be UTF-8.

`text.FromBytes(data [u8]) Option<String>` makes a text with a copy of the bytes. It gives `.None`
when they are not valid UTF-8.

## Cases that can confuse

- **How long the loan lasts.** Only for the call, as for a list. The function cannot return the
  bytes, keep them in a struct or give them to a task. A closure cannot capture them. While the
  function runs, the text cannot change: `add(&name, name)` is a conflicting loan (FDN2073).
- **Short texts.** Up to 23 bytes lie inside the variable, so the address of the bytes is an address
  in the variable. The caller keeps the variable in place until the call ends, also when a backend
  has it in registers. A text that is only a result, as in `spaces(first + second)`, gets a place of
  its own, and the caller drops it after the call.
- **Two functions with one name.** A package has one function for each name, so `[u8]` and `String`
  never compete. For a method of a contract the type has to match as before: a method that takes
  `String` does not satisfy one that takes `[u8]`.
- **Values that are functions.** `fn([u8]) usize` and `fn(String) usize` stay different types. Only
  the argument of a call is lent as bytes, and the function itself is never adapted.
- **Generic functions.** A text never decides a type. `Append<T generic.Copy>(&to Array<T>, values [T])` takes a text when another
  argument has already made `T` a `u8`. With the text alone, as in `CopyOf(name)`, the call is an
  error that asks for the type: `CopyOf<u8>(name)`. Without this rule a text that reaches a generic
  function by mistake would be sorted or counted as bytes and not reported.
- **`[i8]` and other elements.** They do not accept a text.
- **Reading a byte.** `value[i]`, `len(value)` and `for one in value` keep the meaning that they have
  for a text today. Inside the function the parameter is a list, so there they mean bytes.

## Compatibility

Programs that compile today keep their meaning. Calls that were errors now compile. The C ABI and
the interfaces of shared packages do not change.

## Diagnostics

A text for an edit parameter `&[u8]` stays FDN2011.

## Implementation

The checker accepts the loan where it already accepts an `Array<u8>`, and makes one kind of loan in
the program that every backend reads. The address comes from the same helper of the runtime that lends
a text to C:

- C and LLVM write the address and the length to the pair that a slice already is.
- Forge does the same. The variable needs a place in memory from the loan to the end of the call, as
  when its address is taken.
- JavaScript encodes the text to an array of bytes, which is a copy. The function cannot change it, so
  no program sees a difference.

The language server shows the parameter as `[u8]`. Completion offers a text where bytes are expected,
after the lists of bytes, and the hover of the argument says that it is lent as bytes.

## Tests

Short, long, empty and constant texts reach functions of the same package, of another package, of a
shared library and through function values, on every backend. Texts of 0, 1, 22, 23 and 24 bytes check
the change of place, and a text that a call returns checks the drop. Rejected: a task, a returned
loan, an edit parameter, a change of the text during the call, `[i8]`, and a generic call that has only
the text. The language server has a test for completion, hover and the diagnostics.

## Alternatives

- `value[i]` on a text reads as a character to many people, and it would be a byte.
- A function that returns the bytes as a list has to lend them past its end, which no function can.
