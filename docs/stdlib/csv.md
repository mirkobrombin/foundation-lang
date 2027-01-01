# `std.csv`

`std.csv` reads and writes comma-separated values in the same way as `encoding/csv` of Go.

```foundation
import std.csv

fn main() i32 {
    const records = csv.Parse("name,age\nada,36\n", csv.Options {}) else problem {
        print(problem.Text())
        return 1
    }
    const header = csv.NewHeader(records[0])
    const age = header.Field(records[1], "age") else { "" }
    print(age)
    print(csv.Line(records[1], csv.Options { Separator = 59 }))
    0
}
```

A record is an `array.Array<String>`. `Line` writes one with its line end and quotes a field only when
it has to.

For data that arrives in parts, `NewReader` makes a `Reader`. Give it each part with `Feed`, tell the
end with `End`, and take the records with `Next`, which gives `None` while a record is not complete.

`Options` sets the code of the separator and of the sign that starts a comment, drops blanks before a
field with `TrimLeading`, and lets records differ in length with `AnyCount`. A `Problem` has the line, the
column and a `Text`.
