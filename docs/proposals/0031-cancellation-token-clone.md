# 0031: Clone a cancellation token

Status: accepted

## User problem

A library that receives a cancellation token cannot forward it to more than
one owned task. Creating tokens through the source would also give that
library the ability to request cancellation.

## Design

`std.concurrent.Cancellation.Clone(self) Cancellation` returns an owned token
for the same state and keeps the existing token valid. Both tokens observe the
same request and each releases one reference when dropped.

## Compatibility

Existing signatures and the native ABI stay the same.

## Diagnostics

No new diagnostics.

## Implementation

Add the method to `std.concurrent` and document it alongside `Token()`.
The method uses the existing runtime retain operation.

## Tests

The cancellation fixture drops the original token and checks that a task
using the clone still observes the source request on both backends.

## Alternatives

Passing the source lets the recipient cancel work. Passing a single token
keeps that authority separate but limits callers to one owned task.
