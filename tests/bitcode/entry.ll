target datalayout = "e-m:e-p270:32:32-p271:32:32-p272:64:64-i64:64-i128:128-f80:128-n8:16:32:64-S128"
target triple = "x86_64-unknown-linux-gnu"

define i32 @again(i32 %number) {
start:
  switch i32 %number, label %start [
    i32 1, label %a
    i32 2, label %b
    i32 3, label %c
    i32 4, label %d
    i32 5, label %e
    i32 6, label %f
    i32 7, label %g
    i32 8, label %h
  ]
a:
  ret i32 10
b:
  ret i32 23
c:
  ret i32 31
d:
  ret i32 47
e:
  ret i32 52
f:
  ret i32 68
g:
  ret i32 79
h:
  ret i32 85
}
