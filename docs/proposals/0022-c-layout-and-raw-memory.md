# 0022: C layout and raw memory

Status: accepted

## User problem

Foundation can describe a C structure only when every field is a machine scalar, a raw pointer, a
direct C function pointer, or another such structure. Kernel and library structures routinely
contain fixed arrays (`char name[16]`), unions (`union { struct sockaddr_in in; ... }`), bitfields,
explicit alignment, packed layouts, and a trailing flexible array (`struct inotify_event`,
`struct nlmsghdr` payloads). A package that needs any of them writes a C file that copies fields in
and out. Device and firmware code also needs volatile access and integer addresses, which Foundation
cannot express. Taking the address of a local or field to hand it to C is impossible outside slice
`.pointer`.

## Design

### Explicit C layout

`@layout(c)` on a struct declares that its fields follow the C rules of the selected target, in
declaration order, with natural alignment and tail padding.

```foundation
@layout(c)
struct InotifyEvent {
    Wd i32
    Mask u32
    Cookie u32
    Len u32
    @flexible Name [0]u8
}
```

The structures accepted today without the attribute keep their implicit checked layout. Every
feature below requires `@layout(c)`.

A `@layout(c)` field may have:

- any machine scalar, raw pointer, or direct C function pointer;
- another `@layout(c)` struct or `union`;
- a fixed array `[N]T` of any of these, including nested arrays;
- `@flexible` on the last field only, with type `[0]T`. It contributes alignment but no size, as a
  C flexible array member. Its elements are reached only through raw pointers. The struct needs at
  least one other field, and a struct with a flexible member cannot be a field or array element of
  another C layout.

### Alignment and packing

- `@align(N)` on a struct raises its alignment to `N`; on a field it raises that field's
  alignment. `N` is a power of two no larger than 8192. Lowering alignment below the natural value
  is rejected; the natural value is the largest alignment of the type on any supported target, so
  a declaration valid for one triple is valid for all of them.
- `@packed` on a struct removes all padding and sets alignment to 1, as `__attribute__((packed))`.
  A field `@align(N)` still applies inside a packed struct. Reading or writing a misaligned field of
  a packed struct is safe: generated code uses unaligned accesses. A borrow (`&`, an edit or read
  receiver, an implicit view argument, or iteration over the field) of a field whose alignment in
  the packed struct is below its natural alignment is rejected, because references assume natural
  alignment; the field is copied out instead. Taking a raw pointer to such a field yields `*T` with
  alignment 1, recorded in the type as `*align(1) T`.

### Unions

```foundation
@layout(c)
union SocketAddress {
    Family u16
    Inet SockaddrIn
    Inet6 SockaddrIn6
    Unix SockaddrUn
}
```

A union has the size of its largest field rounded to its strictest alignment. Constructing it names
exactly one field. Writing any field is safe. Reading a field is valid only in `unsafe`, because
Foundation cannot know which field was last written. Unions cannot contain owners, Strings, or
drop-requiring types.

### Bitfields

`@bits(W)` on an integer field of a `@layout(c)` struct declares a C bitfield of width `W`. Adjacent
bitfields pack according to the target C ABI, including the allocation unit rules for the field's
declared type. Reading is safe. Writing is safe and checked: a value that does not fit in `W` bits
panics with an arithmetic diagnostic. Taking the address of a bitfield is rejected.

### Layout queries

- `alignOf<T>() usize` returns the alignment of `T` on the selected target.
- `offsetOf<T>("Field") usize` returns the byte offset of a field of a `@layout(c)` struct or union.
  The argument is a string literal naming an existing field; nested paths use dots
  (`"Header.Length"`).

Both are compile-time constants, like `sizeOf`.

### Raw memory operations

These builtins are valid only inside `unsafe`:

- `addressOf(place)` returns `*T` for a mutable place of type `T`, and `*const T` for a read-only
  one. The place must be a local, a field, or an array element; the pointer is valid while the
  place is alive and not moved.
- `volatileRead(pointer *const T) T` and `volatileWrite(pointer *T, value T) void` perform one
  access that the optimizer neither removes, merges, nor reorders against other volatile
  accesses. `T` must be a machine scalar.
- `pointerFromAddress<P>(address usize) P` produces a raw pointer from an integer address.
- `pointerAddress(pointer) usize` returns the address of a raw pointer. This last one is safe,
  because it does not dereference.
- `copyMemory(destination *void, source *const void, length usize) void` and
  `setMemory(destination *void, value u8, length usize) void` lower to `memcpy` and `memset`
  semantics without depending on a C library under `freestanding`.

## Compatibility

Existing structures keep their layout and meaning. `union`, `@layout`, `@align`, `@packed`,
`@bits`, and `@flexible` are new compiler-known attributes and declarations. A package that already
declares a typed attribute with one of these names keeps it under its qualified import; the
unqualified spelling refers to the compiler attribute. PII gains layout records for arrays, unions,
bitfields, alignment, packing, and flexible members under a new ABI minor.

## Diagnostics

- `FDN2500`: a `@layout(c)` field type that has no C representation.
- `FDN2501`: `@flexible` on a field that is not last, or whose type is not `[0]T`.
- `FDN2502`: an `@align` value that is not a power of two or is below the natural alignment.
- `FDN2503`: `@bits` on a non-integer field, a width of zero, or a width larger than the type.
- `FDN2504`: a union field read outside `unsafe`, or a union containing a drop-requiring type.
- `FDN2505`: `offsetOf` naming an unknown field, a bitfield, or a type without C layout.
- `FDN2506`: `addressOf` on a temporary, a bitfield, or a moved place.
- `FDN2507`: `volatileRead` or `volatileWrite` on a type that is not a machine scalar.
- `FDN2508`: a borrow of a packed struct field that may be misaligned.
- The existing unsafe-context diagnostic covers every builtin listed as unsafe-only.

## Implementation

- Parser and FIR: `union`, the attributes, the layout queries, and the raw memory builtins.
- Semantic analysis: one layout engine per target triple, shared by the C header emitter, both
  backends, PII, and `import-c` (0024). Its result is checked against Clang for every supported
  triple in the test suite.
- C backend: emits the same C declarations, including `_Alignas`, packed attributes, and bitfields.
- LLVM backend: emits explicit struct types with padding fields and byte-addressed bitfield access.
- Self-hosted compiler: the same layout engine in Foundation.
- `emit-c-header` and PII: the new layout records.

## Tests

- For every supported triple, `sizeOf`, `alignOf`, and `offsetOf` of a corpus of kernel and library
  structures (`stat`, `sockaddr_storage`, `inotify_event`, `nlmsghdr`, `input_event`,
  `v4l2_format`, `GValue`, `GstPluginDesc`) match Clang's values for the same declarations.
- Bitfield read and write round trips match a C reference compiled with Clang.
- Writing an out-of-range bitfield value panics at the source location.
- Packed field access works on targets that trap on misaligned loads.
- Volatile accesses are not merged in optimized LLVM output.
- Each diagnostic has a failing fixture.

## Alternatives

- Keep these structures in C helpers. Rejected: it is the reason every system package carries C.
- Infer C layout for every struct. Rejected: Foundation structs keep the freedom to reorder and
  compress fields; the C contract is opt-in and explicit.
