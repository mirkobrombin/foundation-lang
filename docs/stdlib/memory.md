# `std.memory`

`std.memory` gives unsafe code raw storage. Each thread keeps up to 16 freed blocks of each size
class up to 1 KiB, so short-lived storage does not return to the system allocator every time.

```foundation
import std.memory

// SAFETY: The block holds four initialized values and is released once with its size.
unsafe {
    const block = memory.Allocate(4 * sizeOf<usize>())
    if isNull(block) { panic("allocation") }
    const values = pointerCast<*usize>(block)
    *(values + 3) = 7
    memory.Release(block, 4 * sizeOf<usize>())
}
```

The public surface is:

```foundation
fn Allocate(size usize) *void
fn Resize(block *void, previous usize, size usize) *void
fn Release(block *void, size usize) void
```

Every call needs `unsafe`. The caller passes back the size of the last `Allocate` or `Resize`.
`Allocate` and `Resize` return null when no storage is left, and `Resize` then leaves the block in
place. Any thread may release a block. A second release that finds the block still kept by the
thread panics.
