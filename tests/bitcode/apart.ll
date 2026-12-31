; A pass makes a loop inside the first of several loops in a row, and its number comes after those
; of the others. Nothing calls the function: it only has to compile.
target datalayout = "e-m:e-p270:32:32-p271:32:32-p272:64:64-i64:64-i128:128-f80:128-n8:16:32:64-S128"
target triple = "x86_64-unknown-linux-gnu"

@format = private constant [4 x i8] c"%p\0A\00"
@kept = internal global ptr @apart

declare i32 @printf(ptr, ...)

define i32 @main() {
  %kept = load volatile ptr, ptr @kept
  %same = icmp eq ptr %kept, @apart
  %shown = select i1 %same, ptr null, ptr %kept
  %ignored = call i32 (ptr, ...) @printf(ptr @format, ptr %shown)
  ret i32 0
}

define void @apart(ptr %arg, i1 %arg1, i1 %arg2) {
bb:
  %i = load ptr, ptr null, align 8
  %i3 = getelementptr i8, ptr %arg, i64 744
  %i4 = getelementptr i8, ptr %arg, i64 40
  br label %bb5

bb5:                                              ; preds = %bb20, %bb
  %i6 = phi ptr [ %i, %bb ], [ %i13, %bb20 ]
  %i7 = icmp eq ptr %i6, null
  br i1 %i7, label %bb8, label %bb12

bb8:                                              ; preds = %bb5
  %i9 = load ptr, ptr %i3, align 8
  %i10 = icmp eq ptr %i9, null
  br i1 %i10, label %bb21, label %bb11

bb11:                                             ; preds = %bb8
  store ptr null, ptr null, align 8
  br label %bb12

bb12:                                             ; preds = %bb11, %bb5
  %i13 = load ptr, ptr null, align 8
  store i32 0, ptr null, align 4
  %i14 = load ptr, ptr null, align 8
  br label %bb15

bb15:                                             ; preds = %bb15, %bb12
  %i16 = phi ptr [ null, %bb15 ], [ %i14, %bb12 ]
  %i17 = load ptr, ptr null, align 8
  %i18 = load ptr, ptr %i4, align 8
  tail call void %i18(ptr null)
  tail call void null(ptr %i16)
  %i19 = icmp eq ptr %i17, null
  br i1 %i19, label %bb20, label %bb15

bb20:                                             ; preds = %bb15
  store i32 0, ptr null, align 4
  br label %bb5

bb21:                                             ; preds = %bb8
  %i22 = load ptr, ptr null, align 8
  br label %bb23

bb23:                                             ; preds = %bb29, %bb21
  %i24 = phi ptr [ %i22, %bb21 ], [ null, %bb29 ]
  br i1 %arg1, label %bb25, label %bb29

bb25:                                             ; preds = %bb23
  %i26 = load ptr, ptr null, align 8
  %i27 = icmp eq ptr %i26, null
  br i1 %i27, label %bb31, label %bb28

bb28:                                             ; preds = %bb25
  store ptr null, ptr null, align 8
  br label %bb29

bb29:                                             ; preds = %bb28, %bb23
  %i30 = phi ptr [ %arg, %bb28 ], [ null, %bb23 ]
  tail call void null(ptr %i30)
  br label %bb23

bb31:                                             ; preds = %bb25
  %i32 = getelementptr i8, ptr %arg, i64 608
  br label %bb33

bb33:                                             ; preds = %bb40, %bb31
  %i34 = phi ptr [ null, %bb31 ], [ null, %bb40 ]
  %i35 = icmp eq ptr %i34, null
  br i1 %i35, label %bb36, label %bb40

bb36:                                             ; preds = %bb33
  %i37 = load ptr, ptr %i32, align 8
  %i38 = icmp eq ptr %i37, null
  br i1 %i38, label %bb42, label %bb39

bb39:                                             ; preds = %bb36
  store ptr null, ptr null, align 8
  br label %bb40

bb40:                                             ; preds = %bb39, %bb33
  %i41 = phi ptr [ null, %bb39 ], [ %arg, %bb33 ]
  tail call void null(ptr %i41)
  br label %bb33

bb42:                                             ; preds = %bb36
  %i43 = load ptr, ptr null, align 8
  %i44 = getelementptr i8, ptr %arg, i64 624
  br label %bb45

bb45:                                             ; preds = %bb51, %bb42
  %i46 = phi ptr [ %i43, %bb42 ], [ null, %bb51 ]
  %i47 = icmp eq ptr %i46, null
  br i1 %i47, label %bb48, label %bb51

bb48:                                             ; preds = %bb45
  %i49 = load ptr, ptr %i44, align 8
  %i50 = icmp eq ptr %i49, null
  br i1 %i50, label %bb53, label %bb51

bb51:                                             ; preds = %bb48, %bb45
  %i52 = phi ptr [ %arg, %bb45 ], [ null, %bb48 ]
  tail call void null(ptr %i52)
  br label %bb45

bb53:                                             ; preds = %bb48
  %i54 = load ptr, ptr null, align 8
  %i55 = icmp eq ptr %i54, null
  br i1 %i55, label %bb62, label %bb56

bb56:                                             ; preds = %bb56, %bb53
  %i57 = phi ptr [ null, %bb56 ], [ null, %bb53 ]
  %i58 = load ptr, ptr null, align 8
  store i32 0, ptr null, align 4
  tail call void null(ptr %i57)
  %i59 = icmp eq ptr %i58, null
  br i1 %i59, label %bb60, label %bb56

bb60:                                             ; preds = %bb56
  %i61 = load ptr, ptr null, align 8
  br label %bb62

bb62:                                             ; preds = %bb60, %bb53
  %i63 = phi ptr [ %i61, %bb60 ], [ null, %bb53 ]
  %i64 = load ptr, ptr null, align 8
  %i65 = icmp eq ptr %i64, null
  br i1 %i65, label %bb70, label %bb66

bb66:                                             ; preds = %bb66, %bb62
  %i67 = phi ptr [ %i69, %bb66 ], [ null, %bb62 ]
  %i68 = phi ptr [ %i67, %bb66 ], [ null, %bb62 ]
  store i32 0, ptr null, align 4
  tail call void null(ptr %i68)
  %i69 = load ptr, ptr null, align 8
  br label %bb66

bb70:                                             ; preds = %bb62
  %i71 = icmp eq ptr %i63, null
  br i1 %i71, label %bb78, label %bb72

bb72:                                             ; preds = %bb72, %bb70
  %i73 = phi ptr [ null, %bb72 ], [ null, %bb70 ]
  %i74 = load ptr, ptr %i73, align 8
  %i75 = load ptr, ptr null, align 8
  %i76 = load ptr, ptr %i75, align 8
  tail call void %i76(ptr null)
  %i77 = icmp eq ptr %i74, null
  br i1 %i77, label %bb78, label %bb72

bb78:                                             ; preds = %bb72, %bb70
  br i1 %arg2, label %bb84, label %bb79

bb79:                                             ; preds = %bb79, %bb78
  %i80 = phi ptr [ %i81, %bb79 ], [ null, %bb78 ]
  %i81 = load ptr, ptr %i80, align 8
  %i82 = load ptr, ptr null, align 8
  %i83 = load ptr, ptr %i82, align 8
  tail call void %i83(ptr null)
  br label %bb79

bb84:                                             ; preds = %bb78
  %i85 = load ptr, ptr inttoptr (i64 296 to ptr), align 8
  %i86 = load ptr, ptr %i85, align 8
  %i87 = load ptr, ptr null, align 8
  tail call void %i86(ptr %i87)
  %i88 = load ptr, ptr inttoptr (i64 16 to ptr), align 8
  %i89 = load ptr, ptr null, align 8
  tail call void %i88(ptr %i89)
  %i90 = load ptr, ptr inttoptr (i64 112 to ptr), align 8
  %i91 = load ptr, ptr %i90, align 8
  %i92 = load ptr, ptr null, align 8
  tail call void %i91(ptr %i92)
  %i93 = load ptr, ptr null, align 8
  %i94 = load ptr, ptr inttoptr (i64 120 to ptr), align 8
  tail call void %i93(ptr %i94)
  %i95 = load ptr, ptr null, align 8
  tail call void null(ptr %i95)
  %i96 = load ptr, ptr null, align 8
  tail call void null(ptr %i96)
  store i32 0, ptr null, align 4
  store i32 0, ptr null, align 4
  %i97 = load ptr, ptr null, align 8
  tail call void null(ptr %i97)
  %i98 = load ptr, ptr null, align 8
  tail call void null(ptr %i98)
  %i99 = load ptr, ptr null, align 8
  tail call void null(ptr %i99)
  %i100 = load ptr, ptr null, align 8
  tail call void null(ptr %i100)
  store i32 0, ptr null, align 4
  ret void
}
