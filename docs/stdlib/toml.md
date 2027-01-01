# `std.toml`

`std.toml` reads TOML 1.0 and changes it in place. What a change does not touch stays as it is
written, comments included.

```foundation
import std.toml

fn main() i32 {
    const read = toml.Parse("name = \"api\" # the service\n[server]\nport = 8080\n") else reason {
        print(reason)
        return 1
    }
    var config = read
    const port = config.Integer("server.port") else { 80 }
    print(port)
    config.SetInteger("server.port", port + 1) else reason {
        print(reason)
        return 1
    }
    print(config.Text())
    0
}
```

`String`, `Integer`, `Float` and `Bool` take a path and give `None` when nothing is there or the value
has another type. `Parse` copies the text, and `Take` keeps the one that it gets. An error tells the
line and the column.

To walk a document, start at `Root` or `Find` and read nodes with `Kind`, `Key`, `Len`, `Each`, `Field`
and `Item`. `AsStamp` gives a date with its offset as a `std.date` stamp, and `AsLocal` one without.

`New` makes an empty document. `Set` takes a value as TOML writes it, `SetString`, `SetInteger` and
`SetBool` write it for you, and `Remove` takes a key or a table out. A change that would leave a text
that is not TOML is refused, and the document stays as it was.
