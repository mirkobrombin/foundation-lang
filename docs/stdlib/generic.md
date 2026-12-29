# `std.generic`

`std.generic` has the contracts that say what a generic function may do with the values of its type
parameter. The compiler knows which types fit, so no type implements them.

```foundation
import std.generic

fn Largest<T generic.Number>(values [T]) Option<T> {
    if len(values) == 0 return .None
    var largest = values[0]
    for value in values {
        if value > largest { largest = value }
    }
    .Some(largest)
}
```

```foundation
contract Equal {}
contract Copy {}
contract Number extends Equal, Copy {}
```

- `Equal`: `==` and `!=` compare the values. Numbers, `bool`, `String` and enums without a payload fit.
- `Copy`: reading a value copies it. Numbers, `bool`, and structs or arrays of them fit.
- `Number`: every type of number, with `<`, `<=`, `>`, `>=`, `+`, `-`, `*` and `/`. Overflow stops the program as it
  does for the number type itself. Remainders, shifts and bit operations need an integer type.
