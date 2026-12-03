#[repr(C)]
#[derive(Clone, Copy)]
pub struct FoundationString {
    pub data: *const u8,
    pub length: usize,
    pub owned: u8,
}

#[repr(C)]
#[derive(Clone, Copy)]
pub struct NativeContext {
    pub value: i32,
}

#[repr(C)]
#[derive(Clone, Copy)]
pub struct NativeScale {
    pub factor: i32,
}

#[repr(C)]
#[derive(Clone, Copy)]
pub struct NativePoint {
    pub context: NativeContext,
    pub x: i32,
    pub y: i32,
    pub ready: bool,
    pub transform: unsafe extern "C" fn(i32) -> i32,
    pub measure: unsafe extern "C" fn(*const NativeContext) -> i32,
    pub scale: unsafe extern "C" fn(*const NativeScale) -> i32,
}

#[link(name = "sample_native", kind = "static")]
unsafe extern "C" {
    #[link_name = "sample_apply"]
    fn ffi_0(value: i32) -> i32;
    #[link_name = "sample_callback"]
    fn ffi_1(value: i32) -> i32;
    #[link_name = "sample_increment"]
    fn ffi_2(value: i32) -> i32;
    #[link_name = "sample_invoke"]
    fn ffi_3(callback: unsafe extern "C" fn(i32) -> i32, value: i32) -> i32;
    #[link_name = "sample_round_trip"]
    fn ffi_4(value: i32) -> i32;
    #[link_name = "sample_shift"]
    fn ffi_5(point: *const NativePoint, shifted: *mut NativePoint, delta: i32) -> ();
    #[link_name = "sample_sine"]
    fn ffi_6(value: f64) -> f64;
}

pub fn foundation_apply(value: i32) -> i32 {
    unsafe { ffi_0(value) }
}

pub fn foundation_callback(value: i32) -> i32 {
    unsafe { ffi_1(value) }
}

pub fn foundation_increment(value: i32) -> i32 {
    unsafe { ffi_2(value) }
}

pub fn foundation_invoke(callback: unsafe extern "C" fn(i32) -> i32, value: i32) -> i32 {
    unsafe { ffi_3(callback, value) }
}

pub fn foundation_round_trip(value: i32) -> i32 {
    unsafe { ffi_4(value) }
}

pub unsafe fn foundation_shift(point: *const NativePoint, shifted: *mut NativePoint, delta: i32) -> () {
    unsafe { ffi_5(point, shifted, delta) }
}

pub fn foundation_sine(value: f64) -> f64 {
    unsafe { ffi_6(value) }
}
