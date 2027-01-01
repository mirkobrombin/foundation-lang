# 0069: Work on bytes without copies

Status: accepted

## User problem

A server reads the head of a request line by line, and each line is a task and a text of its own. A
program that needs two columns of a line cuts all of them. A page made in an array is copied once
more to become `bytes.Bytes`. In each case the program pays for texts that it never uses.

## Design

New names in the standard library:

```foundation
// std.net
task ReadLines(
    reader own TcpReader,
    limit u64,
    most u64,
    deadline Option<Deadline>
) ReadLinesOutcome
fn LineAt(lines [u8], start usize) Line
fn WriteReady(&self, value [u8]) usize                  // a method of TcpWriter

// std.split and std.parse
fn Cuts(value String, separator String) array.Array<Part>
fn Piece(value String, part Part) String
fn I64Part(value String, start u64, end u64) Result<i64, IntegerError>

// std.text and std.bits
fn FindByte(data [u8], start usize, limit usize, wanted u8) usize
fn Part(value String, start usize, end usize) String
fn HashPart(data [u8], from u64, to u64) u64

// std.bytes and std.array
fn FromArray($values array.Array<u8>) own Bytes
fn AppendTo(self, &to array.Array<u8>) Result<void, Error>   // a method of Bytes
fn AppendRaw<T generic.Copy>(&to Array<T>, source *const T, count usize) void
fn Detach<T>($values Array<T>) Loose<T>
```

`json.TakeDocument($source String)` reads a document as `ParseDocument` does and keeps the text that it
gets instead of a copy.

`json.Writer` gets `Label` for a key that is JSON already, and `F64` and `F32`, which return false for
a number that JSON has no text for.

A web server keeps a connection open for more than one request. The contracts of its transport get
three methods: `ServerReader.ReadLines`, `ServerReader.HasDeadlines` and `ServerWriter.WriteReady`.

## Compatibility

Only new names in the standard library. No function of `foundation.web` takes a transport from a
program, so nobody outside of the package implements those contracts.

## Diagnostics

None. A range outside of the data panics in `FindByte`, `Part` and `HashPart`. The functions that
return a `Result` report it there.

## Implementation

All of them are written in Foundation, except `WriteReady`, the read behind `ReadLines` and the hand
over of a block to `Bytes`, which are functions of the runtime. JavaScript lends the bytes of a text
to a `[u8]` parameter too, and reads numbers from bytes.

## Tests

`byte-tools.fn` looks for a byte at every place of lists of up to 49 bytes, hashes the same bytes at
different places, and cuts lines. `lent-texts.fn` reads JSON documents with short and long texts. The
tests of the web server send requests one by one, many on one connection and in pieces.

## Alternatives

- A text that points into another one needs no copy at all. It needs a rule for how long it may live,
  which is a change of the language.
- A `ReadLine` that keeps the task of the line before saves a part of the work, but still makes one
  text for each line.
