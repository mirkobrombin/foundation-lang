# 0042: Values in texts and texts over lines

Status: accepted

## User problem

A text that contains a number needs `std.format`, a conversion for every type, and `+` between the
parts. A help message of ten lines is one long literal with `\n` in it, or ten literals joined with
`+`. Printing a number needs the same conversion.

## Design

An `f` right before the quotes lets a text hold values:

```foundation
const line = f"${name} is ${age + 1}"
```

- `${` starts an expression and `}` ends it, on the same line. Any expression may stand there, also
  one with braces or with another text.
- The value is a `String`, a number, a `bool`, or an enum without payloads, which gives the name of
  its variant. It is read and not moved.
- In such a text `\$` writes the sign. A `$` without `{` after it needs no escape.
- A text without `f` never holds values. `"${name}"` keeps the bytes that it had before.

`"""` opens a text over lines, and `f"""` one that holds values:

```foundation
const Help = """
    usage: copy FROM TO
      -v  say what happens
    """
```

The text starts on the line after the opening mark. The spaces before the closing mark are removed
from every line. Escapes work as in a text on one line, and `"` needs none.

`print` accepts every value that a text can hold, so `print(42)` and `print(Color.Red)` are valid.

Rejected:

```foundation
print(f"a ${}")       // FDN1068
print(f"a ${1 2}")    // FDN1069
print(f"a ${point}")  // FDN2252, point is a struct
print("cost \$5")     // FDN0003, this text has no f
```

## Compatibility

A text that a program already has keeps its meaning. `f` right before a quote was valid only where
a statement ended with a variable `f` and the next one started with a text on the same line,
without a space. The formatter never writes that. `print` keeps the String it took and accepts more
types. The ABI does not change.

## Diagnostics

- `FDN0008`: a value does not end on the line where it starts.
- `FDN0009`: a text over lines starts on the line of its opening mark.
- `FDN0010`: a line of the text starts before the closing mark.
- `FDN1068`: there is no expression between the braces.
- `FDN1069`: something follows the expression.
- `FDN2252`: a text cannot hold a value of this type.
- `FDN2253`: the conversion needs `std.format`, which the target does not have.

## Implementation

The lexer splits a text that holds values into pieces, and the parser joins them. The compiler
loads `std.format` when a program needs a conversion. The backends receive ordinary calls and
joins. The formatter and the editor grammar know both marks.

## Tests

`tests/forms/values-in-texts.fn`, `printed.fn` and `constants.fn` run on every native backend. They
cover nested texts, braces in a value, escapes, enums, and a text without `f` that contains `${`.
The programs in `tests/forms/reject` cover each diagnostic except `FDN2253`.

## Alternatives

- `${` in every text needs no mark, but changes texts that programs already have, such as a shell
  script or a snippet for an editor. A minor release cannot do that.
- A function such as `fprint(...)` covers only printing. A text is also returned, stored, and
  passed to functions that a program defines.
