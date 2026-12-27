# `std.uri`

`std.uri` reads, writes and resolves identifiers as RFC 3986 defines them, and handles the
parameters of a query.

```foundation
import std.uri

const base = uri.Parse("https://example.org/a/b?x=1") else { return }
const link = uri.Parse("../c") else { return }
print(base.Resolve(link).Text())
print(uri.Encode("a b/c", .Segment))
```

```foundation
enum Part {
    Segment
    Path
    Parameter
    Fragment
}

struct Query {
    fn Len(self) usize
    fn At(self, name String) Option<String>
    fn Each(self, visit fn(String, String) void) void
    fn Add(&self, name String, value String) void
    fn Set(&self, name String, value String) void
    fn Remove(&self, name String) void
    fn Text(self) String
}

struct Uri {
    Scheme String
    Authority Option<String>
    Path String
    Query Option<String>
    Fragment Option<String>
    fn Copy(self) Uri
    fn Text(self) String
    fn IsWhole(self) bool
    fn User(self) String
    fn Name(self) String
    fn Password(self) String
    fn Host(self) String
    fn Port(self) Option<u64>
    fn Resolve(self, link Uri) Uri
    fn Normal(self) Uri
    fn Equal(self, other Uri) bool
}

fn Encode(value String, part Part) String
fn Decode(value String) Option<String>
fn DecodeBytes(value String) Option<buffer.Buffer>
fn Parse(value String) Result<Uri, String>
fn NewQuery() Query
fn ParseQuery(value String) Query
```

`Authority`, `Query` and `Fragment` tell an absent part from an empty one. `Normal` writes
equivalent identifiers the same way, and `Equal` compares them so.

Choose the `Part` that a text goes into, because each part allows other signs. Do not encode a text
twice. `Decode` returns nothing for a wrong escape or for bytes that are not UTF-8. `Password` gives
what the identifier holds, so do not write such an identifier into a log.
