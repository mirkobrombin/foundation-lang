; Two loops that test first, where the first test leaves straight to the second one.
target datalayout = "e-m:e-p270:32:32-p271:32:32-p272:64:64-i64:64-i128:128-f80:128-n8:16:32:64-S128"
target triple = "x86_64-unknown-linux-gnu"

@format = private constant [7 x i8] c"%d %d\0A\00"

declare i32 @printf(ptr, ...)

define i32 @sum(i32 %count) {
start:
  %total = alloca i32
  %round = alloca i32
  store i32 0, ptr %total
  store i32 0, ptr %round
  br label %test

test:
  %now = load i32, ptr %round
  %more = icmp slt i32 %now, %count
  br i1 %more, label %body, label %after

body:
  %before = load i32, ptr %total
  %product = mul i32 %now, 3
  %next = add i32 %before, %product
  store i32 %next, ptr %total
  %following = add i32 %now, 1
  store i32 %following, ptr %round
  br label %test

after:
  %left = load i32, ptr %total
  %some = icmp sgt i32 %left, 5
  br i1 %some, label %down, label %done

down:
  %rest = load i32, ptr %total
  %less = sub i32 %rest, 5
  store i32 %less, ptr %total
  br label %after

done:
  %result = load i32, ptr %total
  ret i32 %result
}

define i32 @main() {
start:
  br label %test

test:
  %count = phi i32 [ 0, %start ], [ %next, %body ]
  %more = icmp slt i32 %count, 9
  br i1 %more, label %body, label %done

body:
  %sum = call i32 @sum(i32 %count)
  %written = call i32 (ptr, ...) @printf(ptr @format, i32 %count, i32 %sum)
  %next = add i32 %count, 1
  br label %test

done:
  ret i32 0
}
