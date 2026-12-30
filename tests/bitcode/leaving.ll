; The innermost loop leads straight to the only return of the function, which is outside of every
; loop. The outer ones lead there too.
target datalayout = "e-m:e-p270:32:32-p271:32:32-p272:64:64-i64:64-i128:128-f80:128-n8:16:32:64-S128"
target triple = "x86_64-unknown-linux-gnu"

@format = private constant [13 x i8] c"%d %d %d %d\0A\00"
@days = internal global i32 0
@tasks = internal global i32 0
@limit = internal global i32 0

declare i32 @printf(ptr, ...)

define internal i1 @day() noinline {
  %old = load i32, ptr @days
  %new = add i32 %old, 1
  store i32 %new, ptr @days
  %more = icmp slt i32 %new, 4
  ret i1 %more
}

define internal i32 @following(i32 %number) noinline {
  %less = icmp slt i32 %number, 5
  %next = add i32 %number, 1
  %result = select i1 %less, i32 %next, i32 0
  ret i32 %result
}

define internal i1 @work() noinline {
  %old = load i32, ptr @tasks
  %new = add i32 %old, 1
  store i32 %new, ptr @tasks
  %most = load i32, ptr @limit
  %goes = icmp slt i32 %new, %most
  ret i1 %goes
}

define void @two() noinline {
start:
  br label %outer

outer:
  %more = call i1 @day()
  br i1 %more, label %inner, label %done

inner:
  %number = phi i32 [ 0, %outer ], [ %next, %body ]
  %next = call i32 @following(i32 %number)
  %last = icmp eq i32 %next, 0
  br i1 %last, label %outer, label %body

body:
  %goes = call i1 @work()
  br i1 %goes, label %inner, label %done

done:
  ret void
}

define void @three(i32 %often) noinline {
start:
  br label %outer

outer:
  %more = call i1 @day()
  br i1 %more, label %middle, label %done

middle:
  %number = phi i32 [ 0, %outer ], [ %next, %again ]
  %next = call i32 @following(i32 %number)
  %last = icmp eq i32 %next, 0
  br i1 %last, label %outer, label %inner

inner:
  %round = phi i32 [ 0, %middle ], [ %following, %again ]
  %goes = call i1 @work()
  br i1 %goes, label %again, label %done

again:
  %following = add i32 %round, 1
  %enough = icmp sge i32 %following, %often
  br i1 %enough, label %middle, label %inner

done:
  ret void
}

define i32 @main() {
start:
  br label %test

test:
  %most = phi i32 [ 1, %start ], [ %next, %test ]
  store i32 %most, ptr @limit
  store i32 0, ptr @days
  store i32 0, ptr @tasks
  call void @two()
  %days = load i32, ptr @days
  %tasks = load i32, ptr @tasks
  store i32 0, ptr @days
  store i32 0, ptr @tasks
  %often = and i32 %most, 3
  call void @three(i32 %often)
  %days.more = load i32, ptr @days
  %tasks.more = load i32, ptr @tasks
  %written = call i32 (ptr, ...) @printf(ptr @format, i32 %days, i32 %tasks, i32 %days.more, i32 %tasks.more)
  %next = add i32 %most, 3
  %less = icmp slt i32 %next, 60
  br i1 %less, label %test, label %done

done:
  ret i32 0
}
