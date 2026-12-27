# `std.sha2`

`std.sha2` computes the SHA-2 digests and HMAC over them. `bytes.SumSha256` stays the short way to
one SHA-256 digest.

```foundation
import std.buffer
import std.bytes
import std.sha2

const digest = sha2.Sum(.SHA512, bytes.FromText("abc"))
print(buffer.FromBytes(digest).Hex())
```

```foundation
enum Kind {
    SHA224
    SHA256
    SHA384
    SHA512
    SHA512For256
}

struct Hasher {
    fn Write(&self, data bytes.Bytes) void
    fn Sum(self) own bytes.Bytes
}

fn Size(kind Kind) u64
fn BlockSize(kind Kind) u64
fn New(kind Kind) Hasher
fn Sum(kind Kind, data bytes.Bytes) own bytes.Bytes
fn Hmac(kind Kind, key bytes.Bytes, data bytes.Bytes) own bytes.Bytes
```

A `Hasher` takes data in pieces, and `Sum` can be called on the way without changing it.
`SHA512For256` is SHA-512/256.

These digests are fast, so they do not protect passwords. Compare an HMAC with
`bytes.ConstantTimeEqual`.
