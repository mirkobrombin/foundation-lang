# `std.split`

`std.split` cuts a text into an array of parts and joins parts again.

```foundation
import std.split

for word in split.Fields("one  two\tthree") { print(word) }
print(split.Join(split.Split("a,b,c", ","), " and "))
```

```foundation
fn Split(value String, separator String) array.Array<String>
fn Fields(value String) array.Array<String>
fn Lines(value String) array.Array<String>
fn Join(parts [String], separator String) String
fn Cuts(value String, separator String) array.Array<Part>
fn Piece(value String, part Part) String
```

`Split` keeps empty parts, so a text without the separator gives one part. `Fields` splits at every
run of ASCII white space and gives no empty part. `Lines` leaves out the line feeds, and a line feed
at the end does not start another line.

`Cuts` finds the same parts as `Split` and copies none of them: a `Part` holds the `Start` and the
`End` of one, in bytes. `Piece` makes the text of a part, and `parse.I64Part` reads a number where it
stands. Use them for a line of which only a few columns are needed.

```foundation
const columns = split.Cuts(line, ",")
const name = split.Piece(line, columns[0])
const count = parse.I64Part(line, columns[3].Start, columns[3].End) else { 0 }
```
