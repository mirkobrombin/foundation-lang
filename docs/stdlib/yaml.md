# `std.yaml`

`std.yaml` reads and writes YAML 1.2 with the types of its core schema.

```foundation
import std.yaml

fn main() i32 {
    const config = yaml.Parse("server:\n  port: 8080\nhosts: [a, b]\n") else reason {
        print(reason)
        return 1
    }
    const port = config.Integer("server.port") else { 80 }
    print(port)

    var out = yaml.NewWriter()
    out.StartMap()
    out.Key("port")
    out.Integer(port)
    out.End()
    const written = out.Finish() else reason {
        print(reason)
        return 1
    }
    print(written)
    0
}
```

`String`, `Integer`, `Float` and `Bool` take a path and give `None` when nothing is there or the value
has another type. An error tells the line and the column. `ParseAll` reads a text with several
documents. `Take` and `TakeAll` keep the text that they get instead of copying it.

To walk a document, start at `Root` or `Find` and read nodes with `Kind`, `Len`, `Item`, `Field`, `Each`
and `EachField`. An alias leads to the value that its anchor names.

`Text` writes a document again without its comments. `NewWriter` writes values one after the other,
and `Finish` refuses what is not complete.
