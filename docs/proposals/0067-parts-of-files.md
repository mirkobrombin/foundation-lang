# 0067: Read a part of a file

Status: accepted

## User problem

A font, an archive or a database needs a few tables of a large file. `fs.ReadArraySync` reads all
of it. Only the asynchronous `fs.File` moves to a place and reads from there, and a function that is
not a task cannot use it.

## Design

```foundation
fn ReadPartSync(path String, offset u64, length u64) Result<array.Array<u8>, HostError>
```

It reads up to `length` bytes from `offset`. The list is shorter when the file ends before, and
empty when it ends before `offset`. It opens only regular files and does not follow a link at the
end of the path, as `ReadArraySync`.

```foundation
const header = fs.ReadPartSync("font.ttf", 0, 12) else { return .Err(.Missing) }
```

## Compatibility

Only a new name.

## Diagnostics

None.

## Implementation

A new function of the runtime shares the code behind `ReadArraySync`. It moves to
the offset once and reads on from there.

## Tests

The start, the middle, across the end, behind the end, length zero, a file above 4 GB with a hole,
a link, a folder and a missing file.

## Alternatives

- A file that stays open and reads many parts is better for thousands of small reads. It can come
  later and use the same function of the runtime.
