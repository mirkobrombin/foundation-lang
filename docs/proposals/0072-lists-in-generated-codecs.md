# 0072: Lists in generated JSON codecs

Status: accepted

## User problem

`@serializer.Serializable()` writes the JSON code of a struct. It refused every field that holds a
list, so a type with a list of names needed a codec by hand or a tree of `json.Value`.

## Design

A field may be an `array.Array<T>` when `T` itself is supported: a scalar, a `String`, a `UUID`, an
`Option`, another serializable struct or again a list.

- A list becomes a JSON array, and items keep their order.
- `IgnoreNone` and `IgnoreZero` apply to the field. An empty list is a zero value. Items are always
  written, because leaving one out would move those after it. Fields inside of an item follow the
  policy as usual.
- An error names the place, such as `Places[1].Zip`. A value that is no list gives an error of the
  kind `Custom` with the message `expected a list`. `ErrorKind` gets no new case, so a `match` that
  names all of them still compiles.

Both ways of the codec do the same: the one that reads and writes the text directly, and the one
through `json.Value` that explains errors. `json.Reader` gains `OpenArray` and `NextItem`.

## Compatibility

Types that were refused now compile. Nothing else changes.

## Tests

`tests/cases/accept/serializer-direct.fn` writes and reads lists of texts, structs, optional values,
custom types and lists with every policy, damages each text byte by byte, and compares both ways.

## Alternatives

Maps with text keys are left for later: their order has to be decided first.
