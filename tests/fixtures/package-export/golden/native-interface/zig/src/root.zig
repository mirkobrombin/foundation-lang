pub const FoundationString = extern struct {
    data: [*c]const u8,
    length: usize,
    owned: u8,
};

pub const NativeContext = extern struct {
    value: i32,
};

pub const NativeScale = extern struct {
    factor: i32,
};

pub const NativePoint = extern struct {
    context: NativeContext,
    x: i32,
    y: i32,
    ready: bool,
    transform: *const fn (i32) callconv(.c) i32,
    measure: *const fn (?*const NativeContext) callconv(.c) i32,
    scale: *const fn (?*const NativeScale) callconv(.c) i32,
};

extern fn sample_apply(value: i32) callconv(.c) i32;
pub fn foundationApply(value: i32) i32 {
    return sample_apply(value);
}

extern fn sample_callback(value: i32) callconv(.c) i32;
pub fn foundationCallback(value: i32) i32 {
    return sample_callback(value);
}

extern fn sample_increment(value: i32) callconv(.c) i32;
pub fn foundationIncrement(value: i32) i32 {
    return sample_increment(value);
}

extern fn sample_invoke(callback: *const fn (i32) callconv(.c) i32, value: i32) callconv(.c) i32;
pub fn foundationInvoke(callback: *const fn (i32) callconv(.c) i32, value: i32) i32 {
    return sample_invoke(callback, value);
}

extern fn sample_round_trip(value: i32) callconv(.c) i32;
pub fn foundationRoundTrip(value: i32) i32 {
    return sample_round_trip(value);
}

extern fn sample_shift(point: ?*const NativePoint, shifted: ?*NativePoint, delta: i32) callconv(.c) void;
pub fn foundationShift(point: ?*const NativePoint, shifted: ?*NativePoint, delta: i32) void {
    sample_shift(point, shifted, delta);
}

extern fn sample_sine(value: f64) callconv(.c) f64;
pub fn foundationSine(value: f64) f64 {
    return sample_sine(value);
}
