; Distances from a symbol that no instruction can hold. Passes leave some behind on ways that no
; number takes, and an address may lie anywhere as long as nobody reads there.
target triple = "x86_64-unknown-linux-gnu"

@bytes = global [8 x i8] c"\01\02\03\04\05\06\07\08"
@format = private constant [10 x i8] c"%ld %lx\0A\00\00"

declare i32 @printf(ptr, ...)

define i64 @pick(i64 %n) noinline {
entry:
  %small = icmp ult i64 %n, 8
  br i1 %small, label %near, label %far

near:
  %place = getelementptr i8, ptr @bytes, i64 %n
  %one = load i8, ptr %place
  br label %done

far:
  %two = load i8, ptr getelementptr (i8, ptr @bytes, i64 4294967206)
  br label %done

done:
  %byte = phi i8 [ %one, %near ], [ %two, %far ]
  %word = sext i8 %byte to i64
  br label %loop

loop:
  %round = phi i64 [ 0, %done ], [ %next, %loop ]
  %sum = phi i64 [ %word, %done ], [ %more, %loop ]
  %turned = mul i64 %sum, 31
  %more = xor i64 %turned, %round
  %next = add i64 %round, 1
  %again = icmp ult i64 %next, %n
  br i1 %again, label %loop, label %end

end:
  ret i64 %more
}

define i64 @away(i64 %n) noinline {
  %place = getelementptr i8, ptr getelementptr (i8, ptr @bytes, i64 4294967206), i64 %n
  %there = ptrtoint ptr %place to i64
  %here = ptrtoint ptr @bytes to i64
  %distance = sub i64 %there, %here
  ret i64 %distance
}

define i64 @below() noinline {
  %there = ptrtoint ptr getelementptr (i8, ptr @bytes, i64 -4294967206) to i64
  %here = ptrtoint ptr @bytes to i64
  %distance = sub i64 %there, %here
  ret i64 %distance
}

define i32 @main() {
  %a = call i64 @pick(i64 5)
  %b = call i64 @away(i64 7)
  %c = call i32 (ptr, ...) @printf(ptr @format, i64 %a, i64 %b)
  %d = call i64 @pick(i64 1)
  %e = call i64 @below()
  %f = call i32 (ptr, ...) @printf(ptr @format, i64 %d, i64 %e)
  ret i32 0
}
