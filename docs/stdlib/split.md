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
```

`Split` keeps empty parts, so a text without the separator gives one part. `Fields` splits at every
run of ASCII white space and gives no empty part. `Lines` leaves out the line feeds, and a line feed
at the end does not start another line.
