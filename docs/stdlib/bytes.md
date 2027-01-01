# `std.bytes`

`std.bytes.Bytes` owns arbitrary binary data without weakening the UTF-8 invariant of `String`.
Construction copies text bytes, `Copy` creates independent storage, and `Text` validates UTF-8
before returning a String. `Len`, `At`, and `Slice` inspect or copy bounded ranges without exposing
native storage. `Close` is idempotent, and automatic destruction clears the complete backing
allocation before release.
`ReplaceWithCopy` copies a source into an existing owner and clears its previous storage.
A closed source returns `Closed` and leaves the destination intact.

`Random(length)` returns up to 16 MiB from the operating system cryptographic random source. It
returns `TooLarge` before allocation when the requested length exceeds that bound and
`EntropyUnavailable` when the platform source fails. Random storage follows the same clearing and
ownership rules as every other `Bytes` value.

```foundation
import std.bytes

const value = bytes.FromText("Foundation")
const encoded = bytes.EncodeBase64URL(value) else error {
    return .Err(error)
}
const decoded = bytes.DecodeBase64URL(encoded) else error {
    return .Err(error)
}
```

`NewBuilder(limit)` creates a bounded binary builder. `WriteByte` accepts one value from 0 through
255, `Write` copies another `Bytes` value, and `SetByte` replaces a byte already written without
changing the length. `Finish` consumes the builder. Growth never exceeds the declared limit.
Closing or dropping an unfinished builder clears its allocated capacity.

Base64URL uses the canonical unpadded RFC 4648 alphabet. Decoding rejects padding, invalid
characters, impossible lengths, and nonzero unused tail bits. `HmacSha256` returns an owned
32-byte digest. `ConstantTimeEqual` compares equal-length values without a data-dependent early
exit and is the required comparison for authentication tags. `Pbkdf2Sha256` derives a 32-byte key
with a caller-selected iteration count between 1 and 10,000,000.

`EncodeBase64` and `DecodeBase64` provide canonical padded standard Base64 for protocols that
require it. `EncryptAES256GCM` and `DecryptAES256GCM` require a 32-byte key and use the supplied
String as associated data. Encryption returns `nonce || ciphertext || tag` with a 12-byte random
nonce and 16-byte authentication tag. Authentication failure never returns partial plaintext.

`SecretMemory` is a low-level synchronized store used by `foundation.secrets`. It copies values on
set and get, supports explicit shared ownership through `Clone`, and clears native key/value memory
on replacement, deletion, and final close. Application code should prefer the framework store.

`RuntimeHandle`, `TakeRuntimeHandle`, and `ClaimRuntimeHandle` are the low-level bridge used by
first-party packages that exchange owned bytes with the runtime ABI. `RuntimeHandle` borrows one
opaque handle for a call. `TakeRuntimeHandle` consumes a `Bytes` owner and transfers its handle to
the callback. `ClaimRuntimeHandle` transfers one runtime allocation back into a `Bytes` owner.
The library cannot check the number, so outside `std` and `foundation` this call is valid only in
`unsafe` (`FDN2213`).
Mutable storage is never exposed. Application code should use typed byte operations instead of
persisting or comparing handles.

`FromArray` makes a value of an `array.Array<u8>` and keeps its memory, so nothing is copied.
`AppendTo` adds the bytes of a value at the end of an array.

`CopyFromRaw` copies a native byte range into owned `Bytes`. `Bytes.CopyToRaw` copies the complete
value into caller-owned native storage and rejects a destination with insufficient capacity. These
operations are for native adapters that cannot exchange runtime handles. The caller remains
responsible for proving pointer validity at the raw boundary.
