# `std.ip`

`std.ip` reads, writes and compares IPv4 and IPv6 addresses and their networks.

```foundation
import std.ip

const network = ip.ParseNetwork("10.0.0.0/8") else { return }
const address = ip.Parse("10.1.2.3") else { return }
if network.Holds(address) { print(address.Text() + " is inside") }
```

```foundation
struct Address {
    IsSix bool
    High u64
    Low u64
    fn Copy(self) Address
    fn Bits(self) u64
    fn Bytes(self) buffer.Buffer
    fn Text(self) String
    fn Unmapped(self) Address
    fn Compare(self, other Address) i32
    fn Equal(self, other Address) bool
    fn Next(self) Option<Address>
    fn IsLoopback(self) bool
    fn IsGlobal(self) bool
    fn IsMulticast(self) bool
}

struct Network {
    Address Address
    Bits u64
    fn First(self) Address
    fn Last(self) Address
    fn Holds(self, address Address) bool
    fn HoldsAll(self, other Network) bool
    fn Text(self) String
}

fn FromFour(value u64) Address
fn FromSix(high u64, low u64) Address
fn FromBytes(value buffer.Buffer) Option<Address>
fn ParseNetwork(value String) Option<Network>
fn ParseInside(value String) Option<Network>
fn Parse(value String) Option<Address>
```

`Text` writes IPv6 in the short form of RFC 5952. `Parse` refuses IPv4 numbers with leading zeros,
which other readers take for octal. `ParseNetwork` refuses an address with bits after the prefix,
and `ParseInside` drops them.

An IPv4 address inside an IPv6 one does not equal the plain one. Call `Unmapped` before you test an
address against IPv4 networks. `IsGlobal` is false for private, local and reserved ranges.
