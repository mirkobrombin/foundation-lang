; Blocks that stand before the ones that compute what they read.
target datalayout = "e-m:e-p270:32:32-p271:32:32-p272:64:64-i64:64-i128:128-f80:128-n8:16:32:64-S128"
target triple = "x86_64-unknown-linux-gnu"

@format = private constant [7 x i8] c"%d %d\0A\00"

declare i32 @printf(ptr, ...)

define i32 @pick(i32 %left, i32 %right) noinline {
  br label %compute

leave:
  %sum = add i32 %larger, %twice
  ret i32 %sum

compute:
  %round = phi i32 [ 0, %0 ], [ %next, %compute ]
  %next = add i32 %round, 1
  %above = icmp sgt i32 %left, %right
  %larger = select i1 %above, i32 %left, i32 %right
  %half = xor i32 %left, 5
  %twice = shl i32 %half, 1
  %again = icmp slt i32 %next, 3
  br i1 %again, label %compute, label %leave
}

define i32 @main() {
  %first = call i32 @pick(i32 7, i32 4)
  %second = call i32 @pick(i32 -3, i32 20)
  call i32 (ptr, ...) @printf(ptr @format, i32 %first, i32 %second)
  ret i32 0
}
