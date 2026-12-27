# `std.buffer`

`std.buffer` holds bytes that change, in one block that grows at its end. A byte is a number from 0
to 255. `std.bytes` holds bytes that do not change.

```foundation
import std.buffer
import std.format

var out = buffer.New()
out.PushBig(258, 2)
out.AddText("ok")
print(out.Hex())
var from = buffer.Read($out)
const number = from.Big(2) else { return }
print("read " + format.U64(number))
```

```foundation
struct Buffer {
    fn Len(self) usize
    fn IsEmpty(self) bool
    fn At(self, index usize) u64
    fn Set(&self, index usize, value u64) void
    fn Push(&self, value u64) void
    fn PushBig(&self, value u64, size usize) void
    fn PushLittle(&self, value u64, size usize) void
    fn PushVarint(&self, value u64) void
    fn PushCode(&self, code u64) void
    fn Big(self, index usize, size usize) u64
    fn Little(self, index usize, size usize) u64
    fn SetBig(&self, index usize, value u64, size usize) void
    fn SetLittle(&self, index usize, value u64, size usize) void
    fn Alike(self, first usize, second usize, most usize) usize
    fn Add(&self, part Buffer) void
    fn AddPart(&self, from Buffer, start usize, end usize) void
    fn AddText(&self, part String) void
    fn AddBytes(&self, part bytes.Bytes) void
    fn Repeat(&self, distance usize, size usize) void
    fn Resize(&self, count usize, fill u64) void
    fn Clear(&self) void
    fn Copy(self) Buffer
    fn Part(self, start usize, end usize) Buffer
    fn Equal(self, other Buffer) bool
    fn Compare(self, other Buffer) i32
    fn Find(self, value u64, from usize) Option<usize>
    fn FindPart(self, part Buffer, from usize) Option<usize>
    fn Holds(self, part Buffer, index usize) bool
    fn Text(self) Option<String>
    fn Bytes(self) own bytes.Bytes
    fn Hex(self) String
}

struct Reader {
    fn Position(self) usize
    fn Left(self) usize
    fn Peek(self) Option<u64>
    fn Byte(&self) Option<u64>
    fn Big(&self, size usize) Option<u64>
    fn Little(&self, size usize) Option<u64>
    fn Varint(&self) Option<u64>
    fn Take(&self, size usize) Option<Buffer>
    fn Text(&self, size usize) Option<String>
    fn Skip(&self, size usize) bool
}

fn New() Buffer
fn FromText(value String) Buffer
fn FromBytes(value bytes.Bytes) Buffer
fn FromHex(value String) Option<Buffer>
fn ZigZag(value i64) u64
fn UnZigZag(value u64) i64
fn Signed(value u64) i64
fn Unsigned(value i64) u64
fn Widened(bits u64, exponent u64, fraction u64) u64
fn Narrowed(bits u64, exponent u64, fraction u64) Option<u64>
fn Single(bits u64) u64
fn Read($data Buffer) Reader
```

`At`, `Set`, `Big`, `Little` and `Part` panic past the end, as an array index does. A `Reader`
returns nothing there and does not move, so it is the one to use on data that comes from outside.

`Repeat` copies bytes that lie before the end, as compressed formats do. `PushVarint` and `Varint`
use groups of seven bits, and `ZigZag` keeps small negative numbers short. `Widened`, `Narrowed` and
`Single` convert the bits of 16-bit and 32-bit real numbers.

`Equal` stops at the first difference. Do not compare secrets with it.
