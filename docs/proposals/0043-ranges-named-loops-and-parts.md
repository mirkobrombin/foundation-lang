# 0043: Ranges, named loops and parts of a list

Status: accepted

## User problem

Counting needs a variable, a condition, and an increment that `continue` can skip by mistake.
Leaving two loops at once needs a flag. Passing a part of a list to a function needs a copy or
three parameters.

## Design

`for index in first..end` counts from `first` up to `end`, which it does not reach:

```foundation
for index in 0..len(values) { print(values[index]) }
```

Both ends are integers of one type and are evaluated once. The counter is read-only. A range that
ends before it starts runs no iteration.

A loop may have a name. `break` and `continue` may say which loop they mean, and drop what the
loops between own:

```foundation
rows: for row in 0..9 {
    for column in 0..9 {
        if row * column == wanted { break rows }
    }
}
```

`values[first..end]` lends a part of an array, a slice, or a list of `std.array`, directly to a
call or to a loop:

```foundation
print(sum(values[2..5]))
```

It panics unless `first <= end` and `end <= len(values)`. The whole list stays lent until the call
or the loop ends. A part is read-only and cannot be stored, returned, or bound to a name.

Rejected:

```foundation
const range = 0..3             // FDN1051
for index in 0..1.5 {}         // FDN2217
const part = values[1..3]      // FDN2262
for value in values[0..2] { values.Push(value) }  // FDN2073 and FDN2079
```

## Compatibility

`..` was not a token of Language 1, and a name followed by `:` could not start a statement. No
accepted program changes its meaning. The ABI does not change.

## Diagnostics

- `FDN1051`: a range stands outside of a loop and of the brackets of a list.
- `FDN1072`: a loop inside another one has the same name.
- `FDN1073`: no loop around the statement has this name.
- `FDN2216`: a range is given two loop variables, or one that edits.
- `FDN2217`: an end of a range is not an integer.
- `FDN2262`: something other than a call or a loop would keep a part.
- `FDN2263`: a value that is not a list has no parts.

Ownership errors keep their codes: `FDN2013`, `FDN2067`, `FDN2069`, `FDN2073`, `FDN2075`,
`FDN2077`, `FDN2079`, and `FDN2552`.

## Implementation

The parser and the semantic analysis turn a range into the loop that programs wrote by hand. A part
becomes a slice with a lifetime that ends with its call or loop, and `std.sequence` checks the
bounds. No backend has a new instruction.

The language server finds and renames the name of a loop.

## Tests

`tests/forms/ranges.fn`, `labels.fn`, `label-values.fn` and `parts.fn` run on every native backend.
`tests/forms/panic` covers both bounds of a part, and `tests/forms/reject` covers the diagnostics.

## Alternatives

- A range as a value of its own needs a type, a rule for its ownership, and an allocation or a new
  layout for something that nearly every program uses once.
- A part that a variable can keep needs lifetimes in the types of variables. Foundation has one way
  to manage memory, and this would add a second set of rules to it.
